// How the progress of the GameCube version becomes a save of this version.
//
// Carried over whole: Mario's and the partners' numbers, items, badges and which are worn, letters, star pieces, the
// story's place, and where Mario stood. The story's events have the same names in both versions (core's story_events.h).
// Flags and words have only a number there and only a name here: gamecube_tables.inc pairs those that are known to mean the
// same, about 1,070 flags, among them what was picked up, tattled, cooked and solved. A flag without a pair stays off,
// except those that the game's own scripts set once the story has passed a place: they follow the story.
//
// Not carried over: what the badge shops still have (they begin with a new stock), the records of the Pianta Parlor's
// games, the lottery, running time limits, and what a map remembers only until Mario leaves its area.
#include "convert.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include <algorithm>
#include <memory>

#include "mode_kit/kit.h"
#include "nn/nlib/MemoryStream.h"
#include "nn/os/os_Tick.h"
#include "pcc/story_events.h"
#include "pouch/gsw_event.h"
#include "pouch/pouch.h"
#include "pouch/serialize.h"
#include "pouch/switch.h"
#include "save/data/archive.h"
#include "save/data/pouch.h"
#include "snd/fnd/string_find.h"
#include "wld/fld/item/data.h"

namespace pouch {
extern __attribute__((visibility("hidden"))) snd::fnd::StringFind<s32> s_GswEventTable;  // script.cpp
}

