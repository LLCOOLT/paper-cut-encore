// Partner moves as items to find (port/move_items.h), a choice of Paper Cut's randomizer: the fourteen moves the partners
// learn with their ranks wait at places of the seed instead. Which place teaches which is the randomizer's
// (archipelago/ttyd_ap.cpp); the file remembers what was learned, and the battle and the party menu show only that.
#include <stdio.h>

#include <string>

#include <string.h>

#include "coop/coop.h"
#include "encore/duo_moves.h"
#include "encore/randomizer.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "hud/hud.h"
#include "port/discover.h"
#include "port/move_items.h"
#include "port/save_access.h"
#include "port/save_words.h"
#include "pouch/pouch.h"
#include "shared/shared.h"
#include "wld/btl/battle.h"
#include "wld/btl/command.h"
#include "wld/btl/data/unit_data.h"

const char* pce_GetPartyMove(s32 id, s32 rank);  // game/src/ui/hud/win_party.cpp

namespace {

const int IS_GATED = PORT_GSWF_MOVE_ITEMS_FIRST, FIRST_MOVE = PORT_GSWF_MOVE_ITEMS_FIRST + 1;
const int PARTNERS = PORT_MOVE_ITEMS_COUNT / 2;

bool IsMove(int move) { return move >= 0 && move < PORT_MOVE_ITEMS_COUNT; }
bool IsPartner(int id) { return id >= 1 && id <= PARTNERS; }

/** The battle's record of a move, or null. */
const wld::btl::data::WEAPON* GetWeapon(int move) {
    const char* const name = IsMove(move) ? pce_GetPartyMove(move / 2 + 1, move % 2 + 1) : nullptr;
    return name != nullptr ? wld::btl::data::GetWeapon(name) : nullptr;
}

const char* Keep(std::string* kept, const std::u16string& text) {
    *kept = pce::shared::ToUtf8(text);
    return kept->c_str();
}

}  // namespace

extern "C" {

int portMoveItemsGated(void) {
    // (a mode's lent pouch: its partners' moves go by their rank in it, not by what the file has found)
    return pce::features::IsInGame() && !pce::features::IsModeOn() && portSaveFlag(IS_GATED) ? 1 : 0;
}

void portMoveItemsMark(void) {
    if (!pce::features::IsInGame() || pce::features::IsModeOn() || portSaveFlag(IS_GATED)) {
        return;
    }
    portSaveFlagPut(IS_GATED, 1);
    // A file with ranks already keeps the moves they gave.
    for (int id = 1; id <= PARTNERS; id++) {
        for (int rank = 1; rank <= 2; rank++) {
            if (pouch::g_PouchData->party[id].lv >= rank) {
                portSaveFlagPut(FIRST_MOVE + (id - 1) * 2 + rank - 1, 1);
            }
        }
    }
}

int portMoveItemsKnown(int move) { return IsMove(move) && pce::features::IsInGame() && portSaveFlag(FIRST_MOVE + move) ? 1 : 0; }

int portMoveItemsLearn(int move) {
    if (!IsMove(move) || !pce::features::IsInGame() || portMoveItemsKnown(move)) {
        return 0;
    }
    portSaveFlagPut(FIRST_MOVE + move, 1);
    portDiscoverUsed("rando_moves");
    return 1;
}

const char* portMoveItemsName(int move) {
    static std::string s_Name;
    const wld::btl::data::WEAPON* const weapon = GetWeapon(move);
    return weapon != nullptr && weapon->m_MsgName != nullptr ? Keep(&s_Name, pce::hud::GetGameText(weapon->m_MsgName)) : "";
}

const char* portMoveItemsPartner(int move) {
    static std::string s_Name;
    if (!IsMove(move) || pouch::g_PouchData == nullptr) {
        return "";
    }
    const int partner = move / 2 + 1;
    if (partner == pouch::PARTY_YOSHI) {
        s_Name = pouch::g_PouchData->getYoshiNameText();  // the name he was given
        return s_Name.c_str();
    }
    return Keep(&s_Name, pce::hud::GetGameText(pouch::g_PouchData->getPartyName(partner)));
}

int portMoveItemsRows(int id, int count, int legend) {
    if (!portMoveItemsGated() || !IsPartner(id)) {
        return count;
    }
    return 2 + portMoveItemsKnown((id - 1) * 2) + portMoveItemsKnown((id - 1) * 2 + 1) + (legend ? 1 : 0);
}

int portMoveItemsSlot(int id, int row) {
    if (!portMoveItemsGated() || !IsPartner(id) || row < 2) {
        return row;
    }
    int seen = 1;
    for (int slot = 2; slot <= 3; slot++) {
        if (portMoveItemsKnown((id - 1) * 2 + slot - 2) && ++seen == row) {
            return slot;
        }
    }
    return 3;
}

}  // extern "C"

/**
 * The Veil and Shell Shield are grey for the partners of players 3 and 4: their scripts, and what ends them, take the one who used
 * them for Mario's partner.
 */
bool pce_IsMarioGuard(const wld::btl::unit::BTLUNIT* unit, const wld::btl::data::WEAPON* weapon) {
    const char* const script = weapon != nullptr ? weapon->m_AttackEvent : nullptr;
    return script != nullptr && pce::coop::IsFighter(unit) &&
           (strstr(script, "Attack_KouraGuard") != nullptr || strstr(script, "Attack_ShadowGuard") != nullptr);
}

void pce_ListPartyMoves(wld::btl::CommandWork* command, s32* count, void (*list)(wld::btl::CommandWork*, s32*)) {
    const s32 before = *count;
    wld::btl::unit::BTLUNIT* const unit = wld::btl::g_BattleWork->getParty();
    const s32 id = unit != nullptr ? wld::btl::g_BattleWork->getPartyId(unit->m_Kind) : 0;
    if (!portMoveItemsGated() || !IsPartner(id)) {
        list(command, count);
        return;
    }
    // Every rank's moves are listed, then the ones not learned are taken out.
    const s32 first = *count;
    pouch::PouchParty& party = pouch::g_PouchData->party[id];
    const s16 rank = party.lv;
    party.lv = 2;
    list(command, count);
    party.lv = rank;
    s32 kept = first;
    for (s32 i = first; i < *count; i++) {
        bool isUnknown = false;
        for (int move = (id - 1) * 2; move < id * 2; move++) {
            isUnknown |= command->m_Weapons[i].m_Weapon == GetWeapon(move) && !portMoveItemsKnown(move);
        }
        if (!isUnknown) {
            if (kept != i) {
                command->m_Weapons[kept] = command->m_Weapons[i];
            }
            kept++;
        }
    }
    *count = kept;
}

s32 pce_CountPartyMoves(s32 id, s32 count) { return portMoveItemsRows(id, count, 0); }
s32 pce_GetPartyMoveSlot(s32 id, s32 row) { return portMoveItemsSlot(id, row); }
