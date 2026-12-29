#pragma once
// Shared on-screen touch control layout and hit-testing (no drawing, no OS headers).
// Supports drag-to-edit per-control offset/scale/alpha/hide, fixed/floating stick, left-handed mirror,
// pill shoulder buttons, bent X/Y bars around A, D-pad 8-way angle sectors, and optional photo/layout buttons.

#include <math.h>
#include <stdint.h>

#include <algorithm>

namespace pcc {
namespace touch {

enum Button : uint32_t {
    Button_A = 1u << 0,
    Button_B = 1u << 1,
    Button_X = 1u << 2,
    Button_Y = 1u << 3,
    Button_L = 1u << 4,
    Button_R = 1u << 5,
    Button_ZL = 1u << 6,
    Button_ZR = 1u << 7,
    Button_Plus = 1u << 8,
    Button_Minus = 1u << 9,
    Button_Left = 1u << 10,
    Button_Up = 1u << 11,
    Button_Right = 1u << 12,
    Button_Down = 1u << 13,
    Button_StickL = 1u << 14,
    Button_StickR = 1u << 15,
};

/** Numbers are persisted in player layout files: append new controls at the end only. */
enum Control {
    Control_None = -1,
    Control_Stick,
    Control_RightStick,
    Control_Dpad,
    Control_A,
    Control_B,
    Control_X,
    Control_Y,
    Control_L,
    Control_R,
    Control_ZL,
    Control_ZR,
    Control_Plus,
    Control_Minus,
    Control_Layout,
    Control_Photo,
    TOUCH_CONTROL_COUNT,
};

struct ControlKind {
    const char16_t* label;
    uint32_t buttons;
    uint32_t colour;  // 0xRRGGBB
};

static constexpr ControlKind KINDS[TOUCH_CONTROL_COUNT] = {
    {u"", 0, 0xe2e2ea},
    {u"", 0, 0xf4d03c},
    {u"", 0, 0xe2e2ea},
    {u"A", Button_A, 0x28c896},
    {u"B", Button_B, 0xec4242},
    {u"X", Button_X, 0xe2e2ea},
    {u"Y", Button_Y, 0xe2e2ea},
    {u"L", Button_L, 0xe2e2ea},
    {u"R", Button_R, 0xe2e2ea},
    {u"ZL", Button_ZL, 0x8a6ae0},
    {u"ZR", Button_ZR, 0x8a6ae0},
    {u"+", Button_Plus, 0xe2e2ea},
    {u"\u2212", Button_Minus, 0xe2e2ea},
    {u"\u2026", 0, 0xe2e2ea},
    {u"\u25c9", Button_StickL | Button_StickR, 0xe2e2ea},
};

struct Change {
    float x = 0.0f, y = 0.0f, scale = 1.0f, alpha = 1.0f;
    bool isHidden = false;
};

constexpr float SCALE_MIN = 0.6f, SCALE_MAX = 1.8f, ALPHA_MIN = 0.2f;
constexpr float BEAN_RADIUS = 1.78f, BEAN_THICKNESS = 0.46f;

struct Circle {
    float x = 0.0f, y = 0.0f, r = 0.0f;
};

inline int GetOwner(int control) { return control == Control_X || control == Control_Y ? Control_A : control; }
inline bool IsBean(int control) { return control == Control_X || control == Control_Y; }
inline bool IsPill(int control) { return control >= Control_L && control <= Control_ZR; }

inline void GetBeanEnds(int control, float* from, float* to) {
    const float DEGREE = 3.14159265f / 180.0f;
    *from = (control == Control_X ? -62.0f : -168.0f) * DEGREE;
    *to = (control == Control_X ? 30.0f : -100.0f) * DEGREE;
}

class Layout {
public:
    void Place(float width, float height, float wanted, const Change (&changes)[TOUCH_CONTROL_COUNT]) {
        m_Width = width;
        m_Height = height;
        m_Unit = std::min({wanted, width / 1.7f, height / 1.02f});
        const float u = m_Unit;
        const auto put = [&](int control, float x, float y, float r) {
            const Change& change = changes[control];
            Circle& c = m_Circles[control];
            c.r = r * u * change.scale;
            const float reach = c.r * (control == Control_A ? BEAN_RADIUS + BEAN_THICKNESS : IsPill(control) ? 1.45f : 1.05f);
            const float edge = std::min(reach + 0.01f * u, std::min(width, height) * 0.5f);
            c.x = std::clamp(x + change.x * u, edge, width - edge);
            c.y = std::clamp(y + change.y * u, edge, height - edge);
        };
        put(Control_Stick, 0.25f * u, height - 0.25f * u, 0.18f);
        put(Control_Dpad, 0.25f * u, height - 0.62f * u, 0.10f);
        put(Control_L, 0.16f * u, 0.09f * u, 0.085f);
        put(Control_ZL, 0.16f * u, 0.22f * u, 0.065f);
        put(Control_R, width - 0.16f * u, 0.09f * u, 0.085f);
        put(Control_ZR, width - 0.16f * u, 0.22f * u, 0.065f);
        put(Control_A, width - 0.24f * u, height - 0.22f * u, 0.085f);
        put(Control_B, width - 0.415f * u, height - 0.13f * u, 0.065f);
        put(Control_RightStick, width - 0.59f * u, height - 0.11f * u, 0.08f);
        const float middle = width * 0.5f;
        put(Control_Minus, middle - 0.105f * u, height - 0.07f * u, 0.046f);
        put(Control_Layout, middle, height - 0.07f * u, 0.046f);
        put(Control_Plus, middle + 0.105f * u, height - 0.07f * u, 0.046f);
        put(Control_Photo, middle - 0.21f * u, height - 0.07f * u, 0.046f);
        const Circle& a = m_Circles[Control_A];
        for (int control : {Control_X, Control_Y}) {
            float from, to;
            GetBeanEnds(control, &from, &to);
            const float turn = (from + to) * 0.5f;
            m_Circles[control] = {a.x + cosf(turn) * a.r * BEAN_RADIUS, a.y + sinf(turn) * a.r * BEAN_RADIUS, a.r * BEAN_THICKNESS};
        }
    }

