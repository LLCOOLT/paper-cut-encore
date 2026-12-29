// Paper Cut's open world and the randomizer's finds in this game (port/open_world.h, port/rando_pool.h). The rules are shared
// (extern/paper_cut/src/common/open_world_rules_pc.c), and so is what a file's own words tell (open_world_file_pc.c). Here is
// what they ask of the game (port/open_world_host.h), and the places where the game asks them: the story as a room's script
// sees it, the ways out of a room, Mario's things and the party. The rooms' own questions are in world_open_rooms.cpp.
#include "world_open.h"
#include "world_slot.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include "encore/open_world.h"
#include "encore/story.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "hud/hud.h"
#include "linked_members.h"
#include "new_items/items.h"
#include "pcc/story_events.h"
#include "port/ap_native.h"
#include "port/item_wheel.h"
#include "port/open_world.h"
#include "port/open_world_host.h"
#include "port/open_world_tables.h"
#include "port/rando_pool.h"
#include "port/rando_seeds.h"
#include "port/replay.h"
#include "port/save_access.h"
#include "port/settings.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "shared/shared.h"
#include "wld/fld/item/item.h"
#include "wld/fld/item/manager.h"
#include "wld/fld/manager.h"
#include "wld/fld/maplink/manager.h"
#include "wld/fld/player/player.h"
#include "world_numbers.h"
#include "world_places.h"
#include "world_pool.h"
#include "world_sign.h"

extern "C" void portSaveStateNotice(const char* text);

namespace {

using pouch::g_PouchData;

pouch::PouchData* GetPouch() { return pce::features::IsInGame() ? g_PouchData : nullptr; }

// ---- the story's numbers ----

// This game's events in their order, and the GameCube game's numbers of them. Two of them have no name there; their numbers
// are free in it, between the same two events.
const pcc::story::StoryEvent EXTRA_EVENTS[] = {{333, "STG6_49_00"}, {349, "STG6_71_01"}};

struct Numbers {
    std::vector<int> toStep;  // by this game's number
    std::vector<int> toEvent;  // by the GameCube game's; a number without an event is the one before it

