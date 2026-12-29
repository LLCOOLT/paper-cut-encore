#pragma once
// The on-screen controls (extern/paper_cut/settings/touch_overlay.cpp) in this game.

namespace pce {
namespace paper_cut {

/** One frame of the game: where the window is, and what the fingers did if the game didn't ask for it itself. */
void UpdateTouch();
/** Whether the on-screen controls are drawn now: not while a controller plays, nor with the option off. */
bool AreTouchControlsShown();

/** A tap on the picture that was on no control and no page's, in this part of the hud (1920 by 1080); it is taken only once. */
bool TakeTapIn(float left, float top, float width, float height);

}  // namespace paper_cut
}  // namespace pce

/** The ring of partners is up in this frame: the finger that holds its button turns it. */
void pce_TouchWheelFrame();
