// The Cosmetics page's rows (cosmetics_rules.h): a choice for each of the Wardrobe's slots, the theme, the looks in one
// press and each part's own colour. A game adds them with cosmetics::addPage once it paints what they choose.
#include "cosmetics_rules.h"
#include "../settings_ui.h"

#include "port/settings.h"
#include "port/tr.h"

#include <imgui.h>

#include <cmath>
#include <cstring>
#include <random>

namespace cosmetics {

namespace {

const char* kChoiceNames[kColours];
const char* kThemeNames[kThemeCount];

void setAll(const int* choices) {
  for (int i = 0; i < kSlots; i++) {
    if (sSlots[i].choice != nullptr) {
      *sSlots[i].choice = choices[i] >= 0 && choices[i] < choicesOf(i) ? choices[i] : 0;
    }
  }
  portSettingsSave();
}

void section(int) {
  settle();
  // the Play as pick's looks, as the Wardrobe's (Luigi's own colours while he is picked: Mario's then would
  // change nothing seen)
  for (int i = 1; i < portCosmeticsLookCount(); i++) {
    if (i > 1) {
      ImGui::SameLine();
    }
    if (ImGui::Button(portTrLabel(portCosmeticsLookName(i)))) {
      portCosmeticsSetLook(i);
    }
  }
  if (portCosmeticsLookCount() == 0) {
    ImGui::TextDisabled("%s", portTr("Looks are for Mario and Luigi: change the parts below."));
  }
  if (ImGui::Button(portTrLabel("Random"))) {
    static std::mt19937 sRng{std::random_device{}()};
    std::uniform_int_distribution<int> pick(1, kCustom - 1);
    int c[kSlots];
    for (int i = 0; i < kSlots; i++) {
      c[i] = outlineSlot(i) ? kAuto : pick(sRng); // (the lines follow the random parts)
    }
    setAll(c);
  }
  portui::sameLineOrButton(portTrLabel("Reset all"));
  if (ImGui::Button(portTrLabel("Reset all"))) {
    int c[kSlots] = {};
    for (int i = 0; i < kSlots; i++) {
      c[i] = outlineSlot(i) ? kAuto : 0; // (the outlines' default)
    }
    *sTheme = 0;
    setAll(c);
  }
  // each part's own colour (Custom): picking one chooses it
  for (int i = 0; i < kSlots; i++) {
    ImGui::PushID(i);
    const uint32_t v = uint32_t(*sSlots[i].rgb);
    float col[3] = {float((v >> 16) & 255) / 255.f, float((v >> 8) & 255) / 255.f, float(v & 255) / 255.f};
    if (ImGui::ColorEdit3("##rgb", col, ImGuiColorEditFlags_NoInputs)) {
      *sSlots[i].rgb = int(std::lround(col[0] * 255.f)) << 16 | int(std::lround(col[1] * 255.f)) << 8 |
                       int(std::lround(col[2] * 255.f));
      *sSlots[i].choice = kCustom;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
      portSettingsSave();
    }
    ImGui::SameLine();
    ImGui::TextUnformatted(portTr(sSlots[i].label));
    ImGui::PopID();
  }
}

} // namespace

void addPage() {
  declare();
  for (int i = 0; i < kColours; i++) {
    kChoiceNames[i] = kPalette[i].name;
  }
  for (Slot& s : sSlots) {
    // (an outline's colour is picked in the Wardrobe beside that character's other colours, or as a Custom one in
    // Looks and colour picker: no row of its own on the page, settings merge 4; the setting stays as saved)
    if (std::strstr(s.key, "_outline") == nullptr) {
      portSettingsAddChoice("Cosmetics", s.label, s.note, 0, s.key, kChoiceNames, kColours, s.keywords);
    }
  }
  // Not settled here: settings.txt isn't read yet, and Vivian would take the
  // partner's default instead of the colour a player picked before her slot
  // existed (then saved as hers). Settled where it's used (each frame's tick,
  // the Wardrobe), and as the page shows her row, so it never shows a -1.
  portSettingsSetShown(sSlots[kVivian].key, [] {
    settle();
    return 1;
  });
  for (int i = 0; i < kThemeCount; i++) {
    kThemeNames[i] = kThemes[i].name;
  }
  portSettingsAddChoice("Cosmetics", "Theme",
                        "The status bar's banners and the menus' pages in colours that go together. A part with "
                        "a colour of its own keeps it.",
                        0, "hud_theme", kThemeNames, kThemeCount,
                        "hud theme status bar menu banner skin colour color night forest ocean candy contrast");
  portSettingsAddSection("Cosmetics", "Looks and colour picker",
                         "Mario as his brother or his rivals in one press, every colour at random or back to the "
                         "game's own, and each part's Custom colour. Only how things look. Online, the other players "
                         "see the colours you picked on the characters you play.",
                         0, section, "cosmetics skin outfit palette random reset luigi wario waluigi fire colour color");
}

} // namespace cosmetics
