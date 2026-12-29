// Text to speech (Accessibility > Read text aloud; core/include/port/speech.h).
// The game's message windows read page by page as they show (their text split
// at the game's own page breaks, <p>, its tags taken out), and with "and
// menus" the Start menu's help line and Settings rows as the cursor moves.
// The voice itself is the game's side (core/include/port/voice.h). The pages come
// from message_text.cpp, which the message log shares.
#include "port/audio_mix.h" // portMusicDuckHold: Music dips under voices
#include "port/file_pc.h"
#include "port/savestate.h" // portSaveStateNotice: "No voice found"
#include "port/settings.h"
#include "port/scene_describe.h" // portSpeechDescribe
#include "port/speech.h"
#include "port/tr.h"
#include "../message_text.h"
#include "port/voice.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {

enum { kOff, kMessages, kAll };
const char* kChoices[] = {"Off", "Message windows", "Messages and menus"};
int* sMode;
int* sRate; // -5..5: slower .. faster

using msgtext::japanese;

// Music dips under voices: about how long a text takes to say (a letter's time, a Japanese character's two bytes
// slower, the reading speed's), and until when the last one said should run (SDL_GetTicks; the voices that can't
// say whether they still speak)
Uint64 sSpeakingUntil;
Uint64 sSpokeAt;
double sayMs(size_t bytes) {
  const double perByte = japanese() ? 75.0 : 65.0;
  return std::clamp(double(bytes) * perByte * (1.0 - 0.1 * double(sRate != nullptr ? *sRate : 0)), 600.0, 15000.0);
}

// what's said: to the voice, or ($TTYD_SPEECH_LOG=<file>, tests) a line each in the file, no voice
void speak(const std::string& text) {
  static const char* log = SDL_getenv("TTYD_SPEECH_LOG");
  if (log != nullptr) {
    if (FILE* f = portFopen(log, "ab")) {
      std::fprintf(f, "%s\n", text.c_str());
      std::fclose(f);
    }
    sSpokeAt = SDL_GetTicks();
    sSpeakingUntil = sSpokeAt + Uint64(sayMs(text.size()));
    // (tests: the dip as a voice would get it, the length estimated, and said in the log)
    static int* sDuck = portSettingsDeclare("music_duck", 1, 0, 1);
    if (*sDuck) {
      portMusicDuckHold(int(sayMs(text.size())));
      std::printf("[speech] music dips for %d ms\n", int(sayMs(text.size())));
      std::fflush(stdout);
    }
    return;
  }
  voice::say(text, sRate != nullptr ? *sRate : 0);
  sSpokeAt = SDL_GetTicks();
  sSpeakingUntil = sSpokeAt + Uint64(sayMs(text.size()));
  portMusicDuckHold(400); // (the dip starts with the words; watch() holds it while they last)
}

// a stop: the music comes back (after its short hold) rather than waiting out the estimate
void silence() {
  voice::stop();
  sSpeakingUntil = 0;
}

std::string sLastMenu;

// a scene description being said (portSpeechDescribe, port/include/port/scene_describe.h): the message pages that
// show until about when it ends (SDL_GetTicks) wait for it, the latest one said then
Uint64 sHoldUntil;
std::string sHeld;

bool on(int atLeast) { return sMode != nullptr && *sMode >= atLeast; }

// Read text aloud on (turned on, or on at the start) with no voice to read with: said over the picture,
// where the page's row is (and again if one that was there stops starting: Linux's spd-say)
void watch(int) {
  static bool sToldNone; // (said once while it stays on)
  {
    // Music dips under voices: held down while the voice speaks (asked again each frame: the dip ends ~0.3 s
    // after it stops). The first moments after a say count as speaking: a voice starts a little after the call.
    const Uint64 now = SDL_GetTicks();
    const int speaking = voice::speakingNow();
    const bool starting = sSpokeAt != 0 && now - sSpokeAt < 500 && sSpeakingUntil != 0;
    if (speaking > 0 || (speaking < 0 && now < sSpeakingUntil) || (speaking == 0 && starting)) {
      portMusicDuckHold(300);
    }
  }
  if (!sHeld.empty() && SDL_GetTicks() >= sHoldUntil) {
    std::string words;
    words.swap(sHeld);
    if (on(kMessages)) {
      speak(words);
    }
  }
  if (!on(kMessages) || SDL_getenv("TTYD_SPEECH_LOG") != nullptr) {
    sToldNone = false;
    return;
  }
  if (!sToldNone && !voice::have()) {
    sToldNone = true;
    std::printf("[speech] no voice found\n");
    std::fflush(stdout);
    portSaveStateNotice("No voice found: install one in the system's speech settings (Linux: speech-dispatcher).");
  }
}

