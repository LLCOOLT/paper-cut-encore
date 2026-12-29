#pragma once
// A window of a feature's own that is drawn with Paper Cut's kit (port/ui_kit.h): its functions only draw at their own time in
// a frame, which this gives.

namespace pce {
namespace paper_cut {

class KitWindow {
public:
    /**
     * To be made once, as the program starts. `step` is called once in each frame and says whether there is something to
     * draw; `draw` then draws it. It stands under the kit's notices.
     */
    KitWindow(bool (*step)(), void (*draw)());
};

/** One of the kit's icons (portKitIcon) as a black shape. */
void DrawIconShape(float x, float y, int icon, float scale, unsigned char alpha);

/**
 * A picture of the game (paper_cut::GetIconByName) in the box whose top left corner is at x, y, in the kit's units; its middle, where
 * the box has another form. False: there is none yet. `shade`: how bright it is, 255 as it is.
 */
bool DrawKitPicture(const char* name, float x, float y, float width, float height, unsigned char alpha, unsigned char shade = 255);

}  // namespace paper_cut
}  // namespace pce
