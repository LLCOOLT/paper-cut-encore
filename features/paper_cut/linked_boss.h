#pragma once
// The bosses of the linked games that are fought here (linked_bosses.cpp).

#include <string>

#include "port/pm64_boss.h"

namespace linked {

/** Paper Mario 64's bosses are switched on, its ROM is linked, and they can be met. */
bool HasPm64Bosses();
/** Beaten on the file being played; `fight` as port/pm64.h counts them. */
bool IsPm64BossBeaten(int fight);
/** The same for every fight of linked_fights.h. */
bool IsBossBeaten(int fight);
void SetBossBeaten(int fight);
/** Goombella has tattled this one on the file being played. */
bool IsBossTattled(const Pm64Boss& boss);
/** The page of one of Paper Mario 64's bosses, and of the entry of its log. */
std::string GetBossPage(const Pm64Boss& boss);
std::string GetEntryPage(int entry);
void SetBossTattled(const Pm64Boss& boss, bool isTattled);

}  // namespace linked
