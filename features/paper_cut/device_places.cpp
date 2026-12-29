// Where Mario is and what of the story he has seen, as Paper Cut's code asks for it: the corner map, the race's chapters,
// the clue notebook. And the post-game's places that aren't in this game.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "explore_aids/ways.h"
#include "story_events/story_events.h"
#include "encore/open_world.h"
#include "encore/features.h"
#include "framework/kit.h"
#include "hud/hud.h"
#include "mode_kit/story.h"
#include "msg/manager.h"
#include "msg/text_writer.h"
#include "port/clue_notebook.h"
#include "port/clue_notebook_list.h"
#include "port/explore_aids.h"
#include "port/postgame_extra.h"
#include "port/race_room.h"
#include "port/special_places.h"
#include "pouch/gsw_event.h"
#include "pouch/pouch.h"
#include "shared/shared.h"
#include "wld/chr/chr.h"
#include "wld/fld/manager.h"
#include "wld/fld/maplink/manager.h"
#include "wld/fld/player/player.h"

namespace {

using wld::fld::maplink::LinkNode;
typedef wld::fld::maplink::Manager Links;

const float UNITS = 10.0f;  // a length of Paper Cut's is a tenth of this game's

// ---------------------------------------------------------------------------------------------------------------------
// The corner map
// ---------------------------------------------------------------------------------------------------------------------

const char* const FILE_NAME = "paper_cut-exits.txt";  // each line: the file's number, a room, an exit he has used

std::string s_Room;
math::Vec3 s_LastPlace;
float s_Left, s_Right, s_Back, s_Front;  // how far the room is known: its exits and where Mario has been
int s_Slot = -1;
std::vector<std::pair<std::string, std::string>> s_Used;

struct Exit {
    LinkNode* link;
    math::Vec3 place;
};

const Links* GetLinks() {
    if (!pce::hud::IsInGame() || wld::fld::g_Manager == nullptr || pce::features::GetPlayer() == nullptr) {
        return nullptr;
    }
    const Links* links = wld::fld::g_Manager->m_MaplinkManager;
    return links != nullptr && links->m_Ready && links->m_Step == Links::STEP_FIELD ? links : nullptr;
}

bool GetPlace(int index, LinkNode* link, math::Vec3* place) {
    using namespace wld::fld::maplink;
    // A door that is not there now has no place, and may not be asked for one.
    if (link->getType() == LINK_TYPE_DOOR &&
        (link->locateOrNull() == nullptr ||
         wld::chr::GetManagerHandle(link->locateOrNull(), wld::chr::ChrHandle()).get() == nullptr)) {
        return false;
    }
    if (link->locateOrNull() == nullptr && link->enterLocateOrNull() == nullptr) {
        return false;
    }
    f32 x, y, z;
    if (!wld::fld::g_Manager->m_MaplinkManager->getPos(index, x, y, z, false) || (x == 0.0f && y == 0.0f && z == 0.0f) ||
        !std::isfinite(x + y + z)) {
        return false;
    }
    *place = math::Vec3(x, y, z);
    return true;
}

/** The ways out of the room, without those within it and a scene's own. */
std::vector<Exit> FindExits() {
    using namespace wld::fld::maplink;
    std::vector<Exit> exits;
    const Links* links = GetLinks();
    for (size_t i = 0; links != nullptr && i < links->m_Count; i++) {
        LinkNode* link = links->m_Links[i];
        if (link == nullptr || link->nextMapOrNull() == nullptr || link->m_Name.empty() || s_Room == link->nextMapOrNull() ||
            strcmp(link->nextMapOrNull(), "none") == 0 || link->getType() == LINK_TYPE_SAVE || link->getType() == LINK_TYPE_EVENT) {
            continue;
        }
        Exit exit = {link, math::Vec3(0.0f, 0.0f, 0.0f)};
        if (GetPlace(static_cast<int>(i), link, &exit.place)) {
            exits.push_back(exit);
        }
    }
    return exits;
}

bool IsUsed(const std::string& room, const std::string& exit) {
    return std::find(s_Used.begin(), s_Used.end(), std::make_pair(room, exit)) != s_Used.end();
}

void LoadUsed(int slot) {
    s_Slot = slot;
    s_Used.clear();
    for (const std::string& line : pce::features::ReadLines(FILE_NAME)) {
        std::istringstream words(line);
        int of;
        std::string room, exit;
        if (words >> of >> room >> exit && of == slot) {
            s_Used.emplace_back(room, exit);
        }
    }
}

void AddUsed(const std::string& room, const std::string& exit) {
    if (IsUsed(room, exit)) {
        return;
    }
    s_Used.emplace_back(room, exit);
    std::vector<std::string> lines = pce::features::ReadLines(FILE_NAME);
    lines.push_back(std::to_string(s_Slot) + " " + room + " " + exit);
    pce::features::WriteLines(FILE_NAME, lines);
}

void Widen(const math::Vec3& place) {
    s_Left = std::min(s_Left, place.get_x());
    s_Right = std::max(s_Right, place.get_x());
    s_Back = std::min(s_Back, place.get_z());
    s_Front = std::max(s_Front, place.get_z());
}

/** The name of the exit to `map` that is nearest to `place`, "" for none. */
std::string FindExitTo(const std::string& map, const math::Vec3& place) {
    std::string best;
    float bestDistance = 0.0f;
    for (const Exit& exit : FindExits()) {
        const float distance = (exit.place - place).Length();
        if (map == exit.link->nextMapOrNull() && (best.empty() || distance < bestDistance)) {
            best = exit.link->m_Name;
            bestDistance = distance;
        }
    }
    return best;
}

/** The exits of the room Mario is in, by name and where each leads: asked for once he is in the next one. */
struct KnownExit {
    std::string name, map;
    math::Vec3 place;
};
std::vector<KnownExit> s_Known;

void FollowRooms() {
    if (!pce::hud::IsInGame()) {
        s_Room.clear();  // another file may be loaded next
        s_Slot = -1;
        return;
    }
    if (GetLinks() == nullptr || pouch::g_PouchData->mapName.empty()) {
        return;
    }
    if (s_Slot != pouch::g_PouchData->config.saveSlot) {
        LoadUsed(pouch::g_PouchData->config.saveSlot);
        s_Room.clear();
    }
    const math::Vec3 mario = pce::features::GetPlayer()->m_Position;
    if (pouch::g_PouchData->mapName != s_Room) {
        const std::string before = s_Room;
        s_Room = pouch::g_PouchData->mapName;
        const KnownExit* out = nullptr;
        for (const KnownExit& exit : s_Known) {
            if (exit.map == s_Room &&
                (out == nullptr || (exit.place - s_LastPlace).Length() < (out->place - s_LastPlace).Length())) {
                out = &exit;
            }
        }
        if (!before.empty() && out != nullptr) {
            AddUsed(before, out->name);
            const std::string in = FindExitTo(before, mario);
            if (!in.empty()) {
                AddUsed(s_Room, in);
            }
        }
        s_Left = s_Right = mario.get_x();
        s_Back = s_Front = mario.get_z();
        s_Known.clear();
        for (const Exit& exit : FindExits()) {
            s_Known.push_back({exit.link->m_Name, exit.link->nextMapOrNull(), exit.place});
            Widen(exit.place);
        }
    }
    s_LastPlace = mario;
    Widen(mario);
}

pce::shared::EachFrame s_Frame(FollowRooms);

// ---------------------------------------------------------------------------------------------------------------------
// The clue notebook
// ---------------------------------------------------------------------------------------------------------------------

/** The message file of this game that has a clue of the GameCube game's room: the area's own, the shops' for Merlon's. */
std::string GetClueFile(const PortClue& clue) {
    const std::string area = std::string(clue.file).substr(0, 3);
    return area == "gor" ? "gor_shop" : area;
}

/** The message's words, "" when its file isn't loaded. */
std::string GetMessage(const char* label) {
    const std::u16string text = msg::AsChar16(msg::g_Manager->getText(label));
    return text.empty() || text == u" " ? std::string() : pce::shared::ToUtf8(pce::hud::GetGameText(label));
}

// Merlon's omen is two messages in this game.
const char* GetSecondLabel(const char* label) { return strcmp(label, "powerup_ev_02") == 0 ? "powerup_ev_03" : nullptr; }

}  // namespace