    Numbers() {
        std::vector<std::pair<int, int>> pairs;
        const auto add = [&](const pcc::story::StoryEvent& event) {
            const s32 no = pouch::pce_FindStoryEvent(event.name);
            if (no >= 0) {
                pairs.push_back({event.number, no});
            }
        };
        std::for_each(std::begin(pcc::story::STORY_EVENTS), std::end(pcc::story::STORY_EVENTS), add);
        std::for_each(std::begin(EXTRA_EVENTS), std::end(EXTRA_EVENTS), add);
        std::sort(pairs.begin(), pairs.end());
        for (const auto& pair : pairs) {
            toEvent.resize(pair.first + 1, toEvent.empty() ? 0 : toEvent.back());
            toEvent[pair.first] = pair.second;
            toStep.resize(std::max<size_t>(toStep.size(), pair.second + 1), 0);
            toStep[pair.second] = pair.first;
        }
    }
};
const Numbers& GetNumbers() {
    static Numbers s_Numbers;
    if (s_Numbers.toStep.empty()) {
        s_Numbers = Numbers();  // (the game's list of events wasn't loaded yet)
    }
    return s_Numbers;
}
int GetStep(s32 no) {
    const std::vector<int>& steps = GetNumbers().toStep;
    return no >= 0 && no < static_cast<s32>(steps.size()) ? steps[no] : 0;
}
s32 GetEvent(int step) {
    const std::vector<int>& events = GetNumbers().toEvent;
    return events.empty() ? 0 : events[std::clamp<int>(step, 0, static_cast<int>(events.size()) - 1)];
}

// A thing for another world: one row of the table for each place of the area that has one, so that each has its own name. The
// first row is for the places beyond the last.
const char REMOTE_ITEM[] = "PCE_REMOTE_ITEM";
const int REMOTE_COUNT = 96;
long long s_RemotePlaces[REMOTE_COUNT];
int s_RemotesUsed = 0;

const std::string& GetRemoteName(int row) {
    static std::vector<std::string> s_Names;
    for (int i = static_cast<int>(s_Names.size()); i < REMOTE_COUNT; i++) {
        s_Names.push_back(REMOTE_ITEM + ("_" + std::to_string(i)));
    }
    return s_Names[row];
}

const char* FindRemoteItem(long long place) {
    for (int i = 0; i < s_RemotesUsed; i++) {
        if (s_RemotePlaces[i] == place) {
            return GetRemoteName(i).c_str();
        }
    }
    const std::string name = pce::paper_cut::GetRemoteText(place, false);
    if (name.empty() || s_RemotesUsed == REMOTE_COUNT) {
        return REMOTE_ITEM;
    }
    const std::string about = pce::paper_cut::GetRemoteText(place, true);
    const std::string& row = GetRemoteName(s_RemotesUsed);
    pce::features::SetText(row, pce::features::ToWide(name));
    pce::features::SetText(row + "_ABOUT", pce::features::ToWide(about.empty() ? name : about));
    s_RemotePlaces[s_RemotesUsed++] = place;
    return row.c_str();
}

// ---- things that fall beside Mario ----

struct Dropped {
    std::string name, flag;
    int number;
};
std::vector<Dropped> s_Dropped;
bool s_IsPipeRoom = false;  // while the way out of the sewers' room with the pipe to Poshley Heights is asked for
std::pair<std::string, std::string> s_TrainWay;  // how the train is boarded after the first ride
bool s_HasAsked = false;  // whether this play's file is to be an open world

/** The game sets a flag of its own naming as Mario takes the thing; Paper Cut's number for the place follows it. */
void FollowDropped() {
    for (size_t i = 0; i < s_Dropped.size(); i++) {
        if (pouch::g_Switch->getGswf(s_Dropped[i].flag.c_str())) {
            pouch::g_Switch->setGswf(s_Dropped[i].flag.c_str(), false);
            portSaveFlagPut(s_Dropped[i].number, 1);
            s_Dropped.erase(s_Dropped.begin() + i--);
        }
    }
}

const char* const BOOTS[] = {"ITEM_KEY_BOOTS_LV1", "ITEM_KEY_BOOTS_LV2", "ITEM_KEY_BELLOWS"};
const char* const HAMMERS[] = {"ITEM_KEY_HAMMER_LV1", "ITEM_KEY_KAITEN_HAMMER", "ITEM_KEY_HAMMER_LV3"};

pce::features::EachFrame s_Frame([] {
    if (GetPouch() == nullptr || pouch::g_Switch == nullptr) {
        s_Dropped.clear();
        s_HasAsked = false;
        return;
    }
    FollowDropped();
    if (pce_IsOpenWorld()) {
        // (lesser boots or a lesser hammer taken after the best ones don't take those away)
        g_PouchData->getHammerLv();
        g_PouchData->getBootsLv();
    }
    static bool s_HasText = false;
    if (!s_HasText) {
        s_HasText = true;
        pce::features::SetText(pce::paper_cut::TEN_COINS, pce::features::ToWide(portTr("10 Coins")));
    }
    if (portOpenOn()) {
        static bool s_HasRemote = false;
        if (!s_HasRemote) {
            s_HasRemote = true;
            pce::features::SetText(REMOTE_ITEM, pce::features::ToWide(portTr("A thing for another world")));
        }
        portOpenFrameThings();
        static std::string s_Room;
        static s32 s_Seen = -1;
        const s32 seen = pce_GetOpenStory(pouch::pce_FindStoryEvent(g_PouchData->gswEvent));
        if (s_Seen != seen || s_Room != portOpenHostMap()) {
            s_Seen = seen;
            s_Room = portOpenHostMap();
            fprintf(stderr, "[open] %s reads %s (chapter %d; Rogueport's is %s)\n", s_Room.c_str(), pouch::pce_GetStoryEvent(seen),
                    static_cast<int>(pce_GetOpenChapter()), g_PouchData->gswEvent);
        }
    }
});


}  // namespace

