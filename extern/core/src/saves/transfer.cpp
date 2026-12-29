#include <stdio.h>
#include <stdlib.h>

#include <algorithm>
#include <chrono>
#include <mutex>
#include <thread>

#include "disk.h"
#include "pcc/log.h"
#include "pcc/saves_transfer.h"
#include "pcc/socket.h"
#include "system.h"

namespace pcc {
namespace saves {
namespace {

using Clock = std::chrono::steady_clock;

const int STEP_MS = 100;  // how soon a stop is noticed
const int REQUEST_MS = 5000, SEND_MS = 5000, ANSWER_MS = 15000;
const size_t MAX_REQUEST = 8192, MAX_HEAD = 16384, MAX_NAME = 64;

/** A name that is the same in a path, an address and a page. */
bool IsSharedName(const std::string& name) {
    return !name.empty() && name.size() <= MAX_NAME && name[0] != '.' &&
           name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._-") == std::string::npos;
}

/** 128 random bits as 26 letters and digits; empty: this system has none. */
std::string MakeToken() {
    uint8_t secret[16];
    std::string token;
    if (!GetRandom(secret, sizeof(secret))) {
        return token;
    }
    for (int bit = 0; bit < 128; bit += 5) {
        int value = 0;
        for (int b = bit; b < bit + 5; b++) {
            value = value * 2 + (b < 128 ? (secret[b / 8] >> (7 - b % 8)) & 1 : 0);
        }
        token += "abcdefghijklmnopqrstuvwxyz234567"[value];
    }
    return token;
}

std::string Escape(const std::string& text) {
    std::string out;
    for (const char c : text) {
        out += c == '&' ? "&amp;" : c == '<' ? "&lt;" : c == '>' ? "&gt;" : c == '"' ? "&quot;" : std::string(1, c);
    }
    return out;
}

/** What there is to receive, waited for at most until `end`: a SocketResult or the number of bytes. */
int ReceiveBefore(Socket socket, void* data, size_t size, Clock::time_point end, const std::atomic<bool>* stop) {
    while (stop == nullptr || !*stop) {
        if (WaitReadable(socket, STEP_MS)) {
            return pcc::Receive(socket, data, size);
        }
        if (Clock::now() >= end) {
            break;
        }
    }
    return SOCKET_FAILED;
}

}  // namespace

// --- sending ---

struct Sender::Job {
    Options options;
    std::string token, url;
    Socket listener = NO_SOCKET;
    std::vector<bool> isTaken;  // the thread's
    Clock::time_point end;
    std::atomic<bool> stop{false};
    std::atomic<SendState> state{SEND_RUNNING};
    std::thread thread;

