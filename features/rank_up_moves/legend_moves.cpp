// See legend_moves.h. Paper Cut's numbers (its legend_rank_pc.c), on this game's weapons.
#include "legend_moves.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <string>

#include "as/manager.h"
#include "as/register.h"
#include "encore/legend_moves.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "framework/scripts.h"
#include "game_ui/game_ui.h"
#include "paper_cut/linked_members.h"
#include "paper_cut/text_tags.h"
#include "pouch/pouch.h"
#include "wld/btl/ac.h"
#include "wld/btl/ac/constants.h"
#include "wld/btl/battle.h"
#include "wld/btl/command.h"
#include "wld/btl/constants.h"
#include "wld/btl/seq/constants.h"
#include "wld/btl/seq/steps.h"
#include "wld/btl/seq_command.h"
#include "wld/btl/target.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"

extern "C" const char* portTrGame(const char* text);

namespace pce {
namespace legend {
namespace {

using namespace wld::btl;
using data::WEAPON;
using unit::BTLUNIT;

struct Move {
    const char* own;  // the partner's move that it is made of
    const char *name, *about;  // Paper Cut's texts
    s32 fp;
};

// By the partner's number (PARTY_*).
const Move MOVES[pouch::PARTY_COUNT] = {
    {},
    {"PARTY_WEAPON_PKR_RENZOKU_ZUTSUKI", "Bonk Parade",
     "Headbonk every enemy on the ground in a row. Press {A} as you land on each one: a miss ends the parade.", 5},
    {"PARTY_WEAPON_PNK_LV2", "Ever Shell", "Shell Shield whose shell regrows 1 HP at the start of each turn, for 5 turns.", 6},
    {"PARTY_WEAPON_PBM_LV3", "Mega Bob-ombast", "Bob-ombast with a blast that goes through every enemy's Defense.", 11},
    {"PARTY_WEAPON_PYS_LV3", "Dizzy Stampede", "Stampede that can leave the enemies it tramples dizzy.", 8},
    {"PARTY_WEAPON_PWD_LV2", "Kiss of Life", "Lip Lock that shares the HP Flurrie drains with Mario.", 5},
    {"PARTY_WEAPON_PTR_LV2", "Hex Jinx", "Fiery Jinx whose shadows also lower every enemy's Attack by 1 for 2 turns.", 8},
    {"PARTY_WEAPON_PCR_KISS", "Sweet Smooch", "Smooch that also restores FP: half the HP it heals.", 11},
};
const char PARADE[] = "legend::BonkParade";
const s32 DIZZY_RATE = 10, DIZZY_TURNS = 2, WEAKER_TURNS = 2, REGROW_TURNS = 5;

WEAPON s_Moves[pouch::PARTY_COUNT];

/** The game's weapon with a move's numbers in it, while the move plays. */
struct Play {
    s32 party = 0;  // 0: none
    WEAPON* weapon = nullptr;
    WEAPON own;     // as it was
    BTLUNIT* unit = nullptr;
    s32 unitId = 0, targetId = -1;
    s32 targetHp = 0;
    bool isBegun = false, isShared = false;
} s_Play;

as::ScriptHandle s_Script;

const as::ScriptHandle* GetParade() {
    static bool s_IsLoaded = false;
    if (!s_IsLoaded) {
        s_IsLoaded = true;
        s_Script = features::LoadScript("rank_up_moves/bonk_parade.as");
    }
    return s_Script.get() != nullptr ? &s_Script : nullptr;
}

BTLUNIT* FindUnit(s32 id) { return id >= 0 && id < UNIT_MAX ? g_BattleWork->getUnit(id) : nullptr; }

/** The HP and FP that badges drain, as the partners' own scripts end. */
void DrainBadges() {
    if (BTLUNIT* const unit = FindUnit(as::Context::current()->m_BattleUnitId)) {
        const s32 hp = std::min(unit->m_HeartSuitoruPoint, unit->m_SuitoruPoint), fp = std::min(unit->m_FlowerSuitoruPoint, unit->m_SuitoruPoint);
        if (hp > 0) {
            unit::RunRecoverHpEvent(unit, hp);
        }
        if (fp > 0) {
            unit::RunRecoverFpEvent(unit, fp);
        }
    }
    as::Context::current()->done();
}
as::RegisterGlobalFunction s_DrainBadges("legend", asFUNCTION(DrainBadges), "void DrainBadges()");

/** What a move does after the partner's own part of it. */
void Finish() {
    BTLUNIT* const mario = g_BattleWork->getMario();
    if (s_Play.party == pouch::PARTY_NOKOTARO && mario != nullptr && (mario->m_Attribute & unit::UNITATTR_KouraGuard) != 0) {
        for (s32 i = 0; i < UNIT_MAX; i++) {
            BTLUNIT* const shell = FindUnit(i);
            if (shell != nullptr && shell->m_Belong == unit::BTL_BELONG_PLAYER && shell->m_Hp > 0 && shell->m_Kind == "UNITKIND_MARIO_KOURA") {
                shell->setStatus(STATUS_REGENERATION_HP, REGROW_TURNS, 1);
                fprintf(stderr, "[legend] the shell (%s, %d HP) regrows\n", shell->m_Kind.c_str(), shell->m_Hp);
            }
        }
    } else if (s_Play.party == pouch::PARTY_CHUCHULINA && mario != nullptr && mario->m_Hp > 0) {
        const s32 healed = g_BattleWork->m_AC->m_OutputParams[ac::ACOUTPUTPARAM_REPEATEDLY_LV_POWER];
        if (healed > 0) {
            unit::RunRecoverFpEvent(mario, (healed + 1) / 2);
        }
        fprintf(stderr, "[legend] %d HP healed, %d FP with them\n", healed, (healed + 1) / 2);
    }
}

/** The game's weapon is itself again. */
void End() {
    if (s_Play.weapon != nullptr) {
        *s_Play.weapon = s_Play.own;
    }
    s_Play = Play();
}

features::EachFrame s_EachFrame([] {
    if (s_Play.party == 0) {
        return;
    }
    if (g_BattleWork == nullptr || !g_BattleWork->m_Active) {
        s_Play = Play();  // the battle's data is gone, or is loaded anew
        return;
    }
    if (FindUnit(s_Play.unitId) != s_Play.unit) {
        End();
        return;
    }
    // What Flurrie sucks out does Mario good, too, as soon as she has it.
    BTLUNIT* const target = s_Play.party == pouch::PARTY_CLOUD ? FindUnit(s_Play.targetId) : nullptr;
    if (target != nullptr && !s_Play.isShared && target->m_Hp < s_Play.targetHp) {
        s_Play.isShared = true;
        BTLUNIT* const mario = g_BattleWork->getMario();
        const s32 hp = s_Play.targetHp - target->m_Hp;
        if (mario != nullptr && mario->m_Hp > 0) {
            unit::RunRecoverHpEvent(mario, hp);
        }
        fprintf(stderr, "[legend] Mario gets the %d HP, too\n", hp);
    }
    const bool isRunning = unit::IsEventRunning(s_Play.unit->m_AttackEventContext);
    s_Play.isBegun = s_Play.isBegun || isRunning;
    if (s_Play.isBegun && !isRunning) {
        Finish();
        End();
    }
});

}  // namespace

WEAPON* GetMove(s32 party) {
    if (party < 1 || party >= pouch::PARTY_COUNT) {
        return nullptr;
    }
    const Move& move = MOVES[party];
    const WEAPON* const own = s_Play.party == party ? &s_Play.own : data::GetWeapon(move.own);
    if (own == nullptr) {
        return nullptr;
    }
    static std::string s_Names[pouch::PARTY_COUNT], s_Abouts[pouch::PARTY_COUNT], s_Ids[pouch::PARTY_COUNT];
    if (s_Names[party].empty()) {
        s_Names[party] = "pc_legend_name_" + std::to_string(party);
        s_Ids[party] = "LEGEND_MOVE_" + std::to_string(party);
        s_Abouts[party] = "pc_legend_desc_" + std::to_string(party);
    }
    features::SetText(s_Names[party], paper_cut::ToGameText(portTrGame(move.name)));
    features::SetText(s_Abouts[party], game_ui::WrapHelp(paper_cut::ToGameText(portTrGame(move.about))));
    WEAPON& weapon = s_Moves[party];
    weapon = *own;
    weapon.m_Name = s_Ids[party].c_str();  // the game's own while it plays: its times for the presses go by that
    weapon.m_MsgName = s_Names[party].c_str();
    weapon.m_MsgExplain = s_Abouts[party].c_str();
    weapon.m_ItemValue = move.fp;
    switch (party) {
    case pouch::PARTY_CHRISTINE:
        weapon.m_TargetFlags = (weapon.m_TargetFlags & ~(data::WEAPON_TARGET_FLAG_COUNT_MASK | data::WEAPON_TARGET_FLAG_ONLY_BODIES)) |
                               data::WEAPON_TARGET_FLAG_ONLY_BODY | data::WEAPON_TARGET_FLAG_MULTIPLE;
        weapon.m_SpecialFlags &= ~data::WEAPON_SPECIAL_FLAG_DIMINISH_BY_HIT;
        weapon.m_AttackEvent = PARADE;
        break;
    case pouch::PARTY_BARREL:
        weapon.m_SpecialFlags |= data::WEAPON_SPECIAL_FLAG_PIERCE_DEFENCE;
        break;
    case pouch::PARTY_YOSHI:
        weapon.m_GuruguruRate = DIZZY_RATE;
        weapon.m_GuruguruTurn = DIZZY_TURNS;
        break;
    case pouch::PARTY_VIVIAN:
        weapon.m_AttackChangeRate = 100;
        weapon.m_AttackChangeTurn = WEAKER_TURNS;
        weapon.m_AttackChangeStrength = -1;
        break;
    default:
        break;
    }
    return &weapon;
}

}  // namespace legend
}  // namespace pce

