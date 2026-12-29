#pragma once
// For features/skip_scenes, which the game's own code asks: what Paper Cut's "Skip any scene" and "Hold B for text" do now.

namespace pce {
namespace field {

/** The texts appear whole and turn by themselves. */
bool IsRacingText();
/** A scene is being skipped, so the game's own skip may be taken without its button too. */
bool IsSkippingScene();
/** A script waits for a button of the player's in this frame: that is no scene to skip. */
void NoteListening();

}  // namespace field
}  // namespace pce
