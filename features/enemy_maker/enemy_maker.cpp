// The player's own versions of the game's enemies in this game's battles (Paper Cut's Enemy maker,
// extern/paper_cut/include/port/enemy_variant.h: its page makes, keeps and shares them). A version changes every enemy of its
// kind as it enters a battle. A kind is the number it has in the GameCube version.
#include "encore/enemy_maker.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <mutex>
#include <string>
#include <vector>

#include "enemy_maker.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "hud/hud.h"
#include "ui/hud/monosiri.h"
#include "msg/manager.h"
#include "msg/text_writer.h"
#include "paper_cut/comfort_setting.h"
#include "paper_cut/text_tags.h"
#include "port/battlex.h"
#include "port/enemy_variant.h"
#include "port/pm64_enemy.h"
#include "remix/sets.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"
#include "wld/btl/unit/parts.h"

namespace pce {
namespace enemy_maker {
namespace {

using namespace wld::btl;

const u32 NO_COLOR = 0xffffffff;

// The unit names of the kinds, in the order of their numbers, from 1 on. This game's own two, Whacka and Prince Mush, have the
// numbers of two that neither game ever puts into a battle (ufo and powan): a number has to be one of the GameCube game's.
const char* const KINDS[] = {
    "kuriboo", "patakuri", "togekuri", "hinnya", "hannya", "kanbu1", "monban", "gesso", "gesso_left_arm",
    "gesso_right_arm", "togenoko", "kamec", "kamec_bunsin", "nokonoko", "patapata", "chorobon", "honenoko", "sinnosuke",
    "togedaruma", "gold_chorobon", "chorobon_gundan", "red_honenoko", "gonbaba", "monochrome_kurokumorn",
    "monochrome_pakkun", "monochrome_sinemon", "piders", "gundan_zako", "barriern", "barriern_satellite", "majolyne1",
    "marilyn1", "vivian1", "magnum_battender", "rocket_punch", "kurikuri", "nokonoko_fighter", "patapata_fighter",
    "sambo", "jyugem", "togezo", "hyper_sinnosuke", "bomhei", "borodo", "borodo_king", "crimson_togemet", "ura_noko",
    "ura_pata", "kamec_red", "kamec_red_bunsin", "kamec_white", "kamec_white_bunsin", "kamec_green",
    "kamec_green_bunsin", "dark_keeper", "hammer_bros", "boomerang_bros", "fire_bros", "burst_wanwan", "togenoko_ace",
    "iron_sinemon", "iron_sinemon2", "koopa", "champion", "macho_gance", "hyper_kuriboo", "hyper_patakuri",
    "hyper_togekuri", "pansy", "twinkling_pansy", "hyper_sinemon", "met", "togemet", "basabasa", "teresa",
    "atmic_teresa", "hatena", "hatena", "rampell", "gullible_christine", "gullible_nokotarou", "gullible_yoshi",
    "gullible_clauda", "hermos", "bubble", "green_chorobon", "flower_chorobon", "poison_pakkun", "patamet",
    "killer_cannon", "killer", "heavy_bom", "cortez", "honeduka", "cortez_claw", "cortez_rapier", "cortez_sword",
    "cortez_saber", "kanbu3", "gundan_zako_group1", "gundan_zako_group2", "gundan_zako_group3", "kurokumorn",
    "sambo_mummy", "patatogemet", "purple_teresa", "moamoa", "moamoa_tentacle_a", "moamoa_tentacle_b",
    "moamoa_tentacle_c", "moamoa_mouth", "bllizard", "ice_pakkun", "sinemon", "barriern_z", "barriern_satellite_z",
    "barriern_custom", "barriern_custom_satellite", "gundan_zako_magician", "gundan_zako_elite",
    "magnum_battender_mkii", "rocket_punch_mkii", "basabasa_chururu", "phantom", "super_killer_cannon", "super_killer",
    "wanwan", "super_mahorn", "super_mahorn_bunsin", "karon", "black_karon", "bunbaba", "majolyne4", "marilyn4",
    "rampell", "rampell", "rampell", "rampell", "rampell", "rampell", "rampell", "rampell", "rampell", "koopa",
    "kamec_obaba", "batten_leader", "batten_satellite", "black_peach", "shadow_queen", "shadow_queen", "shadow_queen",
    "shadow_queen", "yami_kuriboo", "yami_patakuri", "yami_togekuri", "yami_noko", "yami_pata", "badge_borodo",
    "hyper_jyugem", "hyper_togezo", "mahorn", "pakkun_flower", "hennya", "churantalar", "yamitogedaruma", "dokugassun",
    "basabasa_green", "giant_bomb", "mahorn_custom", "mahorn_custom_bunsin", "zonbaba", "crimson_met",
    "crimson_patamet", "crimson_patatogemet", "hyper_bomhei", "ultra_bomhei", "christine", "frankli", "frankli",
    "frankli", "act_mario", "act_clauda", "act_teresa", "act_atmic_teresa", "act_kinopio", "act_kinopiko", "test",
    "kanbu2", "majolyne2", "marilyn2", "vivian2", "majolyne3", "marilyn3", "mecha_kuri", "mecha_kame", "okorl",
    "yowarl", "tuyonarl", "wanawana", "minarai_kamec", "heiho", "dancing_heiho", "fire_heiho", "command_heiho",
    "black_heiho", "hatty", "kohatty", "koburon", "prince_mash", "fighter", "nancy", "master", "reporter", "hotdog_master",
    "marco",
};
const int KIND_COUNT = static_cast<int>(sizeof(KINDS) / sizeof(KINDS[0]));

const int GOOMBA_BROS = 36;  // they are called what every Goomba is, but have a kind of their own

const char* GetUnitName(int kind) { return kind >= 1 && kind <= KIND_COUNT ? KINDS[kind - 1] : ""; }

typedef PortEnemyVariant Foe;

std::mutex s_Lock;  // Paper Cut's page isn't on the game's thread
std::vector<Foe> s_Handed;
bool s_IsHanded = false;

std::vector<Foe> s_Own;    // the player's, for every battle while "enemy_variants" is on
std::vector<Foe> s_Armed;  // those of a mode's battle, in their place
std::vector<Foe> s_OfSet;  // those of this battle that a set of Master Quest has a version of (remix/sets.h); they count first

const std::vector<Foe>& GetFoes() {
    static const std::vector<Foe> s_None;
    static const paper_cut::Setting s_IsOn("enemy_variants");
    return !s_Armed.empty() ? s_Armed : s_IsOn.IsOn() ? s_Own : s_None;
}

bool IsKind(const unit::BTLUNIT* unit, int kind) {
    if (kind == EVERY_KIND) {
        return true;
    }
    if (kind == GOOMBA_BROS || unit->m_Kind == "UNITKIND_ENEMY_KURIKURI") {
        return kind == GOOMBA_BROS && unit->m_Kind == "UNITKIND_ENEMY_KURIKURI";
    }
    return strcmp(unit->m_UnitData->m_UnitName, GetUnitName(kind)) == 0;
}

// ---- The names ----

std::string GetNameLabel(int kind) { return std::string("btl_un_") + GetUnitName(kind); }

/** The names that stand in the game's place now: the label and the game's own text, to be put back. */
std::vector<std::pair<std::string, std::u16string>> s_Replaced;

std::u16string GetGameName(int kind) {
    const std::string label = GetNameLabel(kind);
    for (const auto& replaced : s_Replaced) {
        if (replaced.first == label) {
            return replaced.second;
        }
    }
    // Names have no tags, so they end at the first zero.
    return msg::AsChar16(msg::g_Manager->getText(label.c_str()));
}

/** The messages of tattles that say something else now. Taken away, the game's own are back. */
std::vector<std::string> s_Tattles;

/** Has the game call the kinds by the player's names, or by its own again. Not proven in play: every place that names one. */
void SetNames(bool isOn) {
    for (const auto& replaced : s_Replaced) {
        features::SetText(replaced.first, replaced.second);
    }
    s_Replaced.clear();
    for (const std::string& tattle : s_Tattles) {
        features::ClearText(tattle);
    }
    s_Tattles.clear();
    std::vector<Foe> named = s_OfSet;
    named.insert(named.end(), GetFoes().begin(), GetFoes().end());
    for (const Foe& foe : named) {
        const std::string label = GetNameLabel(foe.baseKind);
        const bool isTaken = std::any_of(s_Replaced.begin(), s_Replaced.end(),
                                         [&](const std::pair<std::string, std::u16string>& r) { return r.first == label; });
        if (isOn && foe.name[0] != '\0' && !isTaken) {
            s_Replaced.push_back({label, GetGameName(foe.baseKind)});
            features::SetText(label, features::ToWide(foe.name));
        }
        // What Goombella says of it, as Paper Cut has it (portEnemyVariantTattle).
        const ::ui::hud::MonosiriData* const data = 
            isOn && !isTaken && foe.tattle[0] != '\0' ? ::ui::hud::GetMonosiriData(("UNITKIND_ENEMY_" + features::ToCapitals(GetUnitName(foe.baseKind))).c_str()) : nullptr;
        if (data != nullptr && data->tattle != nullptr) {
            s_Tattles.push_back(data->tattle);
            features::SetText(data->tattle, paper_cut::ToGameText(foe.tattle));
        }
    }
}

// ---- The battles ----

/** The versions of the units of this battle, by their numbers. Copies: the list may change meanwhile. */
struct Mark {
    const unit::BTLUNIT* unit = nullptr;
    Foe foe;
} s_Marks[UNIT_MAX];

const Foe* GetFoe(const unit::BTLUNIT* unit) {
    return unit != nullptr && unit->m_Id >= 0 && unit->m_Id < UNIT_MAX && s_Marks[unit->m_Id].unit == unit
               ? &s_Marks[unit->m_Id].foe : nullptr;
}

void SetHp(unit::BTLUNIT* unit, int hp) {
    unit->m_MaxHp = unit->m_BaseMaxHp = hp;
    unit->setHp(static_cast<s16>(hp));
}

void Change(unit::BTLUNIT* unit, const Foe& foe) {
    int pm64Hp = 0, pm64Attack = 0;
    if (foe.pm64 > 0 && foe.hpPercent > 0) {
        portPm64VariantNumbers(&foe, &pm64Hp, &pm64Attack);  // the HP it has in that game, not those of whom it comes as
    }
    SetHp(unit, pm64Hp > 0 ? pm64Hp : std::clamp(unit->m_MaxHp * foe.hpPercent / 100 + foe.hpAdd, 1, 9999));
    const f32 size = foe.sizePercent / 100.0f;
    unit->m_BaseScale = unit->m_BaseScale * size;
    unit->m_Width = static_cast<s32>(unit->m_Width * size);
    unit->m_Height = static_cast<s32>(unit->m_Height * size);
    if (foe.color != NO_COLOR) {
        for (unit::UNITPARTS* part = unit->m_Parts; part != nullptr; part = part->m_Next) {
            part->m_BaseRed = static_cast<u8>(foe.color >> 24);
            part->m_BaseGreen = static_cast<u8>(foe.color >> 16);
            part->m_BaseBlue = static_cast<u8>(foe.color >> 8);
        }
    }
}

/** Has the weapon also do what the enemy borrows: chances in a hundred, turns and strength as in the GameCube version. */
void Add(int move, data::WEAPON* weapon) {
    switch (move) {
    case PORT_VARIANT_MOVE_BURN:
        weapon->m_FireRate = 60;
        weapon->m_FireTurn = 3;
        break;
    case PORT_VARIANT_MOVE_FREEZE:
        weapon->m_FreezeRate = 40;
        weapon->m_FreezeTurn = 2;
        break;
    case PORT_VARIANT_MOVE_POISON:
        weapon->m_PoisonRate = 70;
        weapon->m_PoisonTurnMin = weapon->m_PoisonTurn = 3;
        weapon->m_PoisonStrength = 1;
        break;
    case PORT_VARIANT_MOVE_ELECTRIC:
        weapon->m_BiribiriRate = 50;
        weapon->m_BiribiriTurn = 3;
        break;
    case PORT_VARIANT_MOVE_SLEEP:
        weapon->m_SleepRate = 50;
        weapon->m_SleepTurn = 2;
        break;
    case PORT_VARIANT_MOVE_DIZZY:
        weapon->m_GuruguruRate = 50;
        weapon->m_GuruguruTurn = 2;
        break;
    case PORT_VARIANT_MOVE_CONFUSE:
        weapon->m_KonranRate = 50;
        weapon->m_KonranTurn = 2;
        break;
    case PORT_VARIANT_MOVE_TINY:
        weapon->m_SizeChangeRate = 60;
        weapon->m_SizeChangeTurn = 3;
        weapon->m_SizeChangeStrength = -2;
        break;
    case PORT_VARIANT_MOVE_SOFT:
        weapon->m_DefenceChangeRate = 60;
        weapon->m_DefenceChangeTurn = 3;
        weapon->m_DefenceChangeStrength = -2;
        break;
    case PORT_VARIANT_MOVE_STOP:
        weapon->m_StopRate = 40;
        weapon->m_StopTurn = 2;
        break;
    default:
        break;
    }
}

/** The names go with the versions that count now. */
features::EachFrame s_Frame([] {
    static std::vector<std::pair<int, std::string>> s_Named;
    {
        std::lock_guard<std::mutex> lock(s_Lock);
        if (s_IsHanded) {
            s_IsHanded = false;
            s_Own = s_Handed;
        }
    }
    if (!hud::IsInBattle()) {
        s_OfSet.clear();
    }
    std::vector<std::pair<int, std::string>> names;
    for (const Foe& foe : s_OfSet) {
        names.push_back({foe.baseKind, foe.name});
    }
    if (hud::IsInGame()) {  // the game's messages are there once a file is played
        for (const Foe& foe : GetFoes()) {
            names.push_back({foe.baseKind, foe.name});
        }
    }
    if (names != s_Named) {
        s_Named = names;
        SetNames(!names.empty());
    }
});

}  // namespace

// (features/paper_cut/fights_numbers.h declares it: Paper Cut's code knows the enemies by these numbers)
const char* GetKindTag(int number) { return GetUnitName(number); }

int FindKind(const std::string& name) {
    for (int kind = 1; kind <= KIND_COUNT; kind++) {
        if (features::ToCapitals(GetUnitName(kind)) == name) {
            return kind;
        }
    }
    return 0;
}

void Arm(const PortEnemyVariant* foes, int count) { s_Armed.assign(foes, foes + std::max(count, 0)); }
bool HasArmed() { return !s_Armed.empty(); }
std::vector<PortEnemyVariant> GetCounted() { return GetFoes(); }

}  // namespace enemy_maker
}  // namespace pce

