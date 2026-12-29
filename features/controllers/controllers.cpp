#include "controllers.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <filesystem>
#include <fstream>

#include "as/context.h"
#include "as/manager.h"
#include "as/register.h"
#include "encore/features.h"
#include "framework/scripts.h"
#include "framework/settings.h"
#include "list_window/list_window.h"
#include "paper_cut/device_mixer.h"
#include "pce/controls.h"
#include "pce/files.h"
#include "port/settings.h"
#include "snd/fade.h"
#include "snd/snd.h"
#include "sys/system.h"

namespace pce {
namespace controllers {
namespace {

using namespace pce::input;

/** The order of the questions; the texts CONTROLLERS_SET_UP_BUTTONS and _STICKS say it too. The numbers are places in input::Button. */
const int STEPS[CONTROL_COUNT - 2] = {
    0, 1, 2, 3, 6, 7, 8, 9, 10, 11, 13, 15, 12, 14,
    Control_StickUp, Control_StickDown, Control_StickLeft, Control_StickRight,
    Control_RightStickUp, Control_RightStickDown, Control_RightStickLeft, Control_RightStickRight,
};
const int STEP_FRAMES = 150;  // five seconds at the game's 30 frames
const int PAUSE_FRAMES = 8;   // after a press, so that a button that chatters or a stick that swings back isn't taken twice

/** The controller the player has set up. It is in a file of its own next to the settings: the menu has no use for it. */
struct Own {
    uint32_t device = 0;
    uint8_t inputs[CONTROL_COUNT] = {};

    static std::filesystem::path GetPath() { return std::filesystem::u8path(files::GetSaveDirectory()) / "controller.txt"; }

    void Load() {
        std::ifstream file(GetPath());
        uint32_t from;
        Own own;
        if (!(file >> from)) {
            return;
        }
        own.device = from;
        for (uint8_t& input : own.inputs) {
            int value;
            if (!(file >> value) || value < 0 || value >= Joystick_End) {
                fprintf(stderr, "[input] controller.txt can't be read\n");
                return;
            }
            input = static_cast<uint8_t>(value);
        }
        *this = own;
    }

    void Save() const {
        std::error_code error;
        std::filesystem::create_directories(GetPath().parent_path(), error);
        std::ofstream file(GetPath());
        file << device;
        for (uint8_t input : inputs) {
            file << ' ' << static_cast<int>(input);
        }
        file << '\n';
    }
};

Own& GetOwn() {
    static Own s_Own = [] {
        Own own;
        own.Load();
        return own;
    }();
    return s_Own;
}

struct SetUp {
    Own own;
    int step = 0;
    int frames = 0;
    int pause = 0;
};
SetUp s_SetUp;

void BeginSetUp() {
    s_SetUp = SetUp();
    StartCapture();
    as::Context::current()->done();
}

/** One frame of the questions. True: that was the last. */
bool UpdateSetUp() {
    as::Context::current()->done();
    SetUp& s = s_SetUp;
    if (s.pause > 0) {
        if (--s.pause == 0) {
            StartCapture();
        }
        return false;
    }
    uint32_t device;
    const int input = GetCaptured(&device);
    const bool isNew = input != 0 && (s.own.device == 0 || s.own.device == device) &&
                       std::find(std::begin(s.own.inputs), std::end(s.own.inputs), input) == std::end(s.own.inputs);
    if (isNew) {
        s.own.device = device;
        s.own.inputs[STEPS[s.step]] = static_cast<uint8_t>(input);
        snd::se::Play("", "SE_SYS_Decide_Normal", snd::Fade(0.0f), 0.0f, 1.0f);
    }
    if (isNew || ++s.frames >= STEP_FRAMES) {
        s.step++;
        s.frames = 0;
    }
    // Nobody is made to wait for all of them when there is no controller to press.
    const bool isHopeless = s.own.device == 0 && s.step >= 3;
    if (s.step == static_cast<int>(std::size(STEPS)) || isHopeless) {
        StopCapture();
        return true;
    }
    if (input != 0) {
        s.pause = PAUSE_FRAMES;
    }
    return false;
}

/** Keeps the answers and has the controller play. False: there were none. */
bool EndSetUp() {
    as::Context::current()->done();
    if (s_SetUp.own.device == 0) {
        return false;
    }
    GetOwn() = s_SetUp.own;
    GetOwn().Save();
    features::SetSetting("controllers.controller", Controller_Own);
    return true;
}

as::RegisterNamespace s_Namespace("controllers");
as::RegisterGlobalFunction s_BeginSetUp("controllers", asFUNCTION(BeginSetUp), "void BeginSetUp()");
as::RegisterGlobalFunction s_UpdateSetUp("controllers", asFUNCTION(UpdateSetUp), "bool UpdateSetUp()");
as::RegisterGlobalFunction s_EndSetUp("controllers", asFUNCTION(EndSetUp), "bool EndSetUp()");

as::ScriptHandle s_Script;

/** Paper Cut's "Sound from the DualSense" (Audio > Output). The host plays the cues, as it has the controller's reports. */
bool HasSpeaker() {
    static const int* const s_Setting = portSettingsDeclare("dualsense_speaker", 1, 0, 1);
    return *s_Setting != 0;
}

}  // namespace

void ReadOptions(Controls* controls) {
    // The choices are in the order of input::Controller.
    controls->controller = pce_GetOption("controllers.controller");
    controls->ownDevice = GetOwn().device;
    memcpy(controls->own, GetOwn().inputs, sizeof(controls->own));
    controls->hasSpeaker = HasSpeaker();
    controls->worksInBackground = pce_GetOption("controllers.background") != 0;
}

void Update() {
    SetRumble(pce_GetOption("controllers.rumble") != 0 ? pce_GetOption("controllers.rumble_strength") / 100.0f : 0.0f);
    // The touchpad is the stick only while the pause menu is up: on the field a swipe would make Mario walk.
    static bool s_WasStick = false;
    const bool isStick = pce_GetOption("controllers.touchpad") != 0 && (sys::GetActiveSystemFlags() & sys::SYSTEM_FLAG_MENU) != 0;
    if (isStick != s_WasStick) {
        s_WasStick = isStick;
        SetTouchpadStick(isStick);
    }
    if (pce_GetOption("controllers.set_up") == 0 || list_window::GetFreePlayer() == nullptr) {
        return;
    }
    features::SetSetting("controllers.set_up", 0);
    if (s_Script.get() == nullptr) {
        s_Script = features::LoadScript("controllers/set_up.as");
    }
    if (s_Script.get() != nullptr) {
        list_window::TakePlayer();
        as::g_Manager->createNamedContext("controllers", s_Script, "void controllers::main()", 0, 0, as::CONTEXT_MAIN_THREAD);
    }
}

}  // namespace controllers
}  // namespace pce

