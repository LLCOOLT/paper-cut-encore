#pragma once
// Shared controller input display layout and state types (supports players 1-4).
// Engine-neutral: games map their native pad masks into PadButton bits and draw with their own canvas.

#include <stddef.h>
#include <stdint.h>

namespace pcc {
namespace input_display {

enum PadButton : uint32_t {
    BTN_A = 1u << 0,
    BTN_B = 1u << 1,
    BTN_X = 1u << 2,
    BTN_Y = 1u << 3,
    BTN_L = 1u << 4,
    BTN_R = 1u << 5,
    BTN_ZL = 1u << 6,
    BTN_ZR = 1u << 7,
    BTN_PLUS = 1u << 8,
    BTN_MINUS = 1u << 9,
    BTN_UP = 1u << 10,
    BTN_DOWN = 1u << 11,
    BTN_LEFT = 1u << 12,
    BTN_RIGHT = 1u << 13,
    BTN_STICK_L = 1u << 14,
    BTN_STICK_R = 1u << 15,
};

struct PadState {
    uint32_t buttons = 0;
    float leftX = 0.0f, leftY = 0.0f;
    float rightX = 0.0f, rightY = 0.0f;
    bool connected = false;
};

struct ButtonShape {
    uint32_t bit;
    float x, y, width, height;
    const char16_t* label;
};

constexpr float PANEL_WIDTH = 340.0f;
constexpr float PANEL_HEIGHT = 190.0f;
constexpr float MARGIN = 24.0f;
constexpr float LEFT_STICK_X = 62.0f, LEFT_STICK_Y = 104.0f, LEFT_STICK_R = 30.0f;
constexpr float RIGHT_STICK_X = 214.0f, RIGHT_STICK_Y = 148.0f, RIGHT_STICK_R = 26.0f;

/** Returns the standard Pro-style button layout in panel-local coordinates. */
const ButtonShape* GetButtons(size_t* outCount);

/** Clamps and quantizes a stick axis to `steps` increments so idle jitter doesn't cause redraws. */
float QuantizeStick(float value, float steps = 12.0f);

/** Computes the top-left panel origin for a player index (0..3) stacked vertically inside the chosen corner. */
void GetPanelOrigin(int corner, int playerIndex, int totalPlayers, float viewWidth, float viewHeight, float* outLeft, float* outTop);

}  // namespace input_display
}  // namespace pcc
