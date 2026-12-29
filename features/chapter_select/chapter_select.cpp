// Paper Cut's Chapter select (extern/paper_cut/include/port/playmodes.h) in this game: puts the story back to where a chapter
// begins, clears what happened on its maps, and ends when the story has reached the chapter's end. The framework puts the
// player's file back; what his own Mario won stays with him, as on the GameCube (port/src/aurora/chapters_aurora.c, whose
// numbers and records these are). The clock over the game and the rows are Paper Cut's own.
#include <limits.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <chrono>
#include <string>
#include <vector>

#include "../framework/kit.h"
#include "../framework/mode.h"
#include "../mode_kit/kit.h"
#include "../paper_cut/runs_start.h"
#include "encore/steady.h"
#include "port/chapter_records.h"
#include "port/pause_forms.h"
#include "port/playbill.h"
#include "port/results.h"
#include "port/tr.h"
#include "port/ui_kit.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "../save_states/state.h"
#include "wld/fld/manager.h"

namespace pce {
namespace {

using namespace modes;

const char MODE[] = "chapter_select";

/** What a first adventure has when the chapter begins. */
struct Kit {
    int level, hp, fp, bp;
    int boots, hammer;
    int curses;  // how many of CURSES
    int rank;
    const char* items[5];
    const char* badges[3];
    int minutes;  // a good time with this kit
};

struct Chapter {
    const char* begin;  // the last story event before it
    const char* end;
    const char* areas;  // the areas whose maps begin anew
    int partners;       // how many of PARTNERS have joined
    const char* splits[PORT_CHAPTER_SPLITS];  // the story events that end its sections (portChapterSplitName has their names)
    Kit kit;
};

const int PARTNERS[] = {pouch::PARTY_CHRISTINE, pouch::PARTY_NOKOTARO, pouch::PARTY_CLOUD, pouch::PARTY_YOSHI, pouch::PARTY_VIVIAN, pouch::PARTY_BARREL};
const char* const CURSES[] = {"ITEM_KEY_PLANE", "ITEM_KEY_SLIT", "ITEM_KEY_ROLL", "ITEM_KEY_SHIP"};
const char* const STARS[] = {"ITEM_KEY_DIAMOND_STAR", "ITEM_KEY_EMERALDSTAR", "ITEM_KEY_GOLD_STAR", "ITEM_KEY_RUBYSTAR",
                             "ITEM_KEY_SAPPHIRESTAR", "ITEM_KEY_GARNETSTAR", "ITEM_KEY_CRYSTAL_STAR"};

#define MUSHROOM "ITEM_USE_KINOKO"
#define SUPER "ITEM_USE_SUPER_KINOKO"
#define ULTRA "ITEM_USE_ULTRA_KINOKO"
#define LIFE "ITEM_USE_KINKYUU_KINOKO"
#define HONEY "ITEM_USE_HONEY_SYRUP"
#define MAPLE "ITEM_USE_MAPLE_SYRUP"
#define JELLY "ITEM_USE_ROYAL_JELLY"
#define FIRE "ITEM_USE_FIRE_FLOWER"
#define SMASH "ITEM_BADGE_GATSUN_NAGURI"
#define MULTI "ITEM_BADGE_TUGITUGI_JUMP"
#define POWER "ITEM_BADGE_GATSUN_JUMP"

const Chapter CHAPTERS[] = {
    {"STG0_END", "STG1_END", "GON NOK HEI", 1,
     {"STG1_01a", "STG1_07", "STG1_09", "STG1_17", "STG1_30"},
     {1, 10, 5, 3, 1, 1, 1, 0, {MUSHROOM, MUSHROOM, FIRE}, {}, 80}},
    {"STG1_END", "STG2_END", "WIN MRI", 2,
     {"STG2_03", "STG2_09", "STG2_19", "STG2_21_03", "STG2_25"},
     {6, 15, 10, 12, 1, 1, 2, 0, {MUSHROOM, MUSHROOM, HONEY, FIRE}, {SMASH}, 130}},
    {"STG2_END", "STG3_END", "TOU", 3,
     {"STG3_06", "STG3_20_01", "STG3_30", "STG3_33", "STG3_34"},
     {9, 20, 15, 15, 2, 1, 2, 0, {SUPER, MUSHROOM, MUSHROOM, HONEY, FIRE}, {SMASH, MULTI}, 95}},
    {"STG3_END", "STG4_END", "USU GRA JIN", 4,
     {"STG4_03", "STG4_08", "STG4_13", "STG4_15_03", "STG4_33"},
     {10, 25, 20, 12, 2, 2, 2, 1, {SUPER, SUPER, MUSHROOM, HONEY, FIRE}, {SMASH, MULTI}, 100}},
    {"STG4_END", "STG5_END", "DOU MUJ", 5,
     {"STG5_11", "STG5_18_01", "STG5_19_01", "STG5_33", "STG5_43"},
     {12, 30, 25, 12, 2, 2, 3, 1, {SUPER, SUPER, MAPLE, HONEY, FIRE}, {SMASH, MULTI, POWER}, 85}},
    {"STG5_END", "STG6_END", "PIK RSH EKI HOM", 6,
     {"STG6_20", "STG6_27", "STG6_44", "STG6_49", "STG6_53"},
     {14, 30, 25, 18, 2, 2, 4, 1, {SUPER, SUPER, MAPLE, MAPLE, FIRE}, {SMASH, MULTI, POWER}, 90}},
    {"STG6_END", "STG7_END", "BOM MOO AJI", 6,
     {"STG7_01", "STG7_06", "STG7_08", "STG7_20", "STG7_52"},
     {20, 35, 30, 30, 3, 3, 4, 1, {ULTRA, SUPER, SUPER, MAPLE, JELLY}, {SMASH, MULTI, POWER}, 75}},
    {"STG7_END", "STG8_END", "LAS", 6,
     {"STG8_04", "STG8_08", "STG8_14_01", "STG8_15", "STG8_16"},
     {24, 50, 45, 24, 3, 3, 4, 1, {ULTRA, ULTRA, LIFE, JELLY, MAPLE}, {SMASH, MULTI, POWER}, 60}},
};
const int CHAPTER_COUNT = sizeof(CHAPTERS) / sizeof(CHAPTERS[0]);
static_assert(CHAPTER_COUNT == PORT_CHAPTERS, "the chapters are Paper Cut's");

// As the title cards of the GameCube game give them, which Paper Cut has in every language.
const char* const NAMES[PORT_CHAPTERS] = {
    "Chapter 1: Castle and Dragon",      "Chapter 2: The Great Boggly Tree", "Chapter 3: Of Glitz and Glory",
    "Chapter 4: For Pigs the Bell Tolls", "Chapter 5: The Key to Pirates",    "Chapter 6: 3 Days of Excess",
    "Chapter 7: Mario Shoots the Moon",  "Chapter 8: The Thousand-Year Door",
};
const char* const STAMP_NAMES[PORT_CHAPTER_STAMPS] = {"Curtain call", "Star Pieces", "Shine Sprites", "No Game Over", "Stage kit", "Encore"};

std::string GetFlagName(const char* start, int number) {
    char name[40];
    snprintf(name, sizeof(name), "%s%02d", start, number);
    return name;
}

// The Star Pieces and Shine Sprites of each chapter, by the numbers in the names of their flags: the first and the last.
struct Finds {
    int pieces[2], shines[2];
    const char* piece;  // one more, whose flag has a name of its own
};
const Finds FINDS[CHAPTER_COUNT] = {
    {{31, 40}, {13, 15}, nullptr}, {{41, 50}, {16, 20}, nullptr}, {{51, 60}, {21, 22}, "GSWF_TOU_05_ITEM_02"}, {{61, 70}, {23, 26}, nullptr},
    {{71, 80}, {27, 33}, nullptr}, {{81, 90}, {34, 39}, nullptr}, {{91, 99}, {40, 41}, nullptr},               {{1, 0}, {1, 0}, nullptr},
};
const int PIECES = 100, SHINES = 42;

std::string GetPieceFlag(int number) { return GetFlagName("GSWF_STARPIECE_", number); }
std::string GetShineFlag(int number) { return GetFlagName("GSWF_SHINE_", number); }

std::vector<std::string> GetPieceFlags(int chapter) {
    std::vector<std::string> flags;
    for (int i = FINDS[chapter].pieces[0]; i <= FINDS[chapter].pieces[1]; i++) {
        flags.push_back(GetPieceFlag(i));
    }
    if (FINDS[chapter].piece != nullptr) {
        flags.push_back(FINDS[chapter].piece);
    }
    return flags;
}
std::vector<std::string> GetShineFlags(int chapter) {
    std::vector<std::string> flags;
    for (int i = FINDS[chapter].shines[0]; i <= FINDS[chapter].shines[1]; i++) {
        flags.push_back(GetShineFlag(i));
    }
    return flags;
}
int CountSet(const std::vector<std::string>& flags) {
    return static_cast<int>(std::count_if(flags.begin(), flags.end(), [](const std::string& flag) { return pouch::g_Switch->getGswf(flag.c_str()); }));
}

/** The chapter that is being played. */
struct Run {
    int chapter = -1;
    int kit = PORT_CHAPTER_KIT_FILE;
    bool isV2 = false;
    int split = 0;
    unsigned splits[PORT_CHAPTER_SPLITS] = {};
    int battles = 0, gameOvers = 0;
    bool isOver = false, isDone = false;
    std::chrono::steady_clock::time_point start;
    // What his own Mario has at the end, for his file: the framework puts all of that back.
    std::vector<std::string> foundPieces, foundShines;  // the flags that are set
    std::vector<std::string> clearedPieces, clearedShines;
    bool isKept = true;     // what his own Mario wins goes into the file
    std::string fileMark;   // what the player's file had when the chapter began
};
Run s_Run;
pouch::PouchData s_Won;
PortChapterResult s_Result;
bool s_IsEndNew = false;
int s_AskedChapter = -1, s_AskedKit = PORT_CHAPTER_KIT_FILE;  // what the mode begins with
int s_Kit = PORT_CHAPTER_KIT_FILE;                            // of the next start
unsigned s_SplitSerial = 0;
int s_SplitIndex = 0, s_SplitDelta = INT_MIN;
int s_ResultCount = 0, s_ResultChapter = 0;
unsigned long long s_ResultTime = 0;

/** The time now: in a run that is recorded or played again it is counted in the game's steps. */
std::chrono::steady_clock::time_point GetNow() {
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    return std::chrono::steady_clock::time_point(
        std::chrono::milliseconds(pce_GetSteadyMilliseconds(std::chrono::duration_cast<std::chrono::milliseconds>(now).count())));
}

unsigned long long GetMilliseconds() {
    return static_cast<unsigned long long>(
        std::chrono::duration_cast<std::chrono::milliseconds>(GetNow() - s_Run.start).count());
}
/** The records are in the GameCube game's frames, 60 a second. */
unsigned GetFrames() { return static_cast<unsigned>(GetMilliseconds() * 60 / 1000); }

/** Whether a name such as "GSWF_GON_..." or "gon_01" belongs to one of the areas. */
bool IsOfAreas(const std::string& name, const std::string& areas) {
    std::string upper = name;
    std::transform(upper.begin(), upper.end(), upper.begin(), [](unsigned char c) { return static_cast<char>(toupper(c)); });
    for (const char* start : {"GSWF_", "GSW_"}) {
        if (upper.compare(0, strlen(start), start) == 0) {
            upper = upper.substr(strlen(start));
            break;
        }
    }
    for (size_t at = 0; at < areas.size(); at += 4) {
        if (upper.size() > 3 && upper.compare(0, 3, areas, at, 3) == 0 && upper[3] == '_') {
            return true;
        }
    }
    return false;
}

void ClearAreas(const std::string& areas) {
    pouch::Switch* flags = pouch::g_Switch;
    std::vector<std::string> names;
    for (const auto& flag : flags->m_Gswf) {
        if (IsOfAreas(flag.first.c_str(), areas)) {
            names.push_back(flag.first.c_str());
        }
    }
    for (const std::string& name : names) {
        flags->setGswf(name.c_str(), false);
    }
    names.clear();
    for (const auto& word : flags->m_Gsw) {
        if (IsOfAreas(word.first.c_str(), areas)) {
            names.push_back(word.first.c_str());
        }
    }
    for (const std::string& name : names) {
        flags->setGsw(name.c_str(), 0);
    }
    names.clear();
    for (const auto& group : flags->m_Lsw) {
        names.push_back(group.first.c_str());
    }
    for (const auto& group : flags->m_Lswf) {
        names.push_back(group.first.c_str());
    }
    for (const std::string& name : names) {
        if (IsOfAreas(name, areas)) {
            flags->clearGroup(name.c_str());
        }
    }
}

void DropItem(const char* id) {
    for (int i = 0; i < 100 && pouch::g_PouchData->checkItem(id) != 0; i++) {
        if (!pouch::g_PouchData->removeItem(id)) {
            return;
        }
    }
}
void SetItem(const char* id, bool isWanted) {
    if (!isWanted) {
        DropItem(id);
    } else if (pouch::g_PouchData->checkItem(id) == 0) {
        pouch::g_PouchData->getItem(id);
    }
}

void SetPartners(int count) {
    pouch::PouchData* pouch = pouch::g_PouchData;
    for (int i = 0; i < static_cast<int>(sizeof(PARTNERS) / sizeof(PARTNERS[0])); i++) {
        pouch->party[PARTNERS[i]].joined = i < count;
        pouch->party[PARTNERS[i]].away = false;
    }
    if (pouch->followingParty != 0 && !pouch->party[pouch->followingParty].joined) {
        pouch->followingParty = pouch::PARTY_CHRISTINE;
    }
}

void WearKit(int number) {
    const Kit& kit = CHAPTERS[number].kit;
    pouch::PouchData* pouch = pouch::g_PouchData;
    pouch->level = static_cast<s16>(kit.level);
    pouch->starPoint = 0;
    pouch->maxHpBase = static_cast<s16>(kit.hp);
    pouch->maxFpBase = static_cast<s16>(kit.fp);
    pouch->maxBp = static_cast<s16>(kit.bp);
    pouch->coin = 100;
    for (std::string& item : pouch->haveItems) {
        item = pouch::ITEM_NULL;
    }
    for (std::string& badge : pouch->haveBadges) {
        badge = pouch::ITEM_NULL;
    }
    for (std::string& badge : pouch->equipBadges) {
        badge = pouch::ITEM_NULL;
    }
    for (const char* item : kit.items) {
        if (item != nullptr) {
            pouch->getItem(item);
        }
    }
    for (const char* badge : kit.badges) {
        // (the newest is always the first in the list)
        if (badge != nullptr && pouch->getItem(badge)) {
            pouch->equipBadgeIndex(0);
        }
    }
    SetItem("ITEM_KEY_BOOTS_LV1", true);
    SetItem("ITEM_KEY_BOOTS_LV2", kit.boots >= 2);
    SetItem("ITEM_KEY_BELLOWS", kit.boots >= 3);
    SetItem("ITEM_KEY_HAMMER_LV1", true);
    SetItem("ITEM_KEY_KAITEN_HAMMER", kit.hammer >= 2);
    SetItem("ITEM_KEY_HAMMER_LV3", kit.hammer >= 3);
    pouch->getBootsLv();
    pouch->getHammerLv();
    for (int i = 0; i < 4; i++) {
        SetItem(CURSES[i], i < kit.curses);
    }
    for (pouch::PouchParty& partner : pouch->party) {
        partner.lv = static_cast<s16>(kit.rank);
    }
    pouch->party[pouch::PARTY_CHUCHULINA].joined = false;
}

void Prepare(int number, bool isKit) {
    const Chapter& chapter = CHAPTERS[number];
    pouch::PouchData* pouch = pouch::g_PouchData;
    ClearAreas(chapter.areas);
    SetStory(FindStory(chapter.begin));
    SetPartners(chapter.partners);
    if (isKit) {
        WearKit(number);
    }
    // The Crystal Stars of this chapter and the later ones are still to be found. The lowest bit and the first 100 of
    // the Star Power are the Magical Map's, which Mario has since the prologue.
    pouch->starStones = static_cast<u16>((1 << (number + 1)) - 1);
    pouch->maxAp = static_cast<s16>(100 * (number + 1));
    for (int i = 0; i < 7; i++) {
        SetItem(STARS[i], i < number);
    }
    pouch->reviseMarioParam();
    pouch->revisePartyParam();
    pouch->ap = isKit ? 0 : std::min(pouch->ap, pouch->maxAp);
    if (isKit) {
        pouch->hp = pouch->maxHp;
        pouch->fp = pouch->maxFp;
        for (pouch::PouchParty& partner : pouch->party) {
            partner.hp = partner.maxHp;
        }
    }
}

/** Star Pieces or Shine Sprites found in the chapter: set at its end, and not in the file, or cleared for the chapter. */
int CountFound(const std::vector<std::string>& set, const std::vector<std::string>& cleared) {
    return static_cast<int>(std::count_if(set.begin(), set.end(), [&cleared](const std::string& flag) {
        return !pouch::g_Switch->getGswf(flag.c_str()) || std::find(cleared.begin(), cleared.end(), flag) != cleared.end();
    }));
}

/** The levels, items, badges and coins that his own Mario has now go into the player's file, which is back. */
void KeepGains() {
    pouch::PouchData* file = pouch::g_PouchData;
    const pouch::PouchData& won = s_Won;
    file->level = won.level;
    file->starPoint = won.starPoint;
    file->maxHpBase = won.maxHpBase;
    file->maxFpBase = won.maxFpBase;
    file->maxBp = won.maxBp;
    file->starRank = won.starRank;
    file->coin = won.coin;
    std::copy(std::begin(won.haveItems), std::end(won.haveItems), std::begin(file->haveItems));
    std::copy(std::begin(won.keepItems), std::end(won.keepItems), std::begin(file->keepItems));
    std::copy(std::begin(won.haveBadges), std::end(won.haveBadges), std::begin(file->haveBadges));
    std::copy(std::begin(won.equipBadges), std::end(won.equipBadges), std::begin(file->equipBadges));
    std::copy(std::begin(won.newBadge), std::end(won.newBadge), std::begin(file->newBadge));
    for (int i = 0; i < pouch::PARTY_COUNT; i++) {
        file->party[i].lv = std::max(file->party[i].lv, won.party[i].lv);
    }
    // The finds of the chapter go, since their flags are the file's again. What was spent on a rank or a badge stays spent.
    const auto getLeft = [](s16 now, int found, s16 before) { return static_cast<s16>(std::clamp<int>(now - found, 0, before)); };
    file->starPiece = getLeft(won.starPiece, CountFound(s_Run.foundPieces, s_Run.clearedPieces), file->starPiece);
    file->superCoin = getLeft(won.superCoin, CountFound(s_Run.foundShines, s_Run.clearedShines), file->superCoin);
    file->reviseMarioParam();
    file->revisePartyParam();
    file->hp = std::clamp<s16>(won.hp, 1, file->maxHp);
    file->fp = std::clamp<s16>(won.fp, 0, file->maxFp);
    file->ap = std::min(file->ap, file->maxAp);
}

// ---------------------------------------------------------------------------------------------------------------------
// The bookmark: what a save block writes while a chapter is played again. The player's own save isn't touched; the same
// chapter, chosen again, goes on from there, after a Game Over too.
// ---------------------------------------------------------------------------------------------------------------------

/** One bookmark for each save file. */
std::string GetBookmarkFile() { return "chapter_bookmark_" + std::to_string(pouch::g_PouchData->config.saveSlot) + ".txt"; }

/** What the file has that a chapter changes at its end, as a short text: it says whether the file has been played since. */
std::string GetFileMark() {
    const pouch::PouchData& file = *pouch::g_PouchData;
    std::string all;
    for (int number : {int(file.level), int(file.starPoint), int(file.maxHpBase), int(file.maxFpBase), int(file.maxBp), int(file.starRank),
                       int(file.coin), int(file.starPiece), int(file.superCoin)}) {
        all += std::to_string(number) + " ";
    }
    const auto add = [&all](const auto& names) {
        for (const auto& name : names) {
            all += std::string(name.c_str()) + " ";
        }
    };
    add(file.haveItems);
    add(file.keepItems);
    add(file.haveBadges);
    add(file.equipBadges);
    for (const pouch::PouchParty& partner : file.party) {
        all += std::to_string(partner.lv) + " ";
    }
    unsigned long long hash = 14695981039346656037ull;
    for (char c : all) {
        hash = (hash ^ static_cast<unsigned char>(c)) * 1099511628211ull;
    }
    return std::to_string(hash);
}

struct Bookmark {
    int chapter = -1, kit = 0, isV2 = 0, split = 0, battles = 0;
    unsigned long long time = 0;
    unsigned splits[PORT_CHAPTER_SPLITS] = {};
    std::string fileMarks;  // the player's file as it may be when his own Mario's winnings still fit it
    states::State state;
};

const char BOOKMARK[] = "PCEBOOKMARK1";

void WriteBookmark(const std::string& place) {
    states::State state;
    state.document = states::WritePouch();
    if (state.isEmpty()) {
        return;
    }
    state.map = pouch::g_PouchData->mapName;
    state.place = place;
    state.slot = pouch::g_PouchData->config.saveSlot;
    std::string numbers = std::to_string(s_Run.chapter) + " " + std::to_string(s_Run.kit) + " " + std::to_string(s_Run.isV2 ? 1 : 0) + " " +
                          std::to_string(s_Run.split) + " " + std::to_string(s_Run.battles) + " " + std::to_string(GetMilliseconds());
    for (unsigned split : s_Run.splits) {
        numbers += " " + std::to_string(split);
    }
    // (the state's text has lines of its own)
    const bool isGood = features::WriteLines(GetBookmarkFile(), {BOOKMARK, numbers, s_Run.isKept ? s_Run.fileMark : "-", states::Write(state, "chapter")});
    fprintf(stderr, "[mode] chapter %d: bookmark on %s at %s %s\n", s_Run.chapter + 1, state.map.c_str(), state.place.c_str(), isGood ? "written" : "failed");
    ShowNotice(GetText(isGood ? "CHAPTER_SELECT_SAVED" : "CHAPTER_SELECT_NOT_SAVED"));
}

/** The bookmark of the file in play in this chapter, or for -1 in any. */
bool ReadBookmark(int chapter, Bookmark* bookmark) {
    const std::vector<std::string> lines = features::ReadLines(GetBookmarkFile());
    if (lines.size() < 4 || lines[0] != BOOKMARK) {
        return false;
    }
    int read = 0;
    const char* at = lines[1].c_str();
    if (sscanf(at, "%d %d %d %d %d %llu%n", &bookmark->chapter, &bookmark->kit, &bookmark->isV2, &bookmark->split, &bookmark->battles, &bookmark->time,
               &read) != 6 ||
        bookmark->chapter < 0 || bookmark->chapter >= PORT_CHAPTERS || (chapter >= 0 && bookmark->chapter != chapter) || bookmark->split < 0 || bookmark->split > PORT_CHAPTER_SPLITS) {
        return false;
    }
    for (unsigned& split : bookmark->splits) {
        int length = 0;
        at += read;
        if (sscanf(at, " %u%n", &split, &length) != 1) {
            return false;
        }
        read = length;
    }
    bookmark->fileMarks = lines[2];
    std::string text, name;
    for (size_t i = 3; i < lines.size(); i++) {
        text += (i > 3 ? "\n" : "") + lines[i];
    }
    return states::Read(text, &bookmark->state, &name) && states::HasMap(bookmark->state.map);
}

/** The chapter was left, and what was won until then is in the player's file: the bookmark fits the file as it is now, too. */
void MarkFileAgain() {
    std::vector<std::string> lines = features::ReadLines(GetBookmarkFile());
    if (lines.size() >= 4 && lines[2].find(s_Run.fileMark) != std::string::npos) {
        lines[2] = s_Run.fileMark + " " + GetFileMark();
        features::WriteLines(GetBookmarkFile(), lines);
    }
}

/** Whether a save block has been used: it leaves the place where Mario stands as the way into the map, which is taken away here. */
void WatchSaveBlock() {
    const std::string place = pouch::g_PouchData->beroName;
    if (!place.empty() && place[0] == '*') {
        WriteBookmark(place);
        pouch::g_PouchData->beroName.clear();
    }
}

/** The chapter's end is reached, or it is left: what it was, before the file is back. */
void EndChapter(bool isDone) {
    if (s_Run.chapter < 0 || s_Run.isOver) {
        return;
    }
    s_Run.isOver = true;
    s_Run.isDone = isDone;
    s_IsEndNew = true;
    s_ResultTime = GetMilliseconds();
    const std::vector<std::string> pieces = GetPieceFlags(s_Run.chapter), shines = GetShineFlags(s_Run.chapter);
    PortChapterResult result = {};
    result.count = s_Result.count + 1;
    result.chapter = s_Run.chapter + 1;
    result.kit = s_Run.kit;
    result.done = isDone ? 1 : 0;
    result.frames = GetFrames();
    result.splitN = s_Run.split;
    std::copy(std::begin(s_Run.splits), std::end(s_Run.splits), std::begin(result.splits));
    result.pieces = CountSet(pieces);
    result.piecesTotal = static_cast<int>(pieces.size());
    result.shines = CountSet(shines);
    result.shinesTotal = static_cast<int>(shines.size());
    result.battles = s_Run.battles;
    result.gameOvers = s_Run.gameOvers;
    s_Result = result;
    s_Won = *pouch::g_PouchData;
    for (int i = 0; i < PIECES; i++) {
        if (pouch::g_Switch->getGswf(GetPieceFlag(i).c_str())) {
            s_Run.foundPieces.push_back(GetPieceFlag(i));
        }
    }
    if (FINDS[s_Run.chapter].piece != nullptr && pouch::g_Switch->getGswf(FINDS[s_Run.chapter].piece)) {
        s_Run.foundPieces.push_back(FINDS[s_Run.chapter].piece);
    }
    for (int i = 0; i < SHINES; i++) {
        if (pouch::g_Switch->getGswf(GetShineFlag(i).c_str())) {
            s_Run.foundShines.push_back(GetShineFlag(i));
        }
    }
    fprintf(stderr, "[mode] chapter %d %s, %u frames\n", result.chapter, isDone ? "done" : "left", result.frames);
}

/** The records and stamps that it earned. */
void KeepRecords(PortChapterResult* result) {
    PortChapterRecord* record = portChapterRecord(result->chapter, result->kit);
    unsigned stamps = 0;
    const auto stamp = [&stamps](int number, bool isEarned) { stamps |= isEarned ? 1u << number : 0; };
    result->best = record->best;
    record->pieces = std::max(record->pieces, result->pieces);
    record->shines = std::max(record->shines, result->shines);
    // (where there is none to find, the stamp comes with the chapter's end)
    stamp(1, result->pieces >= result->piecesTotal && (result->piecesTotal > 0 || result->done != 0));
    stamp(2, result->shines >= result->shinesTotal && (result->shinesTotal > 0 || result->done != 0));
    if (result->done != 0) {
        const bool isStage = result->kit == PORT_CHAPTER_KIT_STAGE;
        record->clears++;
        stamp(0, true);
        stamp(3, result->gameOvers == 0);
        stamp(4, isStage);
        stamp(5, isStage && result->frames < static_cast<unsigned>(CHAPTERS[result->chapter - 1].kit.minutes) * 3600);
        if (record->fewestBattles < 0 || result->battles < record->fewestBattles) {
            record->fewestBattles = result->battles;
        }
        if (record->best == 0 || result->frames < record->best) {
            result->newBest = 1;
            record->best = result->frames;
            for (int i = 0; i < PORT_CHAPTER_SPLITS; i++) {
                record->splits[i] = i < result->splitN ? result->splits[i] : 0;
            }
        }
    }
    result->newStamps = stamps & ~portChapterStamps(result->chapter);
    portChapterStampsAdd(result->chapter, stamps);
    portChapterRecordsSave();
    result->stamps = portChapterStamps(result->chapter);
}

/** What the Playbill counts: a chapter played again, one within the time on the Stage kit, all of them. */
void PayPlaybill(const PortChapterResult& result) {
    portModePlayed(PB_CHAPTERS);
    if (result.done == 0) {
        return;
    }
    portModeGoal(PB_CHAPTERS, "played");
    int cleared = 0, encores = 0;
    for (int chapter = 1; chapter <= PORT_CHAPTERS; chapter++) {
        cleared += portChapterRecord(chapter, PORT_CHAPTER_KIT_FILE)->clears + portChapterRecord(chapter, PORT_CHAPTER_KIT_STAGE)->clears > 0;
        encores += (portChapterStamps(chapter) >> 5) & 1;
    }
    if (result.kit == PORT_CHAPTER_KIT_STAGE && result.frames < static_cast<unsigned>(CHAPTERS[result.chapter - 1].kit.minutes) * 3600) {
        portModeGoal(PB_CHAPTERS, "par");
    }
    if (cleared >= PORT_CHAPTERS) {
        portModeGoal(PB_CHAPTERS, "all");
    }
    portModeRank(PB_CHAPTERS, encores >= PORT_CHAPTERS ? 5 : cleared >= 8 ? 4 : cleared >= 5 ? 3 : cleared >= 3 ? 2 : 1);
}

bool TryStart(int chapter, const char** why) {
    if (chapter < 1 || chapter > PORT_CHAPTERS) {
        *why = "No such chapter.";
        return false;
    }
    *why = s_Run.chapter >= 0 ? "A chapter is being played again already." : runs::GetStartRefusal(MODE);
    if (*why == nullptr && portChapterSelectUnlocked() == 0) {
        *why = "Chapter select opens once this file has finished the game.";
    }
    if (*why != nullptr) {
        return false;
    }
    s_AskedChapter = chapter - 1;
    s_AskedKit = portChapterV2() != 0 ? s_Kit : PORT_CHAPTER_KIT_FILE;
    runs::AskStart(MODE);
    return true;
}

/** "Play it again" and "Next chapter" of the results page. */
int Retry(unsigned action) {
    const char* why = nullptr;
    if (action != PORT_RESULTS_RETRY && action != PORT_RESULTS_NEXT) {
        return 0;
    }
    s_Kit = s_Result.kit;
    if (!TryStart(action == PORT_RESULTS_RETRY ? s_Result.chapter : s_Result.chapter % PORT_CHAPTERS + 1, &why)) {
        fprintf(stderr, "[mode] chapter select: not again: %s\n", why);
    }
    return 1;
}

void ShowResults(const PortChapterResult& result) {
    static const char* const STAMP_LINES[PORT_CHAPTER_STAMPS] = {"Stamp: Curtain call", "Stamp: Star Pieces", "Stamp: Shine Sprites",
                                                                 "Stamp: No Game Over", "Stamp: Stage kit",   "Stamp: Encore"};
    const auto getTime = [](unsigned frames) { return static_cast<unsigned long long>(frames) * 1000 / 60; };
    const bool isDone = result.done != 0;
    char key[32], value[32];
    unsigned before = 0;
    snprintf(key, sizeof(key), "chapter.%d.%s", result.chapter, result.kit == PORT_CHAPTER_KIT_STAGE ? "stage" : "file");
    portResultsBegin(key, "Chapter select", isDone ? PORT_RESULTS_WON : PORT_RESULTS_LEFT, isDone ? 0 : PORT_RESULTS_NO_RECORDS);
    portResultsSubtitle(NAMES[result.chapter - 1]);
    portResultsTime(getTime(result.frames), getTime(result.best));
    for (int i = 0; i < result.splitN; i++) {
        portResultsSplit(portChapterSplitName(result.chapter, i), getTime(result.splits[i] - before), 1);
        before = result.splits[i];
    }
    if (isDone) {
        portResultsSplit("Curtain call", getTime(result.frames - before), 1);
    } else if (portChapterSplitName(result.chapter, result.splitN) != nullptr) {
        portResultsSplit(portChapterSplitName(result.chapter, result.splitN), 0, 0);  // (where it was left)
    }
    portResultsStat("Kit", result.kit == PORT_CHAPTER_KIT_STAGE ? "Stage kit" : "This file's Mario");
    if (result.piecesTotal > 0) {
        snprintf(value, sizeof(value), "%d/%d", result.pieces, result.piecesTotal);
        portResultsStat("Star Pieces", value);
    }
    if (result.shinesTotal > 0) {
        snprintf(value, sizeof(value), "%d/%d", result.shines, result.shinesTotal);
        portResultsStat("Shine Sprites", value);
    }
    portResultsStatInt("Game Overs", result.gameOvers, PORT_RESULTS_LOWER);
    portResultsBattleStats(nullptr);
    for (int i = 0; i < PORT_CHAPTER_STAMPS; i++) {
        if ((result.newStamps & (1u << i)) != 0) {
            portResultsReward(-1, STAMP_LINES[i]);
        }
    }
    portResultsActions(PORT_RESULTS_RETRY | PORT_RESULTS_NEXT | PORT_RESULTS_MODES | PORT_RESULTS_LEAVE, Retry);
    portResultsRetryLabel("Play it again");
    portResultsNextLabel("Next chapter");
    portResultsShow(PORT_RESULTS_IN_FIELD);
}

/** The player's file is back. */
void TellEnding() {
    s_IsEndNew = false;
    s_ResultChapter = s_Run.isDone ? s_Run.chapter + 1 : 0;
    s_ResultTime = s_Run.isDone ? s_ResultTime : 0;
    s_ResultCount++;
    if (s_Run.isDone) {
        features::WriteLines(GetBookmarkFile(), {});
    }
    if (s_Run.kit == PORT_CHAPTER_KIT_FILE && s_Run.isKept) {
        KeepGains();
        if (!s_Run.isDone) {
            MarkFileAgain();
        }
    }
    if (s_Run.isV2) {
        KeepRecords(&s_Result);
        PayPlaybill(s_Result);
        ShowResults(s_Result);
    }
}

/** Follows the story while the chapter is played. */
void Watch(bool isFree) {
    if (s_Run.chapter < 0) {
        return;
    }
    if (!features::IsModeOn()) {
        // A player who went to the title gets nothing from it.
        if (!s_Run.isOver) {
            s_Run = Run();
            return;
        }
        if (IsInGame()) {
            if (s_IsEndNew) {
                TellEnding();
            }
            s_Run = Run();
        }
        return;
    }
    if (s_Run.isOver) {
        return;
    }
    runs::WatchBattle();
    if (wld::fld::g_Manager->m_GameOverEnd) {
        s_Run.gameOvers++;
        EndChapter(false);  // (with it the mode ends, and there is no save to go back to)
        return;
    }
    const Chapter& chapter = CHAPTERS[s_Run.chapter];
    const int story = GetStory();
    while (s_Run.split < PORT_CHAPTER_SPLITS && story >= FindStory(chapter.splits[s_Run.split])) {
        const unsigned best = portChapterRecord(s_Run.chapter + 1, s_Run.kit)->splits[s_Run.split];
        const unsigned frames = GetFrames();
        s_Run.splits[s_Run.split] = frames;
        s_SplitIndex = s_Run.split;
        s_SplitDelta = best > 0 ? static_cast<int>(frames) - static_cast<int>(best) : INT_MIN;
        s_SplitSerial++;
        s_Run.split++;
    }
    // Once the scene that ends the chapter is over.
    if (isFree && story >= FindStory(chapter.end)) {
        EndChapter(true);
    } else if (isFree) {
        WatchSaveBlock();
    }
}
FrameFunction s_Watch(Watch);

BattleFunction s_AfterBattle([](const Battle& battle) {
    if (s_Run.chapter >= 0 && !s_Run.isOver) {
        s_Run.battles++;
        runs::TellWatched(battle.result);
    }
});

void Resume(const Bookmark& bookmark) {
    Run run;
    run.chapter = bookmark.chapter;
    run.kit = bookmark.kit;
    run.isV2 = bookmark.isV2 != 0;
    run.split = bookmark.split;
    run.battles = bookmark.battles;
    std::copy(std::begin(bookmark.splits), std::end(bookmark.splits), std::begin(run.splits));
    run.fileMark = GetFileMark();
    run.isKept = bookmark.fileMarks.find(run.fileMark) != std::string::npos;
    if (run.isV2) {
        run.clearedPieces = GetPieceFlags(run.chapter);
        run.clearedShines = GetShineFlags(run.chapter);
    }
    const auto go = [=] {
        if (!states::ReadPouch(bookmark.state.document)) {
            Say(GetText("CHAPTER_SELECT_NO_WAY"));
            return;
        }
        GoTo(bookmark.state.map, bookmark.state.place, [=](bool isThere) {
            if (!isThere) {
                Say(GetText("CHAPTER_SELECT_NO_WAY"));
                return;
            }
            s_Run = run;
            s_Run.start = GetNow() - std::chrono::milliseconds(bookmark.time);
            pouch::g_PouchData->beroName.clear();
            fprintf(stderr, "[mode] chapter %d: on from the bookmark on %s\n", s_Run.chapter + 1, bookmark.state.map.c_str());
            portRunStatsBegin();
            WaitFor([] { return s_Run.isOver; }, nullptr, true);
        });
    };
    if (run.kit == PORT_CHAPTER_KIT_FILE && !run.isKept) {
        Say(GetText("CHAPTER_SELECT_FILE_CHANGED"), go);
    } else {
        go();
    }
}

void BeginAnew(int chapter, int kit);

// Continue goes on with a chapter that was being played again: once the file is loaded, its bookmark is offered, unless the file
// has been played on since or the player has said "Not now" to this one.
const char REFUSED[] = " no";
bool s_IsOffer = false;  // the mode begins with the offer

void RefuseOffer() {
    std::vector<std::string> lines = features::ReadLines(GetBookmarkFile());
    if (lines.size() >= 4) {
        lines[2] += REFUSED;
        features::WriteLines(GetBookmarkFile(), lines);
    }
}

FrameFunction s_Offer([](bool isFree) {
    static bool s_IsLoaded = false;  // the file has been seen since the title
    if (!IsInGame()) {
        s_IsLoaded = false;
        return;
    }
    if (s_IsLoaded || !isFree || features::IsModeOn() || s_Run.chapter >= 0) {
        s_IsLoaded = s_IsLoaded || features::IsModeOn();
        return;
    }
    s_IsLoaded = true;
    Bookmark bookmark;
    const char* why = nullptr;
    if (!ReadBookmark(-1, &bookmark) || bookmark.fileMarks.find(GetFileMark()) == std::string::npos ||
        bookmark.fileMarks.find(REFUSED) != std::string::npos) {
        return;
    }
    s_IsOffer = TryStart(bookmark.chapter + 1, &why);
});

void Begin() {
    const int chapter = s_AskedChapter, kit = s_AskedKit;
    s_AskedChapter = -1;
    if (chapter < 0) {
        return;
    }
    const bool isOffer = s_IsOffer;
    s_IsOffer = false;
    Bookmark bookmark;
    if (!ReadBookmark(chapter, &bookmark)) {
        if (!isOffer) {
            BeginAnew(chapter, kit);
        }
        return;
    }
    if (isOffer) {
        Ask(GetText("CHAPTER_SELECT_BOOKMARK"), {GetText("CHAPTER_SELECT_GO_ON"), portTrGame("Not now")}, [=](int row) {
            if (row == 0) {
                Resume(bookmark);
            } else {
                RefuseOffer();
            }
        });
        return;
    }
    Ask(GetText("CHAPTER_SELECT_BOOKMARK"), {GetText("CHAPTER_SELECT_GO_ON"), GetText("CHAPTER_SELECT_ANEW")}, [=](int row) {
        if (row == 0) {
            Resume(bookmark);
        } else if (row == 1) {
            BeginAnew(chapter, kit);
        }
    });
}

void BeginAnew(int chapter, int kit) {
    const std::string fileMark = GetFileMark();
    const std::vector<std::string> pieces = GetPieceFlags(chapter), shines = GetShineFlags(chapter);
    const bool isV2 = portChapterV2() != 0;
    Prepare(chapter, kit == PORT_CHAPTER_KIT_STAGE);
    if (isV2) {
        // The chapter's Star Pieces and Shine Sprites are to be found again.
        for (const std::vector<std::string>* flags : {&pieces, &shines}) {
            for (const std::string& flag : *flags) {
                pouch::g_Switch->setGswf(flag.c_str(), false);
            }
        }
    }
    // The map with the chapter's title leads on to where the chapter begins.
    GoTo("sys_01", "stg_" + std::to_string(chapter + 1), [=](bool isThere) {
        if (!isThere) {
            Say(GetText("CHAPTER_SELECT_NO_WAY"));
            return;
        }
        s_Run = Run();
        s_Run.chapter = chapter;
        s_Run.kit = kit;
        s_Run.isV2 = isV2;
        s_Run.fileMark = fileMark;
        pouch::g_PouchData->beroName.clear();  // (the last save block's from before the chapter)
        if (isV2) {
            s_Run.clearedPieces = pieces;
            s_Run.clearedShines = shines;
        }
        s_Run.start = GetNow();
        portRunStatsBegin();
        WaitFor([] { return s_Run.isOver; }, nullptr, true);
    });
}
Mode s_Mode(MODE, Begin);

// ---------------------------------------------------------------------------------------------------------------------
// The chapter's page: Paper Cut's Playbill as a page of lines
// ---------------------------------------------------------------------------------------------------------------------

int s_PageChapter = 1;
const char* s_PageSaid = nullptr;  // the last answer

int GetPageLines(char (*out)[PORT_PAUSE_LINE], int max) {
    int count = 0;
    const auto add = [&](const std::string& line) {
        if (count < max) {
            snprintf(out[count++], PORT_PAUSE_LINE, "%s", line.c_str());
        }
    };
    const auto getClock = [](unsigned frames) {
        char text[32];
        portChapterClock(frames, text, sizeof(text));
        return std::string(frames != 0 ? text : portTrGame("none yet"));
    };
    const int chapter = s_PageChapter;
    const PortChapterRecord& file = *portChapterRecord(chapter, PORT_CHAPTER_KIT_FILE);
    const PortChapterRecord& stage = *portChapterRecord(chapter, PORT_CHAPTER_KIT_STAGE);
    const PortChapterRecord& chosen = s_Kit == PORT_CHAPTER_KIT_STAGE ? stage : file;
    const unsigned stamps = portChapterStamps(chapter);
    add(portTrGame(NAMES[chapter - 1]));
    add(std::string(portTrGame("Kit")) + ": " + portTrGame(s_Kit == PORT_CHAPTER_KIT_STAGE ? "Stage kit" : "This file's Mario"));
    add(std::string(portTrGame("This file's Mario")) + ": " + getClock(file.best));
    add(std::string(portTrGame("Stage kit")) + ": " + getClock(stage.best));
    const int minutes = CHAPTERS[chapter - 1].kit.minutes;
    add(std::string(portUiGameFormat("Par %d:%02d:00", minutes / 60, minutes % 60)) + "   " +
        portUiGameFormat("Played %d", file.clears + stage.clears));
    for (int i = 0; i < PORT_CHAPTER_STAMPS; i++) {
        std::string line = std::string((stamps >> i & 1) != 0 ? "[x] " : "[ ] ") + portTrGame(STAMP_NAMES[i]);
        const int total = static_cast<int>(i == 1 ? GetPieceFlags(chapter - 1).size() : i == 2 ? GetShineFlags(chapter - 1).size() : 0);
        if (total > 0) {
            line += "  " + std::to_string(i == 1 ? std::max(file.pieces, stage.pieces) : std::max(file.shines, stage.shines)) + "/" + std::to_string(total);
        }
        add(line);
    }
    for (int i = 0; i < PORT_CHAPTER_SPLITS; i++) {
        add(std::string(portTrGame(portChapterSplitName(chapter, i))) + ": " + (chosen.best != 0 && chosen.splits[i] != 0 ? getClock(chosen.splits[i]) : "-"));
    }
    return count;
}

int PressOnPage(int button) {
    if (button == 'A') {
        return TryStart(s_PageChapter, &s_PageSaid) ? -2 : 0;
    }
    if (button == 'X') {
        s_Kit = s_Kit == PORT_CHAPTER_KIT_STAGE ? PORT_CHAPTER_KIT_FILE : PORT_CHAPTER_KIT_STAGE;
    } else if (button == 'Y') {
        s_PageChapter = s_PageChapter % PORT_CHAPTERS + 1;
    }
    s_PageSaid = nullptr;
    return 0;
}

const char* GetPageHelp() {
    return s_PageSaid != nullptr ? s_PageSaid : "{A}: raise the curtain. {X}: the kit. {Y}: the next chapter. {B}: back.";
}

}  // namespace
}  // namespace pce

