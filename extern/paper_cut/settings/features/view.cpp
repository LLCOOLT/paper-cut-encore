// The free camera's and mirror mode's rows (both on the Gameplay tab): core/include/port/free_camera.h says what they
// do. Both change only how the game is seen, not what it plays out. What holds the cursor for the mouse camera is the
// program's: Paper Cut's port/settings/features/view.cpp.
#include "port/settings.h"

#ifdef __APPLE__
#include <TargetConditionals.h>
#endif
#if !defined(__ANDROID__) && !(defined(__APPLE__) && TARGET_OS_IPHONE)
#define MOUSE_CAMERA 1
#endif

namespace {

const bool sAdded = [] {
  portSettingsDeclare("free_camera", 0, 0, 1);
  portSettingsDeclare("mirror_mode", 0, 0, 1);
  portSettingsAddToggle("Gameplay", "Free camera",
                        "In the field, the right stick turns the camera a little around Mario and moves it in or "
                        "out. Let go and it eases back.",
                        0, "free_camera", "camera c-stick right stick orbit rotate zoom look around view angle");
#ifdef MOUSE_CAMERA
  portSettingsDeclare("mouse_camera", 1, 0, 1);
  portSettingsDeclare("mouse_camera_speed", 5, 1, 10);
  portSettingsDeclare("mouse_camera_invert", 0, 0, 1);
  portSettingsAddToggle("Gameplay", "Mouse camera",
                        "With the free camera on, the mouse turns it too while Mario walks, and the window holds "
                        "the cursor then; menus and scenes give it back. A middle click centres the camera.",
                        0, "mouse_camera", "mouse look mouselook camera cursor capture free camera");
  portSettingsAddSlider("Gameplay", "Mouse camera speed", "How far the camera turns for a move of the mouse.", 0,
                        "mouse_camera_speed", 1, 10, "%d", "mouse sensitivity speed camera look");
  portSettingsAddToggle("Gameplay", "Invert mouse camera", "Moving the mouse up moves the camera out and higher.", 0,
                        "mouse_camera_invert", "mouse invert inverted y axis camera look");
#endif
  portSettingsAddToggle("Gameplay", "Mirror mode",
                        "The world flipped left to right, with the stick and D-pad turned around to match while "
                        "Mario walks. Menus and messages stay readable.",
                        0, "mirror_mode", "mirror flip flipped reverse left right horizontal");
  return true;
}();

} // namespace