const bool sAdded = [] {
  sMode = portSettingsDeclare("tts", kOff, kOff, kAll);
  sRate = portSettingsDeclare("tts_rate", 0, -5, 5);
  portSettingsAddChoice("Accessibility", "Read text aloud",
                        "The system's voice reads the message windows as each page shows, and with \"and menus\" the "
                        "Start menu's help, the Settings tab, the battle menus and the game's lists as you move "
                        "through them. In the game's language when the system has a voice for it.",
                        0, "tts", kChoices, 3, "text to speech tts read aloud voice narrator screen reader blind");
  portSettingsAddSlider("Accessibility", "Reading speed", "How fast the voice reads.", 0, "tts_rate", -5, 5, "%+d",
                        "text to speech tts rate speed voice");
  portSettingsAddOverlay(watch, nullptr); // "No voice found"
  // the message windows' pages as they show (message_text.cpp); a closed window cuts off its reading
  msgtext::listen([](const void*, const std::string& words, const char*, bool) {
                    if (on(kMessages)) {
                      if (SDL_GetTicks() < sHoldUntil) {
                        sHeld = words; // (after the scene's description)
                      } else {
                        speak(words);
                      }
                    }
                  },
                  [](const void*) {
                    if (on(kMessages)) {
                      if (SDL_GetTicks() < sHoldUntil) {
                        sHeld.clear(); // (a description goes on)
                      } else {
                        silence();
                      }
                    }
                  });
  return true;
}();

} // namespace

extern "C" void portSpeechMenu(const char* text) {
  if (!on(kAll) || text == nullptr) {
    return;
  }
  const std::string words = msgtext::plain(text);
  if (words.empty() || words == sLastMenu) {
    return;
  }
  sLastMenu = words;
  speak(words);
}

extern "C" void portSpeechMenuAgain(void) { sLastMenu.clear(); }

extern "C" void portSpeechDescribe(const char* text) {
  if (!on(kMessages) || text == nullptr || text[0] == '\0') {
    return;
  }
  const std::string words = text;
  speak(words);
  // about how long the voice takes: a letter's time (a Japanese character's two bytes, slower), the reading speed's
  const double perByte = japanese() ? 75.0 : 65.0;
  const double ms = std::clamp(double(words.size()) * perByte * (1.0 - 0.1 * double(*sRate)), 1000.0, 15000.0);
  sHoldUntil = SDL_GetTicks() + Uint64(ms);
  sHeld.clear();
}

// Find your way by sound (sound_guide.cpp): its "Where am I?", said whether Read text aloud is on or not (the player
// asked for it; it cuts off a scene's description as a new page would)
extern "C" void portSpeechSay(const char* text) {
  if (text != nullptr && text[0] != '\0') {
    speak(msgtext::plain(text));
  }
}

// the voice is still saying something (Pages that turn themselves wait for it: port/src/common/auto_pages_pc.c)
extern "C" int portSpeechBusy(void) {
  const Uint64 now = SDL_GetTicks();
  if (sSpeakingUntil == 0) {
    return 0;
  }
  if (SDL_getenv("TTYD_SPEECH_LOG") != nullptr) {
    return now < sSpeakingUntil ? 1 : 0; // (tests: the estimate)
  }
  const int speaking = voice::speakingNow();
  if (speaking >= 0) {
    return speaking > 0 || now - sSpokeAt < 500 ? 1 : 0; // (a voice starts a moment after the call)
  }
  return now < sSpeakingUntil ? 1 : 0;
}
