// Soft shadows and bounce light (setting rt_lighting: Off, On, High; Graphics tab, under Remaster): its row. The game
// draws it (Paper Cut: port/settings/features/rt_lighting.cpp).
#include "port/remaster.h"
#include "port/settings.h"

#if defined(_WIN32) || (defined(__linux__) && !defined(__ANDROID__))
#define RT_LIGHTING_DESKTOP 1
#else
#define RT_LIGHTING_DESKTOP 0
#endif

namespace {

const char* const kLevels[] = {"Off", "On", "High"};

// (its row: under Remaster, shown with Custom, settings merge 6)
int shown() { return portRtLightingAvailable() && portRemasterCustomShown(); }

const bool sAdded = [] {
  portSettingsDeclare("rt_lighting", 0, 0, 2);
#if RT_LIGHTING_DESKTOP
  // (named for what it shows: screen-space, not true ray tracing; "ray-traced" stays a search word. Its key,
  // rt_lighting, never changes)
  portSettingsAddChoice("Graphics", "Soft shadows and bounce light",
                        "Worked out from the picture on screen: soft shade where things meet and fold, contact "
                        "shadows from the room's main light, and on High light bouncing off nearby colours. The HUD "
                        "stays as it is. Costs graphics card time, most at high resolutions. Desktop Windows and "
                        "Linux only.",
                        0, "rt_lighting", kLevels, 3,
                        "ray traced ray tracing rtx lighting ambient occlusion ssao gi global illumination shadows "
                        "screen space bounce");
  portSettingsSetShown("rt_lighting", shown);
#endif
  return true;
}();

} // namespace
