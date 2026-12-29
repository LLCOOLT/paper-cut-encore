#include "pcc/lan_http.h"

#include <stdio.h>
#include <stdlib.h>

#include <algorithm>

#include "pcc/socket.h"
#include "transfer.h"

namespace pcc {
namespace lan {
namespace {

const size_t MAX_HEAD = 16384;
const int CONNECT_MS = 8000;
const int WAIT_MS = 15000;  // for the next bytes

/** The answer's status, and its Content-Length; `hasLength`: it was given, so a body short of it broke off. */
bool ParseHead(const std::string& head, int* status, bool* hasLength, uint64_t* length) {
    if (sscanf(head.c_str(), "HTTP/%*d.%*d %d", status) != 1) {
        return false;
    }
    for (size_t at = 0; at < head.size();) {
        const size_t end = head.find("\r\n", at);
        std::string line = head.substr(at, end == std::string::npos ? end : end - at);
        for (char& c : line) {
            c = char(c >= 'A' && c <= 'Z' ? c + 32 : c);
        }
        if (line.compare(0, 15, "content-length:") == 0) {
            *length = strtoull(line.c_str() + 15, nullptr, 10);
            *hasLength = true;
        }
        if (end == std::string::npos) {
            break;
        }
        at = end + 2;
    }
    return true;
}

/** The answer on `socket`, its body into `transfer`. */
bool ReceiveAnswer(Socket socket, Transfer* transfer, std::string* error) {
    std::string head;  // the status line and the headers, until the empty line after them
    bool isInBody = false, hasLength = false;
    uint64_t length = 0;
    std::vector<uint8_t> chunk(65536);
    for (;;) {
        if (transfer->IsCancelled()) {
            return false;
        }
        const int size = Receive(socket, chunk.data(), chunk.size());
        if (size == 0) {
            break;
        }
        if (size < 0) {
            *error = "the transfer broke off";
            return false;
        }
        if (isInBody) {
            if (!transfer->Take(chunk.data(), size_t(size))) {
                return false;
            }
            continue;
        }
        head.append(chunk.begin(), chunk.begin() + size);
        const size_t end = head.find("\r\n\r\n");
        if (end == std::string::npos) {
            if (head.size() > MAX_HEAD) {
                *error = "not an HTTP answer";
                return false;
            }
            continue;
        }
        const std::string start = head.substr(end + 4);  // of the body
        int status = 0;
        if (!ParseHead(head.substr(0, end), &status, &hasLength, &length)) {
            *error = "not an HTTP answer";
            return false;
        }
        if (status != 200) {
            *error = status == 404 ? "the other device has no such address (was the address typed right?)"
                                   : "the other device answered " + std::to_string(status);
            return false;
        }
        isInBody = true;
        transfer->SetTotal(length);
        if (!start.empty() && !transfer->Take(reinterpret_cast<const uint8_t*>(start.data()), start.size())) {
            return false;
        }
    }
    if (!isInBody) {
        *error = "no answer";
        return false;
    }
    if (hasLength && transfer->GetDone() != length) {
        *error = "the transfer broke off";  // (the other device stopped, or the Wi-Fi dropped in the middle of a file)
        return false;
    }
    return true;
}

}  // namespace

bool SplitUrl(const std::string& url, std::string* host, int* port, std::string* path) {
    const std::string scheme = "http://";
    if (url.compare(0, scheme.size(), scheme) != 0 || !IsPlainUrl(url)) {
        return false;
    }
    const size_t slash = std::min(url.find('/', scheme.size()), url.size());
    *host = url.substr(scheme.size(), slash - scheme.size());
    *path = slash < url.size() ? url.substr(slash) : "/";
    *port = 80;
    const size_t colon = host->rfind(':');
    if (colon != std::string::npos) {
        const std::string digits = host->substr(colon + 1);
        if (digits.empty() || digits.size() > 5 || digits.find_first_not_of("0123456789") != std::string::npos) {
            return false;
        }
        *port = atoi(digits.c_str());
        host->resize(colon);
    }
    return !host->empty() && *port > 0 && *port < 65536;
}

bool IsThisComputer(const std::string& url) {
    std::string host, path;
    int port = 0;
    return SplitUrl(url, &host, &port, &path) && (host == "127.0.0.1" || host == "localhost");
}

bool Get(const std::string& url, const http::Sink& sink, uint64_t maxBytes, const std::string& agent,
         http::Progress* progress, std::string* error) {
    std::string host, path;
    int port = 0;
    if (!SplitUrl(url, &host, &port, &path)) {
        *error = "not an http:// address";
        return false;
    }
    Transfer transfer(sink, maxBytes, progress);
    ConnectLimits limits;
    limits.lastMs = CONNECT_MS;
    limits.stop = progress != nullptr ? &progress->cancel : nullptr;
    const Socket socket = Connect(host, port, limits, error);
    if (socket == NO_SOCKET) {
        if (transfer.IsCancelled()) {
            *error = transfer.GetReason();
        } else {
            *error += " (is the other device still sending, on this network?)";
        }
        return false;
    }
    SetTimeLimits(socket, WAIT_MS, WAIT_MS);
    const std::string request = "GET " + path + " HTTP/1.0\r\nHost: " + host + ":" + std::to_string(port) +
                                "\r\nUser-Agent: " + agent + "\r\nConnection: close\r\n\r\n";
    bool ok = SendAll(socket, request.data(), request.size());
    if (!ok) {
        *error = "the request couldn't be sent";
    } else {
        ok = ReceiveAnswer(socket, &transfer, error);
        if (!transfer.GetReason().empty()) {
            *error = transfer.GetReason();
        }
    }
    CloseSocket(socket);
    return ok;
}

bool Fetch(const std::string& url, std::vector<uint8_t>* out, uint64_t maxBytes, const std::string& agent,
           std::string* error) {
    out->clear();
    return Get(url, MakeCollector(out), maxBytes, agent, nullptr, error);
}

}  // namespace lan
}  // namespace pcc