using namespace pce::enemy_maker;

void pce_ChangeEnemy(unit::BTLUNIT* unit) {
    if (unit == nullptr || unit->m_Id < 0 || unit->m_Id >= UNIT_MAX) {
        return;
    }
    // The number may have belonged to a unit that fell.
    Mark& mark = s_Marks[unit->m_Id];
    mark.unit = nullptr;
    if (unit->m_Belong != unit::BTL_BELONG_MONSTER || unit->m_UnitData == nullptr ||
        unit->m_UnitData->m_UnitName == nullptr) {
        return;
    }
    if (const Foe* const ofSet = pce::remix::GetVersion(unit)) {
        mark.unit = unit;
        mark.foe = *ofSet;
        if (std::none_of(s_OfSet.begin(), s_OfSet.end(), [&](const Foe& foe) { return foe.baseKind == ofSet->baseKind; })) {
            s_OfSet.push_back(*ofSet);
        }
        Change(unit, *ofSet);
        fprintf(stderr, "[enemies] %s of the set has %d HP\n", unit->m_UnitData->m_UnitName, unit->m_Hp);
        return;
    }
    for (const Foe& foe : GetFoes()) {
        if (IsKind(unit, foe.baseKind)) {
            mark.unit = unit;
            mark.foe = foe;
            Change(unit, foe);
            fprintf(stderr, "[enemies] %s has %d HP\n", unit->m_UnitData->m_UnitName, unit->m_Hp);
            return;
        }
    }
}

