#pragma once
// A WebSocket client for text messages. On Windows it is the system's own (WinHTTP), elsewhere RFC 6455 over a TCP
// socket, with Mbed TLS for wss:// where the program builds this module with it.

#include <memory>
#include <string>

namespace pcc {
namespace archipelago {

struct SocketOptions {
    std::string program = "paper-cut-core";  // the name servers are told (User-Agent)
    /** The socket that is ours, on Windows too: without the system's proxy and certificates. */
    bool isOwn = false;
    /** Root certificates (PEM, one after another) for our own socket's wss://, besides the system's. Windows keeps its
     *  own out of files, so there these are all it has. */
    std::string roots;
    /** Called before Mbed TLS is used, on the connection's thread: a program that uses it elsewhere too sets up PSA
     * here, once for all its threads. */
    void (*startTls)() = nullptr;
};

/** Connect and Receive wait, on one thread; Send and Interrupt may come from another. */
class WebSocket {
public:
    virtual ~WebSocket() = default;
    /** `url`: ws://host:port/path or wss://...; once for each WebSocket. False: `error` says why. */
    virtual bool Connect(const std::string& url, std::string* error) = 0;
    /** False: not connected. True does not say that the message arrived. */
    virtual bool Send(const std::string& text) = 0;
    /** Waits for the next message; false once closed or failed. */
    virtual bool Receive(std::string* text) = 0;
    /** Ends a Receive in progress (now, or once the server answers or the wait times out), without waiting for that and
     *  without freeing what it may still be using: Close, or the destructor, does. */
    virtual void Interrupt() = 0;
    /** The full close, by the socket's last user only: it may wait for the server (WinHTTP's close handshake). */
    virtual void Close() = 0;

    static std::unique_ptr<WebSocket> Create(const SocketOptions& options);
    /** Whether wss:// works here. */
    static bool IsSecureSupported(const SocketOptions& options);
};

}  // namespace archipelago
}  // namespace pcc
