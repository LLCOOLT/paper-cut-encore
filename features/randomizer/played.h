#pragma once
// The seeds the player's files were played with, newest first, in randomizer_played.txt.

#include <string>
#include <vector>

namespace pce {
namespace randomizer {

struct Played {
    std::string day;   // it was first played, YYYY-MM-DD
    std::string link;  // of its seed
    int found = 0, places = 0;
    int stars = 0;  // Crystal Stars
    int minutes = 0;
    bool isFinished = false;
};
std::vector<Played> ReadPlayed();

}  // namespace randomizer
}  // namespace pce
