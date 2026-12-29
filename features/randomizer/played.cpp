// Watches the open file: notes how far its seed has come, and says what a find is worth.
#include "played.h"

#include <stdlib.h>
#include <time.h>

#include <algorithm>

#include "encore/features.h"
#include "find_notice.h"
#include "framework/mode.h"
#include "nn/os/os_Tick.h"
#include "places.h"
#include "pouch/gsw_event.h"
#include "pouch/pouch.h"
#include "seed.h"
#include "tool_kit/tools.h"

namespace pce {
namespace randomizer {
namespace {

const char FILE_NAME[] = "randomizer_played.txt";
const size_t MOST = 60;
const int CHECK_FRAMES = 15;
const int NOTE_CHECKS = 60 * 30 / CHECK_FRAMES;  // once a minute

std::string GetToday() {
    const time_t now = time(nullptr);
    char day[16] = "";
    if (const tm* local = localtime(&now)) {
        strftime(day, sizeof(day), "%Y-%m-%d", local);
    }
    return day;
}

void WritePlayed(const std::vector<Played>& seeds) {
    std::vector<std::string> lines;
    for (const Played& seed : seeds) {
        std::string line = seed.day;
        for (const std::string& part : {seed.link, std::to_string(seed.found), std::to_string(seed.places), std::to_string(seed.stars),
                                        std::to_string(seed.minutes), std::string(seed.isFinished ? "1" : "0")}) {
            line += "\t" + part;
        }
        lines.push_back(line);
    }
    tools::WriteLines(FILE_NAME, lines);
}

void Note(const Game& game, int found) {
    const pouch::PouchData& pouch = *pouch::g_PouchData;
    std::vector<Played> seeds = ReadPlayed();
    Played now;
    now.day = GetToday();
    now.link = WriteLink(game.options);
    const auto old = std::find_if(seeds.begin(), seeds.end(), [&now](const Played& seed) { return seed.link == now.link; });
    if (old != seeds.end()) {
        now = *old;
        seeds.erase(old);
    }
    now.found = found;
    now.places = game.result.shuffled;
    now.stars = __builtin_popcount(pouch.starStones & 0xfe);
    now.minutes = static_cast<int>(nn::os::ConvertToTimeSpan(nn::os::Tick{pouch.playTime}).m_NanoSeconds / 60000000000);
    const pouch::GswEvent event;
    now.isFinished |= event.CompareNo("STG8_END") >= 0;
    seeds.insert(seeds.begin(), now);
    seeds.resize(std::min(seeds.size(), MOST));
    WritePlayed(seeds);
}

std::vector<bool> s_Found;  // the places found by the last look
std::string s_Link;         // of the seed they belong to
int s_Frames = 0;
int s_Checks = 0;

/** Looks at the flags twice a second. What was found before the file was opened is no news. */
void Update() {
    if (++s_Frames < CHECK_FRAMES) {
        return;
    }
    s_Frames = 0;
    const Game* game = features::IsModeOn() ? nullptr : GetGame();
    if (game == nullptr || game->isFromServer) {
        s_Link.clear();
        return;
    }
    const size_t count = game->result.items.size();
    std::vector<bool> found(count);
    int total = 0;
    for (size_t i = 0; i < count; i++) {
        found[i] = game->result.isShuffled[i] && IsFound(i);
        total += found[i];
    }
    const std::string link = WriteLink(game->options);
    // A lost battle can lead back to a point where less was found.
    const bool isNews = s_Link == link && s_Found.size() == count;
    for (size_t i = 0; isNews && i < count; i++) {
        if (found[i] && !s_Found[i] && pce_GetOption("randomizer.importance") != 0) {
            const std::string& item = game->result.items[i];
            ShowFind(GetImportance(item), GetItemName(item));
        }
    }
    if (!isNews || found != s_Found || ++s_Checks >= NOTE_CHECKS) {
        s_Checks = 0;
        Note(*game, total);
    }
    s_Link = link;
    s_Found = found;
}
tools::Task s_Task(Update);

}  // namespace

std::vector<Played> ReadPlayed() {
    std::vector<std::string> lines;
    std::vector<Played> seeds;
    tools::ReadLines(FILE_NAME, &lines);
    for (const std::string& line : lines) {
        const std::vector<std::string> parts = tools::Split(line, '\t');
        if (parts.size() >= 7) {
            Played seed;
            seed.day = parts[0];
            seed.link = parts[1];
            seed.found = atoi(parts[2].c_str());
            seed.places = atoi(parts[3].c_str());
            seed.stars = atoi(parts[4].c_str());
            seed.minutes = atoi(parts[5].c_str());
            seed.isFinished = parts[6] == "1";
            seeds.push_back(seed);
        }
    }
    return seeds;
}

}  // namespace randomizer
}  // namespace pce