using namespace pce::legend;

s32 pce_AddLegendMoves(CommandWork* command, BTLUNIT* unit, s32 kind, s32 count) {
    if (kind != seq::ACTCLASS_PARTY_TECH || unit == nullptr || unit->m_Belong != unit::BTL_BELONG_PLAYER || unit->m_KindId != UNITKIND_PARTY ||
        count <= 0 || count >= static_cast<s32>(sizeof(command->m_Weapons) / sizeof(command->m_Weapons[0]))) {
        return count;
    }
    const s32 party = g_BattleWork->getPartyId(unit->m_Kind);
    WEAPON* const weapon = HasRank(party) ? GetMove(party) : nullptr;
    // Whoever stands in the partner's place has moves of his own.
    if (weapon == nullptr || linked::GetWorn(party) != party) {
        return count;
    }
    CommandWeapon& entry = command->m_Weapons[count];
    entry = command->m_Weapons[0];
    entry.m_Weapon = weapon;
    entry.m_ItemIndex = -1;
    strcpy(entry.m_ItemId, "ITEM_NULL");
    strcpy(entry.m_Name, weapon->m_MsgName);
    entry.m_Icon = weapon->m_Icon;
    entry.m_Enable = false;
    entry.m_Disable = 0;
    return count + 1;
}

