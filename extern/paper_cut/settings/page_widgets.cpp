// The settings page's widgets: its notes, buttons, headings and the marks its tests press by (settings_ui.h, portui::;
// page_widgets.h)
#include "page_widgets.h"
#include "launcher_look.h"
#include "launcher_style.h"
#include "settings_ui.h"

#include "port/tr.h"
#include "port/ui_click.h"
#include "game_look.h"

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_internal.h> // CurrentItemFlags (portui::button)

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace portpage;

void portui::hint(const char* text) {
  portui::hintText(portTr(text));
}

namespace {
// ImGui may end a line after any full stop, "Tayce T." | "'s recipes" too. A text with such a name gets its line ends
// here, between words only and never inside the name; any other is left to ImGui.
std::string wrapNames(const char* text) {
  std::string out = text;
  if (std::strstr(text, ".'") == nullptr && std::strstr(text, ".\u2019") == nullptr) {
    return out;
  }
  const float room = ImGui::GetContentRegionAvail().x;
  size_t line = 0, blank = std::string::npos;
  for (size_t i = 0; i <= out.size(); i++) {
    if (i < out.size() && out[i] != ' ' && out[i] != '\n') {
      continue;
    }
    if (i + 2 < out.size() && out[i] == ' ' && out[i + 1] >= 'A' && out[i + 1] <= 'Z' && out[i + 2] == '.') {
      continue; // (the name's initial stays with it)
    }
    if (blank != std::string::npos && ImGui::CalcTextSize(out.c_str() + line, out.c_str() + i).x > room) {
      out[blank] = '\n';
      line = blank + 1;
    }
    blank = i;
    if (i < out.size() && out[i] == '\n') {
      line = i + 1;
      blank = std::string::npos;
    }
  }
  return out;
}
} // namespace

void portui::hintText(const char* text) {
  ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
  ImGui::TextWrapped("%s", wrapNames(text).c_str());
  ImGui::PopStyleColor();
}

std::string portui::pageLabel(const char* label) {
  const char* idPart = std::strstr(label, "##");
  const size_t shownLen = idPart != nullptr ? static_cast<size_t>(idPart - label) : std::strlen(label);
  if (shownLen < 3 || std::strstr(label, "###") != nullptr) {
    return std::string();
  }
  if (std::strncmp(label + shownLen - 3, "...", 3) != 0 && std::strncmp(label + shownLen - 3, "\xE2\x80\xA6", 3) != 0) {
    return std::string();
  }
  std::string shown(label, shownLen - 3);
  while (!shown.empty() && shown.back() == ' ') {
    shown.pop_back();
  }
  shown += "  ##";
  shown += idPart != nullptr ? idPart + 2 : label;
  return shown;
}

void portui::pageChevronInk(unsigned col, float scale) {
  const ImVec2 a = ImGui::GetItemRectMin();
  const ImVec2 b = ImGui::GetItemRectMax();
  const float h = std::max(3.f * scale, (b.y - a.y) * 0.17f);
  const float cx = b.x - 12.f * scale - h * 0.5f;
  const float cy = (a.y + b.y) * 0.5f;
  const ImVec2 pts[3] = {ImVec2(cx - h * 0.5f, cy - h), ImVec2(cx + h * 0.5f, cy), ImVec2(cx - h * 0.5f, cy + h)};
  ImGui::GetWindowDrawList()->AddPolyline(pts, 3, col, ImDrawFlags_None, std::max(1.8f, 2.4f * scale));
}

void portui::pageChevron() {
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 a = ImGui::GetItemRectMin();
  const ImVec2 b = ImGui::GetItemRectMax();
  const float h = std::max(3.f, (b.y - a.y) * 0.2f);
  const float cx = b.x - std::max(4.f, ImGui::GetStyle().FramePadding.x * 0.8f) - h * 0.5f;
  const float cy = (a.y + b.y) * 0.5f;
  const ImVec2 pts[3] = {ImVec2(cx - h * 0.5f, cy - h), ImVec2(cx + h * 0.5f, cy), ImVec2(cx - h * 0.5f, cy + h)};
  dl->AddPolyline(pts, 3, ImGui::GetColorU32(ImGuiCol_Text), ImDrawFlags_None, std::max(1.5f, ImGui::GetFontSize() * 0.1f));
}

