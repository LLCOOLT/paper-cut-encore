// "Jump to chapter" (port/practice_jump.h): the file in play set, in memory, to a point of the story, and Mario taken to
// its first room. The points and Mario's strength there are Paper Cut's own (practice_jump_points_pc.c). The GameCube game
// sets the story up from its own table of events; this game has none, so what Mario owns by then is listed here. The
// flags of single rooms (opened doors, solved puzzles) are not set: the rooms go by the story's event for the rest.
#include <stdio.h>
#include <string.h>

#include <atomic>
#include <string>

#include "encore/open_world.h"
#include "field_numbers.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "port/luigi_challenge.h"
#include "port/practice.h"
#include "port/practice_jump.h"
#include "port/practice_jump_points.h"
#include "port/practice_tools.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "tool_kit/tools.h"
#include "tool_kit/world.h"
#include "wld/fld/item/data.h"

namespace {

using namespace pce;
using pouch::g_PouchData;

// The first room of each point and the way in: the chapters begin with their title card.
const struct {
    const char *map, *entrance;
} ROOMS[PORT_JUMP_COUNT] = {
    {"gor_01", ""},      {"sys_01", "stg_1"}, {"sys_01", "stg_2"}, {"tou_20", "start"}, {"sys_01", "stg_4"}, {"sys_01", "stg_5"},
    {"sys_01", "stg_6"}, {"sys_01", "stg_7"}, {"sys_01", "stg_8"}, {"las_28", ""},      {"gor_00", "n_bero"},
};

// What the prologue and each chapter give: the partner who joins, and the things that open the way on.
const struct {
    s32 partner;
    const char* items[2];
} GAINS[] = {
    {pouch::PARTY_CHRISTINE, {"ITEM_KEY_TREASURE_MAP", "ITEM_KEY_PLANE"}},
    {pouch::PARTY_NOKOTARO, {"ITEM_KEY_DIAMOND_STAR", "ITEM_KEY_SLIT"}},
    {pouch::PARTY_CLOUD, {"ITEM_KEY_EMERALDSTAR", "ITEM_KEY_BOOTS_LV2"}},
    {pouch::PARTY_YOSHI, {"ITEM_KEY_GOLD_STAR", "ITEM_KEY_KAITEN_HAMMER"}},
    {pouch::PARTY_VIVIAN, {"ITEM_KEY_RUBYSTAR", "ITEM_KEY_ROLL"}},
    {pouch::PARTY_BARREL, {"ITEM_KEY_SAPPHIRESTAR", "ITEM_KEY_SHIP"}},
    {0, {"ITEM_KEY_GARNETSTAR", "ITEM_KEY_BELLOWS"}},
    {0, {"ITEM_KEY_CRYSTAL_STAR", "ITEM_KEY_HAMMER_LV3"}},
};
const s32 GUIDE = 11;  // Punio, who walks with Mario as chapter 2 opens

/** The badges he has are worn as far as the BP goes, as a player would. */
void WearBadges(pouch::PouchData& pouch) {
    pouch.reviseMarioParam();
    for (s32 slot = 0; slot < pouch::BADGE_COUNT; slot++) {
        const wld::fld::item::ItemData* const badge = wld::fld::item::GetData(pouch.haveBadges[slot].c_str());
        const std::string& worn = pouch.equipBadges[slot];
        if (badge != nullptr && (worn.empty() || worn == pouch::ITEM_NULL) && pouch.unallocatedBp >= badge->needBp &&
            wld::fld::item::GetItemType(badge) == wld::fld::item::ITEM_TYPE_BADGE) {
            pouch.equipBadgeIndex(slot);
            pouch.reviseMarioParam();
        }
    }
}

/** Runs when nothing of the old map is left. */
void SetUp(int number) {
    const PortJumpPoint& point = *portJumpPoint(number);
    // The ship's scene sets "STG5_00" itself. A file that has it already gets the room's entrance for tests, whose white
    // cover never goes.
    const char* const event = strcmp(point.event, "STG5_00") == 0 ? "STG4_END" : point.event;
    pouch::PouchData& pouch = *g_PouchData;
    // The clock and the title's scene belong to the player, not to the story.
    const s64 playTime = pouch.playTime;
    const s32 titleSeq = pouch.titleSeq;
    pouch.initGame(event, false);
    pouch.playTime = playTime;
    pouch.titleSeq = titleSeq;
    pouch.newGame = false;
    snprintf(pouch.gswEvent, sizeof(pouch.gswEvent), "%s", event);
    pouch.level = point.level;
    pouch.maxHpBase = point.hp;
    pouch.maxFpBase = point.fp;
    pouch.maxBp = point.bp;
    portLuigiChallengeForget();  // what the rule had added went with the old BP; it adds to the new
    pouch.coin = point.coins;
    // (before the first chapter the prologue is done, before the second the first chapter too..)
    const int done = point.stage < 8 ? point.stage : 8;
    for (int chapter = 0; chapter < done; chapter++) {
        if (GAINS[chapter].partner != 0) {
            pouch.party[GAINS[chapter].partner].joined = true;
        }
        for (const char* item : GAINS[chapter].items) {
            pouch.getItem(item);
        }
    }
    for (s32 id = 1; id < pouch::PARTY_COUNT; id++) {
        pouch.party[id].lv = point.rank;
    }
    // A special move and 100 more Star Power for the map and for each Crystal Star.
    pouch.starStones = static_cast<u16>((1 << done) - 1);
    pouch.maxAp = pouch.ap = static_cast<s16>(done * 100);
    pouch.audienceCount = 2.0f;
    for (const short item : point.items) {
        const char* const name = field::GetItemName(item);
        if (name != nullptr) {
            pouch.getItem(name);
        }
    }
    pouch.getBootsLv();
    pouch.getHammerLv();
    WearBadges(pouch);
    pouch.revisePartyParam();
    pouch.hp = pouch.maxHp;
    pouch.fp = pouch.maxFp;
    for (pouch::PouchParty& partner : pouch.party) {
        partner.hp = partner.maxHp;
    }
    pouch.followingParty = pouch.followerPartyId = pouch::PARTY_CHRISTINE;
    pouch.exParty = number == PORT_JUMP_CHAPTER1 + 1 ? GUIDE : 0;
    pouch.mapName = ROOMS[number].map;
    pouch.beroName = ROOMS[number].entrance;
    portPracticeTaint();
    fprintf(stderr, "[practice] jump: point %d, %s on %s\n", number, event, ROOMS[number].map);
}

std::atomic<int> s_Asked{-1};  // the point the page asked for

/** The question in the game's window, as soon as Mario can walk. */
void Ask(int number) {
    features::Page page;
    page.text = [number] {
        const char* const name = portPracticeJumpName(number);
        const int chapter = portPracticeJumpChapter(number);
        const std::string point = chapter != 0 ? portTrf(name, chapter) : portTr(name);
        // (the text ends with the GameCube game's sign for a pause, by which its translations are found)
        std::string ask = portTrf("Jump to %s? Story, party and items change. Not saved until you save.<o>", point.c_str());
        ask.resize(ask.rfind("<o>") != std::string::npos ? ask.rfind("<o>") : ask.size());
        return features::ToWide(ask);
    };
    page.rows = [number] {
        return std::vector<features::Page::Row>{{features::ToWide(portTr("Yes")), [number] {
            features::CloseAllPages();
            tools::WhenFree([number] {
                if (portPracticeJumpRefusal() == nullptr) {
                    tools::Restart([number] { SetUp(number); });
                }
            });
        }}};
    };
    features::OpenPage(page);
}

features::EachFrame s_Frame([] {
    const int number = s_Asked.exchange(-1);
    if (number >= 0 && portPracticeJumpRefusal() == nullptr) {
        Ask(number);
    }
});

}  // namespace

extern "C" {

const char* portPracticeJumpRefusal(void) {
    if (portPracticeEditRefusal() != nullptr) {
        return portPracticeEditRefusal();
    }
    if (!portPracticeCanEdit() || tools::IsInBattle() || tools::GetMario() == nullptr) {
        return "Start it in the field, with a file loaded.";
    }
    if (portPracticeModeRefusal() != nullptr) {
        return portPracticeModeRefusal();
    }
    return pce_IsOpenWorld() ? "Not on an open-world randomizer file." : nullptr;
}

int portPracticeJumpAsk(int point, const char** why) {
    const char* const refusal = point >= 0 && point < PORT_JUMP_COUNT ? portPracticeJumpRefusal() : "No such chapter.";
    if (refusal != nullptr) {
        *why = refusal;
        return 0;
    }
    s_Asked = point;
    return 1;
}

}  // extern "C"
