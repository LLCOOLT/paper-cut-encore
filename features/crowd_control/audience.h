#pragma once
// What a viewer's command does in the battle.

namespace pce {
namespace crowd {

enum Command {
    COMMAND_GIFT,   // someone in the stands throws a good item
    COMMAND_ROCK,   // or a brick or a can
    COMMAND_STAR,   // a little star power
    COMMAND_DRAIN,  // a little less
    COMMAND_BINGO,  // the reels are filled: the slot spins at its next turn
    COMMAND_CHEER,
    COMMAND_LEAVE,
    COMMAND_JOIN,
    COMMAND_COUNT
};

/** Whether a battle with an audience is on that can take a command now. */
bool IsAudienceReady();
/** False: not now (the slot still spins). */
bool Do(Command command);

}  // namespace crowd
}  // namespace pce
