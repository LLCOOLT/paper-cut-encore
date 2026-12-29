#pragma once
// The mouse over the host's window, for the features that use it. The window's thread tells what happens, and the game
// takes it once a frame.

namespace pce {
namespace input {

enum MouseButton { Mouse_Left, Mouse_Right, Mouse_Middle, MOUSE_BUTTON_COUNT };

/** What the mouse did since the last time. */
struct Mouse {
    float x = 0.0f, y = 0.0f;  // where it is: -1 to 1 over the picture, y up
    bool isOverPicture = false;
    bool hasMoved = false;
    int clicks[MOUSE_BUTTON_COUNT] = {};
    int wheel = 0;             // notches, up is positive
    int moveX = 0, moveY = 0;  // in the mouse's own steps while it is held (HoldMouse); y down
};

/** For the host. */
void MouseMoved(float x, float y, bool isOverPicture);
void MouseClicked(MouseButton button);
void MouseWheel(int notches);
void MousePushed(int x, int y);

/** For the game: gives everything since the last call. */
Mouse TakeMouse();

/** All clicks of a button since the start, and where the last was. Takes nothing away from the others that read the mouse. */
int CountClicks(MouseButton button, float* x = nullptr, float* y = nullptr);

/** Asks the window to hide the pointer and keep it inside, so that the mouse has no edge to stop at. Any thread may. */
void HoldMouse(bool isHeld);
bool IsMouseHeld();

}  // namespace input
}  // namespace pce
