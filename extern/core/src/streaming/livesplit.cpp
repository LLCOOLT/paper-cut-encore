#include "pcc/livesplit.h"

#include <math.h>
#include <stdio.h>

#include <chrono>

#include "pcc/log.h"
#include "pcc/socket.h"

namespace pcc {
namespace livesplit {
namespace {

constexpr int64_t RETRY_MS = 3000;
constexpr int64_t SYNC_MS = 1000;
constexpr size_t QUEUE_MAX = 1024;

int64_t NowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

}  // namespace

Client::~Client() { Drop(STATE_OFF); }

void Client::SetPort(int port) {
    if (port > 0 && port <= 65535 && port != m_Port) {
        m_Port = port;
        m_NextTryMs = 0;
        if (m_Socket != NO_SOCKET) {
            Drop(STATE_CONNECTING);
        }
    }
}

void Client::SetEnabled(bool enabled) {
    m_Enabled = enabled;
    if (!enabled) {
        if (m_Socket != NO_SOCKET || m_State != STATE_OFF) {
            Drop(STATE_OFF);
        }
        m_Queue.clear();
        m_WasLoading = false;
        m_LastSyncMs = 0;
    }
}

void Client::SetLoadRemoval(bool removeLoads) { m_RemoveLoads = removeLoads; }

void Client::Reconnect() { m_NextTryMs = 0; }

void Client::Drop(State state) {
    if (m_Socket != NO_SOCKET) {
        CloseSocket(m_Socket);
        m_Socket = NO_SOCKET;
    }
    m_IsConnected = false;
    if (m_State != state) {
        m_State = state;
        Log("[livesplit] state %d, port %d", int(state), m_Port);
    }
}

void Client::Connect() {
    if (!StartSockets()) {
        Drop(STATE_NO_NETWORK);
        return;
    }
    const std::vector<Address> addrs = FindAddresses("127.0.0.1", m_Port);
    if (addrs.empty()) {
        Drop(STATE_NOT_FOUND);
        return;
    }
    m_Socket = BeginConnect(addrs[0]);
    if (m_Socket == NO_SOCKET) {
        Drop(STATE_NOT_FOUND);
        return;
    }
    SetNoDelay(m_Socket);
    if (m_State != STATE_NOT_FOUND) {
        m_State = STATE_CONNECTING;
    }
}

void Client::CheckConnect() {
    const int status = PollConnect(m_Socket, 0);
    if (status == 0) {
        return;
    }
    if (status < 0) {
        Drop(STATE_NOT_FOUND);
        return;
    }
    m_IsConnected = true;
    m_State = STATE_CONNECTED;
    Log("[livesplit] connected, port %d", m_Port);
}

void Client::Exchange() {
    char answer[256];
    const int got = Receive(m_Socket, answer, sizeof(answer));
    if (got == 0 || got == SOCKET_FAILED) {
        Drop(STATE_CLOSED);
        return;
    }
    while (!m_Queue.empty()) {
        const int sent = Send(m_Socket, m_Queue.data(), m_Queue.size());
        if (sent == SOCKET_WAIT) {
            return;
        }
        if (sent <= 0) {
            Drop(STATE_CLOSED);
            return;
        }
        m_Queue.erase(0, size_t(sent));
    }
}

void Client::Queue(const std::string& command) {
    if (m_Queue.size() + command.size() + 2 > QUEUE_MAX) {
        m_Queue.clear();
    }
    m_Queue += command + "\r\n";
}

void Client::Sync(double gameTimeSeconds) {
    const double clamped = isfinite(gameTimeSeconds) && gameTimeSeconds > 0.0 ? gameTimeSeconds : 0.0;
    const long long hundredths = static_cast<long long>(clamped * 100.0);
    char command[64];
    snprintf(command, sizeof(command), "setgametime %d:%02d:%02d.%02d", static_cast<int>(hundredths / 360000),
             static_cast<int>(hundredths / 6000 % 60), static_cast<int>(hundredths / 100 % 60), static_cast<int>(hundredths % 100));
    Queue(command);
    m_LastSyncMs = NowMs();
}

void Client::SendEvent(Event event, double gameTimeSeconds) {
    if (!m_Enabled) {
        return;
    }
    if (event == EVENT_RESET) {
        Queue("reset");
        return;
    }
    if (event == EVENT_START) {
        Queue("initgametime");
        Queue("starttimer");
        m_WasLoading = false;
    }
    if (m_RemoveLoads) {
        Sync(gameTimeSeconds);
    }
    if (event == EVENT_SPLIT) {
        Queue("split");
    }
}

void Client::Update(bool isRunning, bool isLoading, double gameTimeSeconds) {
    if (!m_Enabled) {
        return;
    }
    const int64_t now = NowMs();
    if (isRunning && m_RemoveLoads) {
        if (isLoading != m_WasLoading) {
            m_WasLoading = isLoading;
            Sync(gameTimeSeconds);
            Queue(m_WasLoading ? "pausegametime" : "unpausegametime");
        } else if (now - m_LastSyncMs >= SYNC_MS) {
            Sync(gameTimeSeconds);
        }
    }
    if (m_Socket == NO_SOCKET) {
        if (now >= m_NextTryMs) {
            m_NextTryMs = now + RETRY_MS;
            Connect();
        }
    } else if (!m_IsConnected) {
        CheckConnect();
    }
    if (m_IsConnected) {
        Exchange();
    }
}

}  // namespace livesplit
}  // namespace pcc
