#include "pcc/http.h"

#include "check.h"
#include "server.h"

using namespace pcc;

namespace {

std::string ToText(const std::vector<uint8_t>& bytes) { return std::string(bytes.begin(), bytes.end()); }

void TestAddresses() {
    CHECK(http::IsUrl("https://example.invalid/a?b=c&d=%20"));
    CHECK(http::IsUrl("https://example.invalid"));
    for (const char* url : {"", "https://", "https:///a", "http://example.invalid/", "ftp://example.invalid/",
                            "https://example.invalid/a b", "https://example.invalid/'", "https://example.invalid/\"",
                            "https://example.invalid/`", "https://example.invalid/\\", "https://example.invalid/<",
                            "https://example.invalid/\n", "https://example.invalid/\xC3\xA9"}) {
        CHECK(!http::IsUrl(url));
    }
    CHECK(!http::IsUrl("https://example.invalid/" + std::string(2048, 'a')));

    const std::string base = "http://127.0.0.1:8000";
    CHECK(http::IsUrl(base + "/a", base));
    CHECK(!http::IsUrl("http://127.0.0.1:9000/a", base));
    CHECK(http::IsUrl(base, base) && http::IsUrl(base + "/a", base + "/"));
    CHECK(!http::IsUrl(base + "@example.invalid/a", base));  // (a user's name, before another computer's)
    CHECK(!http::IsUrl(base + "1/a", base));
    CHECK(!http::IsUrl("http://127.0.0.1:1@example.invalid/a", "http://127.0.0.1:1@example.invalid"));
    CHECK(!http::IsUrl("http://example.invalid/a", "http://example.invalid"));  // never another computer
    std::string error;
    std::vector<uint8_t> out;
    CHECK(!http::Fetch("http://127.0.0.1:1/", &out, 10, http::Options(), &error) && error == "not an https:// address");
    http::Options options;
    options.accept = "text/plain'; echo '";
    CHECK(!http::Fetch("https://example.invalid/", &out, 10, options, &error) && error == "a header that can't be sent");
}

/** The system's own client, over plain HTTP to this computer. */
void TestSystem(Server* server) {
    http::Options options;
    options.agent = "TestGame/1.0";
    options.accept = "application/json";
    options.localBase = server->GetBase();
    const std::string base = server->GetBase();
    std::vector<uint8_t> out;
    std::string error, big;
    for (int i = 0; i < 300000; i++) {
        big += char(i * 7 + i / 256);
    }
    server->Set("/small?x=1", "hello");
    server->Set("/big", big);
    server->Set("/empty", "");

    CHECK(http::Fetch(base + "/small?x=1", &out, 5, options, &error) && ToText(out) == "hello");
    const std::string request = server->GetRequests().back();
    CHECK(request.compare(0, 15, "GET /small?x=1 ") == 0);
    CHECK(request.find("User-Agent: TestGame/1.0\r\n") != std::string::npos);
    CHECK(request.find("Accept: application/json\r\n") != std::string::npos);
    CHECK(http::Fetch(base + "/empty", &out, 5, options, &error) && out.empty());

    http::Progress progress;
    std::string got;
    const http::Sink sink = [&got](const uint8_t* data, size_t size) {
        got.append(reinterpret_cast<const char*>(data), size);
        return true;
    };
    CHECK(http::Get(base + "/big", sink, big.size(), options, &progress, &error) && got == big);
    CHECK(progress.done == big.size() && progress.total == big.size());

    CHECK(!http::Fetch(base + "/small?x=1", &out, 4, options, &error) && error == "larger than expected");
    CHECK(!http::Fetch(base + "/none", &out, 99, options, &error) && error.find("the server answered") == 0);
    const http::Sink full = [](const uint8_t*, size_t) { return false; };
    CHECK(!http::Get(base + "/big", full, big.size(), options, nullptr, &error) &&
          error == "can't be written to the disk (is it full?)");

    // stopped from another thread, in a body that never ends
    Answer endless;
    endless.body = big;
    endless.isEndless = true;
    server->Set("/endless", endless);
    http::Progress stopped;
    std::thread stopper([&stopped] {
        while (stopped.done == 0) {
            std::this_thread::yield();
        }
        stopped.cancel = true;
    });
    const http::Sink ignore = [](const uint8_t*, size_t) { return true; };
    CHECK(!http::Get(base + "/endless", ignore, UINT64_MAX, options, &stopped, &error) && error == "cancelled");
    stopper.join();

    // a body cut short is an error
    Answer cut;
    cut.body = big;
    cut.sent = 1000;
    server->Set("/cut", cut);
    CHECK(!http::Fetch(base + "/cut", &out, big.size(), options, &error) && !error.empty());
}

void TestPost(Server* server) {
    http::Options options;
    options.localBase = server->GetBase();
    std::vector<uint8_t> out;
    std::string error, body = "a\nb\r\nc";
    body += '\0';
    body += "'d\xFF";
    int status = -1;
    server->Set("/ok", "thanks\n");
    Answer refused;
    refused.status = 409;
    refused.body = "taken";
    server->Set("/refused", refused);

    CHECK(http::Post(server->GetBase() + "/ok", body, "text/plain", &out, 100, options, &status, &error));
    CHECK(status == 200 && ToText(out) == "thanks\n");
    const std::string request = server->GetRequests().back();
    CHECK(request.compare(0, 9, "POST /ok ") == 0 && request.find("Content-Type: text/plain\r\n") != std::string::npos);
    CHECK(request.substr(request.find("\r\n\r\n") + 4) == body);

    // any status is an answer
    CHECK(http::Post(server->GetBase() + "/refused", "", "", &out, 100, options, &status, &error));
    CHECK(status == 409 && ToText(out) == "taken");
    CHECK(!http::Post(server->GetBase() + "/ok", body, "text/plain", &out, 3, options, &status, &error) &&
          error == "larger than expected");
    CHECK(!http::Post("http://example.invalid/", body, "text/plain", &out, 3, options, &status, &error) && status == 0);
}

void TestNoServer() {
    int port = 0;
    CloseSocket(Listen(0, true, &port));
    http::Options options;
    options.localBase = "http://127.0.0.1:" + std::to_string(port);
    std::vector<uint8_t> out;
    std::string error;
    int status = 0;
    CHECK(!http::Fetch(options.localBase + "/", &out, 10, options, &error) && !error.empty());
    CHECK(!http::Post(options.localBase + "/", "x", "text/plain", &out, 10, options, &status, &error) && status == 0);
}

/** A client of the game's own. */
bool MadeUpTransport(const http::Request& request, http::Receiver* receiver, std::string* error) {
    if (request.url == "https://example.invalid/fails") {
        return false;
    }
    if (request.isLocal || request.agent != "game") {
        *error = "not as asked";
        return false;
    }
    const std::string answer = request.body != nullptr ? "got " + *request.body : "made up";
    receiver->SetStatus(request.body != nullptr ? 201 : 200);
    receiver->SetTotal(answer.size());
    return receiver->Take(reinterpret_cast<const uint8_t*>(answer.data()), answer.size());
}

void TestTransport() {
    http::Options options;
    options.agent = "game";
    std::vector<uint8_t> out;
    std::string error;
    int status = 0;
    http::SetTransport(MadeUpTransport);
    CHECK(http::Fetch("https://example.invalid/a", &out, 10, options, &error) && ToText(out) == "made up");
    CHECK(!http::Fetch("https://example.invalid/a", &out, 3, options, &error) && error == "larger than expected");
    CHECK(!http::Fetch("https://example.invalid/fails", &out, 3, options, &error) && error == "no answer");
    CHECK(http::Post("https://example.invalid/a", "it", "", &out, 10, options, &status, &error));
    CHECK(status == 201 && ToText(out) == "got it");
    http::SetTransport(nullptr);
}

}  // namespace

int main() {
    Server server;
    TestAddresses();
    TestSystem(&server);
    TestPost(&server);
    TestNoServer();
    TestTransport();
    return Finish();
}
