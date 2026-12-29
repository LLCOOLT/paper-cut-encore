// Paper Cut's practice tools that read and change the file in play (port/practice_tools.h, practice_edit.h): saved words
// and flags, stats, items, the random numbers and the memory watch. practice.cpp has the first of them. Every change marks
// the run (portPracticeTaint), so that no achievement comes from it.
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <string>

#include "field_numbers.h"
#include "flag_names.h"
#include "port/discover.h"
#include "port/mode_leave.h"
#include "port/practice.h"
#include "port/practice_edit.h"
#include "port/practice_tools.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "tool_kit/tools.h"
#include "tool_kit/world.h"
#include "wld/btl/battle.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/fld/item/data.h"
#include "wld/fld/player/player.h"

const char* const kPortPracticeModeNamed = "Not during %s: leave it first (Start menu, Settings).";

namespace {

using namespace pce;
using pouch::g_PouchData;

const char* const MODE_ANY = "Not while a mode or a chapter replay is running.";

// The kinds of the lists, and where each begins and ends among the GameCube game's items.
enum { KIND_ITEM, KIND_BADGE, KIND_KEY };
const int FIRST_KEY = 1, FIRST_ITEM = 0x79, FIRST_BADGE = 0xF0, BADGES_END = 0x153;
const int FIRST_STAR = 0x72;  // the Diamond Star; the other six follow
const int STAR_COUNT = 7;
const int POUCH_ITEM = 1;  // the Strange Sack
const int MONTE_MAX = 99999;

int GetKind(int id) {
    if (field::IsLinkedItem(id)) {
        return field::GetBadgeName(id) != nullptr ? KIND_BADGE : KIND_ITEM;
    }
    if (const char* const own = id >= BADGES_END ? field::GetItemName(id) : nullptr) {  // this game's own items
        return strncmp(own, "ITEM_BADGE_", 11) == 0 ? KIND_BADGE : strncmp(own, "ITEM_KEY_", 9) == 0 ? KIND_KEY : KIND_ITEM;
    }
    return id >= FIRST_KEY && id < FIRST_ITEM    ? KIND_KEY
           : id >= FIRST_ITEM && id < FIRST_BADGE ? KIND_ITEM
           : id >= FIRST_BADGE && id < BADGES_END ? KIND_BADGE
                                                  : -1;
}

/** Mario's unit while a battle is up: his HP and FP are there then, and the battle's end writes them back. */
wld::btl::unit::BTLUNIT* GetBattleMario() {
    return tools::IsInBattle() && wld::btl::g_BattleWork != nullptr ? wld::btl::g_BattleWork->getMario() : nullptr;
}

s16* GetStatField(int which) {
    pouch::PouchData& pouch = *g_PouchData;
    switch (which) {
    case PORT_STAT_COINS: return &pouch.coin;
    case PORT_STAT_HP: return &pouch.hp;
    case PORT_STAT_MAX_HP: return &pouch.maxHpBase;
    case PORT_STAT_FP: return &pouch.fp;
    case PORT_STAT_MAX_FP: return &pouch.maxFpBase;
    case PORT_STAT_BP: return &pouch.maxBp;
    case PORT_STAT_SP: return &pouch.ap;
    case PORT_STAT_MAX_SP: return &pouch.maxAp;
    case PORT_STAT_LEVEL: return &pouch.level;
    case PORT_STAT_STAR_POINTS: return &pouch.starPoint;
    case PORT_STAT_STAR_PIECES: return &pouch.starPiece;
    case PORT_STAT_SHINE_SPRITES: return &pouch.superCoin;
    default: return nullptr;
    }
}

/** A Crystal Star held or not: its key item and its special move, which is the bit after its number. */
void SetStar(int star, bool isHeld) {
    pouch::PouchData& pouch = *g_PouchData;
    const u16 bit = static_cast<u16>(1 << (star + 1));
    const char* const item = field::GetItemName(FIRST_STAR + star);
    if (item == nullptr) {
        return;
    }
    if (isHeld) {
        if (pouch.starStones == 0) {
            pouch.audienceCount = 2.0f;  // (the first move: the crowd that the game begins with)
        }
        pouch.starStones |= bit | 1;  // (no file has a star without the map's own move)
        if (pouch.checkItem(item) == 0) {
            pouch::AddItem(item);
        }
    } else {
        pouch.starStones &= static_cast<u16>(~bit);
        while (pouch.checkItem(item) != 0 && pouch.removeItem(item)) {
        }
    }
}

/** Star Power is 100 for each special move, at most. */
void ReviseStarPower() {
    const int most = std::min<int>(100 * __builtin_popcount(g_PouchData->starStones & 0xFF), pouch::MAX_AP_MAX);
    g_PouchData->maxAp = static_cast<s16>(most);
    g_PouchData->ap = std::min(g_PouchData->ap, g_PouchData->maxAp);
}

int CountStars() { return __builtin_popcount((g_PouchData->starStones >> 1) & 0x7F); }

void SetStars(int count) {
    count = std::clamp(count, 0, STAR_COUNT);
    int have = CountStars();
    const auto isHeld = [](int star) { return (g_PouchData->starStones & (1 << (star + 1))) != 0; };
    for (int star = 0; star < STAR_COUNT && have < count; star++) {  // more: the first ones missing, in the story's order
        if (!isHeld(star)) {
            SetStar(star, true);
            have++;
        }
    }
    for (int star = STAR_COUNT - 1; star >= 0 && have > count; star--) {  // fewer: the last ones held
        if (isHeld(star)) {
            SetStar(star, false);
            have--;
        }
    }
    for (int star = 0; star < STAR_COUNT; star++) {
        SetStar(star, isHeld(star));
    }
    ReviseStarPower();
}

/** A battle counts the badges as it begins: again now, HP and FP kept as far as the new limits allow. */
void RecountBattle() {
    wld::btl::unit::BTLUNIT* const mario = GetBattleMario();
    if (mario == nullptr) {
        return;
    }
    const s32 hp = mario->m_Hp, fp = mario->m_Fp;
    mario->equipItems(wld::btl::unit::EQUIP_CLEAR | wld::btl::unit::EQUIP_MARIO, nullptr, false);
    mario->m_Hp = std::min(hp, mario->m_MaxHp);
    mario->m_Fp = std::min(fp, mario->m_MaxFp);
    mario->checkPinchStatus(true);
    wld::btl::unit::BTLUNIT* const partner = wld::btl::g_BattleWork->getParty();
    if (partner != nullptr) {
        const s32 partnerHp = partner->m_Hp;
        partner->equipItems(wld::btl::unit::EQUIP_CLEAR | wld::btl::unit::EQUIP_PARTY, nullptr, false);
        partner->m_Hp = std::min(partnerHp, partner->m_MaxHp);
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// The memory watch
// ---------------------------------------------------------------------------------------------------------------------

std::string Print(const char* format, double a, double b = 0.0, double c = 0.0) {
    char text[96];
    snprintf(text, sizeof(text), format, a, b, c);
    return text;
}
std::string Whole(int value) { return std::to_string(value); }

// Lengths are ten times this game's, as everywhere in Paper Cut's code.
std::string ReadPosition() {
    wld::fld::player::Player* const mario = tools::GetMario();
    if (mario == nullptr) {
        return "(none)";
    }
    const math::Vec3 at = mario->getPos();
    return Print("%.2f, %.2f, %.2f", at.get_x() * 10.0, at.get_y() * 10.0, at.get_z() * 10.0);
}
std::string ReadState() {
    wld::fld::player::Player* const mario = tools::GetMario();
    return mario != nullptr ? Whole(mario->getStateId()) : "(none)";
}

// Paper Cut's names, so that a chosen list means the same in both games. The fields that only the GameCube game's memory
// has (its motion numbers, its gravity) are not in the list. The names are written to the player's settings.
const struct Watch {
    const char* name;
    std::string (*read)();
} WATCHES[] = {
    {"mario.position", ReadPosition},
    {"mario.state", ReadState},
    {"party.currentMemberId", [] { return Whole(g_PouchData->followingParty); }},
    {"follower.currentMemberId", [] { return Whole(g_PouchData->exParty); }},
    {"pouch.currentHP", [] { return Whole(g_PouchData->hp); }},
    {"pouch.maximumHP", [] { return Whole(g_PouchData->maxHp); }},
    {"pouch.currentFP", [] { return Whole(g_PouchData->fp); }},
    {"pouch.maximumFP", [] { return Whole(g_PouchData->maxFp); }},
    {"pouch.coins", [] { return Whole(g_PouchData->coin); }},
    {"pouch.currentSP", [] { return Whole(g_PouchData->ap); }},
    {"pouch.maximumSP", [] { return Whole(g_PouchData->maxAp); }},
    {"pouch.level", [] { return Whole(g_PouchData->level); }},
    {"pouch.rank", [] { return Whole(g_PouchData->starRank); }},
    {"pouch.starPoints", [] { return Whole(g_PouchData->starPoint); }},
    {"pouch.availableBP", [] { return Whole(g_PouchData->unallocatedBp); }},
    {"pouch.maximumBP", [] { return Whole(g_PouchData->maxBp); }},
    {"pouch.starPieceCount", [] { return Whole(g_PouchData->starPiece); }},
    {"pouch.shineSpriteCount", [] { return Whole(g_PouchData->superCoin); }},
    {"pouch.audienceCount", [] { return Print("%.3f", g_PouchData->audienceCount); }},
    {"pouch.jumpLevel", [] { return Whole(g_PouchData->bootsLv); }},
    {"pouch.hammerLevel", [] { return Whole(g_PouchData->hammerLv); }},
    {"pouch.shopPoints", [] { return Whole(g_PouchData->shopPoint); }},
    {"gp.inBattle", [] { return Whole(tools::IsInBattle() ? 1 : 0); }},
    {"gp.currentMapName", [] { return g_PouchData->mapName; }},
    {"gp.currentAreaName", [] { return g_PouchData->mapName.substr(0, g_PouchData->mapName.find('_')); }},
};
const int WATCH_COUNT = sizeof(WATCHES) / sizeof(WATCHES[0]);

}  // namespace

void pce_RecountBattleBadges() { RecountBattle(); }

extern "C" {

// ---------------------------------------------------------------------------------------------------------------------
// Whether something may be changed now
// ---------------------------------------------------------------------------------------------------------------------

int portPracticeCanEdit(void) { return portPracticeInGame() && portPracticeEditRefusal() == nullptr ? 1 : 0; }

const char* portPracticeModeRefusal(void) { return portModeLeaveName() != nullptr ? kPortPracticeModeNamed : nullptr; }

const char* portPracticeRefusalShown(const char* why) {
    if (why == nullptr || why != kPortPracticeModeNamed) {
        return why != nullptr ? portTr(why) : nullptr;
    }
    const char* const name = portModeLeaveName();
    return name != nullptr ? portTrf(kPortPracticeModeNamed, portTr(name)) : portTr(MODE_ANY);
}

// ---------------------------------------------------------------------------------------------------------------------
// Saved words and flags
// ---------------------------------------------------------------------------------------------------------------------

// A number whose name in this game isn't known reads as 0 and can't be set; this game's others are in the list with numbers of
// their own (flag_names.cpp).
int portPracticeGsw(int index) {
    if (!portPracticeInGame() || pouch::g_Switch == nullptr) {
        return 0;
    }
    if (index == 0) {
        return std::max(field::GetStory(), 0);
    }
    const char* const name = index < pce::flag_names::FIRST ? field::GetWordName(index) : pce::flag_names::Get(1, index);
    return name != nullptr ? pouch::g_Switch->getGsw(name) : 0;
}

void portPracticeSetGsw(int index, int value) {
    if (!portPracticeCanEdit() || pouch::g_Switch == nullptr) {
        return;
    }
    const char* const name = index == 0 ? nullptr : index < pce::flag_names::FIRST ? field::GetWordName(index) : pce::flag_names::Get(1, index);
    if (index == 0) {
        field::SetStory(value);
    } else if (name != nullptr) {
        pouch::g_Switch->setGsw(name, value);
    } else {
        return;
    }
    portPracticeTaint();
}

int portPracticeGswf(int index) {
    if (index < pce::flag_names::FIRST) {
        return portPracticeInGame() && field::IsSet(index) ? 1 : 0;
    }
    const char* const name = pce::flag_names::Get(0, index);
    return portPracticeInGame() && name != nullptr && field::IsSet(std::string(name)) ? 1 : 0;
}

void portPracticeSetGswf(int index, int on) {
    const char* const name = index < pce::flag_names::FIRST ? field::GetFlagName(index) : pce::flag_names::Get(0, index);
    if (portPracticeCanEdit() && pouch::g_Switch != nullptr && name != nullptr) {
        pouch::g_Switch->setGswf(name, on != 0);
        portPracticeTaint();
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// Stats
// ---------------------------------------------------------------------------------------------------------------------

int portPracticeStat(int which) {
    if (!portPracticeInGame()) {
        return 0;
    }
    if (which == PORT_STAT_CRYSTAL_STARS) {
        return CountStars();
    }
    if (which == PORT_STAT_PIANTA_TOKENS) {
        return g_PouchData->yuugijouWork.monte;
    }
    const wld::btl::unit::BTLUNIT* const mario = GetBattleMario();
    if (mario != nullptr && (which == PORT_STAT_HP || which == PORT_STAT_FP)) {
        return which == PORT_STAT_HP ? mario->m_Hp : mario->m_Fp;
    }
    const s16* const field = GetStatField(which);
    return field != nullptr ? *field : 0;
}

void portPracticeSetStat(int which, int value) {
    if (!portPracticeCanEdit()) {
        return;
    }
    pouch::PouchData& pouch = *g_PouchData;
    if (which == PORT_STAT_CRYSTAL_STARS) {
        SetStars(value);
        portPracticeTaint();
        portDiscoverUsed("item_editor");
        return;
    }
    if (which == PORT_STAT_PIANTA_TOKENS) {
        pouch.yuugijouWork.monte = pouch.yuugijouWork.monteDisp = std::clamp(value, 0, MONTE_MAX);
        portPracticeTaint();
        return;
    }
    s16* const field = GetStatField(which);
    if (field == nullptr) {
        return;
    }
    *field = static_cast<s16>(value);
    if (which == PORT_STAT_MAX_HP || which == PORT_STAT_MAX_FP || which == PORT_STAT_BP) {
        pouch.reviseMarioParam();  // the limits with their badges, and the BP left
    }
    pouch.hp = std::min(pouch.hp, pouch.maxHp);
    pouch.fp = std::min(pouch.fp, pouch.maxFp);
    wld::btl::unit::BTLUNIT* const mario = GetBattleMario();
    if (mario != nullptr && (which == PORT_STAT_HP || which == PORT_STAT_FP || which == PORT_STAT_MAX_HP || which == PORT_STAT_MAX_FP)) {
        if (which == PORT_STAT_HP) {
            mario->m_Hp = value;
        } else if (which == PORT_STAT_FP) {
            mario->m_Fp = value;
        }
        mario->reviseHpFp(false);
        mario->m_Hp = std::min(mario->m_Hp, mario->m_MaxHp);
        mario->m_Fp = std::min(mario->m_Fp, mario->m_MaxFp);
        mario->checkPinchStatus(true);
        pouch.hp = static_cast<s16>(mario->m_Hp);
        pouch.fp = static_cast<s16>(mario->m_Fp);
    }
    portPracticeTaint();
}

// ---------------------------------------------------------------------------------------------------------------------
// Items, badges and key items
// ---------------------------------------------------------------------------------------------------------------------

int portPracticeItemListedIn(int kind, int id) { return portPracticeItemListed(id) && GetKind(id) == kind ? 1 : 0; }

int portPracticeGiveItem(int id) {
    if (!portPracticeCanEdit() || !portPracticeItemListed(id)) {
        return 0;
    }
    portPracticeTaint();
    portDiscoverUsed("item_editor");
    if (id >= FIRST_STAR && id < FIRST_STAR + STAR_COUNT) {
        SetStar(id - FIRST_STAR, true);  // the star with its special move and its Star Power, never twice
        ReviseStarPower();
        return 1;
    }
    const char* const item = field::GetEditedItemName(id);
    return g_PouchData->canGetItem(item) && g_PouchData->getItem(item) ? 1 : 0;
}

// (an item that only this game has shows as an empty slot: it has no number)
int portPracticeHeldItem(int i) {
    return portPracticeInGame() && i >= 0 && i < pouch::HAVE_ITEM_COUNT ? field::GetEditedItemNumber(g_PouchData->haveItems[i].c_str()) : 0;
}

void portPracticeRemoveItem(int id) {
    const char* const item = field::GetEditedItemName(id);
    if (portPracticeCanEdit() && item != nullptr) {
        g_PouchData->removeItem(item);
        portPracticeTaint();
    }
}

int portPracticeOwnedSlots(int kind) {
    return kind == KIND_BADGE ? pouch::BADGE_COUNT : kind == KIND_KEY ? pouch::KEY_ITEM_COUNT : 0;
}

int portPracticeOwned(int kind, int slot) {
    if (!portPracticeInGame() || slot < 0 || slot >= portPracticeOwnedSlots(kind)) {
        return 0;
    }
    return field::GetEditedItemNumber((kind == KIND_BADGE ? g_PouchData->haveBadges : g_PouchData->keyItems)[slot].c_str());
}

int portPracticeBadgeWornAt(int slot) {
    return portPracticeInGame() && slot >= 0 && slot < pouch::BADGE_COUNT && g_PouchData->equipBadges[slot] != pouch::ITEM_NULL &&
                   !g_PouchData->equipBadges[slot].empty()
               ? 1
               : 0;
}

int portPracticeItemBp(int id) {
    const char* const item = GetKind(id) == KIND_BADGE ? field::GetEditedItemName(id) : nullptr;
    return item != nullptr ? wld::fld::item::GetData(item)->needBp : 0;
}

const char* portPracticeRemoveOwned(int kind, int slot) {
    if (portPracticeEditRefusal() != nullptr) {
        return portPracticeEditRefusal();
    }
    if (!portPracticeCanEdit()) {
        return "Load a file first.";
    }
    const int id = portPracticeOwned(kind, slot);
    const char* const item = field::GetEditedItemName(id);
    if (item == nullptr) {
        return "Nothing there.";
    }
    pouch::PouchData& pouch = *g_PouchData;
    if (kind == KIND_BADGE) {
        if (portPracticeBadgeWornAt(slot)) {
            pouch.unequipBadgeIndex(slot);  // off first, for its BP
        }
        pouch.removeItemIndex(item, slot);
        pouch.reviseMarioParam();
        pouch.revisePartyParam();
        RecountBattle();
    } else {
        // (without the sack the bag holds 15 here, 10 in the GameCube game)
        if (id == POUCH_ITEM && std::count_if(std::begin(pouch.haveItems), std::end(pouch.haveItems), [](const std::string& held) {
                return !held.empty() && held != pouch::ITEM_NULL;
            }) > pouch::HAVE_ITEM_COUNT_SMALL) {
            return "Drop held items down to 15 first.";
        }
        if (id >= FIRST_STAR && id < FIRST_STAR + STAR_COUNT) {
            SetStar(id - FIRST_STAR, false);
            ReviseStarPower();
        } else {
            pouch.removeItemIndex(item, slot);
        }
        pouch.getBootsLv();
        pouch.getHammerLv();
    }
    portPracticeTaint();
    portDiscoverUsed("item_editor");
    return nullptr;
}

// ---------------------------------------------------------------------------------------------------------------------
// The random numbers and the memory watch
// ---------------------------------------------------------------------------------------------------------------------

// (this game's generator has no state of one number: what shows is the next number it gives, what is set is its seed)
unsigned int portPracticeRand(void) { return tools::PeekRandom(); }

void portPracticeSetRand(unsigned int seed) {
    if (portPracticeCanEdit()) {
        tools::SeedRandom(seed);
    }
}

int portWatchCount(void) { return WATCH_COUNT; }

const char* portWatchName(int i) { return i >= 0 && i < WATCH_COUNT ? WATCHES[i].name : ""; }

int portWatchRead(int i, char* out, int size) {
    if (i < 0 || i >= WATCH_COUNT || !portPracticeInGame() || g_PouchData == nullptr) {
        snprintf(out, static_cast<size_t>(size), "-");
        return 0;
    }
    const std::string text = WATCHES[i].read();
    field::Copy(text, out, size);
    return text != "(none)" ? 1 : 0;
}

}  // extern "C"
