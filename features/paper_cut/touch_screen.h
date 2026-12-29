#pragma once
// The window as the on-screen controls have it: in points, with the picture in it and the part that is safe from a notch, on
// a phone or a tablet, held either way, and on a computer with a touch screen.
#include "port/layout.h"

namespace pce {
namespace paper_cut {

/** Where all is in this frame; false: the window isn't known yet. */
struct TouchScreen {
    int width = 0, height = 0;  // in points
    float pixels = 1.0f;        // of the window in a point
    float pointsPerMm = 0.0f;
    float unit = 0.0f;          // the controls' size, in points
    PortLayout layout = {};
    float safe[4] = {};         // what a notch, round corners or the home indicator take: left, top, right, bottom
    float insets[4] = {};       // the parts of the picture beyond the safe area: left, top, right, bottom
};
bool GetTouchScreen(TouchScreen* screen);

/** A phone, by the size of its screen: its thumbs reach all of it, and there is little room for the controls. */
bool IsPhone();

/** One frame: moves the picture up in a window held upright, while there are controls to lie below it. */
void PlacePicture(bool hasControls);

}  // namespace paper_cut
}  // namespace pce
