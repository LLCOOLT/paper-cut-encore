#include "pcc/input_display.h"

#include <math.h>

#include <algorithm>

namespace pcc {
namespace input_display {
namespace {

enum { CORNER_OFF, CORNER_TOP_LEFT, CORNER_TOP_RIGHT, CORNER_BOTTOM_LEFT, CORNER_BOTTOM_RIGHT };

const ButtonShape BUTTONS[] = {
    {BTN_ZL, 62, 22, 76, 20, u"ZL"},       {BTN_L, 62, 46, 76, 20, u"L"},
    {BTN_ZR, 278, 22, 76, 20, u"ZR"},      {BTN_R, 278, 46, 76, 20, u"R"},
    {BTN_MINUS, 142, 62, 24, 24, u"-"},    {BTN_PLUS, 198, 62, 24, 24, u"+"},
    {BTN_X, 278, 78, 28, 28, u"X"},        {BTN_B, 278, 126, 28, 28, u"B"},
    {BTN_Y, 254, 102, 28, 28, u"Y"},       {BTN_A, 302, 102, 28, 28, u"A"},
    {BTN_UP, 124, 130, 16, 16, u""},       {BTN_DOWN, 124, 162, 16, 16, u""},
    {BTN_LEFT, 108, 146, 16, 16, u""},     {BTN_RIGHT, 140, 146, 16, 16, u""},
};

}  // namespace

const ButtonShape* GetButtons(size_t* outCount) {
    if (outCount != nullptr) {
        *outCount = sizeof(BUTTONS) / sizeof(BUTTONS[0]);
    }
    return BUTTONS;
}

float QuantizeStick(float value, float steps) {
    const float clamped = std::clamp(value, -1.0f, 1.0f);
    if (!(steps > 0.0f)) {
        return clamped;
    }
    return roundf(clamped * steps) / steps;
}

void GetPanelOrigin(int corner, int playerIndex, int totalPlayers, float viewWidth, float viewHeight, float* outLeft, float* outTop) {
    const bool isRight = corner == CORNER_TOP_RIGHT || corner == CORNER_BOTTOM_RIGHT;
    const bool isBottom = corner == CORNER_BOTTOM_LEFT || corner == CORNER_BOTTOM_RIGHT;
    const float gap = 10.0f;
    const int count = totalPlayers < 1 ? 1 : totalPlayers;
    const float scale = count > 1 ? 0.65f : 1.0f;
    const float pw = PANEL_WIDTH * scale;
    const float ph = PANEL_HEIGHT * scale;
    const float totalH = count * ph + (count - 1) * gap;
    if (outLeft != nullptr) {
        *outLeft = isRight ? viewWidth - MARGIN - pw : MARGIN;
    }
    if (outTop != nullptr) {
        *outTop = isBottom ? viewHeight - MARGIN - totalH + playerIndex * (ph + gap) : MARGIN + playerIndex * (ph + gap);
    }
}

}  // namespace input_display
}  // namespace pcc
