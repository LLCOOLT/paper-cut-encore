// Graphics > Safe graphics: every setting that costs the graphics card much is held at its lightest while this is on. The
// player's own values stay in the file and come back when it goes off. (Paper Cut's own code for the row also picks among
// graphics programs that this game doesn't use.)
#include <string>

#include "framework/kit.h"
#include "port/settings.h"

namespace {

int* const s_IsOn = portSettingsDeclare("safe_graphics", 0, 0, 1);

struct Hold {
    const char* key;
    int safe;
    bool isHeld;
    int own;
} s_Holds[] = {
    {"picture_size", 1, false, 0},      {"pictures_a_second", 0, false, 0}, {"post_filter", 0, false, 0},
    {"aniso", 0, false, 0},             {"bloom", 0, false, 0},             {"hdr", 0, false, 0},
    {"stereo_3d", 0, false, 0},         {"wide_audience", 0, false, 0},     {"rt_lighting", 0, false, 0},
    {"remaster_shadows", 0, false, 0},  {"remaster_ssao", 0, false, 0},     {"remaster_dof", 0, false, 0},
    {"remaster_grading", 0, false, 0},  {"remaster_rim", 0, false, 0},
};
// The two that are fields of Paper Cut's oldest settings: held through their own way.
struct FieldHold {
    const char* key;
    int PortSettings::*field;
    bool isHeld;
    int own;
} s_FieldHolds[] = {{"msaa", &PortSettings::msaa, false, 0}, {"side_bars", &PortSettings::sideBars, false, 0}};

void TakeHold() {
    for (Hold& hold : s_Holds) {
        const int* const value = portSettingsFind(hold.key);
        if (value != nullptr && *value != hold.safe) {
            hold.isHeld = portSettingsExtraHeld(hold.key) == 0;  // else somebody else gives it back
            hold.own = *value;
            portSettingsExtraHoldRun(hold.key, hold.safe);
        }
    }
    for (FieldHold& hold : s_FieldHolds) {
        hold.own = portSettings()->*hold.field;
        hold.isHeld = hold.own != 0;
        if (hold.isHeld) {
            portSettingsSetForRun(hold.key, "0");
        }
    }
    portSettingsApply();
}

void GiveBack() {
    for (Hold& hold : s_Holds) {
        // (one that the player changed meanwhile is theirs)
        if (hold.isHeld && portSettingsExtraHeld(hold.key) != 0) {
            portSettingsExtraSaveAs(hold.key, 0, hold.own);
            if (int* const value = portSettingsFind(hold.key)) {
                *value = hold.own;
            }
        }
        hold.isHeld = false;
    }
    for (FieldHold& hold : s_FieldHolds) {
        if (hold.isHeld) {
            portSettingsSetForRun(hold.key, std::to_string(hold.own).c_str());
        }
        hold.isHeld = false;
    }
    portSettingsApply();
}

[[maybe_unused]] const bool s_IsAdded = [] {
    portSettingsAddToggle("Graphics", "Safe graphics",
                          "The least the graphics card is asked for, for a device whose screen slows right down or that "
                          "restarts while playing: no anti-aliasing, filters or effects, and the picture at 540 lines. Off "
                          "gives your own settings back.",
                          0, "safe_graphics", "safe graphics crash restart reset slow gpu driver compatibility");
    return true;
}();

bool s_WasOn = false;

void Update() {
    const bool isOn = *s_IsOn != 0;
    if (isOn != s_WasOn) {
        s_WasOn = isOn;
        isOn ? TakeHold() : GiveBack();
    }
}

pce::features::EachFrame s_Frame(Update);

}  // namespace

/** Before the first picture: a start may fail at just what is held here. */
void pce_UseSafeGraphics() { Update(); }
