#pragma once
// What the player is told when no graphics card can draw the game: which card there is, what it lacks, and whether a newer
// driver would help or the card is too old.

#include <string>

#include "pce/gfx.h"

namespace pce {
namespace host {

enum GraphicsVerdict {
    GRAPHICS_TOO_OLD,     // no driver of this card has Vulkan 1.3
    GRAPHICS_OLD_DRIVER,  // the card's newer drivers have it
    GRAPHICS_UNKNOWN,
};
GraphicsVerdict JudgeCard(const gfx::Card& card);

/** The whole message, in the language of the menus. */
std::string DescribeProblem(const gfx::Card& card);

/** The computer's best card, as the system calls it: for when there is no Vulkan to ask. Windows only. */
gfx::Card GetSystemCard();

/** Tells the player and ends the program with EXIT_CODE_GRAPHICS. Any thread. A card without a name: the system's is named. */
[[noreturn]] void StopWithoutGraphics(const gfx::Card& card);

}  // namespace host
}  // namespace pce
