#include "seed.h"

#include <stdio.h>

#include <chrono>
#include <vector>

#include "encore/features.h"
#include "framework/settings.h"
#include "places.h"
#include "pouch/gsw_event.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "tool_kit/tools.h"
#include "wld/fld/gmap/gmap.h"
#include "wld/fld/manager.h"

namespace pce {
namespace randomizer {
namespace {

const char SEED_FILE[] = "randomizer_seed.txt";
const char VERSION_NAME[] = "PCE_RANDOMIZER";
const char POOLS_NAME[] = "PCE_RANDOMIZER_POOLS";
const char KEPT_NAME[] = "PCE_RANDOMIZER_KEPT";  // a number made of the words below; 0: no place is kept
const size_t SEED_WORDS = SEED_LENGTH / sizeof(s32);

struct Choice {
    const char* option;
    Pool pool;
};
const Choice CHOICES[] = {
    {"randomizer.badges", POOL_BADGES},
    {"randomizer.items", POOL_ITEMS},
    {"randomizer.star_pieces", POOL_STAR_PIECES},
    {"randomizer.shine_sprites", POOL_SHINE_SPRITES},
    {"randomizer.pit", POOL_PIT},
};

Game s_Game;
bool s_IsOn = false;
const Game* (*s_Source)() = nullptr;
int s_Version = 0;
s32 s_Kept = 0;

std::string GetSeedName(size_t word) { return "PCE_RANDOMIZER_SEED_" + std::to_string(word); }

/** The seed's text out of the save, four characters in each number. */
std::string ReadSavedSeed() {
    std::string seed;
    for (size_t word = 0; word < SEED_WORDS; word++) {
        const u32 value = static_cast<u32>(pouch::g_Switch->getGsw(GetSeedName(word).c_str()));
        for (int i = 0; i < 4; i++) {
            const char c = static_cast<char>(value >> (8 * i) & 0xff);
            if (c == '\0') {
                return seed;
            }
            seed += c;
        }
    }
    return seed;
}

void WriteSavedSeed(const std::string& seed) {
    for (size_t word = 0; word < SEED_WORDS; word++) {
        u32 value = 0;
        for (size_t i = 0; i < 4 && word * 4 + i < seed.size(); i++) {
            value |= static_cast<u32>(static_cast<u8>(seed[word * 4 + i])) << (8 * i);
        }
        pouch::g_Switch->setGsw(GetSeedName(word).c_str(), static_cast<s32>(value));
    }
}

std::string GetKeptName(size_t word) { return std::string(KEPT_NAME) + "_" + std::to_string(word); }

/** The places that keep their item, a bit each. */
std::vector<bool> ReadKept() {
    std::vector<bool> kept(GetTable().places.size());
    for (size_t i = 0; i < kept.size(); i++) {
        kept[i] = (static_cast<u32>(pouch::g_Switch->getGsw(GetKeptName(i / 32).c_str())) >> (i % 32) & 1) != 0;
    }
    return kept;
}

void WriteKept(const std::vector<bool>& kept) {
    std::string text;
    for (size_t start = 0; start < kept.size(); start += 32) {
        u32 value = 0;
        for (size_t i = start; i < kept.size() && i < start + 32; i++) {
            value |= static_cast<u32>(kept[i]) << (i % 32);
        }
        pouch::g_Switch->setGsw(GetKeptName(start / 32).c_str(), static_cast<s32>(value));
        text += std::to_string(value) + ",";
    }
    pouch::g_Switch->setGsw(KEPT_NAME, static_cast<s32>(GetNumber(text) | 1));
}

/** Whether the room that is loaded takes its data from `map`; the rooms of the Pit share those of one. */
bool IsLoaded(const std::string& map) {
    const wld::fld::gmap::MapData* room = wld::fld::g_Manager->m_MapData;
    for (const char* name : {room != nullptr ? room->m_MapId : nullptr, room != nullptr ? room->m_ObjVariant : nullptr, room != nullptr ? room->m_ItemVariant : nullptr}) {
        if (name != nullptr && map == name) {
            return true;
        }
    }
    return false;
}

std::string GetPlanFile(const std::string& id) { return "randomizer_plan_" + id + ".txt"; }

/** The plan the seed names; empty when it names none. False: it names one that isn't on this device. */
bool LoadPlan(const std::string& seed, Plan* plan) {
    plan->clear();
    const std::string id = GetSeedPlanId(seed);
    std::vector<std::string> lines;
    return id.empty() || (id.find_first_not_of("0123456789ABCDEF") == std::string::npos && tools::ReadLines(GetPlanFile(id), &lines) &&
                          !lines.empty() && ReadPlan(lines[0], plan) && GetPlanId(*plan) == id);
}

void WriteLog(const Game& game) {
    const Table& table = GetTable();
    std::vector<std::string> lines = {"Seed: " + WriteLink(game.options), std::to_string(game.result.shuffled) + " places, " + std::to_string(game.result.moved) + " with another item", ""};
    for (size_t i = 0; i < table.places.size(); i++) {
        if (game.result.isShuffled[i]) {
            lines.push_back(tools::ToUtf8(GetPlaceName(i)) + " = " + tools::ToUtf8(GetItemName(game.result.items[i])));
        }
    }
    tools::WriteLines("randomizer_log_" + GetSeedBase(game.options.seed) + ".txt", lines);
}

}  // namespace

const Game* GetGame() {
    if (!tools::IsInGame() || pouch::g_Switch == nullptr) {
        return nullptr;
    }
    if (const Game* game = s_Source != nullptr ? s_Source() : nullptr) {
        return game;
    }
    const int version = pouch::g_Switch->getGsw(VERSION_NAME);
    if (version == 0) {
        s_IsOn = false;
        s_Version = 0;
        return nullptr;
    }
    const unsigned pools = static_cast<unsigned>(pouch::g_Switch->getGsw(POOLS_NAME));
    const std::string seed = ReadSavedSeed();
    const s32 kept = pouch::g_Switch->getGsw(KEPT_NAME);
    if (s_Version != version || s_Kept != kept || s_Game.options.pools != pools || s_Game.options.seed != seed) {
        s_Version = version;
        s_Kept = kept;
        s_Game = Game();
        s_Game.options.pools = pools;
        s_Game.options.seed = seed;
        if (kept != 0) {
            s_Game.options.kept = ReadKept();
        }
        const bool hasPlan = LoadPlan(seed, &s_Game.options.plan);
        s_IsOn = version == VERSION && hasPlan;
        if (s_IsOn) {
            s_Game.result = Generate(GetTable().places, s_Game.options);
            s_IsOn = s_Game.result.error == ERROR_NONE;
        }
        fprintf(stderr, "[randomizer] file with seed %s, version %d: %s, %d places, %d changed\n", seed.c_str(), version,
                s_IsOn ? "on" : hasPlan ? "can't be made" : "its plan is missing", s_Game.result.shuffled, s_Game.result.moved);
    }
    return s_IsOn ? &s_Game : nullptr;
}

void SetSource(const Game* (*source)()) { s_Source = source; }

bool IsNewFile() {
    const pouch::GswEvent event;
    return event.CompareNo("STG0_02") <= 0;
}

Error StartGame(bool isRoomMade) {
    const Table& table = GetTable();
    Options options = GetNextOptions();
    // What was found would be lost at a place that is empty already, and what lies there now would be found twice.
    std::vector<bool> kept(table.places.size());
    bool isAnyKept = false;
    for (size_t i = 0; i < kept.size(); i++) {
        kept[i] = IsFound(i);
        isAnyKept |= kept[i];
    }
    for (const Spot& spot : table.spots) {
        if (isRoomMade && IsLoaded(spot.map)) {
            kept[spot.place] = isAnyKept = true;
        }
    }
    options.kept = kept;
    const Result result = Generate(table.places, options);
    if (result.error != ERROR_NONE) {
        fprintf(stderr, "[randomizer] no seed: %s\n", GetErrorLabel(result.error));
        return result.error;
    }
    if (isAnyKept) {
        WriteKept(kept);
    }
    pouch::g_Switch->setGsw(VERSION_NAME, VERSION);
    pouch::g_Switch->setGsw(POOLS_NAME, static_cast<s32>(options.pools));
    WriteSavedSeed(options.seed);
    // The next file gets another one, unless the player chooses this one again.
    SetNextSeed("");
    const Game* game = GetGame();
    if (game != nullptr && pce_GetOption("randomizer.log") != 0) {
        WriteLog(*game);
    }
    return ERROR_NONE;
}

Options GetNextOptions() {
    Options options;
    options.pools = 0;
    for (const Choice& choice : CHOICES) {
        options.pools |= pce_GetOption(choice.option) != 0 ? choice.pool : 0;
    }
    std::vector<std::string> lines;
    if (tools::ReadLines(SEED_FILE, &lines) && !lines.empty()) {
        options.seed = CleanSeed(lines[0]);
    }
    if (options.seed.empty()) {
        options.seed = MakeSeed(static_cast<uint64_t>(std::chrono::system_clock::now().time_since_epoch().count()));
        SetNextSeed(options.seed);
    }
    if (!LoadPlan(options.seed, &options.plan)) {
        options.seed = GetSeedBase(options.seed);
    }
    return options;
}

void SetNextSeed(const std::string& seed) { tools::WriteLines(SEED_FILE, {seed}); }

void SetNextPlan(const Plan& plan) {
    // Room for "~" and the plan's name.
    std::string seed = GetSeedBase(GetNextOptions().seed).substr(0, SEED_LENGTH - 9);
    if (!plan.empty()) {
        const std::string id = GetPlanId(plan);
        tools::WriteLines(GetPlanFile(id), {WritePlan(plan)});
        seed += "~" + id;
    }
    SetNextSeed(seed);
}

bool UseLink(const std::string& link) {
    Options options;
    if (!ReadLink(link, &options)) {
        return false;
    }
    if (options.plan.empty()) {
        SetNextSeed(options.seed);
    } else {
        SetNextSeed(GetSeedBase(options.seed));
        SetNextPlan(options.plan);
    }
    for (const Choice& choice : CHOICES) {
        features::SetSetting(choice.option, (options.pools & choice.pool) != 0);
    }
    return true;
}

const char* GetErrorLabel(Error error) {
    switch (error) {
    case ERROR_EMPTY:
        return "RANDOMIZER_ERROR_EMPTY";
    case ERROR_PLAN_PLACE:
        return "RANDOMIZER_ERROR_PLAN_PLACE";
    case ERROR_PLAN_ITEM:
        return "RANDOMIZER_ERROR_PLAN_ITEM";
    default:
        return "";
    }
}

bool IsFound(size_t place) { return pouch::g_Switch->getGswf(GetTable().places[place].flag.c_str()); }

int CountFound(const Game& game) {
    int count = 0;
    for (size_t i = 0; i < game.result.items.size(); i++) {
        count += game.result.isShuffled[i] && IsFound(i);
    }
    return count;
}

}  // namespace randomizer
}  // namespace pce
