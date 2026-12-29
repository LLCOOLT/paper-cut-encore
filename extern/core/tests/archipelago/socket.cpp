// The WebSockets, ours and the system's, against a server that cuts, joins and breaks what it sends.
#include "pcc/archipelago_socket.h"

#include <atomic>

#include "server.h"

using namespace pcc::archipelago;

namespace {

SocketOptions sOptions;

std::string MakeText(size_t size) {
    std::string text(size, ' ');
    for (size_t i = 0; i < size; i++) {
        text[i] = char('a' + (i * 7 + i / 1000) % 26);
    }
    return text;
}

/** Texts of every length's form, both ways. */
void TestTalk() {
    const std::vector<std::string> texts = {
        "x", MakeText(125), MakeText(126), MakeText(65535), MakeText(65536), MakeText(300000)};
    Server server({[&](Peer& peer) {
        CHECK(peer.Accept());
        for (const std::string& text : texts) {
            CHECK(peer.ReadText() == text);
            CHECK(peer.SendText(text));
        }
        peer.WaitEnd();
    }});
    std::string error, got;
    const std::unique_ptr<WebSocket> socket = WebSocket::Create(sOptions);
    CHECK(!socket->Send("too early"));
    CHECK(socket->Connect(server.GetUrl() + "/room", &error));
    for (const std::string& text : texts) {
        CHECK(socket->Send(text));
        CHECK(socket->Receive(&got) && got == text);
    }
    socket->Interrupt();
}

/** One byte at a time; a message in several frames with a ping between them; several messages at once. */
void TestPieces() {
    Server server({[](Peer& peer) {
        CHECK(peer.Accept(1, Peer::MakeFrame(1, "right behind")));
        CHECK(peer.SendText(MakeText(200), 1));
        CHECK(peer.Write(Peer::MakeFrame(1, "one ", false) + Peer::MakeFrame(9, "ping") +
                             Peer::MakeFrame(0, "two ", false) + Peer::MakeFrame(0, "three"),
                         3));
        std::string payload;
        int op;
        while ((op = peer.ReadFrame(&payload)) == 10 && payload != "ping") {
        }
        CHECK(op == 10 && payload == "ping");
        CHECK(peer.Write(Peer::MakeFrame(1, "a") + Peer::MakeFrame(1, "") + Peer::MakeFrame(1, "b")));
        peer.WaitEnd();
    }});
    std::string error, got;
    const std::unique_ptr<WebSocket> socket = WebSocket::Create(sOptions);
    CHECK(socket->Connect(server.GetUrl(), &error));
    CHECK(socket->Receive(&got) && got == "right behind");
    CHECK(socket->Receive(&got) && got == MakeText(200));
    CHECK(socket->Receive(&got) && got == "one two three");
    CHECK(socket->Receive(&got) && got == "a");
    CHECK(socket->Receive(&got) && got.empty());
    CHECK(socket->Receive(&got) && got == "b");
    socket->Interrupt();
}

/** Every way for a connection to end: no text that isn't whole comes out, and nobody waits. */
void TestCut() {
    const std::vector<Server::Script> ends = {
        [](Peer&) {},                                                                       // at once
        [](Peer& peer) { peer.Write(Peer::MakeFrame(1, MakeText(1000)).substr(0, 500)); },  // in a frame
        [](Peer& peer) { peer.Write(Peer::MakeFrame(1, "half", false)); },                  // between two frames
        [](Peer& peer) {
            peer.Write(std::string("\x81\x7F\x7F\xFF\xFF\xFF\xFF\xFF\xFF\xFF", 10));
        },  // a size beyond reason
        [](Peer& peer) {
            peer.Write(Peer::MakeFrame(8, "\x03\xE8"));  // the server's goodbye
            Sleep(100);
        },
    };
    for (const Server::Script& end : ends) {
        Server server({[&](Peer& peer) {
            CHECK(peer.Accept());
            CHECK(peer.SendText("last"));
            end(peer);
        }});
        std::string error, got;
        const std::unique_ptr<WebSocket> socket = WebSocket::Create(sOptions);
        CHECK(socket->Connect(server.GetUrl(), &error));
        CHECK(socket->Receive(&got) && got == "last");
        CHECK(!socket->Receive(&got));
        CHECK(!socket->Receive(&got));
    }
}

/** Another thread ends a Receive in a quiet room. */
void TestInterrupt() {
    Server server({[](Peer& peer) {
        CHECK(peer.Accept());
        peer.WaitEnd();
    }});
    std::string error;
    const std::unique_ptr<WebSocket> socket = WebSocket::Create(sOptions);
    CHECK(socket->Connect(server.GetUrl(), &error));
    std::atomic<bool> isDone{false};
    std::thread reader([&] {
        std::string got;
        CHECK(!socket->Receive(&got));
        isDone = true;
    });
    Sleep(200);
    CHECK(!isDone);
    socket->Interrupt();
    reader.join();
    CHECK(!socket->Send("too late"));
}

void TestRefused() {
    std::string error;
    {
        Server server({[](Peer& peer) {
            peer.ReadRequest();
            peer.Write("HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n\r\n");
            Sleep(100);
        }});
        CHECK(!WebSocket::Create(sOptions)->Connect(server.GetUrl(), &error));
        CHECK(error.find("404") != std::string::npos && error.find("not a WebSocket") != std::string::npos);
    }
    {
        Server server({[](Peer& peer) { peer.ReadRequest(); }});  // cut without an answer
        CHECK(!WebSocket::Create(sOptions)->Connect(server.GetUrl(), &error));
    }
    CHECK(!WebSocket::Create(sOptions)->Connect("ws://" + FindClosedAddress(), &error) && !error.empty());
    for (const char* url : {"", "http://127.0.0.1", "ws://", "ws://:80", "ws://127.0.0.1:", "ws://127.0.0.1:x",
                            "ws://127.0.0.1:0", "ws://127.0.0.1:65536", "ws://127.0.0.1:99999999999999999999",
                            "ws://[::1", "ws://[::1]x", "ws://127.0.0.1/a b", "ws://127.0.0.1\r\nX: y"}) {
        error.clear();
        CHECK(!WebSocket::Create(sOptions)->Connect(url, &error) && !error.empty());
    }
    if (!WebSocket::IsSecureSupported(sOptions)) {
        CHECK(!WebSocket::Create(sOptions)->Connect("wss://127.0.0.1", &error) &&
              error == "wss:// isn't supported here");
    }
}

}  // namespace

int main() {
    CHECK(pcc::StartSockets());
    CHECK(HashKey("dGhlIHNhbXBsZSBub25jZQ==258EAFA5-E914-47DA-95CA-C5AB0DC85B11") == "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=");
    for (const bool isOwn : {true, false}) {
        sOptions.isOwn = isOwn;
        TestTalk();
        TestPieces();
        TestCut();
        TestInterrupt();
        TestRefused();
    }
    return Finish();
}
