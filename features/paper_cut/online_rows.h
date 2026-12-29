#pragma once
// A row of Paper Cut's settings page, read by a feature of this game. The value is Paper Cut's own (core/include/port/settings.h):
// the feature has no option beside it, so there is one switch.

#include "runs_results.h"

extern "C" int* portSettingsFind(const char* key);
extern "C" int portSettingsIsOpen(void);
extern "C" int portQuizShowActive(void);
bool pce_IsPaperCutSettingsUp();

namespace pce {
namespace game_ui {  // (as in game_ui.h, which brings much with it)
bool IsStartMenuUp();
bool IsListOpen();
bool IsSheetOpen();
}  // namespace game_ui

namespace paper_cut {

/** The value of one setting of Paper Cut's: `standard` until its page has declared it, which it does before main. */
class Row {
public:
    constexpr Row(const char* key, int standard) : m_Key(key), m_Standard(standard) {}
    operator int() const {
        if (m_Value == nullptr) {
            m_Value = portSettingsFind(m_Key);
        }
        return m_Value != nullptr ? *m_Value : m_Standard;
    }

private:
    const char* m_Key;
    int m_Standard;
    mutable const int* m_Value = nullptr;  // stays where it is for the whole run
};

/** Whether the settings page or a mode's results lie over the picture: names and arrows over the figures would stand on it. */
inline bool IsPageOpen() { return portSettingsIsOpen() != 0 || HasResultsUp(); }
/** Or any other window: a name over a figure is painted after all windows, so it would stand on their text. */
inline bool IsFieldCovered() {
    return IsPageOpen() || game_ui::IsStartMenuUp() || game_ui::IsListOpen() || game_ui::IsSheetOpen() || pce_IsPaperCutSettingsUp() ||
           portQuizShowActive() != 0;
}

}  // namespace paper_cut
}  // namespace pce
