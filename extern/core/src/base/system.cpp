// The one file of this module with system headers: files and sockets, on Windows and elsewhere.
#include "system.h"

#include <string.h>

#include <algorithm>

#include "pcc/socket.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
// (after windows.h)
#include <io.h>
#undef ReplaceFile  // a macro of windows.h
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif

namespace pcc {

// --- files ---

#ifdef _WIN32

namespace {

/** The path as UTF-16; empty when it isn't UTF-8. */
std::wstring Widen(const std::string& text) {
    const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.c_str(), -1, nullptr, 0);
    if (size <= 0) {
        return std::wstring();
    }
    std::wstring wide(size_t(size), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.c_str(), -1, &wide[0], size);
    wide.pop_back();  // the end's zero
    return wide;
}

}  // namespace

FILE* OpenFile(const std::string& path, const char* mode) {
    const std::wstring wide = Widen(path);
    return wide.empty() ? nullptr : _wfopen(wide.c_str(), Widen(mode).c_str());
}

bool SyncFile(FILE* file) { return _commit(_fileno(file)) == 0; }

bool ReplaceFile(const std::string& from, const std::string& to, bool waits) {
    const std::wstring wideFrom = Widen(from), wideTo = Widen(to);
    return !wideFrom.empty() && !wideTo.empty() &&
           MoveFileExW(wideFrom.c_str(), wideTo.c_str(), MOVEFILE_REPLACE_EXISTING | (waits ? MOVEFILE_WRITE_THROUGH : 0));
}

std::string GetSystemError() {
    const DWORD code = GetLastError();
    wchar_t wide[256];
    char text[768];
    DWORD size = FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, code, 0, wide, 256, nullptr);
    while (size > 0 && (wide[size - 1] == L'\r' || wide[size - 1] == L'\n' || wide[size - 1] == L' ')) {
        size--;
    }
    const int length = size > 0 ? WideCharToMultiByte(CP_UTF8, 0, wide, int(size), text, sizeof(text), nullptr, nullptr) : 0;
    return length > 0 ? std::string(text, size_t(length)) : "error " + std::to_string(code);
}

#else

FILE* OpenFile(const std::string& path, const char* mode) { return fopen(path.c_str(), mode); }

bool SyncFile(FILE* file) { return fsync(fileno(file)) == 0; }

bool ReplaceFile(const std::string& from, const std::string& to, bool) { return rename(from.c_str(), to.c_str()) == 0; }

std::string GetSystemError() { return strerror(errno); }

#endif

// --- sockets ---

namespace {

#ifdef _WIN32

using Handle = SOCKET;
using Length = int;

bool IsWaiting() { return WSAGetLastError() == WSAEWOULDBLOCK; }
bool IsInterrupted() { return false; }

#else

using Handle = int;
using Length = socklen_t;

bool IsWaiting() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINPROGRESS; }
bool IsInterrupted() { return errno == EINTR; }

#endif

/** A send to a peer that reset its end must give an error, not SIGPIPE, whose default ends the game. Apple has no
 *  MSG_NOSIGNAL: SO_NOSIGPIPE is set on every socket there (Prepare). */
#if !defined(_WIN32) && defined(MSG_NOSIGNAL)
const int SEND_FLAGS = MSG_NOSIGNAL;
#else
const int SEND_FLAGS = 0;
#endif

const size_t MAX_STEP = 1 << 20;  // the bytes of one call: its size is an int on Windows

Handle ToHandle(Socket socket) { return Handle(socket); }

void SetOption(Socket socket, int level, int name, int value) {
    setsockopt(ToHandle(socket), level, name, reinterpret_cast<const char*>(&value), sizeof(value));
}

/** The system's new socket as ours. */
Socket Prepare(Handle handle) {
    const Socket socket = Socket(handle);
#ifdef SO_NOSIGPIPE
    if (socket != NO_SOCKET) {
        SetOption(socket, SOL_SOCKET, SO_NOSIGPIPE, 1);
    }
#endif
    return socket;
}

int ToResult(int moved) {
    if (moved >= 0) {
        return moved;
    }
    return IsWaiting() ? SOCKET_WAIT : SOCKET_FAILED;
}

bool HasIPv6() {
    const Socket socket = Prepare(::socket(AF_INET6, SOCK_STREAM, IPPROTO_TCP));
    if (socket == NO_SOCKET) {
        return false;
    }
    CloseSocket(socket);
    return true;
}

