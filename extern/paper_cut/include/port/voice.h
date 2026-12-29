// The system's voice, as Read text aloud (core/settings/features/speech.cpp) asks the game's
// side for it: Paper Cut's is port/settings/features/speech_voice.cpp.
#pragma once

#include <string>

namespace voice {

// the text (the game's encoding) said now in the game's language, cutting off what was being said;
// rate -5 .. 5: slower .. faster
void say(const std::string& text, int rate);
void stop();
bool have(); // there is a voice to read with
// -1: the voice can't say (an estimate from the text's length is used), else whether it speaks now
int speakingNow();

} // namespace voice
