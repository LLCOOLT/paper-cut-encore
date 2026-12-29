#pragma once
// What the relay offers outside of rooms: the list of open rooms, paper notes, echoes and the weekend goal. Each request
// runs on a thread of its own; the answer comes in update(), on the game's thread.

#include <functional>
#include <string>
#include <vector>

namespace pce {
namespace online {

struct Answer {
    int status = 0;  // of a post; a get that went well has 200. 0: no answer
    std::string text;
    std::string error;
    bool isGood() const { return status == 200; }
    std::vector<std::string> getLines() const;
};

class Services {
public:
    typedef std::function<void(const Answer&)> Done;

    /** `relay` is "https://host", or "http://127.0.0.1:port" for a relay on this computer. */
    static void Get(const std::string& relay, const std::string& path, Done done);
    static void Post(const std::string& relay, const std::string& path, const std::string& body, Done done);
    /** Hands out the answers that came in. Once a frame. */
    static void Update();
};

/** "wss://host" as the address for requests. */
std::string GetServiceAddress(const std::string& relay);
/** The parts of a line between blanks. */
std::vector<std::string> SplitWords(const std::string& line);

}  // namespace online
}  // namespace pce
