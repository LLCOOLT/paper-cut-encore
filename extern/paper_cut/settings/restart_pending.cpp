// Which settings wait for the next start (core/include/port/restart.h): those changed since this run began, and why each
// one waits. The restart itself is each game's own (restart.cpp).
#include "port/restart.h"
#include "port/settings.h"
#include "launcher_game.h" // isRemake

#include <cstddef>
#include <map>
#include <vector>

namespace {

// The values of the "next start" settings when this run began: taken the first
// time the page or the Start menu's tab lists the settings (before they can be
// changed), a setting declared later at its first sight.
std::map<const int*, int>& started() {
  static std::map<const int*, int> sStarted;
  return sStarted;
}

// The settings as a whole (the fixed fields, every declared one's value, how many are declared): the controls listed
// change only with these (another's value shows or hides a row; a feature declares its settings later)
unsigned settingsSig() {
  const unsigned char* p = reinterpret_cast<const unsigned char*>(portSettings());
  unsigned h = 2166136261u;
  for (size_t i = 0; i < sizeof(PortSettings); i++) {
    h = (h ^ p[i]) * 16777619u;
  }
  return portSettingsValuesHash(h);
}

// Listed again only when the settings changed: the page's settings and the Start menu asked every frame, and each
// listing walks the whole settings table (portSettingsControls: every tab's rows), several times a frame
void snapshot() {
  static std::vector<PortSettingsControl> controls(512);
  static unsigned sSig;
  static bool sTaken;
  const unsigned sig = settingsSig();
  if (sTaken && sig == sSig) {
    return;
  }
  sTaken = true;
  sSig = sig;
  const int n = portSettingsControls(controls.data(), static_cast<int>(controls.size()));
  for (int i = 0; i < n; i++) {
    if ((controls[i].flags & PORT_SETTING_NEXT_START) && controls[i].value != nullptr) {
      started().emplace(controls[i].value, *controls[i].value); // (kept when already there)
    }
  }
}

} // namespace

extern "C" int portRestartPendingFor(const int* value) {
  snapshot();
  if (value != nullptr) {
    started().emplace(value, *value); // (its first sight: a row shown since the last listing, by something else)
  }
  for (const auto& [at, was] : started()) {
    if ((value == nullptr || at == value) && *at != was) {
      return 1;
    }
  }
  return 0;
}

extern "C" int portRestartPending(void) { return portRestartPendingFor(nullptr); }

// The settings that still wait for the next start, and why (the 0.6.0 audit: everything else applies at once).
// Each is something the game or the graphics card takes only as it starts.
extern "C" const char* portRestartWhy(const int* value) {
  static const struct {
    const char* key;
    const char* why;
  } kWhy[] = {
      {"safe_graphics", "Some of it is asked of the graphics card only as the game opens it."},
      {"gfx_backend", "The graphics API is chosen as the game opens the graphics card."},
      // (the GameCube game reads another release's disc for it; a Switch game has every language in one place)
      {"text_language", launcherGame().isRemake ? "The game reads its text in one language as it starts."
                                                : "This is read from your discs as the game opens its disc."},
      {"second_text", "This is read from your discs as the game opens its disc."},
      {"translation", "This is read from your discs as the game opens its disc."},
      {"rs_chalk_outline", "This is read from your discs as the game opens its disc."},
  };
  if (value == nullptr) {
    return nullptr;
  }
  const PortSettings* s = portSettings();
  if (value == &s->language) {
    return "The game reads its text in one language as it starts.";
  }
  if (value == &s->pal50Hz) {
    return "The game sets its TV mode (50 or 60 Hz) as it starts.";
  }
  for (const auto& w : kWhy) {
    if (portSettingsFind(w.key) == value) {
      return w.why;
    }
  }
  return nullptr;
}
