#pragma once
// What happens in the game that single features want to know. Each is a function of the feature named with it, and does
// nothing while the feature is off.

#include "types.h"

namespace wld {
namespace btl {
namespace data {
struct WEAPON;
}  // namespace data
namespace unit {
class BTLUNIT;
}  // namespace unit
class BattleCamera;
}  // namespace btl
namespace chr {
class Chr;
}  // namespace chr
namespace fld {
namespace npc {
class Npc;
}  // namespace npc
}  // namespace fld
}  // namespace wld

/** A unit is hit (battle_info): by `attacker`, null for poison and the like. `result` is the BTL_CODE_* of the hit. */
void pce_BattleHit(wld::btl::unit::BTLUNIT* attacker, wld::btl::unit::BTLUNIT* target, s32 damage, s32 fpDamage, u32 result);

/**
 * The battle's camera heads for the eye `eye` (x, y, z) that looks at `at` (calm_camera): the feature may bring both nearer
 * to the camera's usual place, and make its way there slower.
 */
void pce_BattleCameraAims(wld::btl::BattleCamera* camera, f32* eye, f32* at);

/** How strong the glow around bright parts is drawn (bloom), from the strength that the scene asks for. */
f32 pce_GetBloomStrength(f32 strength);

/** A fight with `npc` is about to begin. True: it is won without a battle (auto_battle), and its star points are given. */
bool pce_WinsAtOnce(const wld::fld::npc::Npc* npc);
/** A fight that is won so, by whichever rule, leaves the coins, hearts, flowers and the item of its battle where `npc` stands. */
void pce_PayFightWonAtOnce(wld::fld::npc::Npc* npc);

/**
 * A sound begins (captions): `name` as in the sound list, `place` its x, y, z in the world or null. On any thread. A sound
 * that stands for another one is told of under both names.
 */
void pce_SoundPlays(const char* name, const f32* place);

/** How many levels easier `unit`'s next action command is (timing_assist). */
s32 pce_GetAttackAssist(const wld::btl::unit::BTLUNIT* unit);
/** The frames in which a press counts: of a guard, a superguard (timing_assist).. */
void pce_WidenGuard(s32* guardFrames, s32* counterFrames);
/** ..and of a stylish move of the unit `unitId`, which has `length` frames. */
void pce_WidenStylishMove(s32 unitId, s32* start, s32* end, s32 length);
/** Whether the action commands of our side are played for the player (timing_assist). */
bool pce_PlaysActionCommands();
/** An attack lands on `unit` of our side: a feature may still open the guard's window (timing_assist). */
void pce_GuardLands(const wld::btl::unit::BTLUNIT* unit, f32* guardTime, f32* counterTime);

/** The two moments at which presses are judged that only the attacks' scripts know (timing_notes), just before it. */
void pce_JumpIsJudged();
void pce_GuardIsJudged(const wld::btl::unit::BTLUNIT* unit);

/** An enemy has chosen its target `target`, negative for none, for the attack `weapon` (battle_cues).. */
void pce_EnemyAims(s32 unit, s32 target, const wld::btl::data::WEAPON* weapon);
/** ..and the attack of the unit `unit` has reached somebody, for the last time or not. */
void pce_EnemyAttackLands(s32 unit, bool isLast);

/** The "!" or "?" balloon shows over `chr` (captions). */
void pce_BalloonShows(const wld::chr::Chr* chr, bool isQuestion);

/** How large the camera shakes on the field and in battles, 1 as the game has it (gentle_effects). */
f32 pce_GetShakeSize();
/** Takes strength from the effect called `name` when it is a flash: `color` is red, green, blue, alpha (gentle_effects). */
void pce_DimFlash(const char* name, f32* color);
/** The same for a colour over the whole screen that goes away (`isLeaving`) or comes within `msec`: only a flash is one. */
void pce_DimCover(f32* color, bool isLeaving, s32 msec);

/** Whether an enemy's HP shows though nobody tattled it (enemy_hp). */
bool pce_ShowsEveryHp();

/** Whether Goombella's lesson after the fight with Lord Crump in Rogueport is left out (skip_scenes). */
bool pce_SkipsStarPointLesson();

/** The milliseconds a count-down of the story lasts (slower_games), from those the story asks for. */
s32 pce_GetCountDownTime(s32 milliseconds);

namespace gfx {
namespace anim {
class Anim;
}  // namespace anim
}  // namespace gfx

/** The movement `name` of a menu's page or window begins as `anim`, null if it has none such (menu_speed). */
void pce_PaceMenu(const char* name, gfx::anim::Anim* anim);

namespace math {
class Vec3;
}  // namespace math
namespace msg {
class Message;
}  // namespace msg

/**
 * How many times as large the message window is drawn (text_size), and where: `place` is its middle, from the middle of the
 * screen up and to the right.
 */
void pce_EnlargeWindow(const msg::Message& message, f32* scale, math::Vec3* place);

/** Whether Merlon has something for a partner whom the game itself can't raise any more (rank_up_moves). */
bool pce_CanRankHigher();