    std::string MakePage() const;
    bool SendBytes(Socket socket, const void* data, size_t size) const;
    bool Answer(Socket socket, bool isFound, const char* type, const void* body, size_t size, const std::string& extra = "") const;
    bool AnswerText(Socket socket, const char* type, const std::string& text) const {
        return Answer(socket, true, type, text.data(), text.size());
    }
    void ServeOne(Socket socket);
    void Run();
};

std::string Sender::Job::MakePage() const {
    const std::string title = Escape(options.title);
    std::string page = "<!doctype html><html><head><meta charset=\"utf-8\"><meta name=\"viewport\" "
                       "content=\"width=device-width,initial-scale=1\"><title>" + title + "</title><style>body{"
                       "font-family:system-ui,sans-serif;margin:24px;line-height:1.5}a{display:block;padding:12px;"
                       "margin:8px 0;border:1px solid #888;border-radius:8px;text-decoration:none}</style></head><body>"
                       "<h1>" + title + "</h1><p>" + Escape(options.intro) + "</p>";
    const auto addLink = [&](const char* kind, const std::string& name, const std::string& label) {
        page += "<a download href=\"/" + token + kind + name + "\">" + name +
                (label.empty() ? std::string() : " (" + Escape(label) + ")") + "</a>";
    };
    for (const Shared& file : options.files) {
        addLink("/f/", file.name, file.label);
        if (!file.other.empty()) {
            addLink("/d/", file.name, file.otherLabel);
        }
    }
    if (!options.note.empty()) {
        page += "<p>" + Escape(options.note) + "</p>";
    }
    return page + "</body></html>";
}

bool Sender::Job::SendBytes(Socket socket, const void* data, size_t size) const {
    const char* bytes = static_cast<const char*>(data);
    while (size > 0) {
        const size_t part = std::min(size, size_t(1) << 16);
        if (stop || !SendAll(socket, bytes, part)) {
            return false;
        }
        bytes += part;
        size -= part;
    }
    return true;
}

bool Sender::Job::Answer(Socket socket, bool isFound, const char* type, const void* body, size_t size,
                         const std::string& extra) const {
    const std::string head = std::string("HTTP/1.0 ") + (isFound ? "200 OK" : "404 Not Found") + "\r\nContent-Type: " + type +
                             "\r\nContent-Length: " + std::to_string(size) + "\r\nCache-Control: no-store\r\n" + extra +
                             "Connection: close\r\n\r\n";
    return SendBytes(socket, head.data(), head.size()) && SendBytes(socket, body, size);
}

void Sender::Job::ServeOne(Socket socket) {
    const char* const BINARY = "application/octet-stream";
    const char* const TEXT = "text/plain; charset=utf-8";
    const Clock::time_point limit = Clock::now() + std::chrono::milliseconds(REQUEST_MS);
    std::string request;
    char piece[2048];
    while (request.find("\r\n\r\n") == std::string::npos && request.size() < MAX_REQUEST) {
        const int got = ReceiveBefore(socket, piece, sizeof(piece), limit, &stop);
        if (got <= 0) {
            return;
        }
        request.append(piece, size_t(got));
    }
    const std::string base = "/" + token;
    std::string path;
    if (BeginsWith(request, "GET ")) {
        path = request.substr(4, request.find_first_of(" \r\n", 4) - 4);
        path = path.substr(0, path.find('?'));
    }
    if (path == base || path == base + "/") {
        AnswerText(socket, "text/html; charset=utf-8", MakePage());
        return;
    }
    if (path == base + "/list") {
        std::string list;
        for (const Shared& file : options.files) {
            list += std::to_string(file.bytes.size()) + " " + file.name + "\n";
        }
        AnswerText(socket, TEXT, list);
        return;
    }
    const bool isOther = BeginsWith(path, base + "/d/");
    for (size_t i = 0; i < options.files.size() && (isOther || BeginsWith(path, base + "/f/")); i++) {
        const Shared& file = options.files[i];
        if (path.substr(base.size() + 3) == file.name && (!isOther || !file.other.empty())) {
            const std::vector<uint8_t>& bytes = isOther ? file.other : file.bytes;
            // (taken only when all of it went out: a phone that lost the Wi-Fi half way can ask again)
            if (Answer(socket, true, BINARY, bytes.data(), bytes.size(),
                       "Content-Disposition: attachment; filename=\"" + file.name + "\"\r\n")) {
                isTaken[i] = true;
            }
            return;
        }
    }
    for (const Shared& extra : options.extras) {
        if (path == base + "/" + extra.name) {
            Answer(socket, true, BINARY, extra.bytes.data(), extra.bytes.size());
            return;
        }
    }
    Answer(socket, false, TEXT, "", 0);  // (a wrong token: nothing about the files)
}

void Sender::Job::Run() {
    bool isDone = false;
    while (!stop && !isDone && Clock::now() < end) {
        if (!WaitReadable(listener, STEP_MS)) {
            continue;
        }
        const Socket socket = Accept(listener);
        if (socket == NO_SOCKET) {
            continue;
        }
        SetTimeLimits(socket, SEND_MS, REQUEST_MS);
        ServeOne(socket);
        EndSending(socket);
        CloseSocket(socket);
        isDone = std::all_of(isTaken.begin(), isTaken.end(), [](bool taken) { return taken; });
    }
    CloseSocket(listener);
    state = isDone ? SEND_DONE : stop ? SEND_STOPPED : SEND_TIMED_OUT;
    Log("[saves] sending: %s", isDone ? "done" : stop ? "stopped" : "timed out");
}

Sender::Sender() = default;
Sender::~Sender() { Stop(); }

bool Sender::Start(Options options, std::string* error) {
    if (GetState() == SEND_RUNNING) {
        SetError(error, "it is sending already");
        return false;
    }
    if (options.files.empty() || options.host.empty()) {
        SetError(error, options.files.empty() ? "there are no saves to send" : "this device isn't on a network");
        return false;
    }
    std::vector<std::string> names = {"list", "f", "d"};
    for (const std::vector<Shared>* list : {&options.files, &options.extras}) {
        for (const Shared& file : *list) {
            const bool isExtra = list == &options.extras;
            if (!IsSharedName(file.name) || (isExtra && std::count(names.begin(), names.end(), file.name) != 0)) {
                SetError(error, "a file with that name can't be sent: " + file.name);
                return false;
            }
        }
    }
    std::unique_ptr<Job> job(new Job);
    job->token = MakeToken();
    if (job->token.empty()) {
        SetError(error, "this device has no random numbers for the address");
        return false;
    }
    int port = 0;
    job->listener = Listen(0, options.isLocal, &port);  // (a port of the system's choice, another each time)
    if (job->listener == NO_SOCKET) {
        SetError(error, "no other device can connect to this one (no network?)");
        return false;
    }
    job->url = "http://" + options.host + ":" + std::to_string(port) + "/" + job->token;
    job->isTaken.assign(options.files.size(), false);
    job->end = Clock::now() + std::chrono::seconds(options.seconds);
    job->options = std::move(options);
    Stop();  // (joins the one before)
    job_ = std::move(job);
    job_->thread = std::thread(&Job::Run, job_.get());
    return true;
}

void Sender::Stop() {
    if (job_ != nullptr && job_->thread.joinable()) {
        job_->stop = true;
        job_->thread.join();
    }
}

SendState Sender::GetState() const { return job_ == nullptr ? SEND_IDLE : job_->state.load(); }
std::string Sender::GetUrl() const { return job_ == nullptr ? std::string() : job_->url; }

int Sender::GetSecondsLeft() const {
    if (GetState() != SEND_RUNNING) {
        return 0;
    }
    return int(std::max<int64_t>(0, std::chrono::duration_cast<std::chrono::seconds>(job_->end - Clock::now()).count()));
}

// --- receiving ---

namespace {

struct Server {
    std::string host;
    int port = 80;
    std::string base;  // the path, without a separator at its end
};

/** The address as typed or pasted: "http://" may be missing, and "/" or "/list" be at the end. */
bool ParseAddress(std::string text, Server* server, std::string* error) {
    const char* const SPACES = " \t\r\n";
    text = text.substr(std::min(text.find_first_not_of(SPACES), text.size()));
    while (!text.empty() && (text.back() == '/' || std::string(SPACES).find(text.back()) != std::string::npos)) {
        text.pop_back();
    }
    if (EndsWith(text, "/list")) {
        text.resize(text.size() - 5);
    }
    if (BeginsWith(text, "https://")) {
        SetError(error, "use the http:// address the other device shows");
        return false;
    }
    if (BeginsWith(text, "http://")) {
        text = text.substr(7);
    }
    const bool isPlain = std::all_of(text.begin(), text.end(), [](char c) {
        return c > ' ' && c < 0x7F && std::string("'\"\\`<>").find(c) == std::string::npos;
    });
    const size_t slash = std::min(text.find('/'), text.size());
    server->host = text.substr(0, slash);
    server->base = text.substr(slash);
    const size_t colon = server->host.rfind(':');
    if (colon != std::string::npos) {
        const std::string digits = server->host.substr(colon + 1);
        const bool isNumber = !digits.empty() && digits.size() <= 5 && digits.find_first_not_of("0123456789") == std::string::npos;
        server->port = isNumber ? atoi(digits.c_str()) : 0;
        server->host.resize(colon);
    }
    if (!isPlain || text.size() > 2048 || server->host.empty() || server->port <= 0 || server->port > 65535 ||
        text.find("://") != std::string::npos) {
        SetError(error, "that isn't the address of another device");
        return false;
    }
    return true;
}

/** The size in the answer's head; false: there is none. */
bool GetLength(const std::string& head, uint64_t* length) {
    std::string lower = head;
    for (char& c : lower) {
        c = char(c >= 'A' && c <= 'Z' ? c + 32 : c);
    }
    const char* const KEY = "\r\ncontent-length:";
    const size_t at = lower.find(KEY);
    if (at != std::string::npos) {
        *length = strtoull(lower.c_str() + at + 17, nullptr, 10);
    }
    return at != std::string::npos;
}

bool Fetch(const Server& server, const std::string& path, uint64_t maxBytes, const std::atomic<bool>* stop,
           std::vector<uint8_t>* body, std::string* error) {
    body->clear();
    ConnectLimits limits;
    limits.lastMs = 8000;
    limits.stop = stop;
    std::string why;
    const Socket socket = StartSockets() ? Connect(server.host, server.port, limits, &why) : NO_SOCKET;
    if (socket == NO_SOCKET) {
        SetError(error, "can't connect to " + server.host + ":" + std::to_string(server.port) +
                            " (is the other device still sending, on this network?)");
        return false;
    }
    SetTimeLimits(socket, ANSWER_MS, ANSWER_MS);
    const std::string request = "GET " + server.base + path + " HTTP/1.0\r\nHost: " + server.host + ":" +
                                std::to_string(server.port) + "\r\nConnection: close\r\n\r\n";
    why = SendAll(socket, request.data(), request.size()) ? "" : "the request couldn't be sent";
    std::string head;
    bool isInBody = false, isSized = false;
    uint64_t length = 0;
    std::vector<char> piece(1 << 16);
    while (why.empty()) {
        const int got = ReceiveBefore(socket, piece.data(), piece.size(), Clock::now() + std::chrono::milliseconds(ANSWER_MS), stop);
        if (got == 0) {
            break;
        }
        if (got < 0) {
            why = stop != nullptr && *stop ? "cancelled" : "the transfer broke off";
            break;
        }
        const char* bytes = piece.data();
        size_t size = size_t(got);
        if (!isInBody) {
            const size_t before = head.size();
            head.append(bytes, size);
            const size_t end = head.find("\r\n\r\n");
            if (end == std::string::npos) {
                why = head.size() > MAX_HEAD ? "not an HTTP answer" : "";
                continue;
            }
            isInBody = true;
            const size_t skipped = end + 4 - before;  // (of this piece: the head's)
            bytes += skipped;
            size -= skipped;
            head.resize(end);
            int status = 0;
            if (sscanf(head.c_str(), "HTTP/%*d.%*d %d", &status) != 1) {
                why = "not an HTTP answer";
            } else if (status != 200) {
                why = status == 404 ? "the other device has no such address (was the address typed right?)"
                                    : "the other device answered " + std::to_string(status);
            }
            isSized = GetLength(head, &length);
        }
        if (why.empty() && size > maxBytes - body->size()) {
            why = "larger than expected";
        }
        if (why.empty()) {
            body->insert(body->end(), bytes, bytes + size);
        }
    }
    CloseSocket(socket);
    if (why.empty() && !isInBody) {
        why = "no answer";
    } else if (why.empty() && isSized && body->size() != length) {
        why = "the transfer broke off";  // (the other device stopped, or the Wi-Fi dropped in the middle of a file)
    }
    if (!why.empty()) {
        body->clear();
        SetError(error, why);
    }
    return why.empty();
}

}  // namespace

bool Receive(const std::string& address, const ReceiveOptions& options, std::vector<Received>* files,
             std::vector<Received>* extras, std::string* error) {
    Server server;
    std::vector<uint8_t> list;
    files->clear();
    if (extras != nullptr) {
        extras->clear();
    }
    if (!ParseAddress(address, &server, error) || !Fetch(server, "/list", 65536, options.stop, &list, error)) {
        return false;
    }
    // (the extras first: the sender stops once every file was taken)
    for (const std::string& name : options.extras) {
        Received extra;
        extra.name = name;
        if (extras != nullptr && IsSharedName(name) &&
            Fetch(server, "/" + name, options.maxFileBytes, options.stop, &extra.bytes, nullptr)) {
            extras->push_back(std::move(extra));
        }
    }
    std::vector<std::string> names;
    const std::string text(list.begin(), list.end());
    for (size_t at = 0; at < text.size();) {
        const size_t end = std::min(text.find('\n', at), text.size());
        const std::string line = text.substr(at, end - at);
        at = end + 1;
        const size_t space = line.find(' ');
        const std::string name = space == std::string::npos ? std::string() : line.substr(space + 1);
        if (IsSharedName(name) && std::count(names.begin(), names.end(), name) == 0) {
            names.push_back(name);
        }
    }
    if (names.empty() || int(names.size()) > options.maxFiles) {
        SetError(error, names.empty() ? "the other device sent no saves" : "the other device sends too many files");
        return false;
    }
    for (const std::string& name : names) {
        Received file;
        file.name = name;
        if (!Fetch(server, "/f/" + name, options.maxFileBytes, options.stop, &file.bytes, error)) {
            files->clear();
            return false;
        }
        files->push_back(std::move(file));
    }
    return true;
}

}  // namespace saves
}  // namespace pcc
