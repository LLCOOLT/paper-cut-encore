#include "pcc/livesplit.h"

#include <chrono>
#include <string>
#include <thread>

#include "check.h"
#include "pcc/log.h"
#include "pcc/socket.h"

using namespace pcc;
using namespace pcc::livesplit;

namespace {

std::string ReadUntil(Socket sock, const std::string& needle, int timeoutMs = 2000) {
    std::string out;
    char buf[256];
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (out.find(needle) == std::string::npos && std::chrono::steady_clock::now() < deadline) {
        if (!WaitReadable(sock, 20)) {
            continue;
        }
        const int n = Receive(sock, buf, sizeof(buf));
        if (n <= 0) {
            break;
        }
        out.append(buf, size_t(n));
    }
    return out;
}

}  // namespace

int main() {
    SetLog([](const char*) {});
    CHECK(StartSockets());

    Client client;
    CHECK(client.GetState() == STATE_OFF);
    CHECK(!client.IsEnabled());
    CHECK(client.GetPort() == 16834);

    // Invalid ports are ignored.
    client.SetPort(0);
    CHECK(client.GetPort() == 16834);
    client.SetPort(70000);
    CHECK(client.GetPort() == 16834);

    // Disabled client stays off.
    client.SendEvent(EVENT_START, 10.0);
    client.Update(true, false, 10.0);
    CHECK(client.GetState() == STATE_OFF);

    // Start local loopback stand-in server.
    int port = 0;
    Socket listener = Listen(0, true, &port);
    CHECK(listener != NO_SOCKET && port > 0);

    client.SetPort(port);
    CHECK(client.GetPort() == port);
    client.SetLoadRemoval(true);
    client.SetEnabled(true);
    client.SendEvent(EVENT_START, -5.0);  // negative time must clamp to 0:00:00.00
    client.Update(true, false, 0.0);
    CHECK(WaitReadable(listener, 2000));
    Socket peer = Accept(listener);
    CHECK(peer != NO_SOCKET);

    // Drive connection completion and queue flush.
    for (int i = 0; i < 40 && client.GetState() != STATE_CONNECTED; i++) {
        client.Update(true, false, 1.25);
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CHECK(client.GetState() == STATE_CONNECTED);
    client.Update(true, true, 65.5);   // loading edge -> setgametime + pausegametime
    client.Update(true, false, 65.5);  // unloading edge -> setgametime + unpausegametime
    client.SendEvent(EVENT_SPLIT, 123.45);
    client.SendEvent(EVENT_RESET, 0.0);
    client.Update(false, false, 0.0);

    const std::string got = ReadUntil(peer, "reset\r\n");
    CHECK(got.find("initgametime\r\nstarttimer\r\nsetgametime 0:00:00.00\r\n") != std::string::npos);
    CHECK(got.find("setgametime 0:01:05.50\r\npausegametime\r\n") != std::string::npos);
    CHECK(got.find("unpausegametime\r\n") != std::string::npos);
    CHECK(got.find("split\r\n") != std::string::npos);
    CHECK(got.find("reset\r\n") != std::string::npos);

    // Server closing transitions client to STATE_CLOSED.
    CloseSocket(peer);
    for (int i = 0; i < 40 && client.GetState() == STATE_CONNECTED; i++) {
        client.Update(false, false, 0.0);
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CHECK(client.GetState() == STATE_CLOSED);

    // Disabling resets cleanly to STATE_OFF.
    client.SetEnabled(false);
    CHECK(client.GetState() == STATE_OFF);
    CHECK(!client.IsEnabled());

    CloseSocket(listener);

    // Connecting to a closed port yields STATE_NOT_FOUND (Windows loopback refuse takes ~1-2s).
    client.SetPort(port);
    client.SetEnabled(true);
    client.Reconnect();
    for (int i = 0; i < 500 && client.GetState() != STATE_NOT_FOUND; i++) {
        client.Update(false, false, 0.0);
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CHECK(client.GetState() == STATE_NOT_FOUND);
    client.SetEnabled(false);

    return Finish();
}
