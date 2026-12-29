// Fast-forward: the game waits for the screen once in each picture, so leaving out pictures makes it run faster. Each of
// its frames still counts as much time as always.

#include "fast_forward.h"

#include <stdio.h>

#include <algorithm>

#include "framework/kit.h"
#include "hud/hud.h"
#include "pce/testing.h"
#include "port/bindings.h"
#include "port/settings.h"
#include "port/speed.h"
#include "port/statesync.h"

int portMapEditorState();  // map_editor.cpp: 1 it has the controls, 2 its test play, 0 it isn't open

namespace {

int s_Speed = 1;
bool s_IsTouchHeld = false;  // the on-screen button
int s_Requested = 1;
int s_RequestFrames = 0;  // two, as the one who asks may come before or after this in a frame
bool s_IsOn = false;  // by a press, with "stays on"
bool s_IsSwitched = false, s_IsKept = false;  // by "Fast-forward on and off"

/** What the player asks for with Paper Cut's binding for it. */
int GetButtonSpeed() {
    // (online nobody's world runs ahead of the others')
    if (!pce::hud::IsInGame() || portStateSyncOn()) {
        s_IsOn = s_IsSwitched = s_IsKept = false;
        return 1;
    }
    static bool s_WasHeld = false;
    // (in the map editor Tab begins and ends its test play)
    const bool isHeld = (portMapEditorState() == 0 && portBindingsHeld(PORT_BIND_FAST_FORWARD) != 0) || s_IsTouchHeld;
    if (portSettings()->ffToggle == 0) {
        s_IsOn = isHeld;
    } else if (isHeld && !s_WasHeld) {
        s_IsOn = !s_IsOn;
    }
    s_WasHeld = isHeld;
    if (s_IsSwitched) {  // (a key of its own, whatever the setting says)
        s_IsSwitched = false;
        bool& isOn = portSettings()->ffToggle != 0 ? s_IsOn : s_IsKept;
        isOn = !isOn;
    }
    return s_IsOn || s_IsKept ? std::max(portSettings()->ffSpeed, 1) : 1;
}

pce::features::EachFrame s_Frame([] {
    const int before = s_Speed;
    s_Speed = std::max(GetButtonSpeed(), s_RequestFrames > 0 ? s_Requested : 1);
    if (s_Speed != before && pce::testing::IsOn()) {
        fprintf(stderr, "[speed] %d times\n", static_cast<int>(s_Speed));
    }
    s_RequestFrames = std::max(s_RequestFrames - 1, 0);
});

[[maybe_unused]] const bool s_HasSwitch = [] {
    portBindingsSetHandler(PORT_BIND_FF_TOGGLE, [](int down, int repeat) {
        s_IsSwitched = s_IsSwitched || (down != 0 && repeat == 0);
        return 1;
    });
    return true;
}();

}  // namespace

void pce::features::RequestSpeed(int speed) {
    s_Requested = speed;
    s_RequestFrames = 2;
}

static unsigned s_PictureFrame = 0;

/** Whether to leave out this frame's picture. */
bool pce_SkipsForSpeed() {
    return s_Speed > 1 && ++s_PictureFrame % s_Speed != 0;
}

/** Asked after a frame: whether the next one's picture is left out, so that nothing needs to be drawn for it. */
bool pce_LeavesNextPictureOut() {
    return s_Speed > 1 && (s_PictureFrame + 1) % s_Speed != 0;
}

bool pce_IsFastForward() { return s_Speed > 1; }

// The on-screen button (extern/paper_cut/settings/touch_overlay.cpp).
extern "C" {
void portSpeedControl(int down) { s_IsTouchHeld = down != 0; }
int portSpeedActive(void) { return pce_IsFastForward() ? 1 : 0; }
}
