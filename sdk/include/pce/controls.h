#pragma once
// What the player's keys and controllers do, and what goes back to a controller. The features say it, the host carries it out. All of it may be called from any thread.

#include <stdint.h>

namespace pce {
namespace input {

/** What a key or a button can be set to do: the bits of Button by their place, then the directions of the sticks. */
enum Control {
    Control_StickLeft = 16,
    Control_StickUp,
    Control_StickRight,
    Control_StickDown,
    Control_RightStickLeft,
    Control_RightStickUp,
    Control_RightStickRight,
    Control_RightStickDown,
    CONTROL_COUNT,
};
const int BUTTON_COUNT = 16;
const int KEYS_EACH = 2;

/** Controls::controller; 1 to 4 are the Xbox-style controllers by their number. */
enum Controller {
    Controller_First = 0,  // the first Xbox-style one
    Controller_PlayStation = 5,
    Controller_Own = 6,  // one the player has set up button by button
};

/**
 * A button or a direction of a controller that the player sets up: 0 is none, then 32 buttons, then six axes with two
 * directions each (the positive one first), then up, right, down and left of the direction pad.
 */
enum JoystickInput {
    Joystick_Button = 1,
    Joystick_Axis = 33,
    Joystick_Pad = 45,
    Joystick_End = 49,
};

/** How a worn or uneven stick is put right. */
struct StickRange {
    static const int DIRECTIONS = 16;
    bool isOn;
    int16_t centreX, centreY;  // where it rests, of 32767
    int16_t inner;             // so far from there counts as at rest
    int16_t reach[DIRECTIONS];  // how far it goes: to the right first, then on against the clock
};

struct Controls {
    // Windows' numbers of the keys, 0 for none.
    uint8_t keys[CONTROL_COUNT][KEYS_EACH];
    // The controller's button that does the job of each of the game's buttons, by its place in Button; -1 for none. From
    // Control_StickLeft on: a direction of one of the controller's own sticks, pushed at least half way (GetStickPlaces).
    int8_t buttons[BUTTON_COUNT];
    int controller;
    uint8_t own[CONTROL_COUNT];  // JoystickInput
    uint32_t ownDevice;          // the maker's number, shifted by 16, and the product's
    int light;                   // 0xRRGGBB, or -1: the controller's own
    bool hasSpeaker;             // PlayCue sounds from the controller
    bool swapSticks;             // the controller's right stick is the game's left one, and the other way round
    bool worksInBackground;      // the controller plays while another program's window is in front
    StickRange sticks[2];        // the controller's left and right stick
    // What the player has chosen for the first player's controller, up to STICK_MAX; -1: what suits its kind.
    int32_t stickPlay[2];        // how far a stick goes before it counts
    int32_t triggerPoint[2];     // how far a trigger goes before it is pressed
    // What moves each way of the game's sticks, as Way; Way_AsItIs: the same way of the same stick (or the other one, swapSticks).
    int16_t ways[8];
    bool shakesDevice;           // a phone vibrates itself while the controller in use has no motors, or there is none
};

/** The order of Controls::ways: left stick right, left, up, down, then the right stick. Its values: one of these ways of the
 *  controller's own sticks, or a button (Way_Button and its place in Button), or nothing. */
enum Way { Way_AsItIs = -1, Way_Button = 16, Way_None = 255 };

/** Whether the phone or handheld itself does the vibrating now, as shakesDevice says. The host tells it. */
void SetDeviceShaking(bool isDoing);
bool IsDeviceShaking();

/** The keys and buttons without any setting. */
Controls GetDefaultControls();
void SetControls(const Controls& controls);
Controls GetControls();

/** The directions that a controller's sticks are pushed in, as bits by their place in Control. */
uint32_t GetStickPlaces(int32_t leftX, int32_t leftY, int32_t rightX, int32_t rightY);

/** Whether a swipe over the touchpad counts as the left stick. */
void SetTouchpadStick(bool isOn);
bool IsTouchpadStick();

/** Where the sticks of the controller in use are, as it says it: left x and y, right x and y, up to 32767. */
void SetRawSticks(const int32_t (&sticks)[4]);
void GetRawSticks(int32_t (*sticks)[4]);

/** Shakes the controller in use for a moment. Strengths are 0 to 1; `low` is the heavy motor. */
void Pulse(float low, float high, int milliseconds);
/** How strong the game's own rumble is, 0 to 1. Pulse has its own strength. */
void SetRumble(float strength);
/** For the host: the game's own rumble on one side of its controller, as SetVibrationCallback (pce/input.h) tells it. */
void SetGameRumble(bool isRight, float low, float high);
/** For the host: what the motors should do now, with everything in it. */
void GetPulse(float* low, float* high);

/** Whether the right trigger of a DualSense pushes back. */
void SetTriggerWall(bool isOn);
bool GetTriggerWall();

/** Short sounds of the port's own for the speaker of a DualSense. Of several at once the last of this list is heard. */
enum Cue { Cue_None, Cue_Blip, Cue_Rating, Cue_Coin, Cue_Clink, CUE_COUNT };
void PlayCue(Cue cue);
/** For the host: the sound to play, once. */
Cue TakeCue();

/** Waits for the next button or direction on any controller Windows knows. */
void StartCapture();
void StopCapture();
/** What was pressed since StartCapture, a JoystickInput, or 0. */
int GetCaptured(uint32_t* device);
/** For the host. */
bool IsCapturing();
void SetCaptured(int input, uint32_t device);

}  // namespace input
}  // namespace pce
