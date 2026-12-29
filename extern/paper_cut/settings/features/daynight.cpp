// Day and night's rows (Graphics > Remaster and light; core/include/port/daynight.h). Each game draws the look itself
// and answers whether it can (portDayNightAvailable).
#include "port/daynight.h"
#include "port/settings.h"
#include "../launcher_game.h"

namespace {

// --- the settings ---

constexpr const char* kModes[] = {"Off", "Real time", "Cycle"};
constexpr const char* kLengths[] = {"12 minutes", "24 minutes", "48 minutes", "2 hours"};

int* sMode;
int* sShow;
int* sForm;
int shownMode() { return portDayNightAvailable(); }
int shownLength() { return shownMode() && sMode != nullptr && *sMode == 2; }
// (the on-screen time and its form: Real time and Cycle; setting and freezing the hour: Cycle only, Real time
// being the world's clock)
int shownClock() { return shownMode() && sMode != nullptr && *sMode != 0; }
int shownForm() { return shownClock() && sShow != nullptr && *sShow != 0; }

// Set the time: the cycle's hour, as the chosen Clock names it (a choice of other settings: daynight_shift, or
// the held minute while frozen; core/src/common/daynight_sleep_pc.c)
const char* const kHours12[] = {"12 AM", "1 AM",  "2 AM",  "3 AM",  "4 AM",  "5 AM",  "6 AM",  "7 AM",
                                "8 AM",  "9 AM",  "10 AM", "11 AM", "12 PM", "1 PM",  "2 PM",  "3 PM",
                                "4 PM",  "5 PM",  "6 PM",  "7 PM",  "8 PM",  "9 PM",  "10 PM", "11 PM"};
const char* const kHours24[] = {"00:00", "01:00", "02:00", "03:00", "04:00", "05:00", "06:00", "07:00",
                                "08:00", "09:00", "10:00", "11:00", "12:00", "13:00", "14:00", "15:00",
                                "16:00", "17:00", "18:00", "19:00", "20:00", "21:00", "22:00", "23:00"};
int getHour() {
  portSettingsSetChoices("daynight_set_hour", sForm != nullptr && *sForm == 1 ? kHours24 : kHours12, 24);
  const int h = static_cast<int>(portDayNightCycleHour());
  return h < 0 ? 0 : h > 23 ? 23 : h;
}
void setHour(int h) { portDayNightSetCycleHour(h); }

constexpr const char* kForms[] = {"12-hour", "24-hour"};

const bool sAdded = [] {
  sMode = portSettingsDeclare("daynight", 0, 0, 2);
  portSettingsDeclare("daynight_length", 1, 0, 3);
  portSettingsDeclare("daynight_test_hour", 0, 0, 97); // (tests: daynight.h)
  portSettingsDeclare("daynight_freeze", 0, 0, 1);
  portSettingsDeclare("daynight_frozen_at", 0, 0, 1439);
  sShow = portSettingsDeclare("daynight_clock", 1, 0, 1);
  sForm = portSettingsDeclare("daynight_clock_form", 0, 0, 1);
  portSettingsAddChoice("Graphics", "Day and night",
                        // (the GameCube game's battles keep their own light)
                        launcherGame().isRemake
                            ? "Outdoor places get morning, sunset and starry night; houses and battles get a softer light to "
                              "match. Real time follows your clock; Cycle runs a day in the Day length. Only the look: places "
                              "with their own time of day keep it."
                            : "Outdoor places get morning, sunset and starry night. Real time follows your clock; "
                              "Cycle runs a day in the Day length. Only the look: indoors, battles and the story's own "
                              "lighting stay as they are.",
                        0, "daynight", kModes, 3,
                        "day night cycle time of day sunset dusk dawn evening stars clock lighting");
  portSettingsAddChoice("Graphics", "Day length",
                        "How long one day lasts with Day and night's Cycle, from sunrise to sunrise. A night's sleep "
                        "moves it on 8 hours.",
                        0,
                        "daynight_length", kLengths, 4, "day night cycle speed length minutes hours");
  portSettingsAddChoiceOf("Graphics", "Set the time",
                          "Moves Cycle's day to this hour now; it runs on from there. Real time always keeps "
                          "your clock's.",
                          0, "daynight_set_hour", getHour, setHour, kHours12, 24,
                          "day night cycle set time hour clock change noon midnight morning evening");
  portSettingsAddToggle("Graphics", "Freeze time",
                        "Cycle's hour stays where it is until this is off, then runs on from there. A night's "
                        "sleep doesn't move it either. Not in Real time.",
                        0, "daynight_freeze", "day night cycle freeze stop pause hold time hour");
  portSettingsAddToggle("Graphics", "Show the time",
                        "The hour, small at the top right in the field, with a sun or a moon. Hidden in battles, "
                        "menus, scenes and places with their own time.",
                        0, "daynight_clock", "day night clock show time hour hud display watch");
  portSettingsAddChoice("Graphics", "Clock",
                        "How the time reads: 7:30 PM or 19:30.", 0, "daynight_clock_form", kForms, 2,
                        "day night clock 12 24 hour am pm time format military");
  portSettingsSetShown("daynight", shownMode);
  portSettingsSetShown("daynight_length", shownLength);
  portSettingsSetShown("daynight_set_hour", shownLength);
  portSettingsSetShown("daynight_freeze", shownLength);
  portSettingsSetShown("daynight_clock", shownClock);
  portSettingsSetShown("daynight_clock_form", shownForm);
  return true;
}();

} // namespace
