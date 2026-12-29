// The one file of this module with system headers: WinHTTP's WebSocket on Windows, and where the other systems keep
// their root certificates.
#include "system.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
// (after windows.h)
#include <winhttp.h>

#include <atomic>
#include <mutex>
#include <string>

#include "url.h"
#endif

namespace pcc {
namespace archipelago {

#ifdef _WIN32

namespace {

std::wstring Widen(const std::string& text) {
    std::wstring wide(text.size(), L'\0');
    const int size = MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), &wide[0], int(wide.size()));
    wide.resize(size > 0 ? size_t(size) : 0);
    return wide;
}

/** A failed call's reason, in words for the common ones (the status line shows it). */
std::string GetReason(const std::string& what) {
    const DWORD code = GetLastError();
    const char* why = "";
    switch (code) {
        case ERROR_WINHTTP_TIMEOUT:
            why = "no answer in 10 s, ";
            break;
        case ERROR_WINHTTP_CANNOT_CONNECT:
            why = "nothing answers at that address and port, ";
            break;
        case ERROR_WINHTTP_NAME_NOT_RESOLVED:
            why = "the address's name isn't known, ";
            break;
        case ERROR_WINHTTP_CONNECTION_ERROR:
            why = "the server closed the connection, ";
            break;
        case ERROR_WINHTTP_SECURE_FAILURE:
            why = "the secure (wss://) handshake failed, ";
            break;
        case ERROR_WINHTTP_INVALID_SERVER_RESPONSE:
            why = "the server's answer isn't HTTP, ";
            break;
    }
    return what + " failed (" + why + "WinHTTP error " + std::to_string(code) + ")";
}

// The connection's own handshake gets an answer in 10 s or fails: with no receive timeout (0, WinHTTP's "forever") a
// wss:// try against a plain ws:// server that waits for an HTTP request that never comes (the TLS hello isn't one)
// hung there, so an address typed without ws:// never reached its ws:// try and the status line said "connecting" for
// good. Once it's a WebSocket, a receive waits as long as the room is quiet (an Archipelago server sends nothing
// between events, and no pings).
const DWORD HANDSHAKE_MS = 10000;
const size_t MAX_MESSAGE = 64u << 20;  // a data package is a few MB at most

class WinHttpSocket final : public WebSocket {
public:
    explicit WinHttpSocket(const std::string& program) : mProgram(program) {}
    ~WinHttpSocket() override { Close(); }

    bool Connect(const std::string& text, std::string* error) override {
        Url url;
        if (!ParseUrl(text, &url, error)) {
            return false;
        }
        mSession = WinHttpOpen(Widen(mProgram).c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                               WINHTTP_NO_PROXY_BYPASS, 0);
        if (mSession == nullptr) {
            *error = GetReason("WinHttpOpen");
            return false;
        }
        WinHttpSetTimeouts(mSession, HANDSHAKE_MS, HANDSHAKE_MS, HANDSHAKE_MS, HANDSHAKE_MS);
        mConnection = WinHttpConnect(mSession, Widen(url.host).c_str(), INTERNET_PORT(url.port), 0);
        if (mConnection == nullptr) {
            *error = GetReason("connecting to " + url.host);
            return false;
        }
        const HINTERNET request =
            WinHttpOpenRequest(mConnection, L"GET", Widen(url.path).c_str(), nullptr, WINHTTP_NO_REFERER,
                               WINHTTP_DEFAULT_ACCEPT_TYPES, url.isSecure ? WINHTTP_FLAG_SECURE : 0);
        if (request == nullptr) {
            *error = GetReason("WinHttpOpenRequest");
            return false;
        }
        const bool isUpgraded = Upgrade(request, url, error);
        WinHttpCloseHandle(request);
        return isUpgraded;
    }

    bool Send(const std::string& text) override {
        std::lock_guard<std::mutex> lock(mSendLock);
        const bool isSent = mSocket != nullptr && !mIsShut &&
                            WinHttpWebSocketSend(mSocket, WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE,
                                                 const_cast<char*>(text.data()), DWORD(text.size())) == NO_ERROR;
        ShutLocked();  // (an Interrupt that came while this one sent: its close frame now)
        return isSent;
    }

    bool Receive(std::string* text) override {
        text->clear();
        if (mBuffer.empty()) {
            mBuffer.resize(64 * 1024);
        }
        while (mSocket != nullptr) {
            DWORD size = 0;
            WINHTTP_WEB_SOCKET_BUFFER_TYPE type;
            if (WinHttpWebSocketReceive(mSocket, &mBuffer[0], DWORD(mBuffer.size()), &size, &type) != NO_ERROR ||
                type == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE || text->size() + size > MAX_MESSAGE) {
                return false;
            }
            text->append(mBuffer.data(), size);
            if (type == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE ||
                type == WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE) {
                return true;
            }
        }
        return false;
    }

