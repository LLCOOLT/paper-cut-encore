#pragma once
// TCP sockets, the same on every system. No system header comes with this one: what only one module needs of its
// system's sockets (a broadcast, say) goes into that module's system.cpp, where a Socket is the system's own handle.

#include <stddef.h>
#include <stdint.h>

#include <atomic>
#include <string>
#include <vector>

namespace pcc {

using Socket = intptr_t;
constexpr Socket NO_SOCKET = -1;

/** What Send and Receive give when they moved no bytes. */
enum SocketResult {
    SOCKET_WAIT = -1,    // nothing now, on a socket that doesn't block: try again later
    SOCKET_FAILED = -2,  // the connection is gone, or a time limit ran out (some systems give SOCKET_WAIT for that)
};

struct Address {
    alignas(8) uint8_t bytes[128];  // the system's sockaddr
    int size;
    bool isIPv4;
};

/** Call before the first socket; any number of times, on any thread. False: there is no network. */
bool StartSockets();

/** This computer's outbound IPv4 address (no packet is sent), or empty if unavailable. */
std::string GetOwnAddress();

/** The addresses of a name or a number, in the system's order. A lookup can take seconds and can't be cut short. */
std::vector<Address> FindAddresses(const std::string& host, int port);

/** Starts a connection without waiting for it, on a socket that doesn't block. NO_SOCKET: refused at once. */
Socket BeginConnect(const Address& address);
/** The connection under way, waited for at most `ms`: 1 made, 0 not yet, -1 failed (close it). */
int PollConnect(Socket socket, int ms);

struct ConnectLimits {
    int addressMs = 3000;                     // for an address with another after it
    int lastMs = 10000;                       // for the last one
    const std::atomic<bool>* stop = nullptr;  // set by another thread: give up, within about 100 ms
};

/** Connects to the first address that answers, IPv4 first: a phone's IPv6 that the name has but the network doesn't
 *  carry (a mobile network, a home router) took the whole time before the IPv4 one was tried. The socket blocks. */
Socket Connect(const std::string& host, int port, const ConnectLimits& limits, std::string* error);

/** Takes connections, on a socket that doesn't block. `port` 0: the system's choice, put into `chosen` if given.
 *  `isLocal`: from this computer alone (127.0.0.1); else from anywhere, by IPv6 and IPv4 (IPv4 alone
 *  on a system without IPv6). */
Socket Listen(int port, bool isLocal, int* chosen = nullptr);
/** The next connection, on a socket that blocks; NO_SOCKET: none now. */
Socket Accept(Socket listener);

void SetBlocking(Socket socket, bool blocks);
/** Each Send goes out at once, not held back to be joined with the next. */
void SetNoDelay(Socket socket);
/** How long a Send and a Receive on a blocking socket take at most; 0: no limit. A Send stuck on a dead network (the
 *  system's buffer full) otherwise fails only after minutes. */
void SetTimeLimits(Socket socket, int sendMs, int receiveMs);

/** Whether there is something to receive (or to accept), or the connection ended, within `ms`. */
bool WaitReadable(Socket socket, int ms);
/** The bytes sent, or a SocketResult. */
int Send(Socket socket, const void* data, size_t size);
/** Sends all of it, on a blocking socket. */
bool SendAll(Socket socket, const void* data, size_t size);
/** The bytes received, 0 when the other side has closed, or a SocketResult. */
int Receive(Socket socket, void* data, size_t size);

/** Nothing more to send: the other side's Receive gives 0 after the last bytes. */
void EndSending(Socket socket);
/** Ends the connection both ways, from any thread; it still needs CloseSocket. Windows does not wake a thread that is
 *  already in Receive: a reader another thread may stop waits with WaitReadable, in short steps, and looks at a flag. */
void Interrupt(Socket socket);
void CloseSocket(Socket socket);

}  // namespace pcc
