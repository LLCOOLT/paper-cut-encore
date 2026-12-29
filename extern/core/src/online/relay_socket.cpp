#include "pcc/relay_socket.h"

#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>
#endif

namespace pcc {
namespace online {

/** One connection. The game and its two threads hold it together; whoever lets go last deletes it. */
struct RelaySocket::Link {
    mutable std::mutex mutex;
    std::condition_variable wake;
    State state = STATE_OPENING;
    std::string error, refusal;
    int closeCode = 0;
    std::deque<Message> in, out;
    size_t backlog = 0;
    bool isStopping = false;
    bool isLeaving = false;

    void end(const std::string& why) {
        std::lock_guard<std::mutex> lock(mutex);
        if (state != STATE_CLOSED) {
            state = STATE_CLOSED;
            error = why;
        }
        wake.notify_all();
    }
};

namespace {

#ifdef _WIN32

const DWORD HANDSHAKE_MS = 15000;
const DWORD SEND_MS = 10000;
const size_t MAX_MESSAGE = 2u << 20;  // the relay passes up to 1 MB
const size_t MAX_WAITING = 8u << 20;  // more than a game leaves unread only when it hangs

/** The three handles of WinHTTP, closed in their order. */
struct Handles {
    HINTERNET session = nullptr, connection = nullptr, request = nullptr, socket = nullptr;
    ~Handles() {
        for (HINTERNET handle : {socket, request, connection, session}) {
            if (handle != nullptr) {
                WinHttpCloseHandle(handle);
            }
        }
    }
};

std::wstring Widen(const std::string& text) { return std::wstring(text.begin(), text.end()); }  // ASCII

struct Url {
    bool isSecure = false;
    std::string host, path;
    int port = 0;

