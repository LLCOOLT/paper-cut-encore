#include "pcc/lan_http.h"

#include "check.h"
#include "server.h"

using namespace pcc;

namespace {

const char* const AGENT = "TestGame/1.0";

std::string ToText(const std::vector<uint8_t>& bytes) { return std::string(bytes.begin(), bytes.end()); }

void TestAddresses() {
    std::string host, path;
    int port = 0;
    CHECK(lan::SplitUrl("http://127.0.0.1:8000/a/b?c", &host, &port, &path));
    CHECK(host == "127.0.0.1" && port == 8000 && path == "/a/b?c");
    CHECK(lan::SplitUrl("http://device", &host, &port, &path) && host == "device" && port == 80 && path == "/");
    for (const char* url : {"", "http://", "http://:80/", "https://device/", "http://device:/", "http://device:0/",
                            "http://device:65536/", "http://device:123456/", "http://device:8x/", "http://device/a b",
                            "http://device/'"}) {
        CHECK(!lan::SplitUrl(url, &host, &port, &path));
    }
    CHECK(lan::IsThisComputer("http://localhost:1/x") && lan::IsThisComputer("http://127.0.0.1/"));
    CHECK(!lan::IsThisComputer("http://127.0.0.1.example.invalid/") && !lan::IsThisComputer("https://127.0.0.1/"));
}

void TestGet(Server* server) {
    const std::string base = server->GetBase(), big(300000, 'b');
    std::vector<uint8_t> out;
    std::string error, got;
    server->Set("/a", "hello");
    server->Set("/big", big);
    server->Set("/empty", "");
    CHECK(lan::Fetch(base + "/a", &out, 5, AGENT, &error) && ToText(out) == "hello");
    const std::string request = server->GetRequests().back();
    CHECK(request.compare(0, 17, "GET /a HTTP/1.0\r\n") == 0);
    CHECK(request.find("User-Agent: TestGame/1.0\r\n") != std::string::npos);
    CHECK(lan::Fetch(base + "/empty", &out, 5, AGENT, &error) && out.empty());

    http::Progress progress;
    const http::Sink sink = [&got](const uint8_t* data, size_t size) {
        got.append(reinterpret_cast<const char*>(data), size);
        return true;
    };
    CHECK(lan::Get(base + "/big", sink, big.size(), AGENT, &progress, &error) && got == big);
    CHECK(progress.done == big.size() && progress.total == big.size());

    Answer answer;  // no length: the end of the connection is the end of the body
    answer.body = "until the end";
    answer.hasLength = false;
    server->Set("/nolength", answer);
    CHECK(lan::Fetch(base + "/nolength", &out, 100, AGENT, &error) && ToText(out) == "until the end");
}

void TestErrors(Server* server) {
    const std::string base = server->GetBase();
    std::vector<uint8_t> out;
    std::string error;
    Answer answer;
    answer.body = "a body that breaks off";
    answer.sent = 6;
    server->Set("/cut", answer);
    CHECK(!lan::Fetch(base + "/cut", &out, 100, AGENT, &error) && error == "the transfer broke off");
    CHECK(!lan::Fetch(base + "/none", &out, 100, AGENT, &error) && error.find("no such address") != std::string::npos);
    answer = Answer();
    answer.status = 500;
    server->Set("/wrong", answer);
    CHECK(!lan::Fetch(base + "/wrong", &out, 100, AGENT, &error) && error == "the other device answered 500");
    answer = Answer();
    answer.raw = "hello, I am no web server\r\n\r\n";
    server->Set("/other", answer);
    CHECK(!lan::Fetch(base + "/other", &out, 100, AGENT, &error) && error == "not an HTTP answer");
    answer.raw = std::string(20000, 'x');
    server->Set("/other", answer);
    CHECK(!lan::Fetch(base + "/other", &out, 100, AGENT, &error) && error == "not an HTTP answer");
    answer.raw = "HTTP/1.0 200";
    server->Set("/other", answer);
    CHECK(!lan::Fetch(base + "/other", &out, 100, AGENT, &error) && error == "no answer");
    CHECK(!lan::Fetch(base + "/a", &out, 4, AGENT, &error) && error == "larger than expected");
    CHECK(!lan::Fetch("https://127.0.0.1/", &out, 4, AGENT, &error) && error == "not an http:// address");

    http::Progress progress;
    progress.cancel = true;
    const http::Sink ignore = [](const uint8_t*, size_t) { return true; };
    CHECK(!lan::Get(base + "/a", ignore, 100, AGENT, &progress, &error) && error == "cancelled");

    int port = 0;
    CloseSocket(Listen(0, true, &port));
    CHECK(!lan::Fetch("http://127.0.0.1:" + std::to_string(port), &out, 4, AGENT, &error) &&
          error.find("can't connect to 127.0.0.1:") == 0);
}

void TestRandom() {
    uint8_t a[32] = {}, b[32] = {};
    CHECK(lan::GetRandomBytes(a, sizeof(a)) && lan::GetRandomBytes(b, sizeof(b)));
    CHECK(ToText({a, a + 32}) != ToText({b, b + 32}));
}

}  // namespace

int main() {
    Server server;
    TestAddresses();
    TestGet(&server);
    TestErrors(&server);
    TestRandom();
    return Finish();
}
