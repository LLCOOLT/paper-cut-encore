#pragma once
// The fingers on a touch screen, on their way from the host, whose window feels them, to the on-screen controls
// (features/paper_cut/touch_game.cpp) and from those to the pages; and what the controls hold, on its way to the game. All of
// it may be called from any thread.

#include <stdint.h>

namespace pce {
namespace input {

/** What a finger did in the window: `x` and `y` from its top left, 0 to 1. */
struct TouchFinger {
    enum Kind {
        Down,
        Move,
        Up,
        Lost,     // the system took it away: it is no tap
        AllLost,  // the window isn't in front any more, or is again: whatever was down counts as let go
    };
    Kind kind = Down;
    uint64_t id = 0;
    float x = 0.0f, y = 0.0f;
};

/** For the host: tells of a finger, once and in order. */
void PushTouchFinger(const TouchFinger& finger);
/** The next one that nobody has taken; false: there is none. */
bool TakeTouchFinger(TouchFinger* finger);
/** Whether a finger has come down or moved since the last call: the player plays on the screen. */
bool TakeTouchUsed();

/** Whether the player wants the on-screen controls. Without them Windows makes the mouse of a finger, as in any program. */
void SetTouchControlsOn(bool isOn);
bool AreTouchControlsOn();

/** What the fingers hold: buttons by the bits of Button (pce/input.h), sticks up to STICK_MAX, y up. */
struct TouchState {
    uint32_t buttons = 0;
    int32_t leftX = 0, leftY = 0, rightX = 0, rightY = 0;
};
/** The game gets it with the first player's buttons. */
void SetTouchState(const TouchState& state);
TouchState GetTouchState();
/** Has `read` called before each time the game reads the first player's controller: the fingers count at once. */
void SetTouchReader(void (*read)());

/** For the host: the player has used a key or a controller, so the controls step aside. */
void SetOtherInputUsed();
/** Whether that was so since the last call. */
bool TakeOtherInputUsed();

/**
 * Whether a page over the game takes the mouse and the fingers itself (TakeTouchPointer), so that they aren't made into the
 * game's buttons. The on-screen controls stay as they are: a finger on one of them is the control's, any other the page's.
 */
void SetOverlayMenuOpen(bool isOpen);
bool IsOverlayMenuOpen();

/** Android's Back, a button or a swipe: whether it is the game's B now, as something is open to go back from. Told each frame. */
void SetBackKeyOn(bool isOn);
bool IsBackKeyOn();

/** Asks for the settings page over the game (F1). */
void RequestOverlayMenuOpen(int startTab = -1);
/** Returns the requested tab (>= 0) and clears it, or -1 if none pending. */
int TakeOverlayMenuOpenRequest();

/** A finger that is on no control, for the pages (in 16:9 picture coordinates [0, 1], y down). */
struct TouchPointerEvent {
    enum Type { Down, Move, Up, Lost };  // Lost: it is gone, and was no tap
    Type type = Down;
    float x = 0.0f;
    float y = 0.0f;
};
void PushTouchPointer(const TouchPointerEvent& ev);
/** The next one. What nobody took within half a second is gone: it was meant for something else. */
bool TakeTouchPointer(TouchPointerEvent* out);
void ClearTouchPointers();
/** Whether a page has asked for them just now: then the fingers are its, whether or not it said so (SetOverlayMenuOpen). */
bool AreTouchPointersWanted();

}  // namespace input
}  // namespace pce
