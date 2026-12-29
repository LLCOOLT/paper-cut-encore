#pragma once
// Rows of Paper Cut's settings outside of the Settings: found as its page finds them, shown and changed in one of the game's lists.
// Each one IS the settings page's row, with the same value, the same words and the same reasons why it can't be changed.
#include "game_ui/game_ui.h"
#include "port/settings.h"

namespace pce {
namespace paper_cut {

/** The row that a feature added to `tab` as `label` (both English). False: the page doesn't show it now. */
bool FindSettingRow(const char* tab, const char* label, PortSettingsControl* row);
/** The row that is a choice made of other settings ("play_as"), by its name. */
bool FindChoiceRow(const char* name, PortSettingsControl* row);

/** Its value in words, translated. */
std::u16string GetSettingText(const PortSettingsControl& row);
/** Why it can't be changed now, in English; null when it can. */
const char* GetSettingLock(const PortSettingsControl& row);
/** Sets it as the player would on the page, and keeps it. */
void SetSettingRow(const PortSettingsControl& row, int value);

/** The row for a list: A and left and right change it, and its help says what it is or why it stays. */
game_ui::ListRow MakeSettingRow(const PortSettingsControl& row);

}  // namespace paper_cut
}  // namespace pce
