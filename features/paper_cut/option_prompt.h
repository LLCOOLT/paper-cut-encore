#pragma once
// The prompt of Paper Cut's small Options window ("{Y} Options") where a feature is met that has no window of its own.

#include <algorithm>

#include "port/pou.h"
#include "port/ui_kit.h"

namespace pce {
namespace paper_cut {

const float PROMPT_SCALE = 0.5f;  // its letters

inline float GetPromptHeight() { return 24.0f * PROMPT_SCALE + 12.0f; }

/** Shows it for this frame, its upper left corner here (units of port/ui_kit.h, y up). `isCentred`: `x` is its middle. */
inline void ShowOptionPrompt(const char* feature, float x, float y, bool isCentred) {
    if (portPouShowing() != 0) {
        return;
    }
    const char* const text = portPouPrompt();
    const float height = GetPromptHeight(), width = std::min(portUiMeasure(text, PROMPT_SCALE), 220.0f) + 24.0f;
    const float edge = portUiSafeHalfWidth() - 8.0f, bottom = portUiSafeBottom() + height + 8.0f;
    x = std::clamp(isCentred ? x - width * 0.5f : x, -edge, std::max(edge - width, -edge));
    y = std::clamp(y, bottom, std::max(150.0f, bottom));
    portUiTouchPlace(&x, &y, width, height);  // off the touch controls: those never move
    portUiPostWindow(feature, x, y, width, height, PORT_UI_WHITE);
    portUiPostText(feature, x + width * 0.5f, y - 5.0f, PROMPT_SCALE, PORT_UI_INK, PORT_UI_CENTRE | PORT_UI_SQUEEZE, width - 24.0f, text);
    portPouOffer(feature, x, y, width, height, PORT_POU_IN_FIELD);
}

}  // namespace paper_cut
}  // namespace pce
