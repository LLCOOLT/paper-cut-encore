// The voice of "Read text aloud" (port/voice.h) is the host's, which has the system's own on each platform.
#include "port/voice.h"

#include <algorithm>
#include <string>

#include "framework/package.h"
#include "nn/settings/settings_Language.h"
#include "pce/voice.h"
#include "script/game.h"

void voice::say(const std::string& text, int rate) {
    const std::string tag = nn::settings::LanguageCode::Make(sys::g_Language).string;
    std::u16string words = pce::features::ToWide(text.c_str());
    std::replace(words.begin(), words.end(), u'\n', u' ');
    pce::voice::Say(words, tag.substr(0, tag.find('-')), rate * 2);
}

void voice::stop() { pce::voice::Stop(); }
bool voice::have() { return !pce::voice::IsMissing(); }
int voice::speakingNow() { return pce::voice::IsSpeaking() ? 1 : 0; }

// (until Paper Cut's own mix of the sounds is here: src/common/audio_mix_pc.c)
extern "C" __attribute__((weak)) void portMusicDuckHold(int) {}