using namespace pce;

extern "C" {

int portChapterStart(int chapter, const char** why) { return TryStart(chapter, why) ? 1 : 0; }

// (at once, wherever he is: the story and all that the file has are put back whole)
void portChapterAbandon(void) {
    if (portChapterActive() != 0) {
        EndChapter(false);
        features::LeaveMode();
    }
}

int portChapterActive(void) { return s_Run.chapter >= 0 && !s_Run.isOver ? s_Run.chapter + 1 : 0; }
unsigned long long portChapterElapsed(void) { return portChapterActive() != 0 ? GetMilliseconds() : 0; }

int portChapterLastResult(int* chapter, unsigned long long* ms) {
    *chapter = s_ResultChapter;
    *ms = s_ResultTime;
    return s_ResultCount;
}

int portChapterKit(void) { return s_Kit; }
void portChapterSetKit(int kit) { s_Kit = kit == PORT_CHAPTER_KIT_STAGE ? PORT_CHAPTER_KIT_STAGE : PORT_CHAPTER_KIT_FILE; }

int portChapterV2Active(int* kit, unsigned* frames) {
    if (portChapterActive() == 0 || !s_Run.isV2) {
        return 0;
    }
    *kit = s_Run.kit;
    *frames = GetFrames();
    return 1;
}

unsigned portChapterSplitSerial(int* index, int* delta) {
    *index = s_SplitIndex;
    *delta = s_SplitDelta;
    return s_SplitSerial;
}

const PortChapterResult* portChapterResult(void) { return &s_Result; }

// The GameCube's draws itself with that game's windows; here it is a page of lines, with the same records and choices.
void portChapterOpenPlaybill(int chapter) {
    static const PortPauseInfo s_Page = {"Chapter select", GetPageLines, PressOnPage, GetPageHelp, nullptr, nullptr, 0};
    s_PageChapter = std::clamp(chapter, 1, PORT_CHAPTERS);
    s_PageSaid = nullptr;
    portPauseInfoOpen(&s_Page);
}

}  // extern "C"
