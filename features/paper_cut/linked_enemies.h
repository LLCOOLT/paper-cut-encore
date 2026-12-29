#pragma once
// The enemies of the linked games in the battle that is on (linked_enemies.cpp).

#include <string>

namespace wld {
namespace btl {
namespace unit {
class BTLUNIT;
}  // namespace unit
}  // namespace btl
}  // namespace wld

namespace gfx {
namespace models {
class DefaultObj;
}  // namespace models
}  // namespace gfx

namespace linked {

/** An enemy of Paper Mario 64's fights in the place of the enemy with this number (port/gc_numbers.h). */
bool HasPm64Foe(int number);
/** An enemy of a linked game's in the place of this unit. */
bool IsCousin(const wld::btl::unit::BTLUNIT* unit);
/** The page of the linked games' logs (features/linked_logs) that this unit is on, as the end of a word of the file; empty: none. */
std::string GetPageOf(const wld::btl::unit::BTLUNIT* unit);
/** Which of the enemies without a cousin this unit is, in English, and how strong here, in a hundred of its own power. Null: none. */
const char* GetNewcomerOf(const wld::btl::unit::BTLUNIT* unit, int* scale);

/** The picture of Super Paper Mario's enemy `foe` (port/spm_foes.h) on one of the game's icons. False: it can't be had now. */
bool PutSpmFoeOnIcon(::gfx::models::DefaultObj* icon, int foe);

/** One of Paper Mario 64's enemies that has no cousin in this game (linked_bosses.cpp): its sprite, the rows of that, and its numbers there. */
struct Newcomer {
    int sprite, palette, idle, walk, hurt, act;
    int home;  // the chapter
    int hp, attack;
};
/** By its name in English. */
bool GetNewcomer(const char* english, Newcomer* newcomer);

namespace fights {
/** One of those without a cousin acts and is drawn by its table (linked_fights.cpp). */
bool IsGuest(const wld::btl::unit::BTLUNIT* unit);
/** The page of a boss. */
std::string GetPageOf(const wld::btl::unit::BTLUNIT* unit);
}  // namespace fights

}  // namespace linked
