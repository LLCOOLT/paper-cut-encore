#pragma once
// Everybody's controllers for the party games that several people play on one screen, as Paper Cut's code counts them: the
// GameCube's buttons, and its picture 480 high with the middle at 0. Everything is for the main thread.

#include "tool_kit/pad.h"
#include "types.h"

namespace pce {
namespace modes {

/** Player 1 has the game's own controller and the keyboard, the others one each. */
class PartyPads {
public:
    static const int PLAYERS = 4;

    /** A game begins: the places are free again, and what is held doesn't count until it is let go. */
    void start();
    /** Once in each frame. `isTaken` false: the game doesn't have the controls, nothing counts as pressed. */
    void read(bool isTaken);
    /** The presses of this frame have been taken. */
    void clear();
    /** PAD_BUTTON_*, pressed in this frame. */
    u16 getPressed(int player) const { return player >= 0 && player < PLAYERS ? m_Pressed[player] : u16(0); }
    bool isConnected(int player) const;
    /** The whole controller of player 2, 3 or 4 as it is now, as the game would read it; nothing is held on one that isn't there. */
    tools::Pad readWhole(int player) const;
    /** The player's controller (pce/pads.h), -1: none, or player 1's. */
    int getPad(int player) const { return player > 0 && player < PLAYERS ? m_Pads[player] : -1; }

private:
    void findPads();
    int m_Pads[PLAYERS] = {-1, -1, -1, -1};  // it stays theirs for the game
    u16 m_Held[PLAYERS] = {}, m_Pressed[PLAYERS] = {};
};

/** Where the mouse or a finger is. `kind`: 0 nothing new, 1 a click or tap, 2 it only points there. */
struct PartyPointer {
    int kind = 0;
    float x = 0.0f, y = 0.0f;

    void read();
};

}  // namespace modes
}  // namespace pce
