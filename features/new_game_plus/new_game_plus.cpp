// New Game+: a new file starts with the level and stats, and perhaps the badges and tattles, of another.
#include "new_game_plus.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <string>

#include "encore/adventure.h"
#include "encore/features.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "shared/shared.h"

namespace pce {
namespace new_game_plus {
namespace {

// The places in the choice new_game_plus.keep; each keeps what the ones before it do.
enum { KEEP_NOTHING, KEEP_STATS, KEEP_BADGES, KEEP_TATTLES };

/**
 * The words and flags of the files aren't in their pouches: the file select reads one file after another into the game's
 * one Switch.
 */
pouch::Switch s_Flags[4];

/** The BP that Luigi's challenge gave a file are not its own. */
s32 GetOwnBp(const pouch::PouchData& file, pouch::Switch& flags) { return std::max(0, file.maxBp - flags.getGsw("PCE_LUIGI_ADDED")); }

s16 Limit(s32 value, s32 stat) { return static_cast<s16>(std::min(value, pce_GetStatCap(stat))); }

s32 s_EmptyFile = 0;  // the chosen one had nothing to copy: told once Mario can walk
features::EachFrame s_Tell([] {
    if (s_EmptyFile != 0 && features::IsFieldFree()) {
        shared::ShowNotice(features::GetText("NEW_GAME_PLUS_EMPTY", {features::ToWide(std::to_string(s_EmptyFile))}));
        s_EmptyFile = 0;
    }
});

}  // namespace

void NoteFile(s32 slot) { s_Flags[slot] = *pouch::g_Switch; }

void Apply(const pouch::PouchData* files, const bool* hasData) {
    const s32 keep = pce_GetOption("new_game_plus.keep");
    const s32 slot = pce_GetOption("new_game_plus.from") - 1;
    if (keep == KEEP_NOTHING) {
        return;
    }
    if (!hasData[slot]) {
        fprintf(stderr, "[adventure] new game+: file %d is empty\n", slot + 1);
        s_EmptyFile = slot + 1;
        return;
    }
    const pouch::PouchData& from = files[slot];
    pouch::PouchData* to = pouch::g_PouchData;
    to->level = from.level;
    to->maxHpBase = Limit(from.maxHpBase, PCE_STAT_HP);
    to->maxFpBase = Limit(from.maxFpBase, PCE_STAT_FP);
    to->maxBp = Limit(GetOwnBp(from, s_Flags[slot]), PCE_STAT_BP);
    to->starPoint = from.starPoint;
    if (keep >= KEEP_BADGES) {
        for (s32 i = 0; i < pouch::BADGE_COUNT; i++) {
            to->haveBadges[i] = from.haveBadges[i];
            if (from.haveBadges[i] != pouch::ITEM_NULL) {
                // What getItem notes of a badge that was found.
                pouch::g_Switch->setGswf(("GSWF_" + from.haveBadges[i]).c_str(), true);
            }
        }
    }
    if (keep >= KEEP_TATTLES) {
        for (const auto& flag : s_Flags[slot].m_Gswf) {
            if (flag.second && strncmp(flag.first.c_str(), "GSWF_BTL_MONOSIRI_", 18) == 0) {
                pouch::g_Switch->setGswf(flag.first.c_str(), true);
            }
        }
        for (const auto& place : s_Flags[slot].m_Gsw) {
            if (strncmp(place.first.c_str(), "GSW_BTL_MONOSIRI_PLACE_", 23) == 0) {
                pouch::g_Switch->setGsw(place.first.c_str(), place.second);
            }
        }
    }
    to->reviseMarioParam();
    to->hp = to->maxHp;
    to->fp = to->maxFp;
    fprintf(stderr, "[adventure] new game+: level %d from file %d\n", to->level, slot + 1);
}

}  // namespace new_game_plus
}  // namespace pce