namespace pce {
namespace paper_cut {

const char* GetPartnerItem(int partner) {
    static const char* const NAMES[] = {"",              "PCE_PARTNER_1", "PCE_PARTNER_2", "PCE_PARTNER_3",
                                        "PCE_PARTNER_4", "PCE_PARTNER_5", "PCE_PARTNER_6", "PCE_PARTNER_7"};
    return partner >= 1 && partner <= 7 ? NAMES[partner] : nullptr;
}

const char* FindOpenItem(int number, long long place) {
    if (portApNativeOn()) {  // a server's seed has numbers of its own for them, and one for the things of other worlds
        return number == PORT_AP_ROM_REMOTE ? FindRemoteItem(place) : GetPartnerItem(portApPartnerOfRom(number));
    }
    for (int partner = 2; partner <= 6; partner++) {
        if (portOpenPartnerToken(partner) == number) {
            return GetPartnerItem(partner);
        }
    }
    return nullptr;
}

void ForgetRemoteItems() { s_RemotesUsed = 0; }

void AddPartnerItems() {
    AddTroublePacks();
    AddPoolItems();
    new_items::PutThing(TEN_COINS, "ITEM_USE_COIN", TEN_COINS, TEN_COINS);
    new_items::PutPartner(REMOTE_ITEM, "PCE_REMOTE_ITEM");
    PutSign(REMOTE_ITEM);
    for (int i = 0; i < REMOTE_COUNT; i++) {
        const std::string& row = GetRemoteName(i);
        new_items::PutPartner(row.c_str(), row, row + "_ABOUT");
        PutSign(row.c_str());
    }
    for (int partner = 1; partner <= 7; partner++) {
        // (the game counts its partners' names from Goombella's on; hers is 0)
        static const char* const ICONS[] = {"",
                                            "ICON_ID_BATTLE_KURIBO",
                                            "ICON_ID_BATTLE_KAME",
                                            "ICON_ID_BATTLE_BOMB",
                                            "ICON_ID_BATTLE_YOSHI",
                                            "ICON_ID_BATTLE_CLOUD",
                                            "ICON_ID_BATTLE_VIVIAN",
                                            "ICON_ID_BATTLE_CHUCHU"};
        new_items::PutPartner(GetPartnerItem(partner), "name_party" + std::to_string(partner - 1));
        PutPicture(GetPartnerItem(partner), ICONS[partner]);
    }
}

void PrepareNewFile() {
    if (s_HasAsked || g_PouchData == nullptr || pouch::g_Switch == nullptr) {
        return;
    }
    s_HasAsked = true;
    HasSeed();  // (the seeds have to know this game's places before one is made)
    const bool isNew = g_PouchData->startMode == pouch::START_NEW_GAME && strcmp(g_PouchData->gswEvent, "STG0_00") == 0;
    // (a test's seed is for the file it begins with, wherever that is)
    if (!pce_IsOpenWorld() && (isNew || portOpenTestSeed() != nullptr)) {
        portOpenNewFile();
        if (isNew) {
            portRandoPoolNewFile();
        }
    }
}

int GetStoryStep(int event) { return GetStep(event); }

}  // namespace paper_cut
}  // namespace pce

// ---- the game asks ----

bool pce_IsOpenWorld() {
    // The stamp's four letters stand in one word of the file ("PCOW", from byte 1920).
    static const std::string s_Word = "PCE_GSW_" + std::to_string(PORT_OPEN_MAGIC / 4);
    static const s32 STAMP = 'P' | 'C' << 8 | 'O' << 16 | 'W' << 24;
    return pouch::g_Switch != nullptr && g_PouchData != nullptr && pouch::g_Switch->getGsw(s_Word.c_str()) == STAMP;
}

