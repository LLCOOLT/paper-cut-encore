#pragma once
// What the battle's specials, its BINGO! and its end tell those who fight beside Mario and his partner: the other brother of
// Brothers mode and the partners of players 3 and 4 (features/coop/allies.cpp). Without any of them each does nothing.

#include "types.h"

namespace wld {
namespace btl {
class ACWork;
namespace data {
struct WEAPON;
}  // namespace data
namespace ui {
class UIGenki;
class UILayer;
}  // namespace ui
namespace unit {
class BTLUNIT;
}  // namespace unit
}  // namespace btl
}  // namespace wld

// Sweet Treat and Sweet Feast. The other brother has heads of his own among the falling ones, as many as the one who uses the move.
/** SacGenkiObject::m_Type of his small and large head, after SAC_GENKI_KIND_POISON. */
const s32 PCE_GENKI_KIND_BROTHER = 7;
const s32 PCE_GENKI_KIND_BROTHER_LARGE = 8;

/** The game is made ready: how many more cards than `num` its table has. */
s32 pce_GenkiBegins(s32 mode, s32 num);
/** Puts those cards at `table`, and returns how many. */
s32 pce_GenkiFill(s32* table);
/** More cards in the same time: what the frames between two of them are times. */
f32 pce_GenkiPace();
/** Once all cards have fallen: the kind of a further one, from the one the game has drawn. */
s32 pce_GenkiNextKind(s32 kind);
/** A star has hit one of his heads. */
void pce_GenkiHit(bool isLarge);
/** The icon of a falling thing is shown: whose head it is. */
void pce_GenkiDrawHead(wld::btl::ui::UILayer* icon, s32 kind);
/** The totals are shown: his as well. */
void pce_GenkiDrawTotals(wld::btl::ui::UIGenki* ui);
/** The one who used the move is cured and healed now. */
void pce_GenkiHeals();

/** Power Lift has raised attack or defence with `weapon` for the one who used it and the partner: now the others. */
void pce_MukiRaises(wld::btl::data::WEAPON* weapon);

/** A power that heals: `unit` gets `hp` and `fp`, with the hearts, the flowers and the numbers. */
void pce_HealWithShow(wld::btl::unit::BTLUNIT* unit, s32 hp, s32 fp);

/** BINGO! gives back all HP, all FP. */
void pce_BingoHeals(bool isHp, bool isFp);

// The end of a battle that is won.
void pce_AlliesEndStatuses();
void pce_AlliesStand();
/** Whether `unit` is one of them (null: no). The star points are counted, and each has his cheer. */
bool pce_IsAlly(const wld::btl::unit::BTLUNIT* unit);
/** A new level: the sparkle, then all HP, then all FP with the new highest. */
void pce_AlliesLevelUp();
void pce_AlliesLevelUpHp();
void pce_AlliesLevelUpFp();
void pce_AlliesWinPose();

/** As the battle runs off: a pose of running for each. */
void pce_AlliesRunOff();

/**
 * The weapon of a player's strike from the field, for a character with a strike of his own (null: the game's own). A feature sets this
 * to its function; null: nobody has one.
 */
extern wld::btl::data::WEAPON* (*pce_firstStrikeWeapon)(const wld::btl::unit::BTLUNIT* attacker, s32 kind);

/** A strike from the field begins the battle: FIRSTATTACK_* `kind`, by `attacker` on `target`. */
void pce_FirstStrike(wld::btl::unit::BTLUNIT* attacker, wld::btl::unit::BTLUNIT* target, s32 kind);
