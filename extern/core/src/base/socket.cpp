#include "pcc/socket.h"

#include <algorithm>
#include <chrono>

namespace pcc {

Socket Connect(const std::string& host, int port, const ConnectLimits& limits, std::string* error) {
    using Clock = std::chrono::steady_clock;
    const auto isStopped = [&] { return limits.stop != nullptr && limits.stop->load(); };
    std::vector<Address> addresses;
    if (StartSockets()) {
        addresses = FindAddresses(host, port);
    }
    if (addresses.empty()) {
        *error = "can't find " + host;
        return NO_SOCKET;
    }
    std::stable_partition(addresses.begin(), addresses.end(), [](const Address& address) { return address.isIPv4; });
    for (size_t i = 0; i < addresses.size() && !isStopped(); i++) {
        const Socket socket = BeginConnect(addresses[i]);
        if (socket == NO_SOCKET) {
            continue;
        }
        const int limit = i + 1 < addresses.size() ? limits.addressMs : limits.lastMs;
        const Clock::time_point until = Clock::now() + std::chrono::milliseconds(limit);
        int state = 0;
        while (state == 0 && Clock::now() < until && !isStopped()) {
            state = PollConnect(socket, std::min(limit, 100));
        }
        if (state == 1) {
            SetBlocking(socket, true);
            return socket;
        }
        CloseSocket(socket);
    }
    *error = "can't connect to " + host + ":" + std::to_string(port);
    return NO_SOCKET;
}

bool SendAll(Socket socket, const void* data, size_t size) {
    const char* at = static_cast<const char*>(data);
    while (size > 0) {
        const int sent = Send(socket, at, size);
        if (sent <= 0) {
            return false;
        }
        at += sent;
        size -= size_t(sent);
    }
    return true;
}

}  // namespace pcc