bool portui::button(const char* label, bool small) {
  // a label ending in "..." opens another page, panel or window: drawn without the dots and with a chevron at its
  // right end (the label's id and a test's click name stay the original's)
  const std::string shown = portui::pageLabel(label);
  bool clicked;
  if (!shown.empty()) {
    clicked = small ? ImGui::SmallButton(shown.c_str()) : ImGui::Button(shown.c_str());
    portui::pageChevron();
  } else {
    clicked = small ? ImGui::SmallButton(label) : ImGui::Button(label);
  }
  // (a test's queued click: never a disabled button's, as a real click can't press one)
  return clicked || ((GImGui->CurrentItemFlags & ImGuiItemFlags_Disabled) == 0 && portUiClickTake(label));
}

void portui::sameLineOr(float width) {
  // (the room left on the row after the last control, as SameLine would place the next)
  const ImGuiStyle& style = ImGui::GetStyle();
  const float right = ImGui::GetItemRectMax().x + style.ItemSpacing.x + width;
  const float edge = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
  if (right <= edge) {
    ImGui::SameLine();
  }
}

void portui::sameLineOrButton(const char* label) {
  const char* end = std::strstr(label, "##"); // (what's shown: the label before its id)
  sameLineOr(ImGui::CalcTextSize(label, end).x + ImGui::GetStyle().FramePadding.x * 2.f);
}

void portui::sameLineOrSmallButton(const char* label) {
  // (a small button: no vertical padding, the same across)
  sameLineOrButton(label);
}

// the content y of the section heading drawn last (portSettingsAddSection): a test's press scrolls the heading of its
// button's section to the top, so what it answers is seen under its own heading
float portpage::sSectionHeadY = -1.f;
// tests: the button $TTYD_SETTINGS_PRESS names was drawn at least once (portui::testPress)
bool portpage::sPressSeen = false;
// the content y of the search results' tab name drawn last ("Enhancements > Field"): taken with a section right
// under it, so the press's view starts at the tab's name, not under it with the name cut
float portpage::sTabHeadY = -1.f;
// every heading drawn so far this frame (sections', tabs', portui::heading's), content y: where the page's end keeps
// a section's own heading from the top, the press's view starts at the nearest heading above it that can be
std::vector<float> portpage::sHeads;
int portpage::sHeadsFrame = -1;

void portpage::noteHead(float y) {
  if (sHeadsFrame != ImGui::GetFrameCount()) {
    sHeadsFrame = ImGui::GetFrameCount();
    sHeads.clear();
  }
  sHeads.push_back(y);
}

// A dotted rule from x0 to x1 at y, as the launcher's Play page draws between its parts (one rule style on every page)
void portpage::dottedRule(ImDrawList* dl, float x0, float x1, float y, ImU32 col) {
  const float scale = ImGui::GetFontSize() / 18.f;
  const float step = 9.f * scale, dot = 4.5f * scale, thick = std::max(1.f, 1.6f * scale);
  // (only the part in sight: a window still sizing itself can report a width near FLT_MAX, which would never end)
  const ImVec4 clip = dl->_CmdHeader.ClipRect;
  x0 = std::max(x0, clip.x - step);
  x1 = std::min(x1, clip.z);
  if (!(step > 0.f) || !(x1 - x0 < 100000.f)) {
    return;
  }
  for (float x = x0; x < x1; x += step) {
    dl->AddLine(ImVec2(x, y), ImVec2(std::min(x + dot, x1), y), col, thick);
  }
}

// ImGui::SeparatorText(Ex)'s heading (its name where SeparatorTextEx puts it, extraW left free after the name for the
// caller's chips) with dotted rules either side of the name in place of its solid lines
void portpage::dottedSeparatorText(const char* label, float extraW) {
  const ImGuiStyle& st = ImGui::GetStyle();
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x;
  const ImVec2 nameSize = ImGui::CalcTextSize(label, nullptr, true);
  const float h = std::max(nameSize.y + st.SeparatorTextPadding.y * 2.f, st.SeparatorTextBorderSize);
  const float availW = std::max(0.f, width - st.SeparatorTextPadding.x * 2.f);
  const float textX = at.x + st.SeparatorTextPadding.x + std::max(0.f, (availW - nameSize.x - extraW) * st.SeparatorTextAlign.x);
  const float textY = at.y + std::floor((h - nameSize.y) * st.SeparatorTextAlign.y + 0.99999f);
  ImGui::Dummy(ImVec2(width, h));
  ImDrawList* dl = ImGui::GetWindowDrawList();
  dl->AddText(ImVec2(textX, textY), ImGui::GetColorU32(ImGuiCol_Text), label, ImGui::FindRenderedTextEnd(label));
  const float lineY = at.y + std::floor(h * 0.5f);
  const ImU32 col = ImGui::GetColorU32(ImGuiCol_Separator);
  if (textX - st.SeparatorTextPadding.x > at.x) {
    dottedRule(dl, at.x, textX - st.SeparatorTextPadding.x, lineY, col);
  }
  dottedRule(dl, textX + nameSize.x + extraW + st.SeparatorTextPadding.x, at.x + width, lineY, col);
}