bool pce_HasStoryReached(const char* name) {
    if (g_PouchData == nullptr) {
        return false;
    }
    const s32 event = pouch::pce_FindStoryEvent(name);
    return pce_IsOpenWorld() ? portStoryReached(GetStep(event)) != 0 : pouch::pce_FindStoryEvent(g_PouchData->gswEvent) >= event;
}

s32 pce_GetOpenChapter() { return pce_IsOpenWorld() ? portOpenTrackPeek() : 0; }

s32 pce_GetOpenStory(s32 own) {
    if (!pce_IsOpenWorld()) {
        return own;
    }
    pce::paper_cut::PrepareQuestion();
    const int raw = GetStep(own), step = pce::paper_cut::GetRoomStory(portOpenStoryGet(raw));
    return step == raw ? own : GetEvent(step);
}

s32 pce_GetOpenStoryFor(s32 own, s32 step, pce_StoryQuestion question) {
    const s32 now = pce_GetOpenStory(own);
    if (!pce_IsOpenWorld()) {
        return now;
    }
    const int story = GetStep(now), asked = GetStep(step);
    int seen = story;
    if (pce::paper_cut::AnswerRoom(asked, question, &seen)) {
        // (its answer)
    } else if (question == PCE_STORY_PAST) {
        seen = portOpenStoryIfReached(story, asked);
    } else {
        // Two kinds of question of the GameCube game's scripts are one here.
        const int isBefore = question == PCE_STORY_BEFORE ? 1 : 0;
        seen = portOpenStoryIf(story, asked, isBefore);
        seen = seen == story ? portOpenStoryCase(story, asked, isBefore) : seen;
    }
    return seen == story ? now : GetEvent(seen);
}

bool pce_SetOpenStory(s32 no) {
    if (!pce_IsOpenWorld()) {
        return false;
    }
    if (pce::paper_cut::LeavesStory(GetStep(no))) {
        return true;
    }
    portOpenStoryScript(1);
    const bool isTaken = portOpenStorySet(GetStep(no)) != 0;
    portOpenStoryScript(0);
    return isTaken;
}

void pce_OpenExit(wld::fld::maplink::LinkNode* link) {
    if (!pce_IsOpenWorld() || link->m_NextMap.empty()) {
        return;
    }
    // Where the way leads in the GameCube game's names: there the train's cars are rooms of their own for the time of the day,
    // and the sewers' room with the pipe to Poshley Heights is another one.
    static const struct {
        const char *from, *map, *way;  // this game's
        const char *gcMap, *gcWay;
    } NAMES[] = {
        {"pik_00", "rsh_01", "s_bero", "rsh_01_a", "s_bero"},
        {"pik_01", "tik_22", "dokan_6", "tik_17", "dokan_1"},
        {"gor_00", "muj_20", "from_gor_00", "muj_20", ""},
        {"gor_04", "tou_00", "start", "tou_00", nullptr},
    };
    const std::string map = link->m_NextMap, name = link->m_NextName, from = portOpenHostMap();
    const char *gcMap = map.c_str(), *gcWay = name.c_str();
    for (const auto& names : NAMES) {
        if (from == names.from && map == names.map && name == names.way) {
            gcMap = names.gcMap;
            gcWay = names.gcWay;
        }
    }
    // A ride whose scene is skipped has a way of its own, past the arrival. Shuffled, it is the ride like any other, and the one it
    // leads to begins with its own scene, which can be skipped in turn.
    if (link->m_Name == "to_muj_skip") {
        gcMap = "muj_20";
        gcWay = "";
    } else if (link->m_Name == "hikousen_go_exit_skip") {
        gcMap = "tou_00";
        gcWay = nullptr;
    }
    if (from == "gor_04" && map.compare(0, 4, "rsh_") == 0 && name.find("nidome") != std::string::npos) {
        gcMap = "rsh_02_a";
        gcWay = "nidome_start";
        s_TrainWay = {map, name};
    }
    s_IsPipeRoom = from == "tik_22" && map == "pik_01";
    const char *to = gcMap, *by = gcWay;
    portOpenGate(&to, &by);
    portOpenNamelessMapChange(to);
    s_IsPipeRoom = false;
    if (to == gcMap && by == gcWay) {
        return;
    }
    std::string room = to, way = by != nullptr ? by : "";
    if (way == "nidome_start") {
        room = s_TrainWay.first.empty() ? "rsh_02" : s_TrainWay.first;
        way = s_TrainWay.second.empty() ? "e_bero" : s_TrainWay.second;
    }
    for (const auto& names : NAMES) {
        if (names.gcMap != names.map && room == names.gcMap && way == names.gcWay) {
            room = names.map;
            way = names.way;
        }
    }
    if (room.compare(0, 4, "rsh_") == 0) {
        room.resize(6);
    } else if (room == "tou_00" && way.empty()) {
        way = "start";
    } else if (room == "muj_20" && way.empty()) {
        way = "from_gor_00";
    }
    fprintf(stderr, "[open] the way from %s to %s/%s leads to %s/%s\n", from.c_str(), map.c_str(), name.c_str(), room.c_str(), way.c_str());
    link->m_NextMap = room;
    link->m_NextName = way;
}

