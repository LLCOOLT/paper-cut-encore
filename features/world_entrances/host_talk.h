#pragma once
// What a person who offers Paper Cut's modes says and asks, for those on the maps for it (world_entrances.cpp) and for the town's own
// people (features/town_offers): the modes, the question that a mode asks before it begins, and "Hide...".
#include <functional>
#include <string>
#include <vector>

namespace pce {
namespace host_talk {

struct Pick {
    std::string id;                    // Paper Cut's mode (portModeAt), or one of our own: "progress", "remixed_rush"
    const char* says = nullptr;        // a sentence for the host's speech while it is offered; English
    const char* since = nullptr;       // from this event of the story on
};

/** The picks that are on now, by their switches and the story. */
std::vector<Pick> GetOn(const Pick* picks, size_t count);

/**
 * Opens the talk in a balloon over the character `speaker`. `line` gets the picks that are on and gives the speech in English. `host`: a
 * short name for the switches' record of who hid a mode.
 */
void Open(const std::string& speaker, const char* host, std::vector<Pick> picks, std::function<const char*(const std::vector<Pick>& picks)> line);

/** Mario is inside a house that opened as he walked in: no mode can begin there, he would come back to closed walls. */
bool IsIndoors();

}  // namespace host_talk
}  // namespace pce