void portui::heading(const char* label) {
  noteHead(ImGui::GetCursorPosY());
  dottedSeparatorText(label);
}

void portui::dottedHeading(const char* label) {
  dottedSeparatorText(label);
}

static bool sCoverList; // testPress: the list covered this frame (scrollFade draws it) // (no room added after the last row: the view is chosen in testPress)

// a scrolled list's edges (the search results, a tab's rows): where more lies past an edge, the paper fades over
// the last line there, so a line the edge cuts reads as more to scroll to, not as text sliced in half
void portpage::scrollFade() {
  ImGuiWindow* w = ImGui::GetCurrentWindow();
  if (sCoverList) {
    // (a test's press still choosing its view: the list under plain paper this frame, testPress)
    sCoverList = false;
    ImGui::GetWindowDrawList()->AddRectFilled(w->InnerClipRect.Min, w->InnerClipRect.Max, kPaper);
    return;
  }
  const float y = ImGui::GetScrollY(), max = ImGui::GetScrollMaxY();
  const float h = ImGui::GetFontSize() * 1.6f;
  const float x0 = w->InnerClipRect.Min.x, x1 = w->InnerClipRect.Max.x; // (not over the scrollbar)
  const ImU32 solid = kPaper, clear = kPaper & ~IM_COL32_A_MASK;
  ImDrawList* dl = ImGui::GetWindowDrawList();
  if (max - y > 1.f) {
    const float b = w->InnerClipRect.Max.y;
    dl->AddRectFilledMultiColor(ImVec2(x0, b - h), ImVec2(x1, b), clear, clear, solid, solid);
  }
  if (y > 1.f) {
    const float t = w->InnerClipRect.Min.y;
    dl->AddRectFilledMultiColor(ImVec2(x0, t), ImVec2(x1, t + h * 0.6f), solid, solid, clear, clear);
  }
}

// a script's row asked for out of view (notePlace) or the wheel turned: the view testPress keeps is let go for a
// while (two seconds), as a player's own scroll. It was put back every frame, so a row above the pressed button
// never came into view (grad_dev_tools_in_mouse's Developer view at 4:3, _size_phone_port's on an upright phone)
int portpage::sKeptViewLetGoUntil = -1; // (ImGui's frame count)

