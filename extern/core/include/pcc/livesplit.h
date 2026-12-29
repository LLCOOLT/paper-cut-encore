#pragma once
// Shared non-blocking LiveSplit Server TCP client (127.0.0.1:port).
// Engine-neutral: uses pcc::Socket and never blocks the game thread.

#include <stdint.h>

#include <string>

namespace pcc {
namespace livesplit {

enum Event {
    EVENT_START,
    EVENT_SPLIT,
    EVENT_RESET,
};

enum State {
    STATE_OFF,
    STATE_NO_NETWORK,
    STATE_CONNECTING,
    STATE_CONNECTED,
    STATE_NOT_FOUND,
    STATE_CLOSED,
};

class Client {
public:
    Client() = default;
    ~Client();

    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;

    void SetPort(int port);
    int GetPort() const { return m_Port; }

    void SetEnabled(bool enabled);
    bool IsEnabled() const { return m_Enabled; }

    void SetLoadRemoval(bool removeLoads);

    void Reconnect();
    void SendEvent(Event event, double gameTimeSeconds);
    void Update(bool isRunning, bool isLoading, double gameTimeSeconds);

    State GetState() const { return m_State; }

private:
    void Drop(State state);
    void Connect();
    void CheckConnect();
    void Exchange();
    void Queue(const std::string& command);
    void Sync(double gameTimeSeconds);

    intptr_t m_Socket = -1;
    int m_Port = 16834;
    bool m_Enabled = false;
    bool m_RemoveLoads = false;
    bool m_IsConnected = false;
    bool m_WasLoading = false;
    State m_State = STATE_OFF;
    int64_t m_NextTryMs = 0;
    int64_t m_LastSyncMs = 0;
    std::string m_Queue;
};

}  // namespace livesplit
}  // namespace pcc
