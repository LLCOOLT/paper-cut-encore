// Stereoscopic 3D's rows (settings stereo_3d, stereo_depth, stereo_screen; Graphics tab). How far the eyes are apart:
// core/src/aurora/stereo_eyes_aurora.c. Each game draws its cameras for them.
#include "port/settings.h"
#include "port/stereo_eyes.h"

namespace {

const char* const kModes[] = {
    "Off",
    "Side by side",
    "Side by side (half)",
    "Top and bottom",
    "Top and bottom (half)",
    "Anaglyph (red-cyan)",
    "Anaglyph (green-magenta)",
};
constexpr int kModeCount = sizeof(kModes) / sizeof(kModes[0]);

const bool sAdded = [] {
  portSettingsDeclare("stereo_3d", 0, 0, kModeCount - 1);
  portSettingsDeclare("stereo_depth", 50, 0, 100);
  portSettingsDeclare("stereo_screen", 100, 50, 200);
  portSettingsAddChoice(
      "Graphics", "Stereoscopic 3D",
      "Draws the game for two eyes: for a 3D TV or monitor, a phone in a VR viewer, a headset's virtual screen or "
      "coloured 3D glasses. Side by side and Top and bottom keep each eye's shape; the (half) modes squeeze each eye "
      "into half the screen, as 3D TVs expect (set the TV to the same 3D mode). The HUD and menus stay at screen "
      "depth. The scene is drawn twice, about doubling the graphics card's work; soft shadows and bounce light are "
      "off while it is on.",
      0, "stereo_3d", kModes, kModeCount,
      "stereoscopic 3d stereo sbs side by side top bottom tab over under anaglyph red cyan glasses vr 3dtv");
  portSettingsAddSlider("Graphics", "3D depth",
                        "How far apart the two eyes are: more is deeper. Lower it if the picture is hard to see as "
                        "one.",
                        0, "stereo_depth", 0, 100, "%d%%", "stereoscopic 3d depth separation strength");
  portSettingsAddSlider("Graphics", "Screen distance",
                        "How far the picture comes out of the screen: at 100, Mario sits at the screen's depth; "
                        "higher brings more of the scene out towards you.",
                        0, "stereo_screen", 50, 200, "%d%%", "stereoscopic 3d convergence screen distance pop out");
  portSettingsSetShown("stereo_depth", [] { return portStereoMode() != 0 ? 1 : 0; });
  portSettingsSetShown("stereo_screen", [] { return portStereoMode() != 0 ? 1 : 0; });
  return true;
}();

} // namespace
