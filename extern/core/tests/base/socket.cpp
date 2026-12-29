#include "pcc/socket.h"

#include <string.h>

#include <chrono>
#include <thread>

#include "check.h"

using namespace pcc;

namespace {

const char* const HOST = "127.0.0.1";

struct Pair {
    Socket listener = NO_SOCKET, client = NO_SOCKET, server = NO_SOCKET;

    Pair() {
        int port = 0;
        std::string error;
        listener = Listen(0, true, &port);
        CHECK(listener != NO_SOCKET && port > 0);
        CHECK(Accept(listener) == NO_SOCKET);  // none yet, and no waiting for one
        client = Connect(HOST, port, ConnectLimits(), &error);
        CHECK(client != NO_SOCKET);
        CHECK(WaitReadable(listener, 5000));
        server = Accept(listener);
        CHECK(server != NO_SOCKET);
    }
    ~Pair() {
        for (const Socket socket : {listener, client, server}) {
            if (socket != NO_SOCKET) {
                CloseSocket(socket);
            }
        }
    }
};

long long GetMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void TestTalk() {
    Pair pair;
    char buffer[64];
    SetNoDelay(pair.client);
    CHECK(!WaitReadable(pair.server, 20));
    CHECK(SendAll(pair.client, "hello", 5));
    CHECK(WaitReadable(pair.server, 5000));
    CHECK(Receive(pair.server, buffer, sizeof(buffer)) == 5 && memcmp(buffer, "hello", 5) == 0);

    SetBlocking(pair.server, false);
    CHECK(Receive(pair.server, buffer, sizeof(buffer)) == SOCKET_WAIT);
    SetBlocking(pair.server, true);

    // a time limit ends the wait
    SetTimeLimits(pair.server, 200, 200);
    const long long begun = GetMs();
    CHECK(Receive(pair.server, buffer, sizeof(buffer)) < 0);
    CHECK(GetMs() - begun < 5000);

    // one side done: the last bytes, then the end; the other way stays open
    CHECK(SendAll(pair.client, "bye", 3));
    EndSending(pair.client);
    CHECK(WaitReadable(pair.server, 5000) && Receive(pair.server, buffer, sizeof(buffer)) == 3);
    CHECK(WaitReadable(pair.server, 5000) && Receive(pair.server, buffer, sizeof(buffer)) == 0);
    CHECK(SendAll(pair.server, "ok", 2) && WaitReadable(pair.client, 5000));
    CHECK(Receive(pair.client, buffer, sizeof(buffer)) == 2);
}

void TestMuch() {
    Pair pair;
    std::string data(3 << 20, '\0');
    for (size_t i = 0; i < data.size(); i++) {
        data[i] = char(i * 31 + i / 1000);
    }
    std::thread sender([&] {
        CHECK(SendAll(pair.client, data.data(), data.size()));
        EndSending(pair.client);
    });
    std::string got;
    std::vector<char> buffer(100000);
    int size;
    while ((size = Receive(pair.server, buffer.data(), buffer.size())) > 0) {
        got.append(buffer.data(), size_t(size));
    }
    sender.join();
    CHECK(size == 0 && got == data);

    // full, on a socket that doesn't block: wait, not a failure
    SetBlocking(pair.server, false);
    int result = 0;
    for (int i = 0; i < 10000 && result >= 0; i++) {
        result = Send(pair.server, buffer.data(), buffer.size());
    }
    CHECK(result == SOCKET_WAIT);
}

/** The other side gone: an error from Send, and the program goes on (elsewhere than on Windows a signal could end it). */
void TestGone() {
    Pair pair;
    CloseSocket(pair.server);
    pair.server = NO_SOCKET;
    int result = 0;
    for (int i = 0; i < 100 && result >= 0; i++) {
        result = Send(pair.client, "x", 1);
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CHECK(result == SOCKET_FAILED);
}

/** A reader as the modules write them: it waits in short steps, never in Receive. */
void TestInterrupt() {
    Pair pair;
    std::atomic<bool> stop{false};
    int result = 1;
    std::thread reader([&] {
        char byte;
        while (!stop && !WaitReadable(pair.client, 50)) {
        }
        result = Receive(pair.client, &byte, 1);
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    stop = true;
    Interrupt(pair.client);
    reader.join();
    CHECK(result <= 0);
    // and the other side sees the end
    char byte;
    CHECK(WaitReadable(pair.server, 5000) && Receive(pair.server, &byte, 1) <= 0);
}

void TestRefused() {
    int port = 0;
    std::string error;
    const Socket listener = Listen(0, true, &port);
    CHECK(Listen(port, true) == NO_SOCKET);  // taken
    CloseSocket(listener);

    ConnectLimits limits;
    CHECK(Connect(HOST, port, limits, &error) == NO_SOCKET);
    CHECK(error == "can't connect to 127.0.0.1:" + std::to_string(port));
    std::atomic<bool> stop{true};
    limits.stop = &stop;
    CHECK(Connect(HOST, port, limits, &error) == NO_SOCKET);
    // (longer than any name can be: refused without asking the network)
    limits.stop = nullptr;
    const std::string name(300, 'x');
    CHECK(Connect(name, port, limits, &error) == NO_SOCKET && error == "can't find " + name);
}

void TestAddresses() {
    const std::vector<Address> addresses = FindAddresses(HOST, 80);
    CHECK(addresses.size() == 1 && addresses[0].isIPv4);
    const std::vector<Address> six = FindAddresses("::1", 80);
    CHECK(six.empty() || !six[0].isIPv4);
}

}  // namespace

int main() {
    CHECK(StartSockets() && StartSockets());
    TestAddresses();
    TestTalk();
    TestMuch();
    TestGone();
    TestInterrupt();
    TestRefused();
    return Finish();
}
