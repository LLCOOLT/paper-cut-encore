#include "setting_rows.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include "port/tr.h"
#include "text_tags.h"

extern "C" {
int portPauseSettingsRowChange(const PortSettingsControl* c, int dir, const char** why);
int portConsoleAccurateLockedValue(unsigned flags, const int* value);
const char* portConsoleAccurateWhy(const char* key, const int* value);
}

namespace pce {
namespace paper_cut {
namespace {

std::u16string s_Said;                    // what the last change was answered with
const int* s_SaidOf = nullptr;            // and of which row

/** A number past its end starts again with the A Button, so that it reaches every value alone. */
void Change(const PortSettingsControl& row, int by, bool isRound) {
    if (isRound && row.kind == 2 && *row.value >= row.max) {
        by = -((row.max - row.min) / std::max(row.step, 1));
    }
    const char* why = nullptr;
    const int isChanged = portPauseSettingsRowChange(&row, by, &why);
    s_SaidOf = why != nullptr ? row.value : nullptr;
    s_Said = why != nullptr ? ToGameText(portTrGame(why)) : std::u16string();
    if (isChanged == 0 && why != nullptr) {
        game_ui::Play(game_ui::SOUND_CANT);
    }
}

}  // namespace

bool FindSettingRow(const char* tab, const char* label, PortSettingsControl* row) {
    PortSettingsPlaceInfo place = {};
    portSettingsPlace(tab, label, &place);
    if (place.folded != 0) {
        return false;
    }
    static std::vector<PortSettingsPageRow> s_Rows(512);
    const int count = portSettingsPageRows(place.tab != nullptr ? place.tab : tab, s_Rows.data(), static_cast<int>(s_Rows.size()));
    for (int i = 0; i < count; i++) {
        const PortSettingsControl& one = s_Rows[static_cast<size_t>(i)].c;
        if (one.kind >= 0 && one.kind <= 2 && one.value != nullptr && one.label != nullptr && strcmp(one.label, label) == 0) {
            *row = one;
            return true;
        }
    }
    return false;
}

bool FindChoiceRow(const char* name, PortSettingsControl* row) {
    const int* const value = portSettingsChoiceOfValue(name);
    if (value == nullptr) {
        return false;
    }
    static std::vector<PortSettingsControl> s_Rows(1024);
    const int count = portSettingsControls(s_Rows.data(), static_cast<int>(s_Rows.size()));
    for (int i = 0; i < count; i++) {
        const PortSettingsControl& one = s_Rows[static_cast<size_t>(i)];
        if (one.value == value && one.kind == 1 && one.choices != nullptr && one.count > 0) {
            *row = one;
            return true;
        }
    }
    return false;
}

std::u16string GetSettingText(const PortSettingsControl& row) {
    const int value = *row.value;
    if (row.kind == 2) {
        char text[96];
        snprintf(text, sizeof(text), row.format != nullptr ? portTrGame(row.format) : "%d", value);
        return ToGameText(text);
    }
    const char* const name = value >= 0 && value < row.count && row.choices != nullptr ? row.choices[value] : nullptr;
    return ToGameText(portTrGame(name != nullptr ? name : value != 0 ? "On" : "Off"));
}

const char* GetSettingLock(const PortSettingsControl& row) {
    if (portConsoleAccurateLockedValue(row.flags, row.value) != 0) {
        const char* const why = portConsoleAccurateWhy(nullptr, row.value);
        return why != nullptr ? why : "Console-accurate mode is on: rules that change play stay as the original's.";
    }
    return portSettingWhyLocked(row.value);
}

void SetSettingRow(const PortSettingsControl& row, int value) {
    *row.value = value;
    portSettingsApply();
    portSettingsSave();
}

game_ui::ListRow MakeSettingRow(const PortSettingsControl& row) {
    game_ui::ListRow line;
    const char* const lock = GetSettingLock(row);
    line.name = ToGameText(portTrGame(row.label));
    line.value = GetSettingText(row);
    line.help = lock != nullptr           ? ToGameText(portTrGame(lock))
                : s_SaidOf == row.value   ? s_Said
                : row.note != nullptr     ? ToGameText(portTrGame(row.note))
                                          : std::u16string();
    line.isDim = lock != nullptr;
    line.choose = [row] { Change(row, 1, true); };
    line.turn = [row](int by) { Change(row, by, false); };
    return line;
}

}  // namespace paper_cut
}  // namespace pce
