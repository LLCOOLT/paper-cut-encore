#include "pcc/relay_socket.h"

#include <chrono>
#include <thread>

#include "check.h"

using namespace pcc::online;

int main() {
    RelaySocket sock;
    CHECK(sock.getState() == RelaySocket::STATE_IDLE);
    CHECK(sock.getError().empty());
    CHECK(sock.getRefusal().empty());
    CHECK(sock.getCloseCode() == 0);
    CHECK(sock.getBacklog() == 0);

    RelaySocket::Message msg;
    CHECK(!sock.take(&msg));

    // Sends while idle are safe no-ops.
    sock.send({1, 2, 3});
    sock.sendText("hello");
    CHECK(sock.getBacklog() == 0);

    // Invalid scheme fails cleanly to STATE_CLOSED (both on Windows and non-Windows).
    sock.open("http://invalid.example/room");
    for (int i = 0; i < 100 && sock.getState() != RelaySocket::STATE_CLOSED; i++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CHECK(sock.getState() == RelaySocket::STATE_CLOSED);
    CHECK(!sock.getError().empty());

#ifdef _WIN32
    CHECK(HasRelaySocket());
    // IPv6 literal without port should fail at connect rather than URL parse error.
    sock.open("ws://[::1]/");
    for (int i = 0; i < 200 && sock.getState() != RelaySocket::STATE_CLOSED; i++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CHECK(sock.getState() == RelaySocket::STATE_CLOSED);
    CHECK(sock.getError() != "not an address of a relay");
#else
    CHECK(!HasRelaySocket());
#endif

    sock.close(true);
    CHECK(sock.getState() == RelaySocket::STATE_IDLE);
    CHECK(sock.getError().empty());
    return Finish();
}
