#include "pcc/saves_transfer.h"

#include <stdlib.h>

#include <chrono>
#include <thread>

#include "check.h"
#include "pcc/socket.h"

using namespace pcc::saves;

namespace {

std::vector<uint8_t> Make(size_t size, int seed) {
    std::vector<uint8_t> bytes(size);
    for (size_t i = 0; i < size; i++) {
        bytes[i] = uint8_t(i * size_t(seed) + i / 251);
    }
    return bytes;
}

Sender::Options GetOptions() {
    Sender::Options options;
    options.host = "127.0.0.1";
    options.isLocal = true;
    options.title = "Saves <of> \"a\" game";
    Shared one, two, extra;
    one.name = "01-one.sav";
    one.label = "first & best";
    one.bytes = Make(300000, 3);
    one.other = Make(50, 5);
    one.otherLabel = "for another program";
    two.name = "two.sav";
    two.bytes = Make(1, 1);
    extra.name = "place.txt";
    extra.bytes = Make(100, 9);
    options.files = {one, two};
    options.extras = {extra};
    return options;
}

int GetPort(const std::string& url) { return atoi(url.c_str() + url.rfind(':') + 1); }
std::string GetPath(const std::string& url) { return url.substr(url.rfind('/')); }

/** The whole answer to a request sent as it is. */
std::string Ask(int port, const std::string& request) {
    std::string error, answer;
    const pcc::Socket socket = pcc::Connect("127.0.0.1", port, pcc::ConnectLimits(), &error);
    CHECK(socket != pcc::NO_SOCKET && pcc::SendAll(socket, request.data(), request.size()));
    pcc::SetTimeLimits(socket, 10000, 10000);
    char piece[4096];
    for (int got; (got = pcc::Receive(socket, piece, sizeof(piece))) > 0;) {
        answer.append(piece, size_t(got));
    }
    pcc::CloseSocket(socket);
    return answer;
}

void WaitForEnd(const Sender& sender) {
    for (int i = 0; i < 100 && sender.GetState() == SEND_RUNNING; i++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
}

void TestTransfer() {
    Sender sender;
    std::string error;
    std::vector<Received> files, extras;
    CHECK(sender.GetState() == SEND_IDLE && sender.Start(GetOptions(), &error));
    CHECK(sender.GetState() == SEND_RUNNING && sender.GetSecondsLeft() > 290 && !sender.Start(GetOptions(), &error));
    const std::string url = sender.GetUrl();
    const int port = GetPort(url);
    CHECK(GetPath(url).size() == 27);

    const std::string page = Ask(port, "GET " + GetPath(url) + " HTTP/1.1\r\nHost: x\r\n\r\n");
    CHECK(page.find("HTTP/1.0 200") == 0 && page.find("<h1>Saves &lt;of&gt; &quot;a&quot; game</h1>") != std::string::npos);
    CHECK(page.find(GetPath(url) + "/f/01-one.sav\">01-one.sav (first &amp; best)") != std::string::npos);
    CHECK(page.find(GetPath(url) + "/d/01-one.sav") != std::string::npos && page.find("place.txt") == std::string::npos);
    // without the token there is nothing to learn
    for (const char* request : {"GET / HTTP/1.0\r\n\r\n", "GET /list HTTP/1.0\r\n\r\n", "GET /aaaaaaaaaaaaaaaaaaaaaaaaaa/list HTTP/1.0\r\n\r\n",
                                "POST / HTTP/1.0\r\n\r\n", "\r\n\r\n", "GET \r\n\r\n"}) {
        CHECK(Ask(port, request).find("HTTP/1.0 404") == 0);
    }
    CHECK(Ask(port, "GET " + GetPath(url) + "/f/none HTTP/1.0\r\n\r\n").find("HTTP/1.0 404") == 0);
    CHECK(Ask(port, "GET " + GetPath(url) + "/d/two.sav HTTP/1.0\r\n\r\n").find("HTTP/1.0 404") == 0);
    CHECK(sender.GetState() == SEND_RUNNING);

    // typed as a player does; asking for one extra that there isn't
    ReceiveOptions options;
    options.extras = {"none.txt", "place.txt"};
    CHECK(Receive("  " + url.substr(7) + "/list/ \n", options, &files, &extras, &error));
    const Sender::Options sent = GetOptions();
    CHECK(files.size() == 2 && files[0].name == "01-one.sav" && files[0].bytes == sent.files[0].bytes &&
          files[1].bytes == sent.files[1].bytes);
    CHECK(extras.size() == 1 && extras[0].name == "place.txt" && extras[0].bytes == sent.extras[0].bytes);
    WaitForEnd(sender);
    CHECK(sender.GetState() == SEND_DONE && sender.GetSecondsLeft() == 0);
    CHECK(!Receive(url, options, &files, &extras, &error) && files.empty() && !error.empty());  // it is gone
    CHECK(sender.Start(GetOptions(), &error) && sender.GetUrl() != url);
    sender.Stop();
    CHECK(sender.GetState() == SEND_STOPPED);
}

void TestLimits() {
    Sender sender;
    std::string error;
    std::vector<Received> files;
    Sender::Options options = GetOptions();
    options.seconds = 1;
    CHECK(sender.Start(options, &error));
    ReceiveOptions receive;
    receive.maxFileBytes = 1000;
    CHECK(!Receive(sender.GetUrl(), receive, &files, nullptr, &error) && files.empty());  // too large
    std::atomic<bool> stop{true};
    receive.stop = &stop;
    CHECK(!Receive(sender.GetUrl(), receive, &files, nullptr, &error));
    WaitForEnd(sender);
    CHECK(sender.GetState() == SEND_TIMED_OUT);

    options = GetOptions();
    options.files[0].name = "../a.sav";
    CHECK(!sender.Start(options, &error));
    options = GetOptions();
    options.extras[0].name = "list";
    CHECK(!sender.Start(options, &error));
    options = GetOptions();
    options.files.clear();
    CHECK(!sender.Start(options, &error));
    for (const char* address : {"", "https://127.0.0.1:1/x", "ftp://127.0.0.1/x", "127.0.0.1:0/x", "127.0.0.1:99999/x", "a b:80/x"}) {
        CHECK(!Receive(address, ReceiveOptions(), &files, nullptr, &error) && !error.empty());
    }

    // one that connects and says nothing doesn't keep Stop waiting
    CHECK(sender.Start(GetOptions(), &error));
    const pcc::Socket silent = pcc::Connect("127.0.0.1", GetPort(sender.GetUrl()), pcc::ConnectLimits(), &error);
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    const auto start = std::chrono::steady_clock::now();
    sender.Stop();
    CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds(3));
    pcc::CloseSocket(silent);
}

/** Other servers: each gives this answer to every request. */
void TestBadAnswers() {
    const std::string HEAD = "HTTP/1.0 200 OK\r\n";
    const struct {
        std::string answer;
        bool isGood;
    } CASES[] = {
        {HEAD + "Content-Length: 9\r\n\r\n5 one.sav", true},  // (the file's bytes are the same text)
        {HEAD + "\r\n5 one.sav\n5 one.sav\n", true},
        {HEAD + "content-length: 10\r\n\r\n5 one.sav", false},  // cut off
        {HEAD + "\r\n5 ../one.sav\n5 a/b\n5 %41\n\n5\n", false},
        {HEAD, false},
        {"HTTP/1.0 500 No\r\n\r\n5 one.sav", false},
        {"hello\r\n\r\n5 one.sav", false},
        {std::string(20000, 'x'), false},
        {"", false},
    };
    for (const auto& test : CASES) {
        int port = 0;
        const pcc::Socket listener = pcc::Listen(0, true, &port);
        std::atomic<bool> stop{false};
        std::thread server([&] {
            while (!stop) {
                if (!pcc::WaitReadable(listener, 20)) {
                    continue;
                }
                const pcc::Socket socket = pcc::Accept(listener);
                char request[1024];
                pcc::Receive(socket, request, sizeof(request));
                pcc::SendAll(socket, test.answer.data(), test.answer.size());
                pcc::EndSending(socket);
                pcc::CloseSocket(socket);
            }
        });
        std::vector<Received> files;
        std::string error;
        const bool ok = Receive("127.0.0.1:" + std::to_string(port) + "/t", ReceiveOptions(), &files, nullptr, &error);
        CHECK(ok == test.isGood && files.size() == (ok ? 1u : 0u) && (ok || !error.empty()));
        stop = true;
        server.join();
        pcc::CloseSocket(listener);
    }
}

}  // namespace

int main() {
    CHECK(pcc::StartSockets());
    TestTransfer();
    TestLimits();
    TestBadAnswers();
    return Finish();
}
