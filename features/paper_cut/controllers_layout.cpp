// The size of the screen, and where the picture is on it, for Paper Cut's code (port/layout.h). In the launcher the places are
// those of its window. In the game Paper Cut draws on the hud's layer, which is the picture, 1920 by 1080 whatever its size.
#include "shared/windows_headers.h"  // before SDL, which brings the processor's own instructions

#include <SDL3/SDL.h>
#include <aurora/aurora.h>

#include <algorithm>

#include "controllers_layout.h"
#include "hud/hud.h"
#include "port/layout.h"
#include "port/screen_mm.h"
#include "touch_screen.h"

namespace pce {
namespace paper_cut {

int GetLayout(PortLayout* layout) {
    if (aurora_get_window() != nullptr) {
        return 0;  // the launcher's pages have the whole window, and there is no picture yet
    }
    *layout = {};
    layout->picW = layout->ctrlW = hud::WIDTH;
    layout->picH = layout->ctrlH = hud::HEIGHT;
    return 1;
}

}  // namespace paper_cut
}  // namespace pce

extern "C" {

float portLayoutPointsPerMm(void) {
    if (SDL_Window* launcher = aurora_get_window()) {
        return portScreenPointsPerMm(launcher);
    }
    // On the hud, whose 1920 are as wide as the picture.
    pce::paper_cut::TouchScreen screen;
    if (pce::paper_cut::GetTouchScreen(&screen) && screen.layout.picW > 0.0f) {
        return screen.pointsPerMm * pce::hud::WIDTH / screen.layout.picW;
    }
    return portScreenPointsPerMm(nullptr);  // (no window yet)
}

void portLayoutSafeInsets(float out[4]) {
    pce::paper_cut::TouchScreen screen;
    if (aurora_get_window() == nullptr && pce::paper_cut::GetTouchScreen(&screen)) {
        std::copy(screen.insets, screen.insets + 4, out);
    } else {
        std::fill(out, out + 4, 0.0f);
    }
}

}  // extern "C"
