#include "loadouts.h"

#include "port/versus.h"

#include <string.h>

#include <algorithm>
#include <string>
#include <utility>

#include "paper_cut/field_numbers.h"
#include "port/tr.h"
#include "wld/fld/data/item_data.h"
#include "wld/fld/item/data.h"

namespace pce {
namespace versus {
namespace {

using field::GetItemName;
using field::GetItemNumber;

const s16 SP_MOST = 800;

// Not offered: those of the field, of coins and of enemies that aren't there.
const char* const USELESS_BADGES[] = {
    "ITEM_BADGE_HEART_DERU",    "ITEM_BADGE_FLOWER_DERU",    "ITEM_BADGE_COIN_COIN",     "ITEM_BADGE_ITEM_DERU",       "ITEM_BADGE_HP_MIERU",
    "ITEM_BADGE_SENSEI_SARENAI", "ITEM_BADGE_YATTUKE_ATTACK", "ITEM_BADGE_YATTUKE_TOUCH", "ITEM_BADGE_NORONORO_ARUUKU",
};
const char* const LUCK_BADGES[] = {
    "ITEM_BADGE_PINCH_DE_LUCKY",  "ITEM_BADGE_PINCH_DE_LUCKY_P", "ITEM_BADGE_TAMA_NI_LUCKY",   "ITEM_BADGE_TAMA_NI_LUCKY_P",
    "ITEM_BADGE_KEKKOU_LUCKY",    "ITEM_BADGE_KEKKOU_LUCKY_P",   "ITEM_BADGE_NANIKA_LUCKY",    "ITEM_BADGE_NANIKA_LUCKY_P",
};
// The items of battle but those that end a fight by themselves (a Fright Mask, a Mystery) and the Life Shroom.
const char* const ITEMS[] = {
    "ITEM_USE_KAMINARI_GOROGORO", "ITEM_USE_KAMINARI_DOKKAN",  "ITEM_USE_KIRAKIRA_OTOSHI",   "ITEM_USE_KOORINO_IBUKI",
    "ITEM_USE_FIRE_FLOWER",       "ITEM_USE_YURAYURA_JISHIN",  "ITEM_USE_TERESANO_FUKU",     "ITEM_USE_BIRIBIRI_KINOKO",
    "ITEM_USE_TEKI_YOKEERU",      "ITEM_USE_MADOWASENO_KONA",  "ITEM_USE_NEMURE_YOIKOYO",    "ITEM_USE_POW_BLOCK",
    "ITEM_USE_STOP_WATCH",        "ITEM_USE_GURUGURU_MEMAWASHI", "ITEM_USE_DEKADEKA_DRINK",  "ITEM_USE_KATIKATI_KOURA",
    "ITEM_USE_SUITOORU",          "ITEM_USE_MINIMINI_KUN",     "ITEM_USE_FUNYAFUNYA_KUN",    "ITEM_USE_KINOKO",
    "ITEM_USE_SUPER_KINOKO",      "ITEM_USE_ULTRA_KINOKO",     "ITEM_USE_SINABITA_KINOKO",   "ITEM_USE_SUKKIRI_DRINK",
    "ITEM_USE_HONEY_SYRUP",       "ITEM_USE_MAPLE_SYRUP",      "ITEM_USE_ROYAL_JELLY",       "ITEM_USE_JIWAJIWA_KINOKO",
    "ITEM_USE_JIWAJIWA_SYRUP",    "ITEM_USE_IREKAEERU",        "ITEM_USE_SHIKAESHINO_KONA",
};

// The partners by their number, which is the same in both games.
const char* const PARTNERS[] = {
    "UNITKIND_NULL",         "UNITKIND_PARTY_CHRISTINE", "UNITKIND_PARTY_NOKOTAROU", "UNITKIND_PARTY_BARREL",
    "UNITKIND_PARTY_YOSHI",  "UNITKIND_PARTY_CLAUDA",    "UNITKIND_PARTY_VIVIAN",    "UNITKIND_PARTY_CHUCHURINA",
};

template <size_t N>
bool Has(const char* const (&names)[N], const char* name) {
    return name != nullptr && std::any_of(names, names + N, [&](const char* other) { return strcmp(other, name) == 0; });
}

const wld::fld::item::ItemData* GetData(int number) {
    const char* const name = GetItemName(number);
    return name != nullptr ? wld::fld::data::GetItemData(name) : nullptr;
}

int GetCost(int number) {
    const wld::fld::item::ItemData* const data = GetData(number);
    return data != nullptr ? data->needBp : 0;
}

/** Takes a key item of the pouch away, or puts it into the first empty place. */
void SetKeyItem(pouch::PouchData* pouch, const char* id, bool isThere) {
    std::string* empty = nullptr;
    for (std::string& item : pouch->keyItems) {
        if (item == id) {
            item = isThere ? id : pouch::ITEM_NULL;
            return;
        }
        empty = empty == nullptr && item == pouch::ITEM_NULL ? &item : empty;
    }
    if (isThere && empty != nullptr) {
        *empty = id;
    }
}

// The ladder's sides come from their rung alone, so that rung 7 is the same for everybody. Paper Cut's numbers.
unsigned s_Seed = 1;
int Pick(int count) {
    s_Seed ^= s_Seed << 13;
    s_Seed ^= s_Seed >> 17;
    s_Seed ^= s_Seed << 5;
    return count > 0 ? static_cast<int>(s_Seed % static_cast<unsigned>(count)) : 0;
}

}  // namespace

Belongings Copy(const pouch::PouchData& pouch) {
    Belongings own;
    own.hp = pouch.hp;
    own.maxHp = pouch.maxHp;
    own.fp = pouch.fp;
    own.maxFp = pouch.maxFp;
    own.ap = pouch.ap;
    own.maxAp = pouch.maxAp;
    own.level = pouch.level;
    own.maxHpBase = pouch.maxHpBase;
    own.maxFpBase = pouch.maxFpBase;
    own.freeBp = pouch.unallocatedBp;
    own.maxBp = pouch.maxBp;
    own.bootsLv = pouch.bootsLv;
    own.hammerLv = pouch.hammerLv;
    own.starStones = pouch.starStones;
    std::copy(std::begin(pouch.keyItems), std::end(pouch.keyItems), own.keyItems);
    std::copy(std::begin(pouch.haveItems), std::end(pouch.haveItems), own.haveItems);
    std::copy(std::begin(pouch.haveBadges), std::end(pouch.haveBadges), own.haveBadges);
    std::copy(std::begin(pouch.equipBadges), std::end(pouch.equipBadges), own.equipBadges);
    std::copy(std::begin(pouch.party), std::end(pouch.party), own.party);
    return own;
}

void Swap(Belongings* own, pouch::PouchData* pouch) {
    std::swap(own->hp, pouch->hp);
    std::swap(own->maxHp, pouch->maxHp);
    std::swap(own->fp, pouch->fp);
    std::swap(own->maxFp, pouch->maxFp);
    std::swap(own->ap, pouch->ap);
    std::swap(own->maxAp, pouch->maxAp);
    std::swap(own->level, pouch->level);
    std::swap(own->maxHpBase, pouch->maxHpBase);
    std::swap(own->maxFpBase, pouch->maxFpBase);
    std::swap(own->freeBp, pouch->unallocatedBp);
    std::swap(own->maxBp, pouch->maxBp);
    std::swap(own->bootsLv, pouch->bootsLv);
    std::swap(own->hammerLv, pouch->hammerLv);
    std::swap(own->starStones, pouch->starStones);
    std::swap(own->keyItems, pouch->keyItems);
    std::swap(own->haveItems, pouch->haveItems);
    std::swap(own->haveBadges, pouch->haveBadges);
    std::swap(own->equipBadges, pouch->equipBadges);
    std::swap(own->party, pouch->party);
}

void MakePouch(const PortVersusSide& side, const Extras& extras, pouch::PouchData* pouch) {
    for (std::string& item : pouch->haveItems) {
        item = pouch::ITEM_NULL;
    }
    for (s32 i = 0; i < pouch::BADGE_COUNT; i++) {
        pouch->haveBadges[i] = pouch::ITEM_NULL;
        pouch->equipBadges[i] = pouch::ITEM_NULL;
    }
    for (s32 i = 1; i < pouch::PARTY_COUNT; i++) {
        pouch::PouchParty& party = pouch->party[i];
        party.joined = extras.card != PORT_VERSUS_CARD_SOLO && std::count(side.partners, side.partners + PORT_VERSUS_PARTNERS, i) != 0;
        party.away = false;
        party.lv = static_cast<s16>(side.partnerRank);
    }
    pouch->level = static_cast<s16>(side.level);
    pouch->maxHpBase = static_cast<s16>(portVersusMaxHp(&side));
    pouch->maxFpBase = static_cast<s16>(portVersusMaxFp(&side));
    pouch->maxBp = static_cast<s16>(portVersusBp(&side));
    // The levels of the boots and the hammer are counted from the key items at times.
    const int gear = extras.card == PORT_VERSUS_CARD_BASIC_GEAR ? 1 : side.gear;
    SetKeyItem(pouch, "ITEM_KEY_BOOTS_LV1", true);
    SetKeyItem(pouch, "ITEM_KEY_BOOTS_LV2", gear >= 2);
    SetKeyItem(pouch, "ITEM_KEY_BELLOWS", gear >= 3);
    SetKeyItem(pouch, "ITEM_KEY_HAMMER_LV1", true);
    SetKeyItem(pouch, "ITEM_KEY_KAITEN_HAMMER", gear >= 2);
    SetKeyItem(pouch, "ITEM_KEY_HAMMER_LV3", gear >= 3);
    pouch->bootsLv = pouch->hammerLv = static_cast<char>(gear);
    pouch->starStones = 0xff;
    pouch->maxAp = SP_MOST;
    pouch->ap = extras.card == PORT_VERSUS_CARD_CROWD ? 300 : 0;
    pouch->starPoint = 0;
    s32 count = 0;
    for (const short badge : side.badges) {
        const char* const name = badge != 0 && extras.card != PORT_VERSUS_CARD_NO_BADGES ? GetItemName(badge) : nullptr;
        if (name != nullptr && count < pouch::BADGE_COUNT) {
            pouch->haveBadges[count] = name;
            pouch->equipBadges[count++] = name;
        }
    }
    count = 0;
    for (const short item : side.items) {
        const char* const name = item != 0 && extras.card != PORT_VERSUS_CARD_NO_ITEMS ? GetItemName(item) : nullptr;
        if (name != nullptr) {
            pouch->haveItems[count++] = name;
        }
    }
    pouch->hp = pouch->fp = 0;
    pouch->reviseMarioParam();
    pouch->revisePartyParam();
    pouch->hp = pouch->maxHp;
    pouch->fp = pouch->maxFp;
    if (extras.card == PORT_VERSUS_CARD_DANGER) {
        pouch->hp = std::max<s16>(pouch->maxHp / 3, 1);
    } else if (extras.card == PORT_VERSUS_CARD_SUDDEN) {
        pouch->hp = 1;
    }
    for (s32 i = 1; i < pouch::PARTY_COUNT; i++) {
        pouch->party[i].hp = extras.card == PORT_VERSUS_CARD_SUDDEN ? 1 : pouch->party[i].maxHp;
    }
    if (extras.isUnderdog) {
        pouch->ap = std::min<s16>(pouch->ap + 200, pouch->maxAp);
        pouch->maxHpBase += 5;
        pouch->maxHp += 5;
        pouch->hp += 5;
    }
}

void MakeLadderSide(int rung, PortVersusSide* side) {
    static const char* const BADGES[] = {
        "ITEM_BADGE_GATSUN_JUMP",   "ITEM_BADGE_GATSUN_NAGURI", "ITEM_BADGE_TUGITUGI_JUMP",    "ITEM_BADGE_JISHIN_HAMMER",
        "ITEM_BADGE_BOUGYO_PLUS",   "ITEM_BADGE_POWER_PLUS",    "ITEM_BADGE_NICE_DE_BOUGYO",   "ITEM_BADGE_HEART_FUERU",
        "ITEM_BADGE_FLOWER_FUERU",  "ITEM_BADGE_RENZOKU_JUMP",  "ITEM_BADGE_FIRE_NAGURI",      "ITEM_BADGE_ICE_NAGURI",
        "ITEM_BADGE_CONFUSE_HAMMER", "ITEM_BADGE_TSURANUKI_NAGURI", "ITEM_BADGE_TATSUMAKI_JUMP", "ITEM_BADGE_NEMURASE_FUMI",
        "ITEM_BADGE_FUNYAFUNYA_JUMP", "ITEM_BADGE_HAMMER_NAGERU", "ITEM_BADGE_POWER_PLUS_P",   "ITEM_BADGE_BOUGYO_PLUS_P",
        "ITEM_BADGE_NICE_DE_BOUGYO_P", "ITEM_BADGE_HEART_FUERU_P",
    };
    static const char* const BAG[] = {
        "ITEM_USE_KINOKO",        "ITEM_USE_HONEY_SYRUP", "ITEM_USE_FIRE_FLOWER", "ITEM_USE_SUPER_KINOKO", "ITEM_USE_KAMINARI_DOKKAN",
        "ITEM_USE_KOORINO_IBUKI", "ITEM_USE_MAPLE_SYRUP", "ITEM_USE_POW_BLOCK",   "ITEM_USE_ULTRA_KINOKO", "ITEM_USE_YURAYURA_JISHIN",
    };
    const PortVersusSide& mario = portVersusSetup()->side[0];
    s_Seed = 0x9E3779B9u * static_cast<unsigned>(rung) ^ 0x7F4A7C15u;
    s_Seed = s_Seed == 0 ? 1 : s_Seed;
    Pick(1);
    *side = PortVersusSide();
    side->level = std::clamp(mario.level - 3 + rung, 1, 30);
    for (int i = 1; i < side->level; i++) {
        const int drawn = Pick(4);  // half to HP, a quarter each to FP and BP
        (drawn < 2 ? side->hpUps : drawn == 2 ? side->fpUps : side->bpUps)++;
    }
    side->gear = side->level < 8 ? 1 : side->level < 18 ? 2 : 3;
    side->partnerRank = side->level < 10 && rung < 4 ? 0 : side->level < 20 && rung < 8 ? 1 : 2;
    int free[pouch::PARTY_COUNT], count = 0;
    for (int i = 1; i < pouch::PARTY_COUNT; i++) {
        if (std::count(mario.partners, mario.partners + PORT_VERSUS_PARTNERS, i) == 0) {
            free[count++] = i;
        }
    }
    for (int i = 0; i < PORT_VERSUS_PARTNERS && count > 0; i++) {
        const int at = Pick(count);
        side->partners[i] = free[at];
        free[at] = free[--count];
    }
    count = 0;
    for (int tries = 0; tries < 40 && count < PORT_VERSUS_BADGES; tries++) {
        const int badge = GetItemNumber(BADGES[Pick(static_cast<int>(std::size(BADGES)))]);
        if (portVersusBadgeAllowed(badge, nullptr) && GetCost(badge) > 0 && portVersusBpUsed(side) + GetCost(badge) <= portVersusBp(side)) {
            side->badges[count++] = static_cast<short>(badge);
        }
    }
    count = std::min(2 + rung / 2, PORT_VERSUS_ITEMS);
    for (int i = 0; i < count; i++) {
        side->items[i] = static_cast<short>(GetItemNumber(BAG[Pick(rung < 5 ? 8 : static_cast<int>(std::size(BAG)))]));
    }
    side->controller = PORT_VERSUS_COMPUTER;
    side->skill = rung <= 2 ? PORT_VERSUS_EASY : rung <= 5 ? PORT_VERSUS_NORMAL : PORT_VERSUS_HARD;
}

const char* GetFirstPartner(const PortVersusSide& side) {
    for (const int partner : side.partners) {
        if (partner > 0 && partner < pouch::PARTY_COUNT) {
            return PARTNERS[partner];
        }
    }
    return PARTNERS[0];
}

const char* GetStageBattle(int stage) {
    // The Glitz Pit, Petal Meadows, Hooktail Castle, Boggly Woods, Creepy Steeple, Keelhaul Key, the Palace of Shadow, the sewers.
    static const char* const BATTLES[PORT_VERSUS_STAGES] = {
        "tou_rank_1",      "hei_04_01_off_1",  "gon_02_03_off_1",  "win_00_04_off_1",
        "jin_00_04_off_1", "muj_02_01_off_01", "las_04_01_off_1", "tik_01_02_off_1",
    };
    return BATTLES[stage >= 0 && stage < PORT_VERSUS_STAGES ? stage : 0];
}

}  // namespace versus
}  // namespace pce