    // WinHttpWebSocketShutdown only sends the close frame (no wait for the server's, unlike WinHttpWebSocketClose: up
    // to the 10 s receive timeout on a dead network, on the game's thread); the receive ends when the server's close
    // comes or times out, on the connection's own thread. The handle stays open for it: closed by the last user
    // (Close).
    //
    // Never waits (it runs on the game's thread): a send under way on another thread (up to WinHTTP's 10 s send timeout
    // on a dead network) keeps the lock, and the close frame goes from that send's end instead (mIsShutAsked), never
    // cutting its frame. One asked while connecting goes once the socket is there.
    void Interrupt() override {
        mIsShutAsked = true;
        std::unique_lock<std::mutex> lock(mSendLock, std::try_to_lock);
        if (lock.owns_lock()) {
            ShutLocked();
        }
    }

    void Close() override {
        if (mSocket != nullptr) {
            if (!mIsShut.exchange(true)) {  // (after Interrupt the close frame went: no waiting for the answer)
                if (mIsShutAsked) {
                    WinHttpWebSocketShutdown(mSocket, WINHTTP_WEB_SOCKET_SUCCESS_CLOSE_STATUS, nullptr, 0);
                } else {
                    WinHttpWebSocketClose(mSocket, WINHTTP_WEB_SOCKET_SUCCESS_CLOSE_STATUS, nullptr, 0);
                }
            }
        }
        for (HINTERNET* handle : {&mSocket, &mConnection, &mSession}) {
            if (*handle != nullptr) {
                WinHttpCloseHandle(*handle);
                *handle = nullptr;
            }
        }
    }

private:
    bool Upgrade(HINTERNET request, const Url& url, std::string* error) {
        if (!WinHttpSetOption(request, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, nullptr, 0) ||
            !WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, nullptr, 0, 0, 0) ||
            !WinHttpReceiveResponse(request, nullptr)) {
            *error = GetReason("connecting to " + url.host + ":" + std::to_string(url.port) + ": the request");
            return false;
        }
        DWORD status = 0, size = sizeof(status);
        WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX);
        if (status != 101) {
            *error = "the server answered HTTP " + std::to_string(status) + ", not a WebSocket";
            return false;
        }
        DWORD forever = 0;  // (a quiet room isn't a dead one: HANDSHAKE_MS is the handshake's alone)
        WinHttpSetOption(request, WINHTTP_OPTION_RECEIVE_TIMEOUT, &forever,
                         sizeof(forever));  // (the socket inherits it)
        {
            std::lock_guard<std::mutex> lock(mSendLock);  // (an Interrupt from another thread may look meanwhile)
            mSocket = WinHttpWebSocketCompleteUpgrade(request, 0);
            if (mSocket == nullptr) {
                *error = GetReason("WinHttpWebSocketCompleteUpgrade");
                return false;
            }
            ShutLocked();  // (an Interrupt that came while connecting)
        }
        WinHttpSetOption(mSocket, WINHTTP_OPTION_RECEIVE_TIMEOUT, &forever,
                         sizeof(forever));  // (and on it, where allowed)
        return true;
    }

    /** With mSendLock held: the close frame, once, when Interrupt asked for it. */
    void ShutLocked() {
        if (mIsShutAsked && mSocket != nullptr && !mIsShut.exchange(true)) {
            DWORD shortMs = 250;
            WinHttpSetOption(mSocket, WINHTTP_OPTION_SEND_TIMEOUT, &shortMs, sizeof(shortMs));
            WinHttpWebSocketShutdown(mSocket, WINHTTP_WEB_SOCKET_SUCCESS_CLOSE_STATUS, nullptr, 0);
        }
    }

    const std::string mProgram;
    HINTERNET mSession = nullptr, mConnection = nullptr, mSocket = nullptr;
    std::string mBuffer;  // Receive's
    std::atomic<bool> mIsShut{false};
    std::atomic<bool> mIsShutAsked{false};
    std::mutex mSendLock;
};

}  // namespace

std::unique_ptr<WebSocket> CreateSystemSocket(const SocketOptions& options) {
    return std::make_unique<WinHttpSocket>(options.program);
}

#else

std::unique_ptr<WebSocket> CreateSystemSocket(const SocketOptions&) { return nullptr; }

#endif

bool HasThreads() {
#ifdef __EMSCRIPTEN__
    return false;  // (one thread: nothing to keep the connection with while the game runs)
#else
    return true;
#endif
}

std::vector<RootPath> GetRootPaths() {
#if defined(_WIN32)
    return {};
#elif defined(__ANDROID__)
    // (every Android, a de-Googled one too: AOSP's store; the updatable one from Android 14)
    return {{"/apex/com.android.conscrypt/cacerts", true}, {"/system/etc/security/cacerts", true}};
#else
    // the usual Linux and macOS bundles
    return {{"/etc/ssl/certs/ca-certificates.crt", false},
            {"/etc/pki/tls/certs/ca-bundle.crt", false},
            {"/etc/ssl/ca-bundle.pem", false},
            {"/etc/ssl/cert.pem", false}};
#endif
}

}  // namespace archipelago
}  // namespace pcc
