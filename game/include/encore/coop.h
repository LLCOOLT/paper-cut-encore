#pragma once
// What the game tells and asks the co-op (features/coop). With one player each changes nothing.

#include <string>

#include "types.h"

namespace gfx {
namespace cam {
class View;
}  // namespace cam
}  // namespace gfx
namespace hid {
class Manager;
}  // namespace hid
namespace wld {
namespace btl {
namespace unit {
class BTLUNIT;
}  // namespace unit
class ACWork;
}  // namespace btl
namespace cam {
class RoadCamera;
struct RoadView;
}  // namespace cam
namespace fld {
namespace party {
class Party;
}  // namespace party
}  // namespace fld
}  // namespace wld

/** The input manager has read player 1's controller: another player's takes its place while it is their turn. */
void pce_CoopInput(hid::Manager* input);

/** A partner on the field is about to choose what it does: its player says where it goes. */
void pce_CoopWalk(wld::fld::party::Party* party);

/** The field camera has its view: moves it so that everybody is in the picture. */
void pce_CoopFitView(gfx::cam::View* view, f32 fovyDeg, f32 aspect);
/** The same for a room whose view is made from the point looked at: moves `at`, and returns what the distance is times. */
f32 pce_CoopFitPoint(const gfx::cam::View* view, f32* at, f32 fovyDeg, f32 aspect);

/** The road camera has found Mario's view: the other players' part of a split picture asks it for theirs. */
void pce_CoopRoad(const wld::cam::RoadCamera& road, const wld::cam::RoadView& mario, f32 aspect, f32 near, f32 step);

/** Whether the partner's player pressed `key` (BTLPAD_A or BTLPAD_B) for a guard; `pressed`: player 1 did. */
bool pce_CoopGuardPress(wld::btl::unit::BTLUNIT* unit, u32 key, bool pressed);
/** An attack on `unit` lands and its guard is judged: a helper guards by itself. */
void pce_CoopGuardInTime(wld::btl::unit::BTLUNIT* unit, f32* guardTime);
/** `unit` is about to lose HP and FP: a helper loses none. */
void pce_CoopDamage(wld::btl::unit::BTLUNIT* unit, s32* damage, s32* fpDamage);
/** Whether `unit` may run away: a helper may not. */
bool pce_CoopCanEscape(wld::btl::unit::BTLUNIT* unit);
/** The action command of the unit that acts is over; -1: it failed. */
void pce_CoopActionCommand(s32 result);

// Four fighters: partners of players 3 and 4 beside Mario's.
/** Mario's side of a battle is made: the other partners join it. */
void pce_CoopEnterFighters();
/** The enemies are made as well: they are tougher against more fighters. */
void pce_CoopFightersReady();
/** The turn of `unit` begins. */
void pce_CoopUnitMoves(wld::btl::unit::BTLUNIT* unit);
/** Whether the partner `kind` is on the stage already, so that nobody can change to him. */
/** A script asks for the partner on the side of `unit`, and the game has `found` the first one of a partner's kind: the one whom the moment is about. */
s32 pce_CoopPartner(const wld::btl::unit::BTLUNIT* unit, s32 found);
bool pce_CoopIsOnStage(const char* kind);
/**
 * `unit` begins to choose. When Mario's partner goes round the players and it is player 3's or 4's turn, their own companion comes in
 * for him and has the turn: true, with whom in `kind`.
 */
bool pce_CoopRelayChange(const wld::btl::unit::BTLUNIT* unit, std::string* kind);
/** Whether it is the turn of one of the other partners, who cannot change places with Mario. */
bool pce_CoopFighterActs();
/** `next` has come for `old` by a partner change. */
void pce_CoopPartyChanged(wld::btl::unit::BTLUNIT* old, wld::btl::unit::BTLUNIT* next);
/** The guards of the other partners, once a frame after Mario's and his partner's. */
void pce_CoopGuardFighters(wld::btl::ACWork* ac);

// Own partners: players 2 to 4 with HP and FP of their own.
/** Mario's partner is about to enter the battle: player 2's own may take his place. */
void pce_CoopChoosePartner(std::string* kind);
/** The partner is on the stage with Mario's numbers for him. */
void pce_CoopPartnerEnters(wld::btl::unit::BTLUNIT* unit);
/** Whether `unit` is a partner who has a player's own HP and pays with that player's FP, not with Mario's. */
bool pce_CoopHasOwnStats(const wld::btl::unit::BTLUNIT* unit);
/** The highest HP and FP of `unit` have been worked out anew. */
void pce_CoopReviseHpFp(wld::btl::unit::BTLUNIT* unit);
/** Whose FP the status bar shows while such a partner has his turn; else null. */
const wld::btl::unit::BTLUNIT* pce_CoopShownFp();
/** The Star Points of a beaten enemy are asked for. */
void pce_CoopEnemyPoints(const wld::btl::unit::BTLUNIT* enemy);
/** The battle is over with `result`; `fieldPartner` (pouch::PARTY_*) will be with Mario on the field. */
void pce_CoopBattleEnds(u32 result, s32* fieldPartner);

/** While it lives, `target` is the partner for the game's code, with guard times of his own. */
class pce_CoopTarget {
public:
    explicit pce_CoopTarget(wld::btl::unit::BTLUNIT* target);
    ~pce_CoopTarget();
    pce_CoopTarget(const pce_CoopTarget&) = delete;
    pce_CoopTarget& operator=(const pce_CoopTarget&) = delete;

private:
    bool m_IsOtherSide;  // of a versus fight: it changed places with the side that acts
    void* m_Fighter;
    const void* m_Before;
    wld::btl::unit::BTLUNIT* m_Brother;  // who was Mario to the game, when it is the other now
};

// The room as the characters of players 2 to 4 find it (features/coop/world.cpp). With one player each answers "nothing".
namespace wld {
namespace chr {
class Chr;
}  // namespace chr
namespace fld {
namespace item {
class Item;
}  // namespace item
namespace npc {
class Npc;
}  // namespace npc
namespace player {
class Player;
}  // namespace player
}  // namespace fld
}  // namespace wld

/** The places (collision::hit::HIT_PLACE_FLAG_*) at which another player's character touches `item`, as Mario would. */
u32 pce_CoopTouchItem(wld::fld::item::Item* item);
/** The same for the enemy `npc`: a touch, or a player's strike. */
u32 pce_CoopTouchFoe(wld::fld::npc::Npc* npc);
/** Whether what the enemy `npc` met last was another player's character. */
bool pce_CoopHasTouched(const wld::fld::npc::Npc* npc);
/** The same as the enemy's own script asks it: whether Mario met it at `place` (HIT_PLACE_*), which a player's character did. */
bool pce_CoopTouchesAt(const wld::chr::Chr* npc, s32 place);
/** Whom the enemy `npc` looks for and runs after: the nearest player's character, or `mario`. */
wld::chr::Chr* pce_CoopQuarry(const wld::fld::npc::Npc* npc, wld::fld::player::Player* mario);
/** Whom the script that runs now means by Mario, when it is an enemy's or that of an item somebody else picked up. */
wld::chr::Chr* pce_CoopStandIn(wld::fld::player::Player* mario);
