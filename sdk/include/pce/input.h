#pragma once
// What the host tells nn::hid and nn::swkbd, and what it gets back (rumble). All of it may be called from any thread.

#include <stdint.h>

#include <functional>
#include <string>

namespace pce {
namespace input {

enum Style {
    Style_Pro,       // a Pro Controller
    Style_Handheld,  // the console held in the hands (the game reads it as its own controller)
    Style_JoyPair,   // two Joy-Con
};

/** The bits of PlayerState::buttons. The stick directions are added from the sticks. */
enum Button {
    Button_A = 1 << 0,
    Button_B = 1 << 1,
    Button_X = 1 << 2,
    Button_Y = 1 << 3,
    Button_StickL = 1 << 4,
    Button_StickR = 1 << 5,
    Button_L = 1 << 6,
    Button_R = 1 << 7,
    Button_ZL = 1 << 8,
    Button_ZR = 1 << 9,
    Button_Plus = 1 << 10,
    Button_Minus = 1 << 11,
    Button_Left = 1 << 12,
    Button_Up = 1 << 13,
    Button_Right = 1 << 14,
    Button_Down = 1 << 15,
};

const int PLAYER_COUNT = 8;
const int STICK_MAX = 32767;

struct PlayerState {
    bool connected;
    Style style;
    uint32_t buttons;
    // -STICK_MAX to STICK_MAX, x to the right and y up.
    int32_t leftX, leftY, rightX, rightY;
};

/** Until the host sets it, player 0 has a Pro Controller at rest and the others have none. */
void SetPlayerState(int player, const PlayerState& state);

/**
 * Player 0's buttons and left stick from inside the game (the tests that play by themselves): until ClearOverride
 * they stand in for what SetPlayerState gives. The controller counts as connected; its right stick rests.
 */
void SetOverride(uint32_t buttons, int32_t leftX, int32_t leftY);
void ClearOverride();

/**
 * Changes what the game reads of player 0's controller, for features that hold, press or keep back buttons. It is called
 * in the thread that reads, each time, and not while an override stands in. Null: none.
 */
void SetFilter(void (*filter)(PlayerState* state));

/** One motor of one player's controller. Amplitudes are 0 to 1, frequencies are in Hz. */
struct Vibration {
    int player;
    bool isRight;
    float lowAmplitude;
    float lowFrequency;
    float highAmplitude;
    float highFrequency;
};

/** Called when a motor's values change, on the thread that updates the game's vibration. */
void SetVibrationCallback(std::function<void(const Vibration&)> callback);

/** A request for typed text (all strings UTF-8). */
struct TextRequest {
    std::string header;
    int minLength;  // in characters
    int maxLength;
};

/** Asks the player for text; false means cancelled. Without one, every request is cancelled. */
void SetTextEntryCallback(std::function<bool(const TextRequest&, std::string* text)> callback);

/** Asks a yes/no question about typed text (or shows a message about it). Without one the answer is yes. */
void SetTextConfirmCallback(std::function<bool(const std::string& message)> callback);

}  // namespace input
}  // namespace pce
