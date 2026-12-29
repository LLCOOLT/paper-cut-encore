// The moves of those who stand in the places of Mario's partners and whose scripts are Paper Cut's own: the battle's list shows theirs in
// place of the partner's. Also what a Pixl's moves ask of this game (features/gc_scripts/pixl_host.h).
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <string>

#include "encore/script_moves.h"
#include "../gc_scripts/luigi_moves.h"
#include "../gc_scripts/pixl_host.h"
#include "../gc_scripts/pm64_host.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "gc_scripts.h"
#include "linked_members.h"
#include "port/pixl.h"
#include "port/spm.h"
#include "pouch/pouch.h"
#include "text_tags.h"
#include "ui/hud/monosiri.h"
#include "wld/btl/battle.h"
#include "wld/btl/command.h"
#include "wld/btl/constants.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/seq/constants.h"
#include "wld/btl/seq_command.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/party/party.h"

using namespace wld::btl;
using wld::btl::unit::BTLUNIT;

extern "C" void pixlBattleFrame(void);

namespace {

BTLUNIT* FindUnit(int index) { return g_BattleWork != nullptr && g_BattleWork->m_Active ? g_BattleWork->getUnit(index) : nullptr; }

int GetRank(int place) {
    if (place < 1 || place > 7 || pouch::g_PouchData == nullptr) {
        return 0;
    }
    return std::min(std::max<int>(pouch::g_PouchData->party[place].lv, 0), 2);
}


void LoadPixlTexts() {
    static bool s_IsDone = false;
    if (!s_IsDone) {
        s_IsDone = true;
        pixlHostInit();
    } else {
        pixlBattleFrame();  // (another language)
    }
}

/** The move in this place of the list of whoever stands in the partner's place, with its name's text and the rank that it needs; null: he
 *  has the partner's own. */
const data::WEAPON* FindMove(int place, int index, const char** tag, int* rank) {
    *rank = std::max(0, index - 1);
    if (const int luigis = linked::GetWornLuigi(place)) {
        const void* const weapon = luigiMoveWeapon(luigis, index, tag, rank);
        return weapon != nullptr ? gc_scripts::GetWeapon(weapon) : nullptr;
    }
    const int pixl = portSpmPixlOnHost(place), partner = linked::GetWornPm64(place);
    if (pixl != 0 && pixlHasMoves(pixl)) {
        LoadPixlTexts();
        const auto& move = pixlDef(pixl)->moves[index];
        *tag = move.tag;
        return move.weapon != nullptr ? gc_scripts::GetWeapon(move.weapon) : nullptr;
    }
    const void* const own = partner != 0 ? pm64MoveWeapon(partner, index, tag) : nullptr;
    return own != nullptr ? gc_scripts::GetWeapon(own) : nullptr;
}

/** In battle: the Pixl's look moves on, and what is no turtle isn't turned over. */
void EachFrame() {
    static bool s_WasBattle = false;
    const bool isBattle = g_BattleWork != nullptr && g_BattleWork->m_Active;
    if (isBattle != s_WasBattle) {
        pixlLookClear(!isBattle);
        s_WasBattle = isBattle;
    }
    static float s_Time = 0.0f;
    s_Time += pouch::g_PouchData != nullptr ? pouch::g_PouchData->fieldTimeStep : 0.0f;
    for (; s_Time >= 1.0f; s_Time -= 1.0f) {
        pixlLookStep();
    }
}
pce::features::EachFrame s_EachFrame(EachFrame);

}  // namespace

s32 pce_AddScriptMoves(CommandWork* command, BTLUNIT* unit, s32 kind, s32 count) {
    if (kind != seq::ACTCLASS_PARTY_TECH || unit == nullptr || unit->m_Belong != unit::BTL_BELONG_PLAYER || unit->m_KindId != UNITKIND_PARTY) {
        return count;
    }
    const int place = g_BattleWork->getPartyId(unit->m_Kind);
    const CommandWeapon first = command->m_Weapons[0];
    std::string icons[PIXL_MOVES];
    for (s32 i = 0; i < PIXL_MOVES; i++) {
        icons[i] = i < count ? command->m_Weapons[i].m_Icon : first.m_Icon;
    }
    static std::string s_Icons[PIXL_MOVES];
    s32 now = 0;
    for (s32 i = 0; i < PIXL_MOVES; i++) {
        const char* tag = "";
        int rank = 0;
        const data::WEAPON* const weapon = FindMove(place, i, &tag, &rank);
        if (weapon == nullptr || rank > GetRank(place)) {
            continue;
        }
        CommandWeapon& entry = command->m_Weapons[now++];
        entry = first;
        entry.m_Weapon = const_cast<data::WEAPON*>(weapon);
        entry.m_ItemIndex = -1;
        strcpy(entry.m_ItemId, "ITEM_NULL");
        strcpy(entry.m_Name, tag);
        s_Icons[i] = icons[i];  // the icon of the partner's move of this rank
        entry.m_Icon = s_Icons[i].c_str();
        const_cast<data::WEAPON*>(weapon)->m_Icon = s_Icons[i].c_str();
        entry.m_Enable = false;
        entry.m_Disable = 0;
    }
    return now > 0 ? now : count;
}