using namespace pce::versus;

// What the shared pages and the rules ask of a game (port/versus.h, port/versus_rules.h).
extern "C" {

void portVersusGameDefaults(PortVersusSetup* setup) {
    static const char* const BADGES[2][3] = {{"ITEM_BADGE_GATSUN_JUMP", "ITEM_BADGE_GATSUN_NAGURI", "ITEM_BADGE_BOUGYO_PLUS"},
                                             {"ITEM_BADGE_TUGITUGI_JUMP", "ITEM_BADGE_JISHIN_HAMMER", "ITEM_BADGE_NICE_DE_BOUGYO"}};
    static const int FIRST_PARTNERS[2][3] = {{pouch::PARTY_CHRISTINE, pouch::PARTY_NOKOTARO, pouch::PARTY_CLOUD},
                                             {pouch::PARTY_YOSHI, pouch::PARTY_VIVIAN, pouch::PARTY_BARREL}};
    static const char* const BAG[] = {"ITEM_USE_KINOKO", "ITEM_USE_KINOKO", "ITEM_USE_HONEY_SYRUP", "ITEM_USE_FIRE_FLOWER"};
    for (int i = 0; i < 2; i++) {
        PortVersusSide& side = setup->side[i];
        std::copy(FIRST_PARTNERS[i], FIRST_PARTNERS[i] + 3, side.partners);
        for (int k = 0; k < 3; k++) {
            side.badges[k] = static_cast<short>(GetItemNumber(BADGES[i][k]));
        }
        for (int k = 0; k < 4; k++) {
            side.items[k] = static_cast<short>(GetItemNumber(BAG[k]));
        }
    }
}

void portVersusGameClamp(PortVersusSide* side) {
    for (int& partner : side->partners) {
        partner = partner < 0 || partner >= pouch::PARTY_COUNT ? 0 : partner;
    }
    const PortVersusRules all = {0, 0, 1, 0, 0, 0, 0, 0, 0, {}};
    for (short& badge : side->badges) {
        badge = badge != 0 && portVersusBadgeAllowed(badge, &all) ? badge : 0;
    }
    for (short& item : side->items) {
        item = item != 0 && portVersusItemAllowed(item) ? item : 0;
    }
}

int portVersusBadgeFlagged(int item) { return Has(LUCK_BADGES, GetItemName(item)) ? 1 : 0; }

int portVersusBadgeAllowed(int item, const PortVersusRules* rules) {
    const char* const name = GetItemName(item);
    if (name == nullptr || strncmp(name, "ITEM_BADGE_", 11) != 0 || Has(USELESS_BADGES, name) || GetData(item) == nullptr) {
        return 0;
    }
    return portVersusBadgeFlagged(item) == 0 || (rules != nullptr && rules->luckBadges != 0) ? 1 : 0;
}

int portVersusItemAllowed(int item) { return Has(ITEMS, GetItemName(item)) ? 1 : 0; }

int portVersusBp(const PortVersusSide* side) { return 3 + 3 * side->bpUps; }
int portVersusMaxHp(const PortVersusSide* side) { return 10 + 5 * side->hpUps; }
int portVersusMaxFp(const PortVersusSide* side) { return 5 + 5 * side->fpUps; }

int portVersusBpUsed(const PortVersusSide* side) {
    int used = 0;
    for (const short badge : side->badges) {
        used += badge != 0 ? GetCost(badge) : 0;
    }
    return used;
}

const char* portVersusCheck(const PortVersusSetup* setup, int side) {
    const PortVersusSide& own = setup->side[side];
    if (own.hpUps + own.fpUps + own.bpUps != own.level - 1) {
        return "Share out every level-up between HP, FP and BP.";
    }
    if (portVersusBpUsed(&own) > portVersusBp(&own)) {
        return "The badges need more BP than this side has.";
    }
    for (const short badge : own.badges) {
        if (badge != 0 && !portVersusBadgeAllowed(badge, &setup->rules)) {
            return "A luck badge is on, and the rules don't allow them.";
        }
    }
    const int* const others = setup->side[!side].partners;
    for (const int partner : own.partners) {
        if (partner != 0 && std::count(others, others + PORT_VERSUS_PARTNERS, partner) != 0) {
            return "A partner can fight on one side only.";
        }
    }
    return nullptr;
}

}  // extern "C"
