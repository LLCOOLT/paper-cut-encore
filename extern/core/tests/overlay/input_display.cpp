#include "pcc/input_display.h"

#include <cmath>

#include "check.h"

using namespace pcc::input_display;

namespace {

bool Near(float a, float b, float eps = 1e-4f) { return std::fabs(a - b) <= eps; }

}  // namespace

int main() {
    size_t count = 0;
    const ButtonShape* buttons = GetButtons(&count);
    CHECK(buttons != nullptr);
    CHECK(count == 14);
    CHECK(GetButtons(nullptr) == buttons);

    uint32_t seen = 0;
    for (size_t i = 0; i < count; i++) {
        CHECK(buttons[i].bit != 0);
        CHECK((seen & buttons[i].bit) == 0);
        seen |= buttons[i].bit;
        CHECK(buttons[i].width > 0.0f && buttons[i].height > 0.0f);
        CHECK(buttons[i].label != nullptr);
    }
    CHECK((seen & BTN_A) != 0 && (seen & BTN_ZL) != 0 && (seen & BTN_RIGHT) != 0);

    // Stick quantization & clamping.
    CHECK(Near(QuantizeStick(0.0f), 0.0f));
    CHECK(Near(QuantizeStick(1.5f), 1.0f));
    CHECK(Near(QuantizeStick(-2.0f), -1.0f));
    CHECK(Near(QuantizeStick(0.02f, 12.0f), 0.0f));
    CHECK(Near(QuantizeStick(0.51f, 12.0f), 0.5f));
    CHECK(Near(QuantizeStick(0.42f, 0.0f), 0.42f));
    CHECK(Near(QuantizeStick(1.5f, -4.0f), 1.0f));

    // Panel origins for all 4 corners (single player).
    const float vw = 1280.0f, vh = 720.0f;
    float left = 0.0f, top = 0.0f;
    GetPanelOrigin(1, 0, 1, vw, vh, &left, &top);  // top-left
    CHECK(Near(left, MARGIN) && Near(top, MARGIN));

    GetPanelOrigin(2, 0, 1, vw, vh, &left, &top);  // top-right
    CHECK(Near(left, vw - MARGIN - PANEL_WIDTH) && Near(top, MARGIN));

    GetPanelOrigin(3, 0, 1, vw, vh, &left, &top);  // bottom-left
    CHECK(Near(left, MARGIN) && Near(top, vh - MARGIN - PANEL_HEIGHT));

    GetPanelOrigin(4, 0, 1, vw, vh, &left, &top);  // bottom-right
    CHECK(Near(left, vw - MARGIN - PANEL_WIDTH) && Near(top, vh - MARGIN - PANEL_HEIGHT));

    // Multi-player vertical stacking scales to 0.65 and stays ordered.
    float top0 = 0.0f, top1 = 0.0f, top3 = 0.0f;
    GetPanelOrigin(4, 0, 4, vw, vh, &left, &top0);
    GetPanelOrigin(4, 1, 4, vw, vh, &left, &top1);
    GetPanelOrigin(4, 3, 4, vw, vh, &left, &top3);
    CHECK(Near(left, vw - MARGIN - PANEL_WIDTH * 0.65f));
    CHECK(top0 < top1 && top1 < top3);
    CHECK(Near(top3 + PANEL_HEIGHT * 0.65f, vh - MARGIN));

    // Degenerate totalPlayers and null outputs do not crash or misbehave.
    GetPanelOrigin(1, 0, 0, vw, vh, &left, &top);
    CHECK(Near(left, MARGIN) && Near(top, MARGIN));
    GetPanelOrigin(2, 0, 1, vw, vh, nullptr, nullptr);

    return Finish();
}
