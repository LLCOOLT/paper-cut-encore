#pragma once
// Saves from one device to another on the same network, without a cable or an account. The sending device is a web
// server for a few minutes, at an address that can't be guessed:
//   http://HOST:PORT/TOKEN      a page with the files as links, for any browser
//   .../TOKEN/list              a line "SIZE NAME" for each file
//   .../TOKEN/f/NAME            a file
//   .../TOKEN/d/NAME            its other version, if it has one
//   .../TOKEN/NAME              an extra, which /list doesn't name: a receiver that doesn't know it never asks
// The game shows the address, as text or a QR code. What arrives goes through Store::Replace.

#include <stdint.h>

#include <atomic>
#include <memory>
#include <string>
#include <vector>

namespace pcc {
namespace saves {

struct Shared {
    std::string name;   // letters, digits, '.', '_' and '-', at most 64; not beginning with a dot
    std::string label;  // beside the name on the page
    std::vector<uint8_t> bytes;
    std::string otherLabel;  // the same for another version of the file (one for another program, say)
    std::vector<uint8_t> other;
};

enum SendState {
    SEND_IDLE,
    SEND_RUNNING,
    SEND_DONE,       // every file was taken
    SEND_STOPPED,    // by Stop
    SEND_TIMED_OUT,  // nobody took them all in time
};

/** Sends once: until every file was taken, the time is over or Stop. */
class Sender {
public:
    struct Options {
        std::vector<Shared> files;
        std::vector<Shared> extras;  // (name and bytes) not needed for "done": a receiver takes them first
        std::string host;            // this device's address, as the other device reaches it
        bool isLocal = false;        // for this computer alone
        int seconds = 5 * 60;
        std::string title;  // the page's heading, and what stands above and below its links
        std::string intro;
        std::string note;
    };

    Sender();
    ~Sender();  // stops

    bool Start(Options options, std::string* error);
    /** Returns once the server is gone: within a moment, or seconds when it is stuck sending on a dead network. */
    void Stop();
    SendState GetState() const;
    std::string GetUrl() const;
    int GetSecondsLeft() const;

private:
    struct Job;
    std::unique_ptr<Job> job_;
};

struct Received {
    std::string name;
    std::vector<uint8_t> bytes;
};

struct ReceiveOptions {
    uint64_t maxFileBytes = 1 << 20;
    int maxFiles = 64;
    std::vector<std::string> extras;          // the ones to ask for
    const std::atomic<bool>* stop = nullptr;  // set by another thread: give up
};

/** Fetches what the device at `address` (as the player typed or pasted it) sends. It can take a while: call it on a
 *  thread. An extra that didn't come is left out of `extras`; a file that didn't is an error, and none are given. */
bool Receive(const std::string& address, const ReceiveOptions& options, std::vector<Received>* files,
             std::vector<Received>* extras, std::string* error);

}  // namespace saves
}  // namespace pcc
