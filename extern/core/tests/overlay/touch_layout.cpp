#include "pcc/touch_layout.h"

#include <cmath>

#include "check.h"

using namespace pcc::touch;

int main() {
    CHECK(GetOwner(Control_X) == Control_A);
    CHECK(GetOwner(Control_Y) == Control_A);
    CHECK(GetOwner(Control_B) == Control_B);
    CHECK(IsBean(Control_X) && IsBean(Control_Y) && !IsBean(Control_A));
    CHECK(IsPill(Control_L) && IsPill(Control_R) && IsPill(Control_ZL) && IsPill(Control_ZR) && !IsPill(Control_A));

    Change changes[TOUCH_CONTROL_COUNT] = {};
    Layout layout;
    layout.Place(1280.0f, 720.0f, 720.0f, changes);
    CHECK(layout.GetUnit() > 0.0f);

    const Circle& a = layout.Get(Control_A);
    CHECK(layout.GetDistance(Control_A, a.x, a.y) < 0.01f);
    CHECK(layout.GetDistance(Control_A, a.x + a.r * 2.0f, a.y) > 1.5f);

    const Circle& l = layout.Get(Control_L);
    float across = 0.0f, tall = 0.0f;
    Layout::GetPillSize(Control_L, l, &across, &tall);
    CHECK(across > tall);
    CHECK(layout.GetDistance(Control_L, l.x, l.y) < 0.01f);

    const Circle& x = layout.Get(Control_X);
    CHECK(layout.GetDistance(Control_X, x.x, x.y) < 1.0f);

    const Circle& stick = layout.Get(Control_Stick);
    CHECK(layout.IsStickSide(stick.x, stick.y));
    CHECK(!layout.IsStickSide(a.x, a.y));

    // Left-handed mirroring swaps shoulder offsets and negates horizontal offsets.
    changes[Control_Stick].x = 0.25f;
    changes[Control_L].scale = 1.2f;
    changes[Control_R].scale = 0.8f;
    Layout::MirrorLeftHanded(changes);
    CHECK(std::fabs(changes[Control_Stick].x + 0.25f) < 1e-4f);
    CHECK(std::fabs(changes[Control_L].scale - 0.8f) < 1e-4f);
    CHECK(std::fabs(changes[Control_R].scale - 1.2f) < 1e-4f);

    // D-pad deadzone, cardinals, and diagonals.
    const Circle pad = {100.0f, 100.0f, 50.0f};
    CHECK(GetDpadButtons(pad, 100.0f, 100.0f) == 0);
    CHECK(GetDpadButtons(pad, 140.0f, 100.0f) == Button_Right);
    CHECK(GetDpadButtons(pad, 60.0f, 100.0f) == Button_Left);
    CHECK(GetDpadButtons(pad, 100.0f, 60.0f) == Button_Up);
    CHECK(GetDpadButtons(pad, 100.0f, 140.0f) == Button_Down);
    CHECK(GetDpadButtons(pad, 135.0f, 65.0f) == (Button_Right | Button_Up));
    CHECK(GetDpadButtons(pad, 65.0f, 135.0f) == (Button_Left | Button_Down));

    return Finish();
}