extern "C" {

int portCornerMapRoom(PortCornerRoom* out) {
    using namespace wld::fld::maplink;
    memset(out, 0, sizeof(*out));
    if (GetLinks() == nullptr || pce::hud::IsInBattle() || !pce::hud::IsFieldFree() || s_Room.empty() ||
        s_Room != pouch::g_PouchData->mapName) {
        return 0;
    }
    const math::Vec3 mario = pce::features::GetPlayer()->m_Position;
    out->valid = 1;
    out->minX = s_Left * UNITS;
    out->maxX = s_Right * UNITS;
    out->minZ = s_Back * UNITS;
    out->maxZ = s_Front * UNITS;
    out->marioX = mario.get_x() * UNITS;
    out->marioZ = mario.get_z() * UNITS;
    for (const Exit& exit : FindExits()) {
        if (out->exitCount >= static_cast<int>(sizeof(out->exits) / sizeof(out->exits[0]))) {
            break;
        }
        auto& to = out->exits[out->exitCount++];
        const s32 type = exit.link->getType();
        to.x = exit.place.get_x() * UNITS;
        to.z = exit.place.get_z() * UNITS;
        to.kind = type == LINK_TYPE_DOOR || type == LINK_TYPE_BERO_DOOR_BG     ? 1
                  : type == LINK_TYPE_DOKAN || type == LINK_TYPE_DOKAN_BG ? 2
                                                                          : 0;
        to.taken = IsUsed(s_Room, exit.link->m_Name);
        to.open = explore_aids::IsOpen(exit.link->m_Name.c_str());
    }
    return 1;
}

/** The game marks each chapter's start; the prologue has none, and what follows the story counts as the ninth. */
int portRaceChapterNow(void) {
    if (!pce::hud::IsInGame()) {
        return PORT_RACE_CHAPTER_NONE;
    }
    if (pce_IsOpenWorld()) {
        return story_events::CountChapters();  // a split for each chapter done, whichever comes first
    }
    static const char* const STARTS[] = {"STG1_00", "STG2_00", "STG3_00", "STG4_00", "STG5_00",
                                         "STG6_00", "STG7_00", "STG8_00", "STG9_00"};
    int chapter = 0;
    for (const char* start : STARTS) {
        if (pouch::GswEvent().CompareNo(start) < 0) {
            break;
        }
        chapter++;
    }
    return chapter;
}

int portRaceStoryDone(void) { return pce::hud::IsInGame() && pce::modes::HasReached("STG8_END"); }

int portClueIsRead(int i) {
    if (i < 0 || i >= portClueCount() || !pce::hud::IsInGame()) {
        return 0;
    }
    const char* second = GetSecondLabel(portClues[i].tag);
    return msg::GetReadFlag(portClues[i].tag) || (second != nullptr && msg::GetReadFlag(second));
}

/** The whole message: which of its pages are the clue is only known for the GameCube's English text. */
void portClueText(int i, char* out, int size) {
    if (out == nullptr || size <= 0) {
        return;
    }
    out[0] = '\0';
    if (i < 0 || i >= portClueCount() || !pce::hud::IsInGame() || msg::g_Manager == nullptr) {
        return;
    }
    const PortClue& clue = portClues[i];
    std::string text = GetMessage(clue.tag);
    if (text.empty()) {
        // Another area's texts: asked for once in each room (they stay until the next one) and there a moment later.
        static std::string s_AskedRoom;
        static std::vector<std::string> s_Asked;
        if (s_AskedRoom != pouch::g_PouchData->mapName) {
            s_AskedRoom = pouch::g_PouchData->mapName;
            s_Asked.clear();
        }
        const std::string file = GetClueFile(clue);
        if (std::find(s_Asked.begin(), s_Asked.end(), file) == s_Asked.end()) {
            s_Asked.push_back(file);
            msg::g_Manager->loadFile(file.c_str(), 1);
        }
        return;
    }
    if (const char* second = GetSecondLabel(clue.tag)) {
        const std::string more = GetMessage(second);
        text += more.empty() ? more : "\n" + more;
    }
    size_t length = std::min(text.size(), static_cast<size_t>(size) - 1);
    while (length > 0 && length < text.size() && (text[length] & 0xc0) == 0x80) {
        length--;  // (no letter cut in two)
    }
    memcpy(out, text.data(), length);
    out[length] = '\0';
}

// Missing: Paper Cut's own messages among the game's (for people and menus of its own that aren't here).
void portPgAddTexts(const PortPgText*, int) {}

}  // extern "C"
