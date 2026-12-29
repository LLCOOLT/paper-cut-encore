// A finger as Dear ImGui's mouse: a tap, a drag that scrolls, a hold (settings_ui.h's portUiTouchHoldArea). Each game
// hands every event on (portTouchMouseEvent) and says which points over it are its pages' (portTouchOnPage).
#include "touch_mouse.h"
#include "file_browser.h"
#include "settings_ui.h"

#include <SDL3/SDL.h>
#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <vector>

bool gPortLauncherShown;

void portUiReleaseInput() {
  if (ImGui::GetCurrentContext() == nullptr) {
    return;
  }
  ImGuiIO& io = ImGui::GetIO();
  ImGui::SetWindowFocus(nullptr);
  io.ConfigFlags &= ~(ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad);
  io.ClearInputKeys();
}

namespace {

// Touches as ImGui's mouse while the launcher or the settings page is shown, and on any window noted over the
// game (noteWindow: a question at the title, the crash notice):
// Aurora turns SDL's touch-to-mouse events off (the game takes touches as
// its own), so ImGui saw none. One finger: down presses where it lands, up
// releases there (a tap); a drag mostly up or down scrolls the window under
// it instead, its press let go off the item first so nothing is clicked; a
// sideways drag stays a press (sliders).
SDL_FingerID sTouchFinger;
bool sTouchDown;
bool sTouchScroll;
bool sTouchHold; // landed in a hold area (a scroll bar): a press however it moves
ImVec2 sTouchStart, sTouchLast;
struct HoldArea {
  ImVec2 min, max;
  int frame;
};
std::vector<HoldArea> sHoldAreas; // (portUiTouchHoldArea)

bool inHoldArea(ImVec2 p) {
  const int now = ImGui::GetFrameCount();
  for (const HoldArea& a : sHoldAreas) {
    if (now - a.frame <= 1 && p.x >= a.min.x && p.x < a.max.x && p.y >= a.min.y && p.y < a.max.y) {
      return true;
    }
  }
  return false;
}

// a finger landing at p is Dear ImGui's (a list open out of a window over the game reaches past it: its touches too)
bool touchIsUi(ImVec2 p) {
  return gPortLauncherShown || portFileBrowserShown() || portTouchOnPage(p.x, p.y);
}

// the finger that drove Dear ImGui is gone without its up (lost while the app was away): its press let go, on nothing
void touchForget() {
  if (sTouchDown && ImGui::GetCurrentContext() != nullptr) {
    ImGuiIO& io = ImGui::GetIO();
    io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
  }
  sTouchDown = false;
}

void touchToMouse(const SDL_Event* e) {
  if (ImGui::GetCurrentContext() == nullptr) {
    sTouchDown = false;
    return;
  }
  ImGuiIO& io = ImGui::GetIO();
  const ImVec2 p(e->tfinger.x * io.DisplaySize.x, e->tfinger.y * io.DisplaySize.y);
  if (e->type == SDL_EVENT_FINGER_DOWN) {
    if (sTouchDown && e->tfinger.fingerID != sTouchFinger) {
      return; // a second finger: the first one drives
    }
    touchForget();
    if (!touchIsUi(p)) {
      return; // the game's (one that landed on a window is followed to its end, the window closed or not)
    }
    sTouchDown = true;
    sTouchScroll = false;
    sTouchHold = inHoldArea(p);
    sTouchFinger = e->tfinger.fingerID;
    sTouchStart = sTouchLast = p;
    io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
    io.AddMousePosEvent(p.x, p.y);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    return;
  }
  if (!sTouchDown || e->tfinger.fingerID != sTouchFinger) {
    return;
  }
  io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
  if (e->type == SDL_EVENT_FINGER_MOTION) {
    const float dx = p.x - sTouchStart.x, dy = p.y - sTouchStart.y;
    const float slop = 8.f; // points: past a tap's wobble
    if (!sTouchScroll && !sTouchHold && std::fabs(dy) > slop && std::fabs(dy) > 2.f * std::fabs(dx)) {
      sTouchScroll = true; // let the press go off the item, then point back for the wheel
      io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
      io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
      io.AddMousePosEvent(sTouchStart.x, sTouchStart.y);
    }
    if (sTouchScroll) {
      // a finger's movement in wheel steps (ImGui scrolls about 5 lines a step)
      const float step = ImGui::GetFontSize() * 5.f;
      io.AddMouseWheelEvent(0.f, (p.y - sTouchLast.y) / (step > 1.f ? step : 1.f));
    } else {
      io.AddMousePosEvent(p.x, p.y);
    }
    sTouchLast = p;
    return;
  }
  // up or cancelled: let go, and take the pointer away so nothing stays hovered
  if (!sTouchScroll) {
    io.AddMousePosEvent(p.x, p.y);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
  }
  io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
  sTouchDown = false;
}

} // namespace

void portUiTouchHoldArea(float x0, float y0, float x1, float y1) {
  const int now = ImGui::GetFrameCount();
  sHoldAreas.erase(std::remove_if(sHoldAreas.begin(), sHoldAreas.end(), [&](const HoldArea& a) { return now - a.frame > 1; }),
                   sHoldAreas.end());
  sHoldAreas.push_back({ImVec2(x0, y0), ImVec2(x1, y1), now});
}

void portTouchMouseEvent(const void* sdlEvent) {
  const SDL_Event* e = static_cast<const SDL_Event*>(sdlEvent);
  if (e->type == SDL_EVENT_FINGER_DOWN || e->type == SDL_EVENT_FINGER_MOTION || e->type == SDL_EVENT_FINGER_UP ||
      e->type == SDL_EVENT_FINGER_CANCELED) {
    touchToMouse(e);
  } else if (e->type == SDL_EVENT_WINDOW_FOCUS_LOST || e->type == SDL_EVENT_WILL_ENTER_BACKGROUND ||
             e->type == SDL_EVENT_DID_ENTER_FOREGROUND) {
    touchForget();
  }
}