void pce_LegendMoveBegins(BTLUNIT* unit) {
    const WeaponTargetWork& targets = g_WeaponTargetWork;
    if (s_Play.party != 0 || unit == nullptr || targets.m_Weapon == nullptr) {
        return;
    }
    for (s32 party = 1; party < pouch::PARTY_COUNT; party++) {
        if (targets.m_Weapon != &s_Moves[party] || targets.m_AttackUnitId != unit->m_Id || g_BattleWork->getPartyId(unit->m_Kind) != party ||
            g_BattleWork->m_Command->m_ActKind != seq::ACTCLASS_PARTY_TECH) {
            continue;
        }
        WEAPON* const weapon = data::GetWeapon(MOVES[party].own);
        CommandWork* const command = g_BattleWork->m_Command;
        CommandWeapon& chosen = command->m_Weapons[command->m_PartyTechCursor.m_Index];
        if (weapon == nullptr || chosen.m_Weapon != &s_Moves[party]) {
            return;
        }
        s_Play.party = party;
        s_Play.weapon = weapon;
        s_Play.own = *weapon;
        s_Play.unit = unit;
        s_Play.unitId = unit->m_Id;
        if (targets.m_TargetCount > 0) {
            s_Play.targetId = targets.m_Targets[targets.m_Order[targets.m_Current]].m_UnitId;
            const BTLUNIT* const target = FindUnit(s_Play.targetId);
            s_Play.targetHp = target != nullptr ? target->m_Hp : 0;
        }
        // The scripts ask for the weapon by its name, some of them for the game's own.
        const char* const name = weapon->m_Name;
        *weapon = s_Moves[party];
        weapon->m_Name = name;
        chosen.m_Weapon = weapon;
        fprintf(stderr, "[legend] %s with %s\n", MOVES[party].name, name);
        return;
    }
}

const as::ScriptHandle* pce_GetLegendScript(const char* function) {
    return function != nullptr && strcmp(function, PARADE) == 0 ? GetParade() : nullptr;
}

const char* pce_GetLegendMove(s32 party) {
    const WEAPON* const weapon = HasRank(party) && linked::GetWorn(party) == party ? GetMove(party) : nullptr;
    return weapon != nullptr ? weapon->m_Name : nullptr;
}
const WEAPON* pce_FindLegendMove(const char* name) {
    for (s32 party = 1; party < pouch::PARTY_COUNT; party++) {
        if (s_Moves[party].m_Name != nullptr && strcmp(s_Moves[party].m_Name, name) == 0) {
            return &s_Moves[party];
        }
    }
    return nullptr;
}
const char* pce_GetLegendBase(const char* name) {
    const WEAPON* const move = pce_FindLegendMove(name);
    return move != nullptr ? MOVES[move - s_Moves].own : name;
}
