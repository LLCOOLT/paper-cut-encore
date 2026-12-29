#pragma once
// A WebSocket server for the tests, on 127.0.0.1: it does what the test's own function says, on a thread of its own.

#include <stdint.h>
#include <string.h>

#include <chrono>
#include <functional>
#include <string>
#include <thread>
#include <vector>

#include "check.h"
#include "pcc/socket.h"

const int WAIT_MS = 10000;  // for anything that must happen

inline void Sleep(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

/** SHA-1 in base64, for the accept key: WinHTTP checks it. */
inline std::string HashKey(const std::string& text) {
    uint32_t h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
    std::string data = text + '\x80';
    while (data.size() % 64 != 56) {
        data += '\0';
    }
    for (int shift = 56; shift >= 0; shift -= 8) {
        data += char(uint64_t(text.size()) * 8 >> shift);
    }
    const auto rotate = [](uint32_t x, int n) { return (x << n) | (x >> (32 - n)); };
    for (size_t at = 0; at < data.size(); at += 64) {
        uint32_t w[80];
        for (int i = 0; i < 16; i++) {
            w[i] = 0;
            for (int k = 0; k < 4; k++) {
                w[i] = (w[i] << 8) | uint8_t(data[at + size_t(i * 4 + k)]);
            }
        }
        for (int i = 16; i < 80; i++) {
            w[i] = rotate(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        }
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; i++) {
            const uint32_t f = i < 20              ? (b & c) | (~b & d)
                               : i >= 40 && i < 60 ? (b & c) | (b & d) | (c & d)
                                                   : b ^ c ^ d;
            const uint32_t k = i < 20 ? 0x5A827999 : i < 40 ? 0x6ED9EBA1 : i < 60 ? 0x8F1BBCDC : 0xCA62C1D6;
            const uint32_t next = rotate(a, 5) + f + e + k + w[i];
            e = d;
            d = c;
            c = rotate(b, 30);
            b = a;
            a = next;
        }
        h[0] += a;
        h[1] += b;
        h[2] += c;
        h[3] += d;
        h[4] += e;
    }
    std::string out;
    uint32_t bits = 0;
    int count = 0;
    for (int i = 0; i < 21; i++) {
        bits = (bits << 8) | (i < 20 ? (h[i / 4] >> (24 - i % 4 * 8)) & 0xFF : 0);
        if (++count == 3) {
            for (int shift = 18; shift >= 0; shift -= 6) {
                out += "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"[(bits >> shift) & 63];
            }
            count = 0;
            bits = 0;
        }
    }
    out.back() = '=';
    return out;
}

/** One client, seen from the server. The test's TLS server puts its own read and write in place of the socket's. */
class Peer {
public:
    std::function<bool(const std::string&)> write;
    std::function<int(char*, size_t)> read;  // waits; 0 or less: the end

    explicit Peer(pcc::Socket socket) {
        pcc::SetNoDelay(socket);
        pcc::SetTimeLimits(socket, WAIT_MS, WAIT_MS);
        write = [socket](const std::string& data) { return pcc::SendAll(socket, data.data(), data.size()); };
        read = [socket](char* data, size_t size) { return pcc::Receive(socket, data, size); };
    }

    /** `step` bytes at a time; 0: all at once. */
    bool Write(const std::string& data, size_t step = 0) {
        if (step == 0) {
            return write(data);
        }
        for (size_t at = 0; at < data.size(); at += step) {
            if (!write(data.substr(at, step))) {
                return false;
            }
            if (at / step % 16 == 0) {
                Sleep(1);  // (up to 16 ms on Windows)
            }
        }
        return true;
    }

    std::string ReadRequest() {
        size_t end;
        while ((end = mIn.find("\r\n\r\n")) == std::string::npos) {
            if (!ReadMore()) {
                return std::string();
            }
        }
        const std::string request = mIn.substr(0, end + 2);
        mIn.erase(0, end + 4);
        return request;
    }

    /** The upgrade; `behind`: bytes sent together with its answer. */
    bool Accept(size_t step = 0, const std::string& behind = "") {
        const std::string request = ReadRequest();
        const std::string NAME = "Sec-WebSocket-Key: ";
        const size_t at = request.find(NAME);
        if (at == std::string::npos) {
            return false;
        }
        const size_t begin = at + NAME.size();
        const std::string key = request.substr(begin, request.find('\r', begin) - begin);
        return Write(
            "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
            "Sec-WebSocket-Accept: " +
                HashKey(key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11") + "\r\n\r\n" + behind,
            step);
    }

    static std::string MakeFrame(int op, const std::string& payload, bool isLast = true) {
        std::string frame(1, char((isLast ? 0x80 : 0) | op));
        const uint64_t size = payload.size();
        if (size < 126) {
            frame += char(size);
        } else {
            const bool isLong = size >= 65536;
            frame += char(isLong ? 127 : 126);
            for (int shift = isLong ? 56 : 8; shift >= 0; shift -= 8) {
                frame += char(size >> shift);
            }
        }
        return frame + payload;
    }

    bool SendText(const std::string& text, size_t step = 0) { return Write(MakeFrame(1, text), step); }

    /** The next frame, whole; -1: the end. A client's must be masked. */
    int ReadFrame(std::string* payload) {
        if (!Have(2)) {
            return -1;
        }
        const int op = mIn[0] & 0x0F;
        CHECK((mIn[0] & 0x80) != 0 && (mIn[1] & 0x80) != 0);
        uint64_t size = mIn[1] & 0x7F;
        size_t at = 2;
        if (size >= 126) {
            const size_t bytes = size == 126 ? 2 : 8;
            if (!Have(at + bytes)) {
                return -1;
            }
            size = 0;
            for (size_t i = 0; i < bytes; i++) {
                size = (size << 8) | uint8_t(mIn[at++]);
            }
        }
        if (!Have(at + 4 + size_t(size))) {
            return -1;
        }
        payload->clear();
        for (size_t i = 0; i < size; i++) {
            *payload += char(mIn[at + 4 + i] ^ mIn[at + (i & 3)]);
        }
        mIn.erase(0, at + 4 + size_t(size));
        return op;
    }

    /** The next text; empty: the end. Pongs are passed over. */
    std::string ReadText() {
        std::string payload;
        int op;
        while ((op = ReadFrame(&payload)) == 10) {
        }
        return op == 1 ? payload : std::string();
    }

    /** Until the client has gone. */
    void WaitEnd() {
        std::string payload;
        int op;
        while ((op = ReadFrame(&payload)) >= 0 && op != 8) {
        }
    }

private:
    bool ReadMore() {
        char buffer[4096];
        const int size = read(buffer, sizeof(buffer));
        if (size <= 0) {
            return false;
        }
        mIn.append(buffer, size_t(size));
        return true;
    }
    bool Have(size_t size) {
        while (mIn.size() < size) {
            if (!ReadMore()) {
                return false;
            }
        }
        return true;
    }

    std::string mIn;
};

/** Takes one client after another, one for each function; the connection is cut when its function returns. */
class Server {
public:
    using Script = std::function<void(Peer&)>;

    explicit Server(std::vector<Script> scripts) {
        mListener = pcc::Listen(0, true, &mPort);
        CHECK(mListener != pcc::NO_SOCKET);
        mThread = std::thread([this, scripts] {
            for (const Script& script : scripts) {
                const bool isThere = pcc::WaitReadable(mListener, WAIT_MS);
                CHECK(isThere);
                const pcc::Socket socket = isThere ? pcc::Accept(mListener) : pcc::NO_SOCKET;
                if (socket == pcc::NO_SOCKET) {
                    return;
                }
                Peer peer(socket);
                script(peer);
                pcc::CloseSocket(socket);
            }
        });
    }
    ~Server() {
        mThread.join();
        pcc::CloseSocket(mListener);
    }

    std::string GetAddress() const { return "127.0.0.1:" + std::to_string(mPort); }
    std::string GetUrl() const { return "ws://" + GetAddress(); }

private:
    pcc::Socket mListener;
    int mPort = 0;
    std::thread mThread;
};

/** A port of this computer that nobody listens on. */
inline std::string FindClosedAddress() {
    int port = 0;
    const pcc::Socket socket = pcc::Listen(0, true, &port);
    pcc::CloseSocket(socket);
    return "127.0.0.1:" + std::to_string(port);
}
