#pragma once
// The voice, the footsteps and the landing of the one who is played in Mario's place (features/play_as/hero_sounds.cpp).

namespace snd {
class Actor;
class Voice;
}  // namespace snd

/**
 * The sound `name` is about to be played by `actor` (or null). Returns the name of the one to play: the same, the pick's own
 * for Mario's, or null when nothing shall be heard.
 */
const char* pce_GetHeroSound(const char* name, const snd::Actor* actor);
/** The voice made for it, before it starts: Luigi speaks a little higher than Mario does. */
void pce_HeroSoundMade(snd::Voice* voice);
