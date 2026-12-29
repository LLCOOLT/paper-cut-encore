// Foes stay beaten: an enemy beaten in the field stays away for the next three visits to its room. The game brings it back
// as soon as Mario has left the area, or a part of it.
//
// Each of them is a word in the game's own list of story words, "PCE_BEATEN_ROOM_ENEMY", so it belongs to the file, is saved
// with it and is there again when the file is loaded. The words are gone once their enemy is back.

#include <string.h>

#include <mutex>
#include <string>

#include "encore/features.h"
#include "framework/mode.h"
#include "hud/hud.h"
#include "port/discover.h"
#include "port/explore_aids.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "scene/manager.h"

namespace {

const int VISITS = 3;
const int NEW = VISITS + 1;  // beaten in the visit that still goes on
const char WORD[] = "PCE_BEATEN_";

std::string s_Room;
// The enemies of a room may be set up while the main thread goes on.
std::mutex s_Mutex;

/** On the title, in the list of files, or after a Game Over. */
bool IsOutsideAdventure() {
    const scene::Manager* const manager = scene::g_Manager;
    if (manager == nullptr || manager->m_CurrentEntry == nullptr) {
        return true;
    }
    const char* const name = *reinterpret_cast<const char* const*>(manager->m_CurrentEntry);
    return strcmp(name, "B_Title") == 0 || strcmp(name, "C_Load") == 0 || strcmp(name, "F_GameOver") == 0;
}

/** Mario left `room`: one visit less for each enemy of it that is away. */
void EndVisit(const std::string& room) {
    const std::string start = WORD + room + "_";
    auto& words = pouch::g_Switch->m_Gsw;
    for (auto it = words.begin(); it != words.end();) {
        if (strncmp(it->first.c_str(), start.c_str(), start.size()) == 0 && --it->second <= 0) {
            it = words.erase(it);
        } else {
            ++it;
        }
    }
}

pce::hud::Updater s_Updater([] {
    if (pce::features::IsModeOn()) {
        return;  // what happens in a mode is not kept
    }
    if (IsOutsideAdventure()) {
        s_Room.clear();  // the next room is of a file that was loaded: nobody has walked there
        return;
    }
    if (!pce::hud::IsInGame()) {
        return;  // on the way from room to room
    }
    const std::string room = pouch::g_PouchData->mapName;
    if (room == s_Room) {
        return;
    }
    std::lock_guard<std::mutex> lock(s_Mutex);
    if (!s_Room.empty()) {
        EndVisit(s_Room);
    }
    s_Room = room;
});

}  // namespace

/** The flag `name` of a common enemy, one that comes back by itself, was set or taken back. */
void pce_SetFoeBeaten(const char* name, bool isBeaten) {
    if (pce::features::IsModeOn()) {
        return;
    }
    const std::string word = std::string(WORD) + name;
    std::lock_guard<std::mutex> lock(s_Mutex);
    if (isBeaten && portStayBeatenOn()) {
        // The room's script takes an enemy that is away out with the same call, at each visit: its count goes on.
        if (!pouch::g_Switch->hasGsw(word.c_str())) {
            pouch::g_Switch->setGsw(word.c_str(), NEW);
        }
    } else if (pouch::g_Switch->hasGsw(word.c_str())) {
        pouch::g_Switch->m_Gsw.erase(word.c_str());
    }
}

/** Whether the enemy with the flag `name` is still to stay away. */
bool pce_IsFoeBeaten(const char* name) {
    if (!portStayBeatenOn() || pce::features::IsModeOn()) {
        return false;
    }
    std::lock_guard<std::mutex> lock(s_Mutex);
    if (!pouch::g_Switch->hasGsw((std::string(WORD) + name).c_str())) {
        return false;
    }
    portDiscoverReady("stay_beaten");
    portDiscoverUsed("stay_beaten");
    return true;
}
