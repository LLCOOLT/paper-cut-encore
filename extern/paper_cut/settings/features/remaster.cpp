// Remaster (Settings > Graphics > Remaster; port/remaster.h): the settings' rows and the one-row preset. What is drawn
// from them is worked out in core/src/aurora/remaster_look_aurora.c; the pass itself is the game's.
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <iterator>

#include "port/display.h"
#include "port/remaster.h"
#include "port/settings.h"

namespace {

// (settings merge 6: Soft shadows and bounce light, rt_lighting.cpp, is the preset's "with soft light", and the
// parts show only under Custom)
constexpr const char* kPreset[] = {"Off", "Remaster", "Remaster with soft light", "Custom"};
constexpr int kCustomChoice = 3;
constexpr const char* kOnOff[] = {"Off", "On"};
constexpr const char* kLevels[] = {"Off", "Subtle", "Strong"};
constexpr const char* kDof[] = {"Off", "Scenes and photo mode", "Photo mode only"};

#if defined(__ANDROID__) || (defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE)
constexpr bool kPhone = true;
#else
constexpr bool kPhone = false;
#endif

struct PresetValue {
  const char* key;
  int desktop, phone; // the preset's value on a computer and on a phone or tablet
  int off;            // Off's (-1: the player's own, below)
};
// a phone's: no ambient occlusion or rim light (each a full-screen loop of taps), depth of field in photo mode only
// and anisotropic filtering at 4x. Anisotropic filtering and Texture detail are the player's own rows (Graphics >
// Quality, no Lab's): Remaster raises them, and Off gives back what they were before it did (this run's, while the
// player hasn't changed them since) or else leaves them, never the defaults over the player's choice
const PresetValue kPresetValues[] = {
    {"remaster_shadows", 1, 1, 0}, {"remaster_ssao", 1, 0, 0}, {"remaster_dof", 1, 2, 0},
    {"remaster_grading", 1, 1, 0}, {"remaster_rim", 1, 0, 0},  {"aniso", 4, 2, -1},
    {"lod_bias", PORT_LOD_SHARP, PORT_LOD_SHARP, -1},
};
constexpr int kPresetCount = static_cast<int>(sizeof(kPresetValues) / sizeof(kPresetValues[0]));
int sBefore[kPresetCount]; // the player's own values as Remaster was chosen (off < 0 rows), -1 none

// (a phone's depth of field in photo mode only is Off where photo mode's needs no setting)
int presetValue(const PresetValue& p) {
  const int value = kPhone ? p.phone : p.desktop;
  return value == 2 && std::strcmp(p.key, "remaster_dof") == 0 && !portRemasterPhotoIsAChoice() ? 0 : value;
}

int* sRt; // rt_lighting (0 off, 1 on, 2 high): the soft light

// the five parts and the two Quality rows: 0 Off, 1 Remaster, 2 neither
int partsGet() {
  bool remaster = true, off = true;
  for (const PresetValue& p : kPresetValues) {
    const int* v = portSettingsFind(p.key);
    if (v == nullptr) {
      return 2;
    }
    remaster &= *v == presetValue(p);
    if (std::strncmp(p.key, "remaster_", 9) == 0) {
      off &= *v == 0;
    }
  }
  return remaster ? 1 : off ? 0 : 2;
}

// Custom chosen on the row: the parts shown, whatever they match, until another is chosen (tests:
// $TTYD_REMASTER_CUSTOM=1 starts on Custom, so a row of one part is there from the defaults)
bool sCustomPicked = std::getenv("TTYD_REMASTER_CUSTOM") != nullptr;

int presetGet() {
  if (sCustomPicked) {
    return kCustomChoice;
  }
  const int parts = partsGet(), rt = sRt != nullptr ? *sRt : 0;
  if (parts == 0 && rt == 0) {
    return 0;
  }
  if (parts == 1 && rt == 0) {
    return 1;
  }
  if (parts == 1 && rt == 1 && portRtLightingAvailable()) {
    return 2;
  }
  return kCustomChoice; // (soft light on High, or alone, or parts of their own)
}

void partsSet(int choice);

void presetSet(int choice) {
  sCustomPicked = choice == kCustomChoice;
  if (sCustomPicked) {
    return; // (Custom: each row as it is, shown under the row)
  }
  partsSet(choice >= 1 ? 1 : 0);
  if (sRt != nullptr && portRtLightingAvailable()) {
    *sRt = choice == 2 ? 1 : 0;
  }
}

void partsSet(int choice) {
  static bool sInit = [] {
    std::fill(std::begin(sBefore), std::end(sBefore), -1);
    return true;
  }();
  (void)sInit;
  for (int i = 0; i < kPresetCount; i++) {
    const PresetValue& p = kPresetValues[i];
    int* v = portSettingsFind(p.key);
    if (v == nullptr) {
      continue;
    }
    const int preset = presetValue(p);
    if (choice == 1) {
      if (p.off < 0 && *v != preset) {
        sBefore[i] = *v; // (the player's own, given back by Off)
      }
      *v = preset;
    } else if (p.off >= 0) {
      *v = p.off;
    } else if (sBefore[i] >= 0 && *v == preset) {
      *v = sBefore[i]; // (still Remaster's: the player's own back; changed since, theirs stays)
      sBefore[i] = -1;
    }
  }
}

// where the device refused the pass its rows go for the run
int shownAll() { return portRemasterRowsShown(); }
int shownScreen() { return portRemasterRowsShown() && portRemasterAvailable(); }
// a part's row: only under Custom
int shownPart() { return shownAll() && presetGet() == kCustomChoice; }
int shownScreenPart() { return shownScreen() && presetGet() == kCustomChoice; }

const bool sAdded = [] {
  portSettingsDeclare("remaster_shadows", 0, 0, 1);
  portSettingsDeclare("remaster_ssao", 0, 0, 2);
  portSettingsDeclare("remaster_dof", 0, 0, portRemasterPhotoIsAChoice() ? 2 : 1);
  portSettingsDeclare("remaster_grading", 0, 0, 2);
  portSettingsDeclare("remaster_rim", 0, 0, 1);
  portSettingsDeclare("aniso", PORT_ANISO_DEFAULT, 0, 4);
  portSettingsDeclare("lod_bias", PORT_LOD_GAME, 0, PORT_LOD_COUNT - 1);
  portSettingsAddChoiceOf("Graphics", "Remaster",
                          "The graphics upgrades in one choice (phones and tablets get a lighter set). With soft "
                          "light adds Soft shadows and bounce light where it works. Custom shows each part.",
                          0, "remaster_preset", presetGet, presetSet, kPreset, 4,
                          "remaster hd enhanced graphics quality preset upgrade paper shadows");
  portSettingsAddChoice("Graphics", "High-resolution shadows",
                        "The shadows the game draws from its lamps (some rooms', and the characters' in some "
                        "places) drawn several times finer, with soft edges.",
                        0, "remaster_shadows", kOnOff, 2, "shadow map resolution pcf soft edges filtering paper shadows");
  portSettingsAddChoice("Graphics", "Ambient occlusion",
                        "A soft shade, in an ink colour, where things meet: the floor at a wall, under a ledge, "
                        "behind a character. Costs graphics card time.",
                        0, "remaster_ssao", kLevels, 3, "ssao ambient occlusion shade contact corners");
  portSettingsAddChoice("Graphics", "Depth of field",
                        "What is nearer or farther than what the camera looks at gently blurred, in the story's "
                        "scenes and photo mode (where its own depth of field choice uses the scene's depth). "
                        "Never while you play.",
                        0, "remaster_dof", kDof, portRemasterPhotoIsAChoice() ? 3 : 2, "dof depth of field blur bokeh cinematic focus scenes photo");
  portSettingsAddChoice("Graphics", "Area colours",
                        "Colour grading for each area from its own lamps, light and fog: warmer where the lamps "
                        "are warm, cooler in the cold, eased from room to room.",
                        0, "remaster_grading", kLevels, 3, "colour color grading lut tone palette area mood");
  portSettingsAddChoice("Graphics", "Rim light",
                        "A thin light in the colour of the room's main lamp along the edges of the paper "
                        "characters and things in front of the scenery, on the lamp's side.",
                        0, "remaster_rim", kOnOff, 2, "rim light edge outline backlight glow characters");
  portSettingsSetShown("remaster_preset", shownAll);
  portSettingsSetShown("remaster_shadows", shownPart);
  portSettingsSetShown("remaster_ssao", shownScreenPart);
  portSettingsSetShown("remaster_dof", shownScreenPart);
  portSettingsSetShown("remaster_grading", shownScreenPart);
  portSettingsSetShown("remaster_rim", shownScreenPart);
  sRt = portSettingsDeclare("rt_lighting", 0, 0, 2);
  return true;
}();

} // namespace

// rt_lighting.cpp: Soft shadows and bounce light's row shows under Remaster's Custom (settings merge 6)
extern "C" int portRemasterCustomShown(void) { return presetGet() == kCustomChoice; }