const char* pce_GetOpenItem(const char* id) {
    if (id == nullptr || strncmp(id, "ITEM_KEY_", 9) != 0 || !pce_IsOpenWorld()) {
        return id;
    }
    // (only the castle's, the steeple's and the palace's keys have others of their kind)
    static std::vector<std::pair<std::string, std::string>> s_Alike;
    if (s_Alike.empty()) {
        for (int number = 1; number < 0x80; number++) {
            const int first = static_cast<int>(portOpenItemAlias(static_cast<unsigned>(number)));
            const char* const own = pce::paper_cut::FindItem(number);
            const char* const alike = first != number ? pce::paper_cut::FindItem(first) : nullptr;
            if (own != nullptr && alike != nullptr) {
                s_Alike.push_back({own, alike});
            }
        }
    }
    for (const auto& pair : s_Alike) {
        if (pair.first == id) {
            return pair.second.c_str();
        }
    }
    return id;
}

bool pce_GetOpenItemInstead(const char* id, bool* got) {
    static const bool s_IsListed = getenv("PCE_LIST_PLACES") != nullptr;  // for a test
    if (s_IsListed) {
        fprintf(stderr, "[gets] %s\n", id);
    }
    if (g_PouchData == nullptr || strncmp(id, "ITEM_USE_", 9) == 0 || strncmp(id, "ITEM_BADGE_", 11) == 0) {
        return false;
    }
    if (strcmp(id, pce::paper_cut::TEN_COINS) == 0) {
        g_PouchData->coin = static_cast<s16>(std::min<s32>(g_PouchData->coin + 10, pouch::COIN_MAX));
        *got = true;
        return true;
    }
    if (pce::paper_cut::TakePoolItem(id) || pce::paper_cut::TakeStar(id)) {
        *got = true;
        return true;
    }
    if (!pce_IsOpenWorld()) {
        return false;
    }
    if (strncmp(id, REMOTE_ITEM, sizeof(REMOTE_ITEM) - 1) == 0) {
        for (int i = 0; i < s_RemotesUsed; i++) {
            if (GetRemoteName(i) == id) {
                pce::paper_cut::TakeRemoteItem(s_RemotePlaces[i]);
            }
        }
        *got = true;  // for another world: nothing for the bag
        return true;
    }
    for (int partner = 1; partner <= 7; partner++) {
        if (strcmp(id, pce::paper_cut::GetPartnerItem(partner)) == 0) {
            g_PouchData->party[partner].joined = true;
            if (g_PouchData->followingParty == 0) {
                g_PouchData->followingParty = g_PouchData->followerPartyId = partner;
            }
            char text[128];
            const std::string name = pce::shared::ToUtf8(pce::hud::GetGameText(g_PouchData->getPartyName(partner)));
            snprintf(text, sizeof(text), portTr("%s joins the party!"), name.c_str());
            portSaveStateNotice(text);
            fprintf(stderr, "[open] partner %d joins\n", partner);
            *got = true;
            return true;
        }
    }
    // A second pair of the same boots is the next better one; the hammers likewise.
    for (const auto& levels : {BOOTS, HAMMERS}) {
        for (int i = 0; i < 2; i++) {
            if (strcmp(id, levels[i]) == 0 && g_PouchData->checkItem(levels[i]) != 0) {
                *got = g_PouchData->getItem(levels[i + 1]);
                return true;
            }
        }
    }
    const char* const one = pce_GetOpenItem(id);
    if (strcmp(one, id) != 0) {
        *got = g_PouchData->getItem(one);
        return true;
    }
    return false;
}