    const Circle& Get(int control) const { return m_Circles[control]; }
    float GetUnit() const { return m_Unit; }

    float GetDistance(int control, float x, float y) const {
        const Circle& c = m_Circles[control];
        if (IsBean(control)) {
            const Circle& a = m_Circles[Control_A];
            return (GetBeanDistance(control, a, x, y) + c.r) / c.r;
        }
        if (IsPill(control)) {
            float across, tall;
            GetPillSize(control, c, &across, &tall);
            return hypotf(std::max(fabsf(x - c.x) - (across - tall), 0.0f), y - c.y) / tall;
        }
        return hypotf(x - c.x, y - c.y) / c.r;
    }

    static void GetPillSize(int control, const Circle& c, float* across, float* tall) {
        const bool isSmall = control == Control_ZL || control == Control_ZR;
        *across = c.r * (isSmall ? 1.30f : 1.45f);
        *tall = c.r * (isSmall ? 0.72f : 0.78f);
    }

    static float GetBeanDistance(int control, const Circle& a, float x, float y) {
        float from, to;
        GetBeanEnds(control, &from, &to);
        const float radius = a.r * BEAN_RADIUS, dx = x - a.x, dy = y - a.y;
        const float turn = atan2f(dy, dx);
        const float away = turn >= from && turn <= to ? fabsf(hypotf(dx, dy) - radius)
                                                      : std::min(hypotf(dx - radius * cosf(from), dy - radius * sinf(from)),
                                                                 hypotf(dx - radius * cosf(to), dy - radius * sinf(to)));
        return away - a.r * BEAN_THICKNESS;
    }

    bool IsStickSide(float x, float y) const {
        const Circle& stick = m_Circles[Control_Stick];
        const bool isLeft = stick.x < m_Width * 0.5f;
        const bool isSide = isLeft ? x < std::max(m_Width * 0.45f, stick.x + stick.r * 1.5f)
                                   : x > std::min(m_Width * 0.55f, stick.x - stick.r * 1.5f);
        return isSide && y > std::min(0.2f * m_Unit, stick.y - stick.r * 1.5f);
    }

    static void MirrorLeftHanded(Change (&changes)[TOUCH_CONTROL_COUNT]) {
        changes[Control_Stick].x = -changes[Control_Stick].x;
        changes[Control_Dpad].x = -changes[Control_Dpad].x;
        changes[Control_A].x = -changes[Control_A].x;
        changes[Control_B].x = -changes[Control_B].x;
        changes[Control_RightStick].x = -changes[Control_RightStick].x;
        std::swap(changes[Control_L], changes[Control_R]);
        std::swap(changes[Control_ZL], changes[Control_ZR]);
    }

private:
    float m_Width = 0.0f, m_Height = 0.0f, m_Unit = 0.0f;
    Circle m_Circles[TOUCH_CONTROL_COUNT];
};

inline uint32_t GetDpadButtons(const Circle& pad, float x, float y) {
    const float dx = (x - pad.x) / pad.r, dy = (y - pad.y) / pad.r;
    const float across = fabsf(dx), along = fabsf(dy);
    if (hypotf(dx, dy) < 0.18f) {
        return 0;
    }
    const float TAN_60 = 1.7320508f;
    uint32_t buttons = 0;
    if (along <= across * TAN_60) {
        buttons |= dx < 0.0f ? Button_Left : Button_Right;
    }
    if (across <= along * TAN_60) {
        buttons |= dy < 0.0f ? Button_Up : Button_Down;
    }
    return buttons;
}

}  // namespace touch
}  // namespace pcc
