#pragma once
// TLS over a connected socket, by Mbed TLS.

#include <stddef.h>

#include <atomic>
#include <memory>
#include <string>

#include "pcc/archipelago_socket.h"
#include "pcc/socket.h"

namespace pcc {
namespace archipelago {

/** For one thread, all of it. */
class Tls {
public:
    virtual ~Tls() = default;
    /** The handshake with `host`. `stop`, set by another thread, ends it. False: `error` says why. */
    virtual bool Start(Socket socket, const std::string& host, const std::atomic<bool>* stop, std::string* error) = 0;
    /** The bytes sent; 0: try again; -1: failed. */
    virtual int Write(const void* data, size_t size) = 0;
    /** The bytes received within `ms`; 0: none; -1: closed or failed. */
    virtual int Read(void* data, size_t size, int ms) = 0;
    /** Tells the other side that this is the end. */
    virtual void End() = 0;

    /** nullptr: built without Mbed TLS. */
    static std::unique_ptr<Tls> Create(const SocketOptions& options);
    static bool IsSupported();
};

}  // namespace archipelago
}  // namespace pcc
