#pragma once
// Which controller plays, and the setting up of one that nobody knows.

namespace pce {
namespace input {
struct Controls;
}

namespace controllers {

/** Fills in the controller, its buttons if the player has set it up, the touchpad and the speaker. */
void ReadOptions(input::Controls* controls);
/** One frame: starts the questions when the player has asked for them. */
void Update();

}  // namespace controllers
}  // namespace pce

/** The game plays the sound `name`: some also come from the speaker of a DualSense. */
void pce_SoundPlayed(const char* name);