bool portui::testPress(const char* id) {
  // $TTYD_SETTINGS_PRESS=<id>[:<frames>]: that button taken as clicked once, after it was drawn <frames> times
  // (default 60: a capture of the page first)
  static const char* sWant = SDL_getenv("TTYD_SETTINGS_PRESS");
  static int sDrawn;
  static bool sDone;
  if (sWant == nullptr) {
    return false;
  }
  const char* colon = std::strchr(sWant, ':');
  const size_t len = colon != nullptr ? static_cast<size_t>(colon - sWant) : std::strlen(sWant);
  if (std::strlen(id) != len || std::strncmp(id, sWant, len) != 0) {
    return false;
  }
  sPressSeen = true; // (drawn: the page stops looking for it on its other pages, portSettingsTabs)
  // (the button in sight before and after its press, wherever the page's scroll was: its section's heading at the
  // top when the button is near it, so a capture shows the heading, the button and what it answers under it, never
  // the end of the section before with its heading cut; else the button a quarter down the page)
  // The view is chosen over the page's first frames, hidden meanwhile, then kept: the page shows already there
  // (it was drawn at its top for a frame, then snapped), and the board's answer growing under it moves nothing.
  static int sPlacing;
  static float sKept = -1.f;
  static float sCap = 0.f;     // the section's heading at the top: as far as the view goes
  static bool sAtEnd = false;  // the view at the page's end (the section held low by it): follows the end
  const float here = ImGui::GetCursorPosY();
  if (sKept < 0.f) {
    const float pad = ImGui::GetStyle().WindowPadding.y, max = ImGui::GetScrollMaxY();
    float want;
    sAtEnd = false;
    if (sSectionHeadY >= 0.f && here > sSectionHeadY && here - sSectionHeadY < ImGui::GetWindowHeight() * 0.5f) {
      const bool tabAbove = sTabHeadY >= 0.f && sTabHeadY < sSectionHeadY &&
                            sSectionHeadY - sTabHeadY < ImGui::GetFrameHeightWithSpacing() * 1.5f;
      want = std::max(0.f, (tabAbove ? sTabHeadY : sSectionHeadY) - pad);
      sCap = want;
      if (want > max + 0.5f) {
        // (the page's end holds the section low: the page's end in view, and kept there as what the button
        // answers grows under it, up to the section's heading at the top. From a heading further up, r35's view
        // ended above the button)
        want = max;
        sAtEnd = true;
      }
    } else {
      want = std::max(0.f, std::min(max, here - ImGui::GetWindowHeight() * 0.25f));
    }
    ImGui::SetScrollY(want);
    // kept once the page's length is known (its scroll's reach: none on its first frame, which kept the view at the
    // page's top for good, r26) and the choice held a frame at the scroll it asked for; meanwhile the list is
    // covered with the page's paper (scrollFade), never its top shown and then snapped
    static float sLastWant = -1.f;
    const bool settled = max > 0.f && std::fabs(want - sLastWant) < 0.5f && std::fabs(ImGui::GetScrollY() - want) < 0.5f;
    sLastWant = want;
    if (++sPlacing >= 60 || (sPlacing >= 3 && settled)) {
      sKept = want;
    } else {
      sCoverList = true;
    }
  } else if (ImGui::GetIO().MouseWheel != 0.f || ImGui::GetFrameCount() <= sKeptViewLetGoUntil) {
    if (ImGui::GetIO().MouseWheel != 0.f) {
      sKeptViewLetGoUntil = ImGui::GetFrameCount() + 120;
    }
    sKept = ImGui::GetScrollY(); // (kept where it was brought, once let be)
  } else {
    if (sAtEnd) {
      sKept = std::max(sKept, std::min(ImGui::GetScrollMaxY(), sCap)); // (the answer's lines in view as they come)
    }
    if (std::fabs(ImGui::GetScrollY() - sKept) > 0.5f && sKept <= ImGui::GetScrollMaxY() + 0.5f) {
      ImGui::SetScrollY(sKept);
    }
  }
  if (sDone) {
    return false;
  }
  if (++sDrawn < (colon != nullptr ? std::atoi(colon + 1) : 60)) {
    return false;
  }
  sDone = true;
  std::printf("[test] settings button pressed: %s\n", id);
  std::fflush(stdout);
  return true;
}

std::vector<RowPlace>& portpage::rowPlaces() {
  static std::vector<RowPlace> sPlaces;
  return sPlaces;
}
std::string portpage::sScrollTo; // (the row portSettingsRowAt found out of view: scrolled to as it is next drawn)
void portpage::notePlace(const std::string& name) {
  static const bool sOn = SDL_getenv("TTYD_INPUT") != nullptr;
  if (!sOn) {
    return;
  }
  const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
  const ImVec2 mid((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
  const ImRect clip = ImGui::GetCurrentWindow()->ClipRect;
  // (wholly or more than half out of the list's view: away)
  const int away = mid.y < clip.Min.y ? -1 : mid.y > clip.Max.y ? 1 : 0;
  if (away != 0 && sScrollTo == name) {
    ImGui::SetScrollHereY(0.5f);
    sKeptViewLetGoUntil = ImGui::GetFrameCount() + 120;
    sScrollTo.clear();
  }
  for (RowPlace& p : rowPlaces()) {
    if (p.name == name) {
      p.mid = mid;
      p.frame = ImGui::GetFrameCount();
      p.away = away;
      return;
    }
  }
  rowPlaces().push_back({name, mid, ImGui::GetFrameCount(), away});
}

void portui::notePlaceHere(const char* name) {
  if (name != nullptr) {
    notePlace(std::string(name));
  }
}
