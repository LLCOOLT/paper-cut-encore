#pragma once
// Shared WebSocket client for multiplayer relay rooms (binary + text messages).
// Non-blocking on the game thread: background threads handle connect/receive/send.
// System headers (WinHTTP on Windows, etc.) stay inside src/online/system.cpp.

#include <stdint.h>

#include <memory>
#include <string>
#include <vector>

namespace pcc {
namespace online {

using Bytes = std::vector<uint8_t>;

class RelaySocket {
public:
    enum State { STATE_IDLE, STATE_OPENING, STATE_OPEN, STATE_CLOSED };
    struct Message {
        bool isText = false;
        std::string text;
        Bytes bytes;
    };

    RelaySocket();
    ~RelaySocket();

    void open(const std::string& url);
    State getState() const;
    std::string getError() const;
    std::string getRefusal() const;
    int getCloseCode() const;

    void send(const Bytes& bytes);
    void sendText(const std::string& text);
    size_t getBacklog() const;
    bool take(Message* message);

    void close(bool isLeaving);

    struct Link;

private:
    std::shared_ptr<Link> m_Link;
};

/** Whether this platform has a relay WebSocket implementation. */
bool HasRelaySocket();

}  // namespace online
}  // namespace pcc