Socket ListenAt(const sockaddr* address, size_t size, int* chosen) {
    const Socket socket = Prepare(::socket(address->sa_family, SOCK_STREAM, IPPROTO_TCP));
    if (socket == NO_SOCKET) {
        return NO_SOCKET;
    }
    if (address->sa_family == AF_INET6) {
        SetOption(socket, IPPROTO_IPV6, IPV6_V6ONLY, 0);  // IPv4 too
    }
#ifdef _WIN32
    // (Windows' SO_REUSEADDR lets another program bind the same port as well and take connections meant for this one,
    // silently: a second game hosting, another program. The port is this game's.)
    SetOption(socket, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, 1);
#else
    SetOption(socket, SOL_SOCKET, SO_REUSEADDR, 1);
#endif
    sockaddr_storage bound = {};
    Length length = sizeof(bound);
    if (bind(ToHandle(socket), address, Length(size)) != 0 || listen(ToHandle(socket), 4) != 0 ||
        getsockname(ToHandle(socket), reinterpret_cast<sockaddr*>(&bound), &length) != 0) {
        CloseSocket(socket);
        return NO_SOCKET;
    }
    if (chosen != nullptr) {
        *chosen = ntohs(bound.ss_family == AF_INET6 ? reinterpret_cast<sockaddr_in6*>(&bound)->sin6_port
                                                    : reinterpret_cast<sockaddr_in*>(&bound)->sin_port);
    }
    SetBlocking(socket, false);
    return socket;
}

}  // namespace

bool StartSockets() {
#ifdef _WIN32
    static const bool STARTED = [] {
        WSADATA data;
        return WSAStartup(MAKEWORD(2, 2), &data) == 0;
    }();
    return STARTED;
#else
    return true;
#endif
}

std::vector<Address> FindAddresses(const std::string& host, int port) {
    std::vector<Address> addresses;
    addrinfo hints = {};
    addrinfo* found = nullptr;
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &found) != 0) {
        return addresses;
    }
    for (const addrinfo* at = found; at != nullptr; at = at->ai_next) {
        Address address = {};
        if (size_t(at->ai_addrlen) <= sizeof(address.bytes)) {
            memcpy(address.bytes, at->ai_addr, size_t(at->ai_addrlen));
            address.size = int(at->ai_addrlen);
            address.isIPv4 = at->ai_family == AF_INET;
            addresses.push_back(address);
        }
    }
    if (found != nullptr) {
        freeaddrinfo(found);
    }
    return addresses;
}

Socket BeginConnect(const Address& address) {
    const sockaddr* to = reinterpret_cast<const sockaddr*>(address.bytes);
    const Socket socket = Prepare(::socket(to->sa_family, SOCK_STREAM, IPPROTO_TCP));
    if (socket == NO_SOCKET) {
        return NO_SOCKET;
    }
    SetBlocking(socket, false);
    if (connect(ToHandle(socket), to, Length(address.size)) != 0 && !IsWaiting()) {
        CloseSocket(socket);
        return NO_SOCKET;
    }
    return socket;
}

int PollConnect(Socket socket, int ms) {
    bool failed;
#ifdef _WIN32
    fd_set writable, wrong;
    timeval wait = {ms / 1000, (ms % 1000) * 1000};
    FD_ZERO(&writable);
    FD_ZERO(&wrong);
    FD_SET(ToHandle(socket), &writable);
    FD_SET(ToHandle(socket), &wrong);  // (Windows tells a refused connection only here)
    if (select(0, nullptr, &writable, &wrong, &wait) <= 0) {
        return 0;
    }
    failed = FD_ISSET(ToHandle(socket), &wrong) != 0;
#else
    // (poll, not select: a socket numbered 1024 or more is past the end of select's set)
    pollfd item = {ToHandle(socket), POLLOUT, 0};
    if (poll(&item, 1, ms) <= 0) {
        return 0;
    }
    failed = (item.revents & (POLLERR | POLLHUP | POLLNVAL)) != 0;
#endif
    int error = 0;
    Length length = sizeof(error);
    if (failed ||
        getsockopt(ToHandle(socket), SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&error), &length) != 0 || error != 0) {
        return -1;
    }
    return 1;
}

Socket Listen(int port, bool isLocal, int* chosen) {
    if (!StartSockets()) {
        return NO_SOCKET;
    }
    if (!isLocal && HasIPv6()) {
        sockaddr_in6 any6 = {};
        any6.sin6_family = AF_INET6;
        any6.sin6_port = htons(uint16_t(port));
        any6.sin6_addr = in6addr_any;
        // (a refusal is final: Apple's systems would let the IPv4 socket below share a port that is taken)
        return ListenAt(reinterpret_cast<const sockaddr*>(&any6), sizeof(any6), chosen);
    }
    sockaddr_in any = {};
    any.sin_family = AF_INET;
    any.sin_port = htons(uint16_t(port));
    any.sin_addr.s_addr = htonl(isLocal ? INADDR_LOOPBACK : INADDR_ANY);
    return ListenAt(reinterpret_cast<const sockaddr*>(&any), sizeof(any), chosen);
}