namespace pce {
namespace import_saves {
namespace {

struct Pair {
    int number;
    const char* name;
};
struct StoryFlag {
    const char* event;
    const char* flag;
};
#include "gamecube_tables.inc"

/** The place of an event in this version's story, or -1. The game's own functions take only names that exist. */
s32 GetEventNumber(const char* name) {
    const s32* number = pouch::s_GswEventTable.Find(name);
    return number != nullptr ? *number : -1;
}

const char* FindItem(int number) {
    for (const Pair& item : ITEMS) {
        if (item.number == number) {
            // The game looks up what it holds without a check.
            return wld::fld::item::GetData(item.name) != nullptr ? item.name : pouch::ITEM_NULL;
        }
    }
    return pouch::ITEM_NULL;
}

s16 ToS16(int value, int from, int to) { return static_cast<s16>(std::min(std::max(value, from), to)); }

/** The items in their order, without places for those this version doesn't have. */
template <size_t N>
void FillItems(const std::vector<int>& from, std::string (&to)[N]) {
    size_t count = 0;
    for (const int number : from) {
        const char* item = FindItem(number);
        if (strcmp(item, pouch::ITEM_NULL) != 0 && count < N) {
            to[count++] = item;
        }
    }
}

void FillMario(const GameCubeFile& file, pouch::PouchData& pouch) {
    pouch.hp = ToS16(file.hp, 1, 999);
    pouch.maxHp = ToS16(file.maxHp, 1, 999);
    pouch.fp = ToS16(file.fp, 0, 999);
    pouch.maxFp = ToS16(file.maxFp, 0, 999);
    pouch.coin = ToS16(file.coins, 0, pouch::COIN_MAX);
    pouch.maxAp = ToS16(file.maxStarPower, 0, pouch::MAX_AP_MAX);
    pouch.ap = ToS16(file.starPower, 0, pouch.maxAp);
    pouch.audienceCount = file.audience >= 0.0f && file.audience <= 200.0f ? file.audience : 0.0f;
    pouch.starRank = ToS16(file.rank, 0, 3);
    pouch.level = ToS16(file.level, 1, 99);
    pouch.starStones = static_cast<u16>(file.stars & 0xff);
    pouch.maxHpBase = ToS16(file.baseMaxHp, 1, 999);
    pouch.maxFpBase = ToS16(file.baseMaxFp, 0, 999);
    pouch.maxBp = ToS16(file.maxBp, 0, 999);
    pouch.starPoint = ToS16(file.starPoints, 0, 99);
    pouch.starPiece = ToS16(file.starPieces, 0, 100);
    pouch.superCoin = ToS16(file.shineSprites, 0, 999);
    pouch.renzokuJumpRecord = static_cast<u16>(file.jumpRecord);
    pouch.shopPoint = static_cast<s16>(file.shopPoints);
    pouch.shopPointExchanged = file.shopRewards;
    pouch.majinaiCount = static_cast<u8>(file.charmCount);
    pouch.majinaiLeft = static_cast<s8>(file.charmTurns);
    pouch.majinaiEffect = static_cast<u8>(file.charmKind);

    FillItems(file.keyItems, pouch.keyItems);
    FillItems(file.items, pouch.haveItems);
    FillItems(file.storedItems, pouch.keepItems);
    // A worn badge has the same place in both lists.
    size_t count = 0;
    for (size_t i = 0; i < file.badges.size(); i++) {
        const char* badge = FindItem(file.badges[i]);
        if (strcmp(badge, pouch::ITEM_NULL) != 0 && count < static_cast<size_t>(pouch::BADGE_COUNT)) {
            pouch.haveBadges[count] = badge;
            if (file.wornBadges[i] == file.badges[i]) {
                pouch.equipBadges[count] = badge;
            }
            count++;
        }
    }
    count = 0;
    for (const GameCubeFile::Letter& letter : file.letters) {
        const char* mail = letter.number < 44 ? MAILS[letter.number] : nullptr;
        if (mail != nullptr) {
            pouch.mails[count] = mail;
            pouch.mailOpen[count] = letter.opened;
            pouch.mailLook[count] = letter.opened;
            count++;
        }
    }
    // The boots and hammers are items; their levels follow.
    pouch.getBootsLv();
    pouch.getHammerLv();
}

void FillParty(const GameCubeFile& file, pouch::PouchData& pouch) {
    for (size_t i = 1; i < static_cast<size_t>(pouch::PARTY_COUNT); i++) {
        const GameCubePartner& from = file.party[i];
        pouch::PouchParty& to = pouch.party[i];
        to.joined = from.joined;
        to.away = from.away;
        to.color = static_cast<u8>(from.color <= pouch::PARTY_COLOR_WHITE ? from.color : 0);
        to.hp = ToS16(from.hp, 0, 999);
        to.lv = ToS16(from.level, 0, pouch::PARTY_LV_MAX);
    }
    if (file.partner > 0 && file.partner < pouch::PARTY_COUNT && pouch.party[file.partner].joined) {
        pouch.followingParty = file.partner;
    }
    // Whole letters only, as many as there is room for.
    std::string name = file.yoshi;
    if (name.size() >= static_cast<size_t>(pouch::YOSHI_NAME_LENGTH)) {
        size_t size = pouch::YOSHI_NAME_LENGTH - 1;
        while (size > 0 && (static_cast<unsigned char>(name[size]) & 0xc0) == 0x80) {
            size--;
        }
        name.resize(size);
    }
    if (!name.empty()) {
        pouch.setYoshiName(name.c_str(), false);
    }
}

void FillStory(const GameCubeFile& file, pouch::PouchData& pouch) {
    snprintf(pouch.gswEvent, sizeof(pouch.gswEvent), "%s", FindEvent(file.story));
    pouch::Switch* flags = pouch::g_Switch;
    const s32 story = GetEventNumber(pouch.gswEvent);
    for (const StoryFlag& flag : STORY_FLAGS) {
        const s32 event = GetEventNumber(flag.event);
        if (event >= 0 && event < story) {
            flags->setGswf(flag.flag, true);
        }
    }
    for (const Pair& flag : FLAGS) {
        if (file.GetFlag(flag.number)) {
            flags->setGswf(flag.name, true);
        }
    }
    for (const Pair& word : WORDS) {
        if (const int value = file.GetWord(word.number)) {
            flags->setGsw(word.name, value);
        }
    }
}

/** Rooms of the GameCube version that aren't in this one, and the way into the room next to each. */
const struct Gone {
    const char* map;
    const char* next;
    const char* entrance;
} GONE[] = {
    {"tik_09", "tik_06", "e_bero"},   {"tik_10", "tik_06", "e_bero"},   {"tik_14", "tik_06", "e_bero"},
    {"tik_16", "tik_22", "e_bero_1"}, {"tik_17", "tik_22", "w_bero_1"}, {"rsh_08", "rsh_01", "w_bero"},
};

void FillPlace(const GameCubeFile& file, pouch::PouchData& pouch) {
    for (const Gone& room : GONE) {
        if (file.map == room.map) {
            pouch.mapName = room.next;
            pouch.beroName = room.entrance;
            return;
        }
    }
    pouch.mapName = file.map;
    // A place instead of an entrance's name begins with a star. The GameCube version doesn't keep which way Mario looked: to
    // the right.
    const math::Vec3 at = modes::ToRoom(file.map, file.x, file.y, file.z);
    char place[64];
    snprintf(place, sizeof(place), "*%.2f,%.2f,%.2f,90.00", at.get_x(), at.get_y(), at.get_z());
    pouch.beroName = place;
}

void FillTimes(const GameCubeFile& file, pouch::PouchData& pouch) {
    const double seconds = file.seconds >= 0.0 && file.seconds < 4e7 ? file.seconds : 0.0;
    pouch.playTime = static_cast<s64>(seconds * static_cast<double>(nn::os::GetSystemTickFrequency()));
    // The console's clock shows the player's own time and counts from the year 2000.
    const time_t saved = static_cast<time_t>(file.saveTime + 946684800);
    if (const tm* date = gmtime(&saved)) {
        pouch.year = static_cast<u16>(date->tm_year + 1900);
        pouch.month = static_cast<u8>(date->tm_mon + 1);
        pouch.day = static_cast<u8>(date->tm_mday);
        pouch.hour = static_cast<u8>(date->tm_hour);
        pouch.minute = static_cast<u8>(date->tm_min);
        pouch.second = static_cast<u8>(date->tm_sec);
    }
}

std::string WritePouch() {
    std::vector<u8> buffer(save::data::Pouch::BUFFER_SIZE);
    nn::nlib::MemoryOutputStream stream(buffer.data(), buffer.size());
    save::data::JsonWriter writer;
    writer.m_Generator = new save::data::JsonWriter::Generator();
    const nn::nlib::msgpack::JsonStreamGeneratorSettings settings = {0x100};
    writer.m_Generator->Init(settings);
    writer.m_Generator->Open(&stream);
    writer.writeRoot(*pouch::g_PouchData);
    if (writer.m_Generator->GetErrorValue() != 0) {
        return "";
    }
    return std::string(reinterpret_cast<const char*>(buffer.data()), static_cast<size_t>(stream.Pos()));
}

}  // namespace

const char* FindEvent(int story) {
    // The GameCube version's numbers have a few gaps: the event before one counts.
    const char* name = pcc::story::STORY_EVENTS[0].name;
    for (const pcc::story::StoryEvent& event : pcc::story::STORY_EVENTS) {
        if (event.number > story) {
            break;
        }
        name = event.name;
    }
    return name;
}

bool HasMap(const GameCubeFile& file) {
    const auto isPlace = [](float value) { return std::isfinite(value) && fabsf(value) < 100000.0f; };
    const bool isGone = std::any_of(std::begin(GONE), std::end(GONE), [&](const Gone& room) { return file.map == room.map; });
    return (isGone || std::any_of(std::begin(MAPS), std::end(MAPS), [&](const char* map) { return file.map == map; })) &&
           isPlace(file.x) && isPlace(file.y) && isPlace(file.z);
}

std::string ConvertFile(const GameCubeFile& file, std::string* map, std::string* place) {
    if (file.state != GameCubeFile::GOOD || !HasMap(file) || GetEventNumber(FindEvent(file.story)) < 0) {
        return "";
    }
    pouch::PouchData& pouch = *pouch::g_PouchData;
    const std::unique_ptr<pouch::PouchData> ownPouch(new pouch::PouchData);
    const std::unique_ptr<pouch::Switch> ownFlags(new pouch::Switch);
    *ownPouch = pouch;
    *ownFlags = *pouch::g_Switch;

    pouch.initGame("GAMESTART", false);
    pouch.initStatus();  // without what a new game gives Mario
    FillMario(file, pouch);
    FillParty(file, pouch);
    FillStory(file, pouch);
    FillPlace(file, pouch);
    if (map != nullptr && place != nullptr) {
        *map = pouch.mapName;
        *place = pouch.beroName;
    }
    FillTimes(file, pouch);
    pouch.koopaWork.coin = static_cast<u8>(file.bowserCoins);
    pouch.koopaWork.score = file.bowserScore;
    pouch.yuugijouWork.monteKeep = std::max(file.parlorKept, 0);
    pouch.yuugijouWork.monte = std::max(file.parlorTokens, 0);
    // Badges cost and give what they do in this version, and partners have its HP.
    pouch.reviseMarioParam();
    pouch.revisePartyParam();
    const std::string text = WritePouch();

    pouch = *ownPouch;
    *pouch::g_Switch = *ownFlags;
    return text;
}

}  // namespace import_saves
}  // namespace pce
