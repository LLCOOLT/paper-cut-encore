#pragma once
// The settings page's own widgets (page_widgets.cpp), the part only the page itself uses: portui:: (settings_ui.h) is what
// every section draws with. The marks below are the page's as it draws: where its headings are, which rows it drew.
#include <imgui.h>

#include <string>
#include <vector>

namespace portpage {
// tests (flows_pc.c's "dev click|finger srow:NAME", portSettingsRowAt): where the page last drew a row's control
// (its English label), a choice's entry ("Label/Choice") or the Close button, so a script clicks or taps it by
// name as a player would,
// at any window size. A row drawn but scrolled out of its list's view says which way it is (away: -1 above, 1
// below, 0 in view: a tap there would land on whatever covers it), and the page scrolls to the row a script asked
// for, as a player's wheel or drag brings it up (sScrollTo)
struct RowPlace {
  std::string name;
  ImVec2 mid;
  int frame;
  int away;
};

extern float sSectionHeadY;
extern bool sPressSeen;
extern float sTabHeadY;
extern std::vector<float> sHeads;
extern int sHeadsFrame;
void noteHead(float y);
void dottedSeparatorText(const char* label, float extraW = 0.f);
void dottedRule(ImDrawList* dl, float x0, float x1, float y, ImU32 col);
void scrollFade();
extern int sKeptViewLetGoUntil;
std::vector<RowPlace>& rowPlaces();
extern std::string sScrollTo;
void notePlace(const std::string& name);
} // namespace portpage
