#pragma once
// What is done to each finished picture before the window shows it: a filter is put over it, a drawing is laid on top, then
// the colours are shifted. Without any of these, the picture goes to the window as it is.

#include <vector>

#include "pce/gfx.h"

namespace pce {
namespace gfx {

/**
 * Lays `drawing` over every picture from now on, stretched to its size; an empty one takes it away. Rows from the top;
 * the colours are already multiplied with their alpha. Any thread.
 */
void SetDrawing(Picture drawing);

/**
 * Fills the bars that the window has left and right of the picture: the left half of `drawing` goes over the left one, the
 * right half over the right one, stretched to their size. An empty one: they are black. Any thread. Not shown while the window
 * has high dynamic range.
 */
void SetSideDrawing(Picture drawing);

/** A part of the drawing over the window: rows from the top, the colours already multiplied with their alpha. */
struct WindowPart {
    int x = 0, y = 0;
    Picture picture;
};
/**
 * Lays a drawing over the whole window, the picture and what is beside it, for the on-screen controls. It is `width` by
 * `height`, stretched to the window. Only what changed since the last call has to be in `parts`; the first ones, and those
 * after another size, have to cover it. Width 0 takes it away. Any thread.
 */
void SetWindowDrawing(int width, int height, std::vector<WindowPart> parts);

/**
 * Multiplies the colours (red, green, blue, as they are shown) of every picture and of the drawing on it with this
 * matrix of three rows; null: they stay as they are. Any thread.
 */
void SetColorMatrix(const float* matrix);

enum Filter {
    FILTER_NONE,
    FILTER_TELEVISION,  // the lines and stripes of an old one
    FILTER_PAPER,       // fibres, warmer
    FILTER_SHARPEN,
    FILTER_CUT_PAPER,   // a line of ink and a pale rim around shapes
    FILTER_FOLDED,      // a folded sheet with a light that moves over it
};
/** Puts a filter over every picture from now on. `strength` counts for FILTER_PAPER: 1 is the usual one. Any thread. */
void SetFilter(Filter filter, float strength);

/** A photo's look, below the drawing. The numbers of `look` and `frame` are Paper Cut's (port/picture.h, PORT_PHOTO_*). */
struct PhotoLook {
    int look = 0;   // 0 none, 1 sepia, 2 grey, 3 dark grey, 4 vivid, 5 warm, 6 cool, 7 faded
    int frame = 0;  // 0 none, 1 a paper border, 2 a stamp, 3 a film strip, 4 a storybook's
    int blur = 0;   // 0 none, 1 soft, 2 strong: away from the focus
    float focusX = 0.5f, focusY = 0.5f;  // from the picture's top left, 0 to 1
    Filter filter = FILTER_NONE;         // in place of SetFilter's, unless it is none
};
/** Gives every picture this look from now on; null: none. Any thread. */
void SetPhotoLook(const PhotoLook* look);

/** Takes the jagged steps off the edges in the finished picture, below the drawing. Any thread. */
void SetSmoothEdges(bool isOn);

/** How the pictures of the two eyes are put together. */
enum Stereo {
    STEREO_OFF,
    STEREO_SIDES,         // side by side, the left eye's left
    STEREO_SIDES_HALF,    // the same squeezed into the size of one
    STEREO_STACKED,       // on top of each other, the left eye's above
    STEREO_STACKED_HALF,
    STEREO_RED_CYAN,      // in one, for coloured glasses
    STEREO_GREEN_MAGENTA,
    // No eyes, but two views of the game's for two players:
    SPLIT_SIDES,    // the left half of the first picture beside the right half of the second
    SPLIT_STACKED,  // the upper half of the first above the lower half of the second
    SECOND_WINDOW,  // the second one alone; the first is for TakeOtherPicture
    SECOND_SCREEN,  // the same, but the first one has the drawing, and is 1280 wide at most
};
/**
 * The picture presented next is that of `eye` (0: the left, 1: the right). The left one is kept, not shown and not waited
 * for; the right one is shown with it. Has to be called by the thread that presents.
 */
void SetEye(Stereo stereo, int eye);
/** The newest picture for player 2's window (SECOND_WINDOW, half as large) or the second screen (SECOND_SCREEN), rows from the top; false: none since the last call. Any thread. */
bool TakeOtherPicture(Picture* out);
/** How a kept picture leaves the screen. */
enum Page {
    PAGE_NONE,    // it isn't shown
    PAGE_POPUP,   // it falls over backwards, like a page of a pop-up book
    PAGE_TURNED,  // it is rolled up from the right, like a page that is turned over
    PAGE_FOLDED,  // it is folded together to the left
};

/** Keeps the picture that was shown last, for SetPage. Any thread. */
void KeepPicture();

/** Shows the kept picture over each new one, `progress` of the way out (0: all of it, 1: gone). Any thread. */
void SetPage(Page page, float progress);

/** Hangs curtains around the picture where the window is wider or higher than it, instead of black. Any thread. */
void SetTheatreFrame(bool isOn);

}  // namespace gfx
}  // namespace pce
