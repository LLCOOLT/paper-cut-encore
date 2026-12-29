#include "pcc/obs_overlay.h"

#include <stdio.h>
#include <string.h>

#include <atomic>
#include <mutex>
#include <thread>

#include "pcc/log.h"
#include "pcc/socket.h"

namespace pcc {
namespace obs {
namespace {

constexpr size_t STATE_SIZE = 0x20000;
constexpr int REQUEST_SIZE = 8192;
constexpr int WAIT_MS = 100;

std::mutex s_StateMutex;
char s_State[STATE_SIZE] = "{}";
char s_Answer[STATE_SIZE] = "{}";

std::thread s_Thread;
std::atomic<bool> s_IsStopping{false};
std::atomic<bool> s_IsRunning{false};

void Respond(Socket client, const char* status, const char* type, const char* start, const char* body) {
    char head[256];
    const size_t startLen = strlen(start);
    const size_t bodyLen = strlen(body);
    snprintf(head, sizeof(head),
             "HTTP/1.0 %s\r\nContent-Type: %s; charset=utf-8\r\nContent-Length: %u\r\nCache-Control: no-store\r\n"
             "Connection: close\r\n\r\n",
             status, type, static_cast<unsigned>(startLen + bodyLen));
    if (SendAll(client, head, strlen(head)) && (startLen == 0 || SendAll(client, start, startLen))) {
        if (bodyLen > 0) {
            SendAll(client, body, bodyLen);
        }
    }
}

bool IsForThisComputer(const char* request) {
    const char* host = strstr(request, "\r\nHost:");
    if (host == nullptr) {
        return false;
    }
    host += strlen("\r\nHost:");
    host += strspn(host, " ");
    for (const char* name : {"127.0.0.1", "localhost", "[::1]"}) {
        const size_t length = strlen(name);
        if (strncmp(host, name, length) == 0 && (host[length] == ':' || host[length] == '\r')) {
            return true;
        }
    }
    return false;
}

void Serve(Socket client, bool forNetwork) {
    char request[REQUEST_SIZE + 1];
    int size = 0;
    do {
        const int read = Receive(client, request + size, size_t(REQUEST_SIZE - size));
        if (read <= 0) {
            return;
        }
        size += read;
        request[size] = '\0';
    } while (strstr(request, "\r\n\r\n") == nullptr && size < REQUEST_SIZE);
    if (strncmp(request, "GET ", 4) != 0) {
        Respond(client, "404 Not Found", "text/plain", "", "");
        return;
    }
    if (!forNetwork && !IsForThisComputer(request)) {
        Respond(client, "403 Forbidden", "text/plain", "", "");
        return;
    }
    char* path = request + 4;
    path[strcspn(path, " ?\r\n")] = '\0';
    if (strcmp(path, "/state.json") == 0) {
        {
            std::lock_guard<std::mutex> lock(s_StateMutex);
            strcpy(s_Answer, s_State);
        }
        Respond(client, "200 OK", "application/json", "", s_Answer);
        return;
    }
    if (strcmp(path, "/") == 0 || strcmp(path, "/index.html") == 0) {
        Respond(client, "200 OK", "text/html", "", GetPageHtml());
        return;
    }
    for (const char* part : {"input", "timer", "splits", "run"}) {
        if (path[0] == '/' && strcmp(path + 1, part) == 0) {
            char start[64];
            snprintf(start, sizeof(start), "<script>window.PANELS=\"%s\"</script>", part);
            Respond(client, "200 OK", "text/html", start, GetPageHtml());
            return;
        }
    }
    Respond(client, "404 Not Found", "text/plain", "", "");
}

void Run(Socket listener, bool forNetwork) {
    while (!s_IsStopping.load()) {
        if (!WaitReadable(listener, WAIT_MS)) {
            continue;
        }
        const Socket client = Accept(listener);
        if (client == NO_SOCKET) {
            continue;
        }
        SetTimeLimits(client, 1000, 1000);
        Serve(client, forNetwork);
        EndSending(client);
        CloseSocket(client);
    }
    CloseSocket(listener);
}

struct Ender {
    ~Ender() { Stop(); }
} s_Ender;

}  // namespace

void Stop() {
    if (s_Thread.joinable()) {
        s_IsStopping = true;
        s_Thread.join();
        s_IsStopping = false;
        s_IsRunning = false;
        Log("[overlay] stopped");
    }
}

bool Start(int port, bool forNetwork) {
    Stop();
    if (!StartSockets()) {
        return false;
    }
    const Socket listener = Listen(port, !forNetwork);
    if (listener == NO_SOCKET) {
        Log("[overlay] port %d can't be used", port);
        return false;
    }
    s_IsRunning = true;
    s_Thread = std::thread(Run, listener, forNetwork);
    Log("[overlay] at http://127.0.0.1:%d/%s", port, forNetwork ? " and for the network" : "");
    return true;
}

bool IsRunning() { return s_IsRunning.load(); }

void SetState(const char* json) {
    if (json == nullptr) {
        return;
    }
    const size_t len = strlen(json);
    if (len >= sizeof(s_State)) {
        return;
    }
    std::lock_guard<std::mutex> lock(s_StateMutex);
    memcpy(s_State, json, len + 1);
}

std::string GetLocalUrl(int port) { return "http://127.0.0.1:" + std::to_string(port) + "/"; }

std::string GetNetworkUrl(int port) {
    const std::string addr = GetOwnAddress();
    return addr.empty() ? std::string() : "http://" + addr + ":" + std::to_string(port) + "/";
}

}  // namespace obs
}  // namespace pcc