data::WEAPON* pce_ChangeEnemyWeapon(const unit::BTLUNIT* attacker, data::WEAPON* weapon) {
    // The copies stay for a while: a hit may set off another one.
    static data::WEAPON s_Copies[4];
    static u32 s_Next = 0;
    const Foe* foe = GetFoe(attacker);
    if (foe == nullptr || weapon == nullptr || foe->move == PORT_VARIANT_MOVE_NONE || foe->move == PORT_VARIANT_MOVE_DRAIN ||
        data::GetDamageFunction(weapon->m_DamageFunction) == nullptr) {
        return weapon;
    }
    data::WEAPON* copy = &s_Copies[s_Next++ % 4];
    *copy = *weapon;
    Add(foe->move, copy);
    return copy;
}

s32 pce_ChangeEnemyDamage(unit::BTLUNIT* attacker, const unit::BTLUNIT* target, s32 damage, u32* result) {
    const Foe* by = GetFoe(attacker);
    const Foe* on = GetFoe(target);
    if ((by == nullptr && on == nullptr) || damage < 0 || (*result & (BTL_CODE_FLAG_ABSORB | BTL_CODE_FLAG_INVALID_ATTACK)) != 0) {
        return damage;
    }
    if (damage == 0) {
        // Only less defence than the game's lets a hit through that did nothing.
        if (on == nullptr || on->defense >= 0) {
            return 0;
        }
        *result = (*result & ~0xffu) | BTL_CODE_DMG_NORMAL;
    } else if (by != nullptr) {
        damage += by->attack;
    }
    damage = std::max(0, damage - (on != nullptr ? on->defense : 0));
    if (damage == 0) {
        *result = (*result & ~0xffu) | BTL_CODE_DMG_NOTHING;
    } else if (by != nullptr && by->move == PORT_VARIANT_MOVE_DRAIN) {
        attacker->recoverHp(damage);
    }
    return damage;
}

s32 pce_GetEnemyCoins(const unit::BTLUNIT* unit) {
    const Foe* foe = GetFoe(unit);
    return foe != nullptr ? foe->coins : 0;
}

extern "C" void portBattlexSetUserVariants(const struct PortEnemyVariant* list, int count) {
    std::lock_guard<std::mutex> lock(s_Lock);
    s_Handed.assign(list, list + std::max(count, 0));
    s_IsHanded = true;
}
