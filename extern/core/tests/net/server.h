#pragma once
// A web server on 127.0.0.1 for the tests: one answer for each path, one request a connection.

#include <stdint.h>
#include <stdlib.h>

#include <algorithm>
#include <atomic>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "pcc/socket.h"

struct Answer {
    std::string body;
    int status = 200;
    std::string headers;        // more of them, each with its "\r\n"
    size_t sent = SIZE_MAX;     // of the body: less than all is a transfer that breaks off
    bool isEndless = false;     // the body again and again, until the client goes
    bool hasLength = true;      // a Content-Length
    std::string raw;            // sent in place of everything
};

class Server {
public:
    Server() {
        pcc::StartSockets();
        mListener = pcc::Listen(0, true, &mPort);
        mThread = std::thread([this] {
            while (!mStop) {
                if (!pcc::WaitReadable(mListener, 50)) {
                    continue;
                }
                const pcc::Socket socket = pcc::Accept(mListener);
                if (socket != pcc::NO_SOCKET) {
                    Serve(socket);
                    pcc::CloseSocket(socket);
                }
            }
        });
    }
    ~Server() {
        mStop = true;
        mThread.join();
        pcc::CloseSocket(mListener);
    }

    std::string GetBase() const { return "http://127.0.0.1:" + std::to_string(mPort); }

    void Set(const std::string& path, const Answer& answer) {
        std::lock_guard<std::mutex> hold(mLock);
        mAnswers[path] = answer;
    }
    void Set(const std::string& path, const std::string& body) {
        Answer answer;
        answer.body = body;
        Set(path, answer);
    }
    void Clear() {
        std::lock_guard<std::mutex> hold(mLock);
        mAnswers.clear();
        mRequests.clear();
    }
    /** What was asked, head and body, in order. */
    std::vector<std::string> GetRequests() {
        std::lock_guard<std::mutex> hold(mLock);
        return mRequests;
    }
    bool WasAsked(const std::string& path) {
        for (const std::string& request : GetRequests()) {
            if (request.find(" " + path + " ") != std::string::npos) {
                return true;
            }
        }
        return false;
    }

private:
    void Serve(pcc::Socket socket) {
        std::string request;
        std::vector<char> chunk(65536);
        size_t whole = 0;
        while (whole == 0 || request.size() < whole) {
            const int size = pcc::WaitReadable(socket, 5000) ? pcc::Receive(socket, chunk.data(), chunk.size()) : 0;
            if (size <= 0) {
                return;
            }
            request.append(chunk.data(), size_t(size));
            const size_t end = request.find("\r\n\r\n"), length = request.find("Content-Length: ");
            if (end != std::string::npos) {
                whole = end + 4 + (length < end ? size_t(atoi(request.c_str() + length + 16)) : 0);
            }
        }
        const size_t from = request.find(' ') + 1;
        Answer answer;
        answer.status = 404;
        answer.body = "none";
        {
            std::lock_guard<std::mutex> hold(mLock);
            mRequests.push_back(request);
            const auto found = mAnswers.find(request.substr(from, request.find(' ', from) - from));
            if (found != mAnswers.end()) {
                answer = found->second;
            }
        }
        std::string head = answer.raw;
        if (head.empty()) {
            head = "HTTP/1.1 " + std::to_string(answer.status) + " Made up\r\nConnection: close\r\n" + answer.headers;
            if (answer.hasLength && !answer.isEndless) {
                head += "Content-Length: " + std::to_string(answer.body.size()) + "\r\n";
            }
            head += "\r\n";
        }
        bool ok = pcc::SendAll(socket, head.data(), head.size()) &&
                  pcc::SendAll(socket, answer.body.data(), std::min(answer.sent, answer.body.size()));
        while (ok && answer.isEndless && !mStop) {
            ok = pcc::SendAll(socket, answer.body.data(), answer.body.size());
        }
        pcc::EndSending(socket);
        // (until the client has gone: closing with something unread would reset the connection)
        while (ok && pcc::WaitReadable(socket, 2000) && pcc::Receive(socket, chunk.data(), chunk.size()) > 0) {
        }
    }

    pcc::Socket mListener = pcc::NO_SOCKET;
    int mPort = 0;
    std::atomic<bool> mStop{false};
    std::thread mThread;
    std::mutex mLock;
    std::map<std::string, Answer> mAnswers;
    std::vector<std::string> mRequests;
};
