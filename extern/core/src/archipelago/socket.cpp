// Our own WebSocket: RFC 6455 over a TCP socket, through Mbed TLS for wss://. One thread reads (Receive); a Send only
// queues the text, and the reading thread writes it between reads, so the TLS state is only ever that thread's.
#include <stdint.h>
#include <string.h>

#include <atomic>
#include <chrono>
#include <mutex>
#include <random>
#include <vector>

#include "pcc/archipelago_socket.h"
#include "pcc/socket.h"
#include "system.h"
#include "tls.h"
#include "url.h"

namespace pcc {
namespace archipelago {
namespace {

using Clock = std::chrono::steady_clock;

const std::chrono::milliseconds HANDSHAKE_TIME(10000);
const int SEND_MS = 5000;
const int STEP_MS = 50;
// A connection this side hasn't written to for this long gets an unsolicited pong (RFC 6455 5.5.3: a one-way heartbeat,
// no answer expected; WinHTTP's own WebSocket sends the same every 30 s): servers and proxies close a WebSocket quiet
// for a while (some after about two minutes; an Archipelago room between events), and a reader that only reads never
// writes otherwise.
const std::chrono::milliseconds KEEP_ALIVE_TIME(30000);
const size_t MAX_MESSAGE = 64u << 20;  // a data package is a few MB at most
const size_t MAX_ANSWER = 16384;

enum Opcode { OP_TEXT = 1, OP_CLOSE = 8, OP_PING = 9, OP_PONG = 10 };

struct Frame {
    int op = 0;
    bool isLast = false;
    std::string payload;
};

std::string EncodeBase64(const unsigned char* data, size_t size) {
    static const char DIGITS[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    for (size_t i = 0; i < size; i += 3) {
        const uint32_t bits = (uint32_t(data[i]) << 16) | (i + 1 < size ? uint32_t(data[i + 1]) << 8 : 0) |
                              (i + 2 < size ? uint32_t(data[i + 2]) : 0);
        out += DIGITS[(bits >> 18) & 63];
        out += DIGITS[(bits >> 12) & 63];
        out += i + 1 < size ? DIGITS[(bits >> 6) & 63] : '=';
        out += i + 2 < size ? DIGITS[bits & 63] : '=';
    }
    return out;
}

void FillRandom(unsigned char* out, size_t size) {
    std::random_device random;
    for (size_t i = 0; i < size; i++) {
        out[i] = static_cast<unsigned char>(random());
    }
}

class OwnSocket final : public WebSocket {
public:
    explicit OwnSocket(const SocketOptions& options) : mOptions(options) {}
    ~OwnSocket() override { Close(); }

    bool Connect(const std::string& text, std::string* error) override {
        Url url;
        if (!ParseUrl(text, &url, error)) {
            return false;
        }
        if (url.isSecure && !Tls::IsSupported()) {
            *error = "wss:// isn't supported here";
            return false;
        }
        ConnectLimits limits;
        limits.stop = &mIsInterrupted;
        const Socket socket = pcc::Connect(url.host, url.port, limits, error);
        if (socket == NO_SOCKET) {
            return false;
        }
        SetNoDelay(socket);
        SetTimeLimits(socket, SEND_MS, 0);
        {
            std::lock_guard<std::mutex> lock(mSocketLock);
            mSocket = socket;
        }
        if (url.isSecure) {
            mTls = Tls::Create(mOptions);
            if (!mTls->Start(socket, url.host, &mIsInterrupted, error)) {
                return false;
            }
        }
        return Upgrade(url, error);
    }

    bool Send(const std::string& text) override {
        std::lock_guard<std::mutex> lock(mOutLock);
        if (!mIsOpen) {
            return false;
        }
        mOut.push_back(text);
        return true;
    }

    bool Receive(std::string* text) override {
        text->clear();
        std::string message;
        while (mIsOpen && !mIsInterrupted && Flush()) {
            if (Clock::now() - mLastWrite >= KEEP_ALIVE_TIME && !WriteFrame(OP_PONG, std::string())) {
                break;
            }
            // the frames already read
            Frame frame;
            int state;
            while ((state = TakeFrame(&frame)) > 0) {
                if (frame.op == OP_CLOSE) {
                    mIsOpen = false;
                    return false;
                }
                if (frame.op == OP_PING) {
                    WriteFrame(OP_PONG, frame.payload);
                    continue;
                }
                if (frame.op == OP_PONG) {
                    continue;
                }
                if (message.size() + frame.payload.size() > MAX_MESSAGE) {
                    mIsOpen = false;
                    return false;
                }
                message += frame.payload;
                if (frame.isLast) {
                    *text = std::move(message);
                    return true;
                }
            }
            if (state < 0 || ReadSome() < 0) {
                break;
            }
        }
        mIsOpen = false;
        return false;
    }

    void Interrupt() override {
        mIsInterrupted = true;
        std::lock_guard<std::mutex> lock(mSocketLock);
        if (mSocket != NO_SOCKET) {
            pcc::Interrupt(mSocket);
        }
    }

    void Close() override {
        mIsOpen = false;
        Socket socket;
        {
            std::lock_guard<std::mutex> lock(mSocketLock);
            socket = mSocket;
            mSocket = NO_SOCKET;
        }
        if (socket != NO_SOCKET) {
            if (mTls != nullptr) {
                mTls->End();
            }
            pcc::Interrupt(socket);
            CloseSocket(socket);
        }
        mTls.reset();
    }

private:
    bool WriteAll(const void* data, size_t size) {
        const char* at = static_cast<const char*>(data);
        const Clock::time_point until = Clock::now() + HANDSHAKE_TIME;
        while (size > 0) {
            if (mIsInterrupted || Clock::now() >= until) {
                return false;
            }
            const int sent = mTls != nullptr ? mTls->Write(at, size) : pcc::Send(mSocket, at, size);
            if (sent < 0) {
                return false;
            }
            at += sent;
            size -= size_t(sent);
        }
        return true;
    }

    /** What is there now, or within STEP_MS, into mIn: its bytes; 0 nothing; -1 closed. */
    int ReadSome() {
        char buffer[16384];
        int received;
        if (mTls != nullptr) {
            received = mTls->Read(buffer, sizeof(buffer), STEP_MS);
            if (received == 0) {
                return 0;
            }
        } else {
            if (!WaitReadable(mSocket, STEP_MS)) {
                return 0;
            }
            received = pcc::Receive(mSocket, buffer, sizeof(buffer));
        }
        if (received <= 0) {
            return -1;
        }
        mIn.append(buffer, size_t(received));
        return received;
    }

    /** The HTTP upgrade (RFC 6455 4.1); the server's accept key isn't checked. */
    bool Upgrade(const Url& url, std::string* error) {
        unsigned char key[16];
        FillRandom(key, sizeof(key));
        const bool isDefaultPort = url.port == (url.isSecure ? 443 : 80);
        const std::string host = url.host.find(':') != std::string::npos ? "[" + url.host + "]" : url.host;
        const std::string request =
            "GET " + url.path + " HTTP/1.1\r\nHost: " + host + (isDefaultPort ? "" : ":" + std::to_string(url.port)) +
            "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: " + EncodeBase64(key, sizeof(key)) +
            "\r\nSec-WebSocket-Version: 13\r\nUser-Agent: " + mOptions.program + "\r\n\r\n";
        if (!WriteAll(request.data(), request.size())) {
            *error = "the request failed";
            return false;
        }
        // (its answer comes in time or the try fails: a server that never answers isn't "connecting" for good)
        const Clock::time_point until = Clock::now() + HANDSHAKE_TIME;
        size_t end;
        while ((end = mIn.find("\r\n\r\n")) == std::string::npos) {
            if (Clock::now() >= until || mIn.size() > MAX_ANSWER || mIsInterrupted || ReadSome() < 0) {
                *error = "no answer";
                return false;
            }
        }
        const std::string head = mIn.substr(0, end);
        mIn.erase(0, end + 4);  // (a frame right behind the answer stays read)
        if (head.compare(0, 12, "HTTP/1.1 101") != 0) {
            *error = "the server answered " + head.substr(0, head.find('\r')) + ", not a WebSocket";
            return false;
        }
        mIsOpen = true;
        return true;
    }

    /** The queued texts out, as frames. */
    bool Flush() {
        std::vector<std::string> out;
        {
            std::lock_guard<std::mutex> lock(mOutLock);
            out.swap(mOut);
        }
        for (const std::string& text : out) {
            if (!WriteFrame(OP_TEXT, text)) {
                return false;
            }
        }
        return true;
    }

    /** A client's frames are masked (RFC 6455 5.3). */
    bool WriteFrame(int op, const std::string& payload) {
        const size_t size = payload.size();
        std::string frame(1, char(0x80 | op));
        if (size < 126) {
            frame += char(0x80 | size);
        } else {
            const bool isLong = size >= 65536;
            frame += char(0x80 | (isLong ? 127 : 126));
            for (int shift = isLong ? 56 : 8; shift >= 0; shift -= 8) {
                frame += char(uint64_t(size) >> shift);
            }
        }
        unsigned char mask[4];
        FillRandom(mask, sizeof(mask));
        frame.append(reinterpret_cast<const char*>(mask), sizeof(mask));
        for (size_t i = 0; i < size; i++) {
            frame += char(payload[i] ^ mask[i & 3]);
        }
        mLastWrite = Clock::now();
        return WriteAll(frame.data(), frame.size());
    }

    /** One whole frame from mIn: 1 taken, 0 not all there yet, -1 too big. */
    int TakeFrame(Frame* out) {
        const unsigned char* data = reinterpret_cast<const unsigned char*>(mIn.data());
        const size_t have = mIn.size();
        if (have < 2) {
            return 0;
        }
        out->op = data[0] & 0x0F;
        out->isLast = (data[0] & 0x80) != 0;
        const bool isMasked = (data[1] & 0x80) != 0;
        uint64_t size = data[1] & 0x7F;
        size_t at = 2;
        if (size >= 126) {
            const size_t bytes = size == 126 ? 2 : 8;
            if (have < at + bytes) {
                return 0;
            }
            size = 0;
            for (size_t i = 0; i < bytes; i++) {
                size = (size << 8) | data[at++];
            }
        }
        if (size > MAX_MESSAGE) {
            return -1;
        }
        unsigned char mask[4] = {};
        if (isMasked) {
            if (have < at + 4) {
                return 0;
            }
            memcpy(mask, data + at, 4);
            at += 4;
        }
        if (have < at + size) {
            return 0;
        }
        out->payload.assign(mIn, at, size_t(size));
        if (isMasked) {
            for (size_t i = 0; i < out->payload.size(); i++) {
                out->payload[i] = char(out->payload[i] ^ mask[i & 3]);
            }
        }
        mIn.erase(0, at + size_t(size));
        return 1;
    }

    const SocketOptions mOptions;
    std::mutex mSocketLock;
    Socket mSocket = NO_SOCKET;
    std::unique_ptr<Tls> mTls;
    std::string mIn;
    std::mutex mOutLock;
    std::vector<std::string> mOut;
    std::atomic<bool> mIsOpen{false}, mIsInterrupted{false};
    Clock::time_point mLastWrite = Clock::now();  // (the reading thread's)
};

}  // namespace

std::unique_ptr<WebSocket> WebSocket::Create(const SocketOptions& options) {
    if (!options.isOwn) {
        if (std::unique_ptr<WebSocket> socket = CreateSystemSocket(options)) {
            return socket;
        }
    }
    return std::make_unique<OwnSocket>(options);
}

bool WebSocket::IsSecureSupported(const SocketOptions& options) {
    return Tls::IsSupported() || (!options.isOwn && CreateSystemSocket(options) != nullptr);
}

}  // namespace archipelago
}  // namespace pcc