void pce_SoundPlayed(const char* name) {
    using namespace pce::input;
    static const struct {
        const char* name;
        Cue cue;
    } CUES[] = {
        {"SE_SYS_Coin_Get", Cue_Coin}, {"SE_ITEM_Coin_Get", Cue_Coin}, {"SE_BTL_ITEM_Coin_Get", Cue_Coin},
        {"SE_BTL_SYS_SuperGuard", Cue_Clink}, {"SE_BTL_SYS_Guard", Cue_Rating}, {"SE_BTL_SYS_Nice", Cue_Rating},
        {"SE_BTL_SYS_Nice_25Percent", Cue_Rating}, {"SE_BTL_SYS_Nice_50Percent", Cue_Rating}, {"SE_BTL_SYS_Good", Cue_Rating},
        {"SE_BTL_SYS_Great", Cue_Rating}, {"SE_BTL_SYS_Wonderful", Cue_Rating}, {"SE_BTL_SYS_Excellent", Cue_Rating},
        // (the beeps while a command runs: its lights, its steps and its count)
        {"SE_BTL_SYS_Gauge_Lv1", Cue_Blip}, {"SE_BTL_SYS_Gauge_Lv2", Cue_Blip}, {"SE_BTL_SYS_Gauge_Lv3", Cue_Blip},
        {"SE_BTL_SYS_Gauge_Max", Cue_Blip}, {"SE_BTL_SYS_Gauge_OK", Cue_Blip}, {"SE_BTL_SYS_Count_Ready", Cue_Blip},
        {"SE_BTL_SYS_Count_Go", Cue_Blip}, {"SE_BTL_SYS_OK", Cue_Blip}, {"SE_BTL_SYS_KURS_Target_In", Cue_Blip},
        {"SE_BTL_SYS_CLDA_Target_In", Cue_Blip}, {"SE_BTL_SYS_Instruction_Success", Cue_Blip},
    };
    if (name == nullptr || strncmp(name, "SE_", 3) != 0 || !pce::controllers::HasSpeaker() ||
        salPcOutputGain() * pce::paper_cut::GetCategoryGain(pce::paper_cut::CATEGORY_SFX) <= 0.0f) {
        return;
    }
    for (const auto& known : CUES) {
        if (strcmp(name, known.name) == 0) {
            PlayCue(known.cue);
        }
    }
}