Socket Accept(Socket listener) {
    const Socket socket = Prepare(accept(ToHandle(listener), nullptr, nullptr));
    if (socket != NO_SOCKET) {
        SetBlocking(socket, true);  // (on some systems it starts as the listener is)
    }
    return socket;
}

void SetBlocking(Socket socket, bool blocks) {
#ifdef _WIN32
    u_long value = blocks ? 0 : 1;
    ioctlsocket(ToHandle(socket), FIONBIO, &value);
#else
    const int flags = fcntl(ToHandle(socket), F_GETFL, 0);
    fcntl(ToHandle(socket), F_SETFL, blocks ? flags & ~O_NONBLOCK : flags | O_NONBLOCK);
#endif
}

void SetNoDelay(Socket socket) { SetOption(socket, IPPROTO_TCP, TCP_NODELAY, 1); }

void SetTimeLimits(Socket socket, int sendMs, int receiveMs) {
#ifdef _WIN32
    SetOption(socket, SOL_SOCKET, SO_SNDTIMEO, sendMs);
    SetOption(socket, SOL_SOCKET, SO_RCVTIMEO, receiveMs);
#else
    timeval send = {}, receive = {};
    send.tv_sec = sendMs / 1000;
    send.tv_usec = (sendMs % 1000) * 1000;
    receive.tv_sec = receiveMs / 1000;
    receive.tv_usec = (receiveMs % 1000) * 1000;
    setsockopt(ToHandle(socket), SOL_SOCKET, SO_SNDTIMEO, &send, sizeof(send));
    setsockopt(ToHandle(socket), SOL_SOCKET, SO_RCVTIMEO, &receive, sizeof(receive));
#endif
}

bool WaitReadable(Socket socket, int ms) {
#ifdef _WIN32
    fd_set readable;
    timeval wait = {ms / 1000, (ms % 1000) * 1000};
    FD_ZERO(&readable);
    FD_SET(ToHandle(socket), &readable);
    return select(0, &readable, nullptr, nullptr, &wait) > 0;
#else
    pollfd item = {ToHandle(socket), POLLIN, 0};
    return poll(&item, 1, ms) > 0 && (item.revents & (POLLIN | POLLERR | POLLHUP)) != 0;
#endif
}

int Send(Socket socket, const void* data, size_t size) {
    int sent;
    do {
        sent = int(::send(ToHandle(socket), static_cast<const char*>(data), int(std::min(size, MAX_STEP)), SEND_FLAGS));
    } while (sent < 0 && IsInterrupted());
    return ToResult(sent);
}

int Receive(Socket socket, void* data, size_t size) {
    int received;
    do {
        received = int(::recv(ToHandle(socket), static_cast<char*>(data), int(std::min(size, MAX_STEP)), 0));
    } while (received < 0 && IsInterrupted());
    return ToResult(received);
}

void EndSending(Socket socket) { shutdown(ToHandle(socket), 1); }  // SD_SEND, SHUT_WR

void Interrupt(Socket socket) { shutdown(ToHandle(socket), 2); }  // SD_BOTH, SHUT_RDWR

void CloseSocket(Socket socket) {
#ifdef _WIN32
    closesocket(ToHandle(socket));
#else
    close(ToHandle(socket));
#endif
}

std::string GetOwnAddress() {
    if (!StartSockets()) {
        return "";
    }
    // "Connecting" a UDP socket sends nothing; the OS picks the outbound route and local IPv4 address.
    // 192.0.2.1 (RFC 5737 TEST-NET-1) belongs to nobody.
    sockaddr_in there = {}, here = {};
    there.sin_family = AF_INET;
    there.sin_port = htons(9);
    there.sin_addr.s_addr = htonl(0xc0000201);
    const Handle sock = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock == Handle(-1)) {
        return "";
    }
    Length size = sizeof(here);
    char text[INET_ADDRSTRLEN] = "";
    if (::connect(sock, reinterpret_cast<const sockaddr*>(&there), sizeof(there)) == 0 &&
        ::getsockname(sock, reinterpret_cast<sockaddr*>(&here), &size) == 0 && here.sin_addr.s_addr != 0) {
        ::inet_ntop(AF_INET, &here.sin_addr, text, sizeof(text));
    }
#ifdef _WIN32
    closesocket(sock);
#else
    close(sock);
#endif
    return text;
}

}  // namespace pcc