const data::WEAPON* pce_GetShownScriptMove(const data::WEAPON* weapon) {
    // The moves of each partner in the menu's order (game/src/ui/hud/win_party.cpp), by the numbers of the places.
    static const char* const MOVES[8][PIXL_MOVES] = {
        {},
        {"PKR_NORMAL_JUMP", "PKR_MONOSIRI", "PKR_RENZOKU_ZUTSUKI", "PKR_KISS"},
        {"PNK_NORMAL_ATTACK", "PNK_SYUBIBIN_KOURA", "PNK_LV2", "PNK_LV3_TSURANUKI"},
        {"PBM_NORMAL", "PBM_LV1", "PBM_LV2", "PBM_LV3"},
        {"PYS_NORMAL", "PYS_LV1_SHOT", "PYS_LV2_MINIMINI", "PYS_LV3"},
        {"PWD_NORMAL", "PWD_LV1", "PWD_LV2", "PWD_LV3_KUMO"},
        {"PTR_NORMAL", "PTR_LV1", "PTR_LV2", "PTR_LV3"},
        {"PCR_NORMAL_L", "PCR_STEAL", "PCR_MADOWASE", "PCR_KISS"},
    };
    const char* const PREFIX = "PARTY_WEAPON_";
    if (weapon == nullptr || weapon->m_Name == nullptr || strncmp(weapon->m_Name, PREFIX, strlen(PREFIX)) != 0) {
        return weapon;
    }
    for (int place = 1; place < 8; place++) {
        for (int i = 0; i < PIXL_MOVES; i++) {
            if (strcmp(weapon->m_Name + strlen(PREFIX), MOVES[place][i]) != 0) {
                continue;
            }
            const char* tag = "";
            int rank = 0;
            const data::WEAPON* const shown = FindMove(place, i, &tag, &rank);
            return shown != nullptr ? shown : weapon;
        }
    }
    return weapon;
}

extern "C" {

int pixlHostIsOut(int host) {
    BTLUNIT* const unit = g_BattleWork != nullptr && g_BattleWork->m_Active ? g_BattleWork->getParty() : nullptr;
    return unit != nullptr && g_BattleWork->getPartyId(unit->m_Kind) == host;
}
int pixlHostRank(int host) { return GetRank(host); }
void pixlHostSetText(const char* tag, const char* text) { pce::features::SetText(tag, pce::paper_cut::ToGameText(text)); }
void pixlHostPlaySound(const char* name) {
    // The GameCube game's sounds by what they are here.
    static const char* const SOUNDS[][2] = {
        {"SFX_MARIO_HAMMER_HIT_GROUND2", "SE_BTL_MARIO_Hammer_Hit"}, {"SFX_ITEM_SLEEP1", "SE_BTL_COMMON_Sleep"},
        {"SFX_BOMB_IGNITE1", "SE_BTL_BOMB_Appeal_Fuse"}, {"SFX_BOMB_BURST1", "SE_BTL_BOMB_Appeal_Explosion"},
    };
    BTLUNIT* const unit = g_BattleWork != nullptr && g_BattleWork->m_Active ? g_BattleWork->getParty() : nullptr;
    for (const auto& sound : SOUNDS) {
        if (unit != nullptr && strcmp(sound[0], name) == 0) {
            unit->playSe(sound[1], 0.0f, 1.0f, 1.0f);
            return;
        }
    }
}
const char* pixlHostGetKindName(int index) {
    BTLUNIT* const unit = FindUnit(index);
    return unit != nullptr ? unit->m_KindMonosiri.c_str() : nullptr;
}
void pixlHostGetTattle(int index, const char** name, const char** words) {
    BTLUNIT* const unit = FindUnit(index);
    const ::ui::hud::MonosiriData* const data = unit != nullptr ? ::ui::hud::GetMonosiriData(unit->m_Kind.c_str()) : nullptr;
    static std::string s_Words;
    s_Words = unit != nullptr ? unit::party::ChristineGetTattle(index, 1).c_str() : "";
    *name = data != nullptr ? data->name : nullptr;
    *words = s_Words.c_str();
}
void pixlHostSetTattled(int index) { unit::party::ChristineSetTattleFlag(index); }
}
