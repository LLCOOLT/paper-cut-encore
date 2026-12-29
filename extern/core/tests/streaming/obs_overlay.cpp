#include "pcc/obs_overlay.h"

#include <string.h>

#include <string>

#include "check.h"
#include "pcc/log.h"
#include "pcc/socket.h"

using namespace pcc;

namespace {

int FindFreePort() {
    int port = 0;
    const Socket s = Listen(0, true, &port);
    if (s != NO_SOCKET) {
        CloseSocket(s);
    }
    return port;
}

std::string RawRequest(int port, const std::string& request) {
    std::string error;
    const Socket sock = Connect("127.0.0.1", port, ConnectLimits(), &error);
    if (sock == NO_SOCKET) {
        return "";
    }
    SetTimeLimits(sock, 2000, 2000);
    if (!SendAll(sock, request.data(), request.size())) {
        CloseSocket(sock);
        return "";
    }
    std::string out;
    char buf[4096];
    for (;;) {
        const int n = Receive(sock, buf, sizeof(buf));
        if (n <= 0) {
            break;
        }
        out.append(buf, size_t(n));
    }
    CloseSocket(sock);
    return out;
}

}  // namespace

int main() {
    SetLog([](const char*) {});
    CHECK(StartSockets());
    CHECK(!obs::IsRunning());
    CHECK(obs::GetLocalUrl(18934) == "http://127.0.0.1:18934/");
    CHECK(obs::GetPageHtml() != nullptr && strstr(obs::GetPageHtml(), "Paper Cut overlay") != nullptr);

    const int port = FindFreePort();
    CHECK(port > 0);
    CHECK(obs::Start(port, false));
    CHECK(obs::IsRunning());

    const std::string host = "127.0.0.1:" + std::to_string(port);

    // State update and null/oversize guards.
    obs::SetState("{\"ok\":true}");
    obs::SetState(nullptr);
    obs::SetState(std::string(0x20005, 'a').c_str());

    const std::string stateResp = RawRequest(port, "GET /state.json HTTP/1.0\r\nHost: " + host + "\r\n\r\n");
    CHECK(stateResp.find("HTTP/1.0 200 OK") == 0);
    CHECK(stateResp.find("application/json") != std::string::npos);
    CHECK(stateResp.find("\r\n\r\n{\"ok\":true}") != std::string::npos);

    // Main page, /index.html, and single-panel routes.
    const std::string rootResp = RawRequest(port, "GET / HTTP/1.0\r\nHost: localhost\r\n\r\n");
    CHECK(rootResp.find("HTTP/1.0 200 OK") == 0 && rootResp.find("Paper Cut overlay") != std::string::npos);

    const std::string indexResp = RawRequest(port, "GET /index.html HTTP/1.0\r\nHost: [::1]:" + std::to_string(port) + "\r\n\r\n");
    CHECK(indexResp.find("HTTP/1.0 200 OK") == 0 && indexResp.find("Paper Cut overlay") != std::string::npos);

    for (const char* panel : {"input", "timer", "splits", "run"}) {
        const std::string resp = RawRequest(port, std::string("GET /") + panel + "?scale=1.5 HTTP/1.0\r\nHost: " + host + "\r\n\r\n");
        CHECK(resp.find("HTTP/1.0 200 OK") == 0);
        CHECK(resp.find(std::string("window.PANELS=\"") + panel + "\"") != std::string::npos);
    }

    // Security & malformed request checks.
    const std::string forbidden = RawRequest(port, "GET /state.json HTTP/1.0\r\nHost: evil.example\r\n\r\n");
    CHECK(forbidden.find("HTTP/1.0 403 Forbidden") == 0);

    const std::string noHost = RawRequest(port, "GET /state.json HTTP/1.0\r\n\r\n");
    CHECK(noHost.find("HTTP/1.0 403 Forbidden") == 0);

    const std::string postResp = RawRequest(port, "POST /state.json HTTP/1.0\r\nHost: " + host + "\r\n\r\n");
    CHECK(postResp.find("HTTP/1.0 404 Not Found") == 0);

    const std::string missing = RawRequest(port, "GET /nope HTTP/1.0\r\nHost: " + host + "\r\n\r\n");
    CHECK(missing.find("HTTP/1.0 404 Not Found") == 0);

    // Regression: empty target and missing leading slash must return 404 cleanly.
    const std::string emptyTarget = RawRequest(port, "GET  HTTP/1.0\r\nHost: " + host + "\r\n\r\n");
    CHECK(emptyTarget.find("HTTP/1.0 404 Not Found") == 0);
    const std::string noSlash = RawRequest(port, "GET input HTTP/1.0\r\nHost: " + host + "\r\n\r\n");
    CHECK(noSlash.find("HTTP/1.0 404 Not Found") == 0);

    obs::Stop();
    CHECK(!obs::IsRunning());
    return Finish();
}