bool pce_LeavesHintOut(bool hasPlace, bool hasBox) {
    if (!pce_IsOpenWorld()) {
        return false;
    }
    // (Rogueport and the sewers belong to no chapter: a hint for the whole room is about the story there, too)
    const std::string& area = g_PouchData->courseName;
    return !hasPlace || (!hasBox && (area == "gor" || area == "tik"));
}

void pce_OpenStarStone() {
    if (pce_IsOpenWorld()) {
        portOpenStarStone();
    }
}

bool pce_KeepsPartnerOut(s32 id) {
    if (!pce_IsOpenWorld()) {
        return false;
    }
    if (pce::paper_cut::IsInScript("all_party_lecture")) {
        portOpenLectureParty(id);  // his own joining scene: here it comes only where the seed leaves him (world_gifts.cpp)
        pce::paper_cut::NotePartnerPlace(id);
    }
    return portOpenPartyJoin(id) != 0;
}

void pce_PartnerLeaves(s32 id) {
    if (pce_IsOpenWorld()) {
        portOpenPartyLeft(id);
    }
}

extern "C" {

// ---- the rules ask ----

int portOpenHostStory(void) { return g_PouchData != nullptr ? GetStep(pouch::pce_FindStoryEvent(g_PouchData->gswEvent)) : 0; }

void portOpenHostStoryPut(int story) {
    snprintf(g_PouchData->gswEvent, sizeof(g_PouchData->gswEvent), "%s", pouch::pce_GetStoryEvent(GetEvent(story)));
}

const char* portOpenHostMap(void) { return s_IsPipeRoom ? "tik_17" : g_PouchData != nullptr ? g_PouchData->mapName.c_str() : ""; }
const char* portOpenHostEntrance(void) { return g_PouchData != nullptr ? g_PouchData->beroName.c_str() : ""; }
int portOpenHostOther(void) { return g_PouchData != nullptr && g_PouchData->side != pouch::SIDE_MARIO ? 1 : 0; }
int portOpenHostStars(void) { return g_PouchData != nullptr ? g_PouchData->starStones : 0; }
void portOpenHostStarPower(int power) { g_PouchData->maxAp = static_cast<s16>(std::min<int>(power, pouch::MAX_AP_MAX)); }

int portOpenHostPartner(int partner) { return partner > 0 && partner < pouch::PARTY_COUNT && g_PouchData->party[partner].joined ? 1 : 0; }

void portOpenHostPartnerPut(int partner, int joined) {
    if (partner <= 0 || partner >= pouch::PARTY_COUNT) {
        return;
    }
    g_PouchData->party[partner].joined = joined != 0;
    if (!joined && g_PouchData->followingParty == partner) {
        g_PouchData->followingParty = 0;
    }
}

void portOpenHostPartnerOut(int partner) {
    if (g_PouchData->followingParty == 0) {
        g_PouchData->followingParty = g_PouchData->followerPartyId = partner;
    }
}

int portOpenHostInRoom(void) {
    const wld::fld::Manager* const field = wld::fld::g_Manager;
    return pce::features::IsInGame() && field != nullptr && field->m_MaplinkManager != nullptr &&
                   field->m_MaplinkManager->m_Step == wld::fld::maplink::Manager::STEP_FIELD
               ? 1
               : 0;
}
int portOpenHostFree(void) { return pce::features::IsFieldFree() ? 1 : 0; }

int portOpenHostDrop(const char* name, int item, int flag) {
    const char* const id = pce::paper_cut::FindItem(item) != nullptr ? pce::paper_cut::FindItem(item) : pce::paper_cut::FindOpenItem(item);
    wld::fld::player::Player* const player = pce::features::GetPlayer();
    if (id == nullptr || player == nullptr) {
        return 0;
    }
    const std::string mark = "PCE_OPEN_GOT_" + std::to_string(flag);
    pouch::g_Switch->setGswf(mark.c_str(), false);
    wld::fld::item::SetupParam param;
    param.name = name;
    param.itemId = id;
    param.pos = player->getPos() + math::Vec3(0.0f, 8.0f, 0.0f);
    param.getFlag = mark.c_str();
    if (wld::fld::g_Manager->m_ItemManager->entry(&param).get() == nullptr) {
        return 0;
    }
    s_Dropped.push_back({name, mark, flag});
    return 1;
}

int portOpenHostLies(const char* name) {
    return std::any_of(s_Dropped.begin(), s_Dropped.end(), [&](const Dropped& dropped) { return dropped.name == name; }) ? 1 : 0;
}

int portOpenHostIcon(int item) { return portItemIcon(item); }

void portOpenHostGive(int item) {
    if (const char* const id = pce::paper_cut::FindItem(item) != nullptr ? pce::paper_cut::FindItem(item) : pce::paper_cut::FindOpenItem(item)) {
        g_PouchData->getItem(id);
    }
}

void portOpenHostStarGive(int star) {
    if (const char* const id = pce::paper_cut::FindItem(0x71 + star)) {
        g_PouchData->getItem(id);
    }
    g_PouchData->starStones |= static_cast<u16>(1 << star);
    portOpenStarStone();
    g_PouchData->ap = g_PouchData->maxAp;
}

void portOpenHostRoomEntered(void) {
    s_Dropped.clear();  // (what lay in the room before went with it)
    pce::paper_cut::RoomEntered();
}

// Two of the frame's repairs are for files of Paper Cut's versions up to 0.7.0, whose keys could go into the wrong lock. No
// such file was ever made here.
void portOpenWrongLockFrame(void) {}

// (asked for each frame by the door's rooms; the count goes through all places)
int portOpenShinesFound(void) {
    static int s_Count = 0, s_Wait = 0;
    if (portOpenFileShineGoal() == 0) {
        s_Wait = 0;
        return 0;
    }
    if (s_Wait-- <= 0) {
        s_Count = portOpenShinesCount();
        s_Wait = 30;
    }
    return s_Count;
}

// (a scene of this game is no script in memory that the shared side could hand over: world_open_rooms.cpp)
void portOpenSetLecture(void*) {}
void portOpenPrepareItems(void) {}

int portOpenHeldCount(int item) {
    const char* const name = pce::paper_cut::FindItem(item);
    pouch::PouchData* const pouch = GetPouch();
    return pouch != nullptr && name != nullptr ? pouch->checkItem(name) : 0;
}

// (the partners have the same numbers in both games)
int portOpenPartnerIn(int partner) {
    pouch::PouchData* const pouch = GetPouch();
    return pouch != nullptr && partner > 0 && partner < pouch::PARTY_COUNT && pouch->party[partner].joined && !linked::IsLent(partner) ? 1 : 0;
}

int portOpenStarsIn(void) {
    // Bit 0 is the map's, Sweet Treat.
    pouch::PouchData* const pouch = GetPouch();
    return pouch != nullptr ? __builtin_popcount(pouch->starStones & 0xfe) : 0;
}

}  // extern "C"
