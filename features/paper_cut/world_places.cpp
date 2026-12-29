#include "world_places.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <deque>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>

#define VERSION_G8ME01 1  // whose places the shared code is built with too
#include "../archipelago/rando_gen.h"
#include "../archipelago/ttyd_ap.h"
#include "../archipelago/ttyd_ap_data.h"
#include "../archipelago/ttyd_rando.h"
#include "encore/open_world.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "port/ap_native.h"
#include "port/open_world.h"
#include "port/rando_pool.h"
#include "port/settings.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "text_tags.h"
#include "wld/fld/item/data.h"
#include "wld/fld/item/manager.h"
#include "wld/manager.h"
#include "wld/res/res.h"
#include "world_numbers.h"
#include "world_open.h"
#include "world_place_tables.h"
#include "world_pool.h"

void portModsSetGameWords(void* (*words)(const char* name));  // port/mods.h, which wants the mods' own folder

namespace wld {
namespace fld {
namespace item {
std::string MakeDisposGetFlag(const std::string& map, const std::string& name);  // src/wld/fld/item/manager.cpp
}
}  // namespace fld
}  // namespace wld

namespace pce {
namespace paper_cut {
namespace {

using randomizer::AnySpot;
using randomizer::Spot;

const int COINS = 0x53, COIN = 0x79;  // the seed's bundle of coins, and the GameCube game's one


// ---- the words ----

/** The words of one name, as long as the farthest place in them needs. */
struct Words {
    std::unique_ptr<intptr_t[]> data;
    size_t size = 0;  // in bytes
};
std::map<std::string, Words> s_Words;

const TtydApTarget& GetTarget(int index) { return kTtydApTargets[index]; }

bool IsWord(const TtydApTarget& target) { return target.kind != TTYD_AP_LOWMEM && target.name[0] != '\0' && target.area[0] != '\0'; }

void MakeWords() {
    std::map<std::string, size_t> sizes;
    for (const TtydApTarget& target : kTtydApTargets) {
        if (IsWord(target)) {
            size_t& size = sizes[target.name];
            size = std::max<size_t>(size, target.offset + 2 * sizeof(intptr_t));
        }
    }
    for (const auto& entry : sizes) {
        Words& words = s_Words[entry.first];
        words.size = entry.second;
        words.data.reset(new intptr_t[entry.second / sizeof(intptr_t) + 1]());
    }
}

void* FindWords(const char* name) {
    const auto found = s_Words.find(name);
    return found != s_Words.end() ? found->second.data.get() : nullptr;
}

long long ReadWord(const TtydApTarget& target) {
    const char* const at = static_cast<const char*>(FindWords(target.name)) + target.offset;
    if (target.kind == TTYD_AP_SCRIPT) {
        intptr_t word;
        memcpy(&word, at, sizeof(word));
        return word;
    }
    int32_t number;
    memcpy(&number, at, sizeof(number));
    return number;
}

void WriteWord(const TtydApTarget& target, long long value) {
    char* const at = static_cast<char*>(FindWords(target.name)) + target.offset;
    if (target.kind == TTYD_AP_SCRIPT) {
        const intptr_t word = static_cast<intptr_t>(value);
        memcpy(at, &word, sizeof(word));
    } else {
        const int32_t number = static_cast<int32_t>(value);
        memcpy(at, &number, sizeof(number));
    }
}

// ---- the places ----

bool IsCoin(const std::string& item) { return item == "ITEM_USE_COIN" || item == "ITEM_IMM_COIN" || item == "ITEM_USE_COIN_LONG"; }

bool IsSame(int number, const std::string& item) {
    const char* const name = FindItem(number);
    // The castle's four keys and the palace's two are one item each to the seeds, and an item each to both games.
    static const int KEYS[][2] = {{0x0c, 0x0f}, {0x2e, 0x30}, {0x2f, 0x30}};
    for (const auto& keys : KEYS) {
        for (int key = keys[0]; number == keys[0] && key <= keys[1]; key++) {
            if (item == FindItem(key)) {
                return true;
            }
        }
    }
    return number == COINS || number == COIN ? IsCoin(item) : name != nullptr && item == name;
}

/** The room of a place: the part before "::" of the word's name. */
std::string GetRoom(const TtydApLocation& location) {
    const std::string name = location.count > 0 ? GetTarget(location.first).name : "";
    const size_t end = name.find("::");
    const std::string room = end != std::string::npos ? name.substr(0, end) : std::string();
    return room == "tik_17" ? "tik_22" : room;  // the chest with the FP Plus stands in a room that is new in this game
}

struct Match {
    std::vector<const AnySpot*> spots;
};
std::map<int, Match> s_Matches;                 // by the index of the place in kTtydApLocations
std::map<std::string, int> s_Spots;             // the index, by map, name and table
std::vector<const AnySpot*> s_AllSpots;
std::map<int, std::vector<int>> s_ByFlag;       // the places by their flag
std::map<int, std::vector<int>> s_ByWord;       // ... and by their word
std::map<int64_t, int> s_Indexes;               // by their number in the seed

std::map<int, const SceneFind*> s_Scenes;       // by the index of the place
std::deque<SceneFind> s_TableScenes;            // those of SCENE_TABLES
std::map<int, int> s_Partners;                  // by the index of the place where he joins
/** This game's own flag for a place that no spot stands for. (Objects only look at flags of the game's own kind.) */
std::string GetSceneFlag(int index) { return "GSWF_PCE_PLACE_" + std::to_string(kTtydApLocations[index].id); }

std::string GetKey(const std::string& map, const std::string& name, Spot::Table table) { return std::to_string(table) + map + "/" + name; }

/** Whether a place is in this game: a spot of a map, something a scene hands over, a partner's, or a shelf. */
bool HasPlace(int index) {
    const TtydApLocation& location = kTtydApLocations[index];
    return s_Matches.count(index) + s_Scenes.count(index) + s_Partners.count(index) != 0 ||
           ((location.flags & TTYD_AP_SHOP) != 0 && FindItem(location.vanilla) != nullptr);
}

/**
 * Pairs the places with the spots. Most have the same flag in both games. The others, whose flag has another name here or
 * comes from a script there, are found by their room and their own item, but only where there is no doubt: as many spots as
 * places. Last, one place and one spot left over in a room are the same if they hold the same kind of thing; this game has
 * another item in a few chests.
 */
void MakeMatches() {
    static std::deque<AnySpot> s_Own;  // records without a flag, which the table of all spots leaves out
    const std::vector<AnySpot>& all = randomizer::GetTable().all;
    std::map<std::string, std::vector<const AnySpot*>> byFlag, byRoom;
    for (const AnySpot& spot : all) {
        byFlag[spot.flag].push_back(&spot);
        byRoom[spot.spot.map].push_back(&spot);
    }
    std::set<std::string> used;
    std::set<int> elsewhere;  // places whose flag stands for a thing of another room here
    const auto take = [&](int index, const std::string& flag) {
        s_Matches[index].spots = byFlag[flag];
        used.insert(flag);
    };
    const int count = static_cast<int>(std::size(kTtydApLocations));
    const auto isOpen = [&](int i) {
        const TtydApLocation& location = kTtydApLocations[i];
        return s_Matches.count(i) == 0 && s_Scenes.count(i) == 0 && s_Partners.count(i) == 0 && elsewhere.count(i) == 0 && location.name[0] != '\0' && location.count > 0 &&
               (location.flags & (TTYD_AP_SHOP | TTYD_AP_TATTLE)) == 0 && IsWord(GetTarget(location.first));
    };
    const auto findPlace = [&](const std::string& name) {
        for (int i = 0; i < count; i++) {
            if (name == kTtydApLocations[i].name) {
                return i;
            }
        }
        fprintf(stderr, "[randomizer] no place is called %s\n", name.c_str());
        return -1;
    };
    const auto takeSpot = [&](const std::string& place, const char* room, const std::string& name, Spot::Table table) {
        const int index = findPlace(place);
        if (index < 0) {
            return;
        }
        for (const AnySpot* spot : byRoom[room]) {
            if (spot->spot.name == name && spot->spot.table == table) {
                s_Matches[index].spots = {spot};
                used.insert(spot->flag);
                return;
            }
        }
        const std::string flag = table == GROUND ? wld::fld::item::MakeDisposGetFlag(room, name) : GetSceneFlag(index);
        s_Own.push_back({{room, name, table, 0, false, math::Vec3(0.0f, 0.0f, 0.0f), "", false}, "", flag, true});
        s_Matches[index].spots = {&s_Own.back()};
    };
    for (const PlaceSpot& spot : PLACE_SPOTS) {
        takeSpot(spot.place, spot.room, spot.name, spot.table);
    }
    for (int i = 0; i < TRUNK_COUNT; i++) {
        const std::string number = std::to_string(i);
        takeSpot(TRUNKS + std::to_string(i + 1), "tou_06", (i < 10 ? "pants0" : "pants") + number, GROUND);
    }
    for (const SceneFind& scene : SCENE_FINDS) {
        const int index = findPlace(scene.place);
        if (index >= 0) {
            s_Scenes[index] = &scene;
        }
    }
    for (int i = 0; i < count; i++) {
        for (const auto& table : SCENE_TABLES) {
            const char* const own = strncmp(kTtydApLocations[i].name, table.start, strlen(table.start)) == 0 ? FindItem(kTtydApLocations[i].vanilla) : nullptr;
            if (own != nullptr) {
                s_TableScenes.push_back({kTtydApLocations[i].name, table.room, own, table.function, 0, true});
                s_Scenes[i] = &s_TableScenes.back();
            }
        }
    }
    for (int partner = 1; partner < static_cast<int>(std::size(PARTNER_PLACES)); partner++) {
        s_Partners[findPlace(PARTNER_PLACES[partner])] = partner;
    }
    for (int i = 0; i < count; i++) {
        const TtydApLocation& location = kTtydApLocations[i];
        const char* const flag = location.gswType == 1 && location.gswOffset != 0 ? FindFlag(location.gswOffset) : nullptr;
        if (isOpen(i) && flag != nullptr && byFlag.count(flag) != 0 && used.count(flag) == 0) {
            // Kroop's reward for his Trouble has the flag of the routing slip in the Great Tree, far from his room: what a
            // seed puts there would never be read, for its word belongs to his area.
            const std::string room = GetRoom(location);
            const std::vector<const AnySpot*>& spots = byFlag[flag];
            const bool isThere = std::any_of(spots.begin(), spots.end(), [&](const AnySpot* spot) {
                const std::string map = spot->spot.map;
                return map == room || (map.substr(0, 3) == room.substr(0, 3) && IsSame(location.vanilla, spot->item));
            });
            if (isThere) {
                take(i, flag);
            } else {
                elsewhere.insert(i);
                fprintf(stderr, "[randomizer] %s is another thing here (%s)\n", location.name, flag);
            }
        }
    }
    // The flags of the spots in a room that nothing has taken yet, each once, in their order.
    const auto getLeft = [&](const std::string& room, bool canBeHidden, const auto& isWanted) {
        std::vector<std::string> flags;
        for (const AnySpot* spot : byRoom[room]) {
            if (used.count(spot->flag) == 0 && (canBeHidden || !spot->isHidden) && isWanted(*spot) &&
                std::find(flags.begin(), flags.end(), spot->flag) == flags.end()) {
                flags.push_back(spot->flag);
            }
        }
        return flags;
    };
    std::map<std::pair<std::string, int>, std::vector<int>> alike;
    for (int i = 0; i < count; i++) {
        if (isOpen(i)) {
            alike[{GetRoom(kTtydApLocations[i]), kTtydApLocations[i].vanilla}].push_back(i);
        }
    }
    for (const auto& group : alike) {
        const auto isWanted = [&](const AnySpot& spot) { return IsSame(group.first.second, spot.item); };
        std::vector<std::string> flags = getLeft(group.first.first, true, isWanted);
        if (flags.size() != group.second.size()) {
            flags = getLeft(group.first.first, false, isWanted);
        }
        for (size_t i = 0; flags.size() == group.second.size() && i < flags.size(); i++) {
            take(group.second[i], flags[i]);
        }
    }
    std::map<std::pair<std::string, unsigned>, std::vector<int>> left;
    for (int i = 0; i < count; i++) {
        const char* const own = isOpen(i) ? FindItem(kTtydApLocations[i].vanilla) : nullptr;
        if (const unsigned pool = own != nullptr ? randomizer::GetPool(own) : 0) {
            left[{GetRoom(kTtydApLocations[i]), pool}].push_back(i);
        }
    }
    for (const auto& group : left) {
        const std::vector<std::string> flags =
            getLeft(group.first.first, false, [&](const AnySpot& spot) { return randomizer::GetPool(spot.item) == group.first.second; });
        if (flags.size() == 1 && group.second.size() == 1) {
            take(group.second[0], flags[0]);
        }
    }

    for (const auto& match : s_Matches) {
        for (const AnySpot* spot : match.second.spots) {
            s_Spots[GetKey(spot->spot.map, spot->spot.name, spot->spot.table)] = match.first;
            s_AllSpots.push_back(spot);
        }
    }
    for (int i = 0; i < count; i++) {
        const TtydApLocation& location = kTtydApLocations[i];
        s_Indexes[location.id] = i;
        if (HasPlace(i)) {
            (location.gswType == 1 ? s_ByFlag : s_ByWord)[location.gswOffset].push_back(i);
        }
    }
    fprintf(stderr, "[randomizer] %d of Paper Cut's places are in this game\n",
            static_cast<int>(std::count_if(s_Indexes.begin(), s_Indexes.end(), [](const auto& place) { return HasPlace(place.second); })));
    if (getenv("PCE_LIST_PLACES") != nullptr) {
        for (int i = 0; i < count; i++) {
            const TtydApLocation& location = kTtydApLocations[i];
            if (s_Matches.count(i) != 0) {
                const AnySpot* const spot = s_Matches[i].spots.front();
                fprintf(stderr, "[places here] %d\t%s\t%s in %s/%s\t%s\n", i, location.name, spot->item.c_str(), spot->spot.map.c_str(),
                        spot->spot.name.c_str(), spot->flag.c_str());
            } else if (HasPlace(i)) {
                fprintf(stderr, "[places here] %d\t%s\ta scene\t%s\n", i, location.name, GetSceneFlag(i).c_str());
            } else if (location.name[0] != '\0' && (location.flags & (TTYD_AP_SHOP | TTYD_AP_TATTLE)) == 0) {
                const char* const own = FindItem(location.vanilla);
                fprintf(stderr, "[places] %d\t%s\t%s\t%d\t%s\t%d %d %d\t%u\n", i, GetRoom(location).c_str(), location.name,
                        location.vanilla, own != nullptr ? own : "-", location.gswType, location.gswOffset, location.gswValue, location.flags);
            }
        }
    }
}

bool CanRead() { return g_Wld != nullptr && g_Wld->m_FldData.getAs<wld::res::ResElf>() != nullptr; }

/** It takes a while, so only once a seed or a page of the seeds asks. */
bool Prepare() {
    static bool s_IsDone = false;
    if (!s_IsDone && CanRead()) {
        s_IsDone = true;
        MakeMatches();
    }
    return s_IsDone;
}

/** Whether a place of the seeds is there: a spot of a map, or a shelf (the shops sell the same in both games). */
bool IsHere(int64_t id) {
    if (!Prepare()) {
        return true;
    }
    const auto index = s_Indexes.find(id);
    return index != s_Indexes.end() && HasPlace(index->second);
}

/** The first word of the place's item in the area, or null. */
const TtydApTarget* FindItemWord(const TtydApLocation& location, const char* area, bool isPrice = false) {
    for (int i = location.first; i < location.first + location.count; i++) {
        const TtydApTarget& target = GetTarget(i);
        if (IsWord(target) && (target.price != 0) == isPrice && strcmp(target.area, area) == 0) {
            return &target;
        }
    }
    return nullptr;
}

/** The number of a place's own thing. An open world has a partner by the number of the ten coins, and coins by the coin's. */
int GetOwnNumber(const TtydApLocation& location) {
    return location.vanilla == COINS && pce_IsOpenWorld() && !portApNativeOn() ? COIN : location.vanilla;
}

/** What a server's client says lies at a place whose thing is at no word of the game's own. */
int GetServed(const TtydApLocation& location) { return portApNativeOn() ? portApNativePlaceItem(location.id) : 0; }

/** The same for Dazzle's rewards when they are finds of a seed made here. */
int GetDazzle(const TtydApLocation& location) {
    static const char START[] = "Rogueport Sewers Town: Dazzle Item ";
    const bool isHis = strncmp(location.name, START, sizeof(START) - 1) == 0 && (portRandoPoolWorldFinds() & PORT_FINDS_PIT) != 0;
    const int number = isHis ? atoi(location.name + sizeof(START) - 1) - 1 : -1;
    return number < 0 ? 0 : portOpenOn() ? portOpenDazzleItem(number) : portRandoPoolRunDazzleItem(number);
}

/** The shelves that sell one find before their stock, by the word of their item. */
struct ShelfFind {
    std::string area;
    int item, price, stock;
};
std::map<const void*, ShelfFind> s_Shelves;
// The shelves that a server's slot lets Mario buy from only once.
std::set<const void*> s_OnceShelves;
const ShelfFind* FindShelf(const void* word) {
    const auto found = s_Shelves.find(word);
    return found != s_Shelves.end() ? &found->second : nullptr;
}

// ---- the start ----

std::string s_Area;

/**
 * As Paper Cut does before its mods: the settings of the seeds and of Archipelago are read, and the seed of this run made.
 * The game's own data has to be there, since a seed uses only places this game has.
 */
const int FIRST_STAR = 0x72;  // the Diamond Star; the other six follow

bool Start() {
    static bool s_HasStarted = false;
    if (s_HasStarted || !CanRead() || portSettingsUserPath() == nullptr) {
        return s_HasStarted;
    }
    s_HasStarted = true;
    MakeWords();
    portModsSetGameWords(FindWords);
    ttyd_rando::setPlacesHere(IsHere);
    portApInit(portSettingsUserPath());
    return true;
}

features::EachFrame s_Frame([] {
    if (Start()) {
        portApFrame();
    }
});

}  // namespace

bool HasSeed() {
    if (!Start()) {
        return false;
    }
    // (made as the program begins, or never)
    static const bool s_HasSeed = [] {
        ttyd_rando::Options options;
        std::vector<ttyd_rando::Placement> placements;
        return portRandoRunSeed(options, placements);
    }();
    return s_HasSeed || pce_IsOpenWorld();
}

void ReadArea(const std::string& area) {
    if (!Start()) {
        return;
    }
    if (s_Area != area) {
        ForgetRemoteItems();
    }
    s_Area = area;
    if (HasSeed()) {
        // As freshly loaded: the game's own item in each word, and none where this game has no such place, which the seed's
        // writing leaves alone.
        for (int i = 0; i < static_cast<int>(std::size(kTtydApLocations)); i++) {
            const TtydApLocation& location = kTtydApLocations[i];
            const bool isHere = IsHere(location.id);
            for (int k = location.first; k < location.first + location.count; k++) {
                const TtydApTarget& target = GetTarget(k);
                if (IsWord(target) && area == target.area) {
                    WriteWord(target, target.price != 0 ? 0 : isHere ? GetOwnNumber(location) : -1);
                }
            }
        }
    }
    portApAreaLinked(s_Area.c_str());
}

const char* FindSeedItemName(int number, long long place) {
    // In an open world some of the GameCube game's unused numbers are partners.
    const char* const open = pce_IsOpenWorld() ? FindOpenItem(number, place) : nullptr;
    if (open != nullptr) {
        return open;
    }
    static std::set<std::string> s_Finds;  // (the names stay for whoever asked)
    if (number >= 0x149) {
        const std::string find = FindPoolItem(number);
        if (!find.empty() && wld::fld::item::GetData(find.c_str()) != nullptr) {
            return s_Finds.insert(find).first->c_str();
        }
    }
    return number == COINS || number == COIN  ? TEN_COINS  // (the seeds have coins only by the ten)
           : number == PORT_AP_ROM_BRIEFCASE ? FindItem(PORT_AP_BRIEFCASE_GAME)
                                             : FindItem(number);
}

namespace {

/** The number of the thing the seed has at a place: what its word says, or a server's client where the game has no such word. */
long long GetPlaced(const TtydApLocation& location, const char* area) {
    const TtydApTarget* const word = FindItemWord(location, area);
    const long long item = word != nullptr ? ReadWord(*word) : GetOwnNumber(location);
    if (location.vanilla >= 2 && location.vanilla <= 5) {
        return portOpenChestReward(location.vanilla) > 0 ? portOpenChestReward(location.vanilla) : GetServed(location);  // a black chest's word isn't its item
    }
    if (item == GetOwnNumber(location) || item <= 0) {
        const int served = GetServed(location);
        return served > 0 ? served : GetDazzle(location) > 0 ? GetDazzle(location) : GetOwnNumber(location);
    }
    return item;
}

/** Its name, or null for the place's own. The four locks of the fortress and the like have keys with other numbers here: the
 *  seed counts on the one it names. */
const char* GetPlacedName(const TtydApLocation& location, const std::string& own, const char* area) {
    const long long placed = GetPlaced(location, area);
    // (a second pair of Super Boots is the Ultra Boots: shown as what really comes; the hammers likewise)
    const long long item = placed > 0 ? portOpenProgressiveItem(static_cast<int>(placed)) : placed;
    if (item > 0 && item != GetOwnNumber(location)) {
        return FindSeedItemName(static_cast<int>(item), location.id);
    }
    const char* const name = FindItem(location.vanilla);
    const bool isOtherKey = name != nullptr && strncmp(name, "ITEM_KEY_AJI_", 13) == 0 && own != name;
    return isOtherKey ? name : nullptr;
}

const SceneFind* FindScene(const std::string& map, const std::string& own, int* index) {
    for (const auto& scene : s_Scenes) {
        const SceneFind& find = *scene.second;
        if (map == find.room && own == find.item && !pouch::g_Switch->getGswf(GetSceneFlag(scene.first).c_str()) &&
            (find.function == nullptr || IsInScript(find.function)) && (find.trouble == 0 || find.trouble == GetPaidTrouble())) {
            *index = scene.first;
            return &find;
        }
    }
    return nullptr;
}

}  // namespace

const char* GetSceneItem(const std::string& map, const std::string& own, std::string* flag, bool* isSold) {
    int index = 0;
    const SceneFind* const scene = HasSeed() ? FindScene(map, own, &index) : nullptr;
    if (scene == nullptr) {
        return nullptr;
    }
    *flag = GetSceneFlag(index);
    *isSold = scene->isSold;
    const char* const name = GetPlacedName(kTtydApLocations[index], own, map.substr(0, 3).c_str());
    return name != nullptr ? name : scene->item;
}

// ---- the Crystal Stars ----

namespace {

/** A star is handed over in the same scene at every chapter's end: whether what lies in its place is another thing. */
int FindStar(const char* id) {
    for (int chapter = 1; chapter <= 7; chapter++) {
        const char* const star = FindItem(FIRST_STAR + chapter - 1);
        if (star != nullptr && strcmp(star, id) == 0) {
            return chapter;
        }
    }
    return 0;
}

/** What lies where this chapter's star does instead of it, null for the star itself. `isHere`: that place is in this area. */
const char* GetStarGift(int chapter, bool* isHere) {
    const char* const own = HasSeed() ? FindItem(FIRST_STAR + chapter - 1) : nullptr;
    for (int i = 0; own != nullptr && i < static_cast<int>(std::size(kTtydApLocations)); i++) {
        const TtydApLocation& location = kTtydApLocations[i];
        if (location.vanilla == FIRST_STAR + chapter - 1 && location.gswType == 0 && s_Scenes.count(i) != 0) {
            *isHere = true;
            const char* const name = GetPlacedName(location, own, s_Area.c_str());
            return name != nullptr && strcmp(name, own) != 0 ? name : nullptr;
        }
    }
    return nullptr;
}

}  // namespace

const char* GetStarLine(const char* label) {
    static const char* const LINES[] = {"stg1_gon_33_18", "stg2_mri_e25_03", "stg3_tou_475", "stg4_jin_39", "stg5_dou_29_01", "stg6_pik_20", "stg7_aji_42_02"};
    for (int i = 0; i < 7; i++) {
        if (strcmp(label, LINES[i]) != 0) {
            continue;
        }
        bool isHere = false;
        const char* const gift = GetStarGift(i + 1, &isHere);
        if (gift != nullptr) {
            static const char LINE[] = "PCE_STAR_LINE";
            pce::features::SetText(LINE, ToGameText(portTrf("You got %s!", GetPoolItemName(gift).c_str())));
            return LINE;
        }
    }
    return label;
}

bool KeepsStar(int chapter) {
    bool isHere = false;
    return GetStarGift(chapter, &isHere) != nullptr;
}

bool TakeStar(const char* id) {
    static bool s_IsTaking = false;
    const int chapter = s_IsTaking || !HasSeed() ? 0 : FindStar(id);
    bool isHere = false;
    if (chapter == 0 || (IsInScript("evt_sub_starstone") && GetStarGift(chapter, &isHere) == nullptr && isHere)) {
        return false;  // its own scene does the rest
    }
    s_IsTaking = true;
    pouch::PouchData* const pouch = pouch::g_PouchData;
    if (pouch->checkItem(id) == 0) {
        pouch->getItem(id);
    }
    s_IsTaking = false;
    const u16 bit = static_cast<u16>(1 << chapter);
    if ((pouch->starStones & bit) == 0) {
        // Its Star Power comes with it, and room for one more star's.
        pouch->starStones |= bit;
        pouch->maxAp = static_cast<s16>(std::min<s32>(100 * __builtin_popcount(pouch->starStones), pouch::MAX_AP_MAX));
        pouch->ap = pouch->maxAp;
        fprintf(stderr, "[open] the Crystal Star of chapter %d\n", chapter);
    }
    return true;
}

const char* GetPartnerGift(int partner, std::string* flag) {
    const auto place = std::find_if(s_Partners.begin(), s_Partners.end(), [&](const auto& entry) { return entry.second == partner; });
    if (!HasSeed() || !pce_IsOpenWorld() || place == s_Partners.end()) {
        return nullptr;
    }
    const TtydApLocation& location = kTtydApLocations[place->first];
    *flag = GetSceneFlag(place->first);
    if (portApNativeOn()) {
        const long long id = portApNativePlaceOf(PORT_AP_PLACE_PARTNER, partner);
        const int item = id >= 0 ? portApNativePlaceItem(id) : 0;
        return item <= 0 || portApPartnerOfRom(item) == partner ? nullptr : FindSeedItemName(item, location.id);
    }
    const int item = portOpenPartnerReward(partner);
    return item == 0 || item == 0x1000 + partner ? nullptr : item >= 0x1000 ? GetPartnerItem(item - 0x1000) : FindSeedItemName(item, location.id);
}

const char* GetSeedItem(const std::string& map, const std::string& name, Spot::Table table) {
    const auto found = HasSeed() ? s_Spots.find(GetKey(map, name, table)) : s_Spots.end();
    if (found == s_Spots.end()) {
        return nullptr;
    }
    const AnySpot* const spot = s_Matches[found->second].spots.front();
    if (table == PLANT && pouch::g_Switch->getGswf(spot->flag.c_str())) {
        return nullptr;  // a bush goes on with its own
    }
    return GetPlacedName(kTtydApLocations[found->second], spot->item, s_Area.c_str());
}

bool GetSeedShelf(const std::string& map, const std::string& own, std::string* item, int* price, std::string* flag, bool* isSoldOut) {
    if (!HasSeed()) {
        return false;
    }
    if (own.compare(0, 20, "ITEM_KEY_LUIGI__BOOK") == 0) {
        // The next Super Luigi book takes the Mushroom's shelf: it waits until what the seed sells there but once is bought.
        return GetSeedShelf(map, "ITEM_USE_KINOKO", item, price, flag, isSoldOut) && *isSoldOut && !flag->empty();
    }
    for (int i = 0; i < static_cast<int>(std::size(kTtydApLocations)); i++) {
        const TtydApLocation& location = kTtydApLocations[i];
        const TtydApTarget* const word = (location.flags & TTYD_AP_SHOP) != 0 && IsSame(location.vanilla, own) && GetRoom(location) == map
                                             ? FindItemWord(location, s_Area.c_str())
                                             : nullptr;
        if (word == nullptr) {
            continue;
        }
        const TtydApTarget* const cost = FindItemWord(location, s_Area.c_str(), true);
        const bool isBought = pouch::g_Switch->getGswf(GetSceneFlag(i).c_str());
        long long now = ReadWord(*word);
        *price = cost != nullptr ? static_cast<int>(ReadWord(*cost)) : 0;
        flag->clear();
        *isSoldOut = true;
        const void* const shelf = static_cast<const char*>(FindWords(word->name)) + word->offset;
        if (const ShelfFind* const find = FindShelf(shelf)) {
            // Sold once; then the shelf goes on with its stock.
            now = isBought ? (find->stock > 0 ? find->stock : location.vanilla) : find->item;
            *price = isBought ? *price : find->price;
            *flag = isBought ? "" : GetSceneFlag(i);
        } else if (portApNativeOn() || portOpenApFile()) {
            // A check: its first sale is the place. What can be bought again stays, else the shop goes on with its own.
            *isSoldOut = now == PORT_AP_ROM_REMOTE || s_OnceShelves.count(shelf) != 0;
            now = isBought && *isSoldOut ? location.vanilla : now;
            *flag = isBought ? "" : GetSceneFlag(i);
        }
        const char* const name = now != location.vanilla && now > 0 ? FindSeedItemName(static_cast<int>(now), location.id) : nullptr;
        *item = name != nullptr ? name : own;
        return name != nullptr || !flag->empty();
    }
    return false;
}

const std::vector<const AnySpot*>& GetSeedSpots() { return s_AllSpots; }

namespace {

bool IsEmptied(int index) {
    if (pouch::g_Switch->getGswf(GetSceneFlag(index).c_str())) {
        return true;
    }
    if (s_Matches.count(index) == 0) {
        return false;
    }
    for (const AnySpot* spot : s_Matches[index].spots) {
        if (pouch::g_Switch->getGswf(spot->flag.c_str())) {
            return true;
        }
    }
    return false;
}

}  // namespace

bool IsPlaceFound(int index) { return HasPlace(index) && pouch::g_Switch != nullptr && IsEmptied(index); }

std::string GetPlaceName(int index) { return kTtydApLocations[index].name; }

bool IsPlaceEmptied(int flag) {
    const auto found = HasSeed() && pouch::g_Switch != nullptr ? s_ByFlag.find(flag) : s_ByFlag.end();
    return found != s_ByFlag.end() && std::any_of(found->second.begin(), found->second.end(), IsEmptied);
}

void SetPlaceEmptied(int flag, bool isEmptied) {
    const auto found = HasSeed() && pouch::g_Switch != nullptr ? s_ByFlag.find(flag) : s_ByFlag.end();
    if (found != s_ByFlag.end()) {
        for (int index : found->second) {
            pouch::g_Switch->setGswf(GetSceneFlag(index).c_str(), isEmptied);
        }
    }
}

int GetPlaceWord(int word) {
    int value = 0;
    const auto found = HasSeed() && pouch::g_Switch != nullptr ? s_ByWord.find(word) : s_ByWord.end();
    if (found != s_ByWord.end()) {
        for (int index : found->second) {
            value = std::max<int>(value, IsEmptied(index) ? kTtydApLocations[index].gswValue : 0);
        }
    }
    return value;
}

}  // namespace paper_cut
}  // namespace pce

extern "C" {

void portApShelfFind(const char* area, void* shelf, int, int item, int price, int stock) {
    pce::paper_cut::s_Shelves[shelf] = {area != nullptr ? area : "", item, price, stock};
}

void portApAreaListsReset(const char*) {
    pce::paper_cut::s_Shelves.clear();
    pce::paper_cut::s_OnceShelves.clear();
}

// Only the shelves ask for it: every other place gives its thing once by its own flag here.
void portApOnceAdd(const char*, const void* word, int, int, int) { pce::paper_cut::s_OnceShelves.insert(word); }

}  // extern "C"