    bool parse(const std::string& url) {
        const size_t start = url.compare(0, 6, "wss://") == 0 ? 6 : url.compare(0, 5, "ws://") == 0 ? 5 : 0;
        if (start == 0) {
            return false;
        }
        isSecure = start == 6;
        const size_t slash = url.find('/', start);
        host = url.substr(start, slash == std::string::npos ? std::string::npos : slash - start);
        path = slash == std::string::npos ? "/" : url.substr(slash);
        port = isSecure ? 443 : 80;
        const size_t bracket = host.rfind(']');
        const size_t colon = host.rfind(':');
        if (colon != std::string::npos && (bracket == std::string::npos || colon > bracket)) {
            port = atoi(host.c_str() + colon + 1);
            host.resize(colon);
        }
        return !host.empty() && port > 0 && port < 65536;
    }
};

/** Connects and changes to the WebSocket. */
bool Connect(RelaySocket::Link* link, const std::string& address, Handles* handles) {
    const auto fail = [link](const char* what) {
        link->end(std::string(what) + " failed, error " + std::to_string(GetLastError()));
        return false;
    };
    Url url;
    if (!url.parse(address)) {
        link->end("not an address of a relay");
        return false;
    }
    handles->session = WinHttpOpen(L"paper-cut-core", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                                   WINHTTP_NO_PROXY_BYPASS, 0);
    if (handles->session == nullptr) {
        return fail("WinHttpOpen");
    }
    WinHttpSetTimeouts(handles->session, HANDSHAKE_MS, HANDSHAKE_MS, SEND_MS, HANDSHAKE_MS);
    handles->connection =
        WinHttpConnect(handles->session, Widen(url.host).c_str(), static_cast<INTERNET_PORT>(url.port), 0);
    if (handles->connection == nullptr) {
        return fail("WinHttpConnect");
    }
    handles->request =
        WinHttpOpenRequest(handles->connection, L"GET", Widen(url.path).c_str(), nullptr, WINHTTP_NO_REFERER,
                           WINHTTP_DEFAULT_ACCEPT_TYPES, url.isSecure ? WINHTTP_FLAG_SECURE : 0);
    if (handles->request == nullptr) {
        return fail("WinHttpOpenRequest");
    }
    if (!WinHttpSetOption(handles->request, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, nullptr, 0) ||
        !WinHttpSendRequest(handles->request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, nullptr, 0, 0, 0) ||
        !WinHttpReceiveResponse(handles->request, nullptr)) {
        return fail("the connection");
    }
    DWORD status = 0, size = sizeof(status);
    WinHttpQueryHeaders(handles->request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX);
    if (status != 101) {
        wchar_t word[32] = {};
        size = sizeof(word) - sizeof(word[0]);
        if (WinHttpQueryHeaders(handles->request, WINHTTP_QUERY_CUSTOM, L"X-Papercut-Refused", word, &size,
                                WINHTTP_NO_HEADER_INDEX)) {
            std::lock_guard<std::mutex> lock(link->mutex);
            for (const wchar_t* c = word; *c != 0; c++) {
                link->refusal += static_cast<char>(*c < 0x80 ? *c : '?');
            }
        }
        link->end("the relay answered " + std::to_string(status));
        return false;
    }
    DWORD forever = 0;  // a room may be quiet for as long as it likes
    WinHttpSetOption(handles->request, WINHTTP_OPTION_RECEIVE_TIMEOUT, &forever, sizeof(forever));
    handles->socket = WinHttpWebSocketCompleteUpgrade(handles->request, 0);
    if (handles->socket == nullptr) {
        return fail("the change to a WebSocket");
    }
    WinHttpSetOption(handles->socket, WINHTTP_OPTION_RECEIVE_TIMEOUT, &forever, sizeof(forever));
    return true;
}

/** Sends what the game puts in, and the close at the end. */
void RunSender(std::shared_ptr<RelaySocket::Link> link, std::shared_ptr<Handles> handles) {
    for (;;) {
        RelaySocket::Message message;
        {
            std::unique_lock<std::mutex> lock(link->mutex);
            link->wake.wait(lock, [&link] {
                return !link->out.empty() || link->isStopping || link->state == RelaySocket::STATE_CLOSED;
            });
            if (link->state == RelaySocket::STATE_CLOSED) {
                return;
            }
            if (link->out.empty()) {
                break;  // told to stop, and everything is sent
            }
            message = std::move(link->out.front());
            link->out.pop_front();
        }
        void* data = message.isText ? static_cast<void*>(&message.text[0]) : message.bytes.data();
        const DWORD size = static_cast<DWORD>(message.isText ? message.text.size() : message.bytes.size());
        const DWORD error = WinHttpWebSocketSend(handles->socket,
                                                 message.isText ? WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE
                                                                : WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE,
                                                 data, size);
        {
            std::lock_guard<std::mutex> lock(link->mutex);
            link->backlog -= size;
        }
        if (error != NO_ERROR) {
            link->end("sending failed, error " + std::to_string(error));
            break;
        }
    }
    bool isLeaving;
    {
        std::lock_guard<std::mutex> lock(link->mutex);
        isLeaving = link->isLeaving;
    }
    // The receiving thread wakes when the relay answers the close, or gives up with it.
    DWORD limit = SEND_MS;
    WinHttpSetOption(handles->socket, WINHTTP_OPTION_RECEIVE_TIMEOUT, &limit, sizeof(limit));
    WinHttpWebSocketShutdown(
        handles->socket,
        isLeaving ? WINHTTP_WEB_SOCKET_SUCCESS_CLOSE_STATUS : WINHTTP_WEB_SOCKET_ENDPOINT_TERMINATED_CLOSE_STATUS,
        nullptr, 0);
}

void RunReceiver(std::shared_ptr<RelaySocket::Link> link, std::string url) {
    std::shared_ptr<Handles> handles = std::make_shared<Handles>();
    if (!Connect(link.get(), url, handles.get())) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(link->mutex);
        link->state = RelaySocket::STATE_OPEN;
    }
    std::thread sender(RunSender, link, handles);
    Bytes buffer(64 * 1024), message;
    for (;;) {
        DWORD size = 0;
        WINHTTP_WEB_SOCKET_BUFFER_TYPE type;
        const DWORD error =
            WinHttpWebSocketReceive(handles->socket, buffer.data(), static_cast<DWORD>(buffer.size()), &size, &type);
        if (error != NO_ERROR) {
            link->end("receiving failed, error " + std::to_string(error));
            break;
        }
        if (type == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE) {
            USHORT code = 0;
            BYTE reason[WINHTTP_WEB_SOCKET_MAX_CLOSE_REASON_LENGTH];
            DWORD length = 0;
            WinHttpWebSocketQueryCloseStatus(handles->socket, &code, reason, sizeof(reason), &length);
            {
                std::lock_guard<std::mutex> lock(link->mutex);
                link->closeCode = code;
            }
            link->end("closed with " + std::to_string(code));
            break;
        }
        message.insert(message.end(), buffer.begin(), buffer.begin() + size);
        const bool isText = type == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE;
        if (isText || type == WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE) {
            RelaySocket::Message whole;
            whole.isText = isText;
            if (isText) {
                whole.text.assign(message.begin(), message.end());
            } else {
                whole.bytes.swap(message);
            }
            message.clear();
            std::lock_guard<std::mutex> lock(link->mutex);
            link->in.push_back(std::move(whole));
        }
        size_t waiting = message.size();
        {
            std::lock_guard<std::mutex> lock(link->mutex);
            for (const RelaySocket::Message& one : link->in) {
                waiting += one.isText ? one.text.size() : one.bytes.size();
            }
        }
        if (message.size() > MAX_MESSAGE || waiting > MAX_WAITING) {
            link->end("too much came in");
            break;
        }
    }
    sender.join();
}

#endif

}  // namespace

bool HasRelaySocket() {
#ifdef _WIN32
    return true;
#else
    return false;  // needs a TLS library
#endif
}

RelaySocket::RelaySocket() {}
RelaySocket::~RelaySocket() { close(true); }

void RelaySocket::open(const std::string& url) {
    close(false);
    m_Link = std::make_shared<Link>();
#ifdef _WIN32
    std::thread(RunReceiver, m_Link, url).detach();
#else
    m_Link->end("there is no online play on this system yet");
#endif
}

RelaySocket::State RelaySocket::getState() const {
    if (m_Link == nullptr) {
        return STATE_IDLE;
    }
    std::lock_guard<std::mutex> lock(m_Link->mutex);
    return m_Link->state;
}

std::string RelaySocket::getError() const {
    if (m_Link == nullptr) {
        return "";
    }
    std::lock_guard<std::mutex> lock(m_Link->mutex);
    return m_Link->error;
}

std::string RelaySocket::getRefusal() const {
    if (m_Link == nullptr) {
        return "";
    }
    std::lock_guard<std::mutex> lock(m_Link->mutex);
    return m_Link->refusal;
}

int RelaySocket::getCloseCode() const {
    if (m_Link == nullptr) {
        return 0;
    }
    std::lock_guard<std::mutex> lock(m_Link->mutex);
    return m_Link->closeCode;
}

void RelaySocket::send(const Bytes& bytes) {
    if (m_Link == nullptr || bytes.empty()) {
        return;
    }
    std::lock_guard<std::mutex> lock(m_Link->mutex);
    if (m_Link->state == STATE_OPEN) {
        Message message;
        message.bytes = bytes;
        m_Link->out.push_back(std::move(message));
        m_Link->backlog += bytes.size();
        m_Link->wake.notify_all();
    }
}

void RelaySocket::sendText(const std::string& text) {
    if (m_Link == nullptr || text.empty()) {
        return;
    }
    std::lock_guard<std::mutex> lock(m_Link->mutex);
    if (m_Link->state == STATE_OPEN) {
        Message message;
        message.isText = true;
        message.text = text;
        m_Link->out.push_back(std::move(message));
        m_Link->backlog += text.size();
        m_Link->wake.notify_all();
    }
}

size_t RelaySocket::getBacklog() const {
    if (m_Link == nullptr) {
        return 0;
    }
    std::lock_guard<std::mutex> lock(m_Link->mutex);
    return m_Link->backlog;
}

bool RelaySocket::take(Message* message) {
    if (m_Link == nullptr) {
        return false;
    }
    std::lock_guard<std::mutex> lock(m_Link->mutex);
    if (m_Link->in.empty()) {
        return false;
    }
    *message = std::move(m_Link->in.front());
    m_Link->in.pop_front();
    return true;
}

void RelaySocket::close(bool isLeaving) {
    if (m_Link == nullptr) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(m_Link->mutex);
        m_Link->isStopping = true;
        m_Link->isLeaving = isLeaving;
        m_Link->wake.notify_all();
    }
    m_Link.reset();
}

}  // namespace online
}  // namespace pcc
