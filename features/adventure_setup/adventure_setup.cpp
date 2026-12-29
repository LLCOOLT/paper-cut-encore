// Paper Cut's page for a new file (port/src/aurora/adventure_setup_aurora.c): style, hero, twists and difficulty, asked in the
// file select before an empty file begins, in the window the game shows its own lists in. Each row is the Settings row of that
// name, with its value, its reasons and its help, so nothing is kept twice. What a file was begun with is written beside the
// save files, for the plate that the file select shows for the file under the cursor.
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "encore/features.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "framework/settings.h"
#include "game_ui/game_ui.h"
#include "game_ui/sheets.h"
#include "paper_cut/settings_tab.h"
#include "paper_cut/text_tags.h"
#include "port/mod_notes.h"
#include "port/pause_forms.h"
#include "port/presets.h"
#include "port/settings.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "shared/save_files.h"
#include "shared/shared.h"

extern "C" int portPauseSettingsRowChange(const PortSettingsControl* c, int dir, const char** why);

#include "../../extern/paper_cut/archipelago/ttyd_rando.h"

extern "C" int portSealsCount(int slot);  // features/challenge_seals

namespace pce {
namespace adventure_setup {
namespace {

using features::ToWide;
using game_ui::ListRow;

/** The rows of Paper Cut's page that are plain rows of the Settings. */
const struct Spec {
    const char* name;  // on this page, in English
    const char* tab;   // where its feature says it is, and its English name there
    const char* label;
    const char* chip;  // the word for it on the file, null for none
} SPECS[] = {
    {"Hero", "Enhancements", "Play as", nullptr},
    {"Brothers", "Multiplayer", "Brothers mode", "Brothers"},
    {"New Game+", "Enhancements", "New Game+", "New Game+"},
    {"Copy from", "Enhancements", "New Game+ from file", nullptr},
    {"Start in Rogueport", "Enhancements", "Start in Rogueport", nullptr},
    {"Mirror", "Gameplay", "Mirror mode", "Mirror"},
    {"Badge draft", "Adventure", "Badge draft", "Badge draft"},
    {"Director's Cut", "Modes", "Director's Cut", "Director's Cut"},
    {"Remix", "Modes", "Remix", "Remix"},
    {"Difficulty", "Gameplay", "Difficulty", nullptr},
};

/** The ones that have a whole page: it opens in the Settings, and B there comes back here. */
const struct PageSpec {
    const char* name;
    const char* tab;    // of a section that has to be there; null: always
    const char* label;
    const char* place;
} PAGES[] = {
    {"Randomizer...", "Randomizer", "Built-in randomizer", "Adventure/Randomizer"},
    {"Archipelago...", "Archipelago", "Archipelago", "Adventure/Randomizer"},
    {"Challenge rules...", "Challenges", "Rule sets", "Adventure/Challenges"},
    {"Custom...", nullptr, nullptr, "Adventure"},
};
const char* s_Place = nullptr;  // the page asked for
bool s_IsInSettings = false;
size_t s_Row = 0;               // where the cursor was then

enum Result { RESULT_ASKING = 1, RESULT_BEGIN = 0, RESULT_BACK = -1 };
bool s_IsOpen = false;
int s_Result = RESULT_ASKING;
std::u16string s_Reason;     // why the last press did nothing, in place of the row's help
std::string s_Begun;         // what the file was begun with, until the game has made it
int s_BegunSlot = -1;
game_ui::Plate& GetPlate() {
    static game_ui::Plate* const s_Plate = new game_ui::Plate(game_ui::PLATE_KEYS);  // (as long as the program runs)
    return *s_Plate;
}

// (portTr would put the letters of the page's font for the buttons)
std::u16string Tr(const char* english) { return paper_cut::ToGameText(portTrGame(english)); }

bool IsThere(const char* tab, const char* label) {
    PortSettingsPlaceInfo place = {};
    return portSettingsPlaceByLabel(tab, label, &place) != 0 && place.folded == 0 && place.tab != nullptr && portSettingsPlaceHidden(&place) == 0;
}

/** A row of a feature's own form (port/pause_forms.h), as it is now. */
const PortPauseForm* FindForm(const char* section, const char* label, PortPauseRow* row) {
    static std::vector<PortPauseRow> s_FormRows(96);
    for (int i = 0; i < gPortPauseFormCount; i++) {
        const PortPauseForm* const form = gPortPauseForms[i];
        if (form == nullptr || form->section == nullptr || form->rows == nullptr || strcmp(form->section, section) != 0) {
            continue;
        }
        const int count = form->rows(s_FormRows.data(), static_cast<int>(s_FormRows.size()));
        for (int j = 0; j < count; j++) {
            if (s_FormRows[j].label != nullptr && strcmp(s_FormRows[j].label, label) == 0) {
                *row = s_FormRows[j];
                return form;
            }
        }
    }
    return nullptr;
}

/** Whether a rule of the Challenges is on. */
bool HasChallengeRules() {
    for (const char* key : {"challenge_ohko", "challenge_guard", "challenge_commands", "challenge_no_battle_items"}) {
        const int* const value = portSettingsFind(key);
        if (value != nullptr && *value != 0) {
            return true;
        }
    }
    return false;
}

bool IsDailySeedSet() {
    PortPauseRow row;
    return IsThere("Modes", "Daily seed") && FindForm("Daily seed", "Play today's seed", &row) != nullptr && row.valueTr != nullptr &&
           strcmp(row.valueTr, "Set") == 0;
}

void TurnDailySeed() {
    PortPauseRow row;
    const PortPauseForm* const form = FindForm("Daily seed", IsDailySeedSet() ? "Put my settings back" : "Play today's seed", &row);
    const char* const answer = form != nullptr ? form->act(row.id, 0) : nullptr;
    s_Reason = answer != nullptr ? Tr(answer) : std::u16string();
}

/** The row as the Settings have it now; false when it isn't there. */
bool Find(const Spec& spec, PortSettingsControl* control) {
    PortSettingsPlaceInfo place = {};
    if (portSettingsPlaceByLabel(spec.tab, spec.label, &place) == 0 || place.folded != 0 || place.tab == nullptr ||
        portSettingsPlaceHidden(&place) != 0) {
        return false;
    }
    static std::vector<PortSettingsPageRow> s_Rows(512);
    const int count = portSettingsPageRows(place.tab, s_Rows.data(), static_cast<int>(s_Rows.size()));
    for (int i = 0; i < count; i++) {
        const PortSettingsControl& row = s_Rows[i].c;
        if (row.label != nullptr && strcmp(row.label, spec.label) == 0 && row.kind >= 0 && row.kind <= 2 && row.value != nullptr) {
            *control = row;
            return true;
        }
    }
    return false;
}

std::string GetValue(const PortSettingsControl& control) {
    const int value = *control.value;
    if (control.kind == 2) {
        char text[64];
        snprintf(text, sizeof(text), control.format != nullptr ? portTr(control.format) : "%d", value);
        return text;
    }
    if (control.choices == nullptr || control.count < 2) {
        return value != 0 ? "On" : "Off";
    }
    return value >= 0 && value < control.count && control.choices[value] != nullptr ? control.choices[value] : "?";
}

const Spec& GetSpec(const char* name) {
    for (const Spec& spec : SPECS) {
        if (strcmp(spec.name, name) == 0) {
            return spec;
        }
    }
    return SPECS[0];
}

bool IsOn(const char* name) {
    PortSettingsControl control;
    return Find(GetSpec(name), &control) && *control.value != 0;
}

void Turn(const Spec& spec, int by) {
    PortSettingsControl control;
    const char* why = nullptr;
    s_Reason.clear();
    if (!Find(spec, &control)) {
        return;
    }
    if (portPauseSettingsRowChange(&control, by, &why) == 0 && why != nullptr) {
        s_Reason = Tr(why);
    }
}

// The style: Paper Cut's third one, the remake's rules, is what this game has anyway.
const int STYLES = 2;

void TurnStyle(int by) {
    const int now = portPresetNow(nullptr, nullptr);
    const char* const why = portPresetUse(now < 0 || now >= STYLES ? 0 : (now + by + STYLES) % STYLES);
    s_Reason = why != nullptr ? Tr(why) : u"";
    if (why == nullptr) {
        portSettingsSave();
    }
}

std::string GetStyle() {
    const int now = portPresetNow(nullptr, nullptr);
    return now >= 0 ? portPresetName(now) : "Custom";
}

const char HARDCORE[] = "hardcore_next";

bool IsHardcore() {
    const int* const value = portSettingsFind(HARDCORE);
    return value != nullptr && *value != 0;
}

/** The built-in randomizer is on: the new file gets its seed, which it keeps in itself. */
bool IsRandomized() { return portRandoSettings(portSettingsUserPath())->enabled != 0; }

/** What the file is begun with: English words, one on a line. */
std::string Describe() {
    std::string words;
    const auto add = [&words](const std::string& word) { words += (words.empty() ? "" : "\n") + word; };
    PortSettingsControl control;
    if (!IsOn("Brothers") && Find(GetSpec("Hero"), &control) && *control.value != 0) {
        add(GetValue(control));
    }
    add(GetStyle());
    if (IsRandomized()) {
        add("Randomizer");
    }
    if (IsHardcore()) {
        add("Hardcore");
    }
    for (const Spec& spec : SPECS) {
        if (spec.chip != nullptr && IsOn(spec.name)) {
            add(spec.chip);
        }
    }
    if (HasChallengeRules()) {
        add("Challenge rules");
    }
    if (IsDailySeedSet()) {
        add("Daily seed");
    }
    if (Find(GetSpec("Difficulty"), &control) && *control.value != 0) {
        add(GetValue(control));
    }
    return words;
}

std::u16string Join(const std::vector<std::string>& words) {
    std::u16string text;
    for (const std::string& word : words) {
        text += (text.empty() ? u"" : u", ") + Tr(word.c_str());
    }
    return text;
}

std::vector<std::string> Split(const std::string& words) {
    std::vector<std::string> lines;
    for (size_t at = 0; at < words.size();) {
        const size_t end = std::min(words.find('\n', at), words.size());
        lines.push_back(words.substr(at, end - at));
        at = end + 1;
    }
    return lines;
}

std::vector<ListRow> GetRows() {
    std::vector<ListRow> rows;
    // First, so that who wants nothing changed presses A once more.
    std::u16string begun = Tr("This file: %s");
    const size_t gap = begun.find(u"%s");
    begun = gap == std::u16string::npos ? Join(Split(Describe())) : begun.replace(gap, 2, Join(Split(Describe())));
    rows.push_back({Tr("Begin"), u"", begun, [] {
        s_Result = RESULT_BEGIN;
        s_Begun = Describe();
        game_ui::CloseList();
    }});
    const auto help = [](const char* note) { return !s_Reason.empty() ? s_Reason : note != nullptr ? Tr(note) : std::u16string(); };
    const int style = portPresetNow(nullptr, nullptr);
    rows.push_back({Tr("Style"), Tr(GetStyle().c_str()),
                    help(style < 0 ? nullptr : portSetupBaseLine(style == 0 ? PORT_SETUP_CLASSIC : PORT_SETUP_CLASSIC_PLUS)),
                    [] { TurnStyle(1); }, TurnStyle});
    const auto addSwitch = [&](const char* name, bool isOn, const std::u16string& about, const std::function<void()>& change) {
        rows.push_back({Tr(name), Tr(isOn ? "On" : "Off"), about, change, [change](int) { change(); }});
    };
    for (const Spec& spec : SPECS) {
        PortSettingsControl control;
        if ((strcmp(spec.name, "Copy from") == 0 && !IsOn("New Game+")) || !Find(spec, &control)) {
            continue;  // (which file New Game+ copies is only asked with it on)
        }
        rows.push_back({Tr(spec.name), Tr(GetValue(control).c_str()), help(control.note), [&spec] { Turn(spec, 1); },
                        [&spec](int by) { Turn(spec, by); }, portSettingWhyLocked(control.value) != nullptr});
        if (strcmp(spec.name, "Brothers") != 0) {
            continue;
        }
        if (portSettingsFind(HARDCORE) != nullptr) {
            addSwitch("Hardcore", IsHardcore(), features::GetText("HARDCORE_NEXT_FILE_ABOUT"), [] {
                portSettingsSetKey(HARDCORE, IsHardcore() ? "0" : "1");
                portSettingsSave();
            });
        }
    }
    if (IsThere("Modes", "Daily seed")) {
        const bool isSet = IsDailySeedSet();
        addSwitch("Daily seed", isSet,
                  help(isSet ? "Today's seed is set. {A}: put your own randomizer and challenge settings back."
                             : "The day's seed and its two rules, the same for everyone. {A}: set it for this new file."),
                  TurnDailySeed);
    }
    for (const PageSpec& one : PAGES) {
        if (one.label != nullptr && !IsThere(one.tab, one.label)) {
            continue;
        }
        const size_t row = rows.size();
        const bool isRules = strcmp(one.place, "Adventure/Challenges") == 0;
        rows.push_back({Tr(one.name), isRules ? Tr(HasChallengeRules() ? "On" : "Off") : strcmp(one.name, "Randomizer...") == 0 ? Tr(IsRandomized() ? "On" : "Off") : std::u16string(),
                        Tr("Opens its page in Settings. {B} there comes back here."), [&one, row] {
                            s_Place = one.place;
                            s_Row = row;
                            game_ui::CloseList();
                        }});
    }
    return rows;
}

void Open(s32 slot) {
    game_ui::ListPage page;
    page.title = [slot] { return features::GetText("ADVENTURE_SETUP_HEADING", {features::ToWide(std::to_string(slot + 1))}); };
    page.rows = GetRows;
    page.closed = [] { s_Result = s_Result == RESULT_ASKING && s_Place == nullptr ? RESULT_BACK : s_Result; };
    page.cursor = s_Row;
    game_ui::OpenList(page);
}

std::filesystem::path GetRecord(int slot) { return shared::GetSaveFolder() / ("adventure_" + std::to_string(slot) + ".txt"); }

/** Once the new game runs: features/file_records has put away what was kept beside the file of before. */
shared::EachFrame s_Frame([] {
    if (s_BegunSlot >= 0 && shared::IsInGame()) {
        shared::WriteLines(GetRecord(s_BegunSlot), Split(s_Begun));
        fprintf(stderr, "[setup] file %d is begun with %s\n", s_BegunSlot + 1, shared::ToUtf8(Join(Split(s_Begun))).c_str());
        s_BegunSlot = -1;
    }
});

}  // namespace
}  // namespace adventure_setup
}  // namespace pce

// 1 while the page is up, 0 to begin the file, -1 to go back to the files.
s32 pce_RunAdventureSetup(s32 slot) {
    using namespace pce;
    using namespace pce::adventure_setup;
    if (pce_GetOption("adventure_setup.on") == 0) {
        return RESULT_BEGIN;
    }
    if (!s_IsOpen) {
        s_IsOpen = true;
        s_Result = RESULT_ASKING;
        s_Reason.clear();
        s_BegunSlot = -1;
        features::LoadTexts();
        s_Place = nullptr;
        s_IsInSettings = false;
        s_Row = 0;
        Open(slot);
        return RESULT_ASKING;
    }
    if (s_Place != nullptr) {
        if (!s_IsInSettings && !game_ui::IsListOpen()) {
            s_IsInSettings = true;
            pce_OpenPaperCutSettings(s_Place, "");
        } else if (s_IsInSettings && !game_ui::IsSheetOpen() && !game_ui::IsListOpen()) {
            s_IsInSettings = false;
            s_Place = nullptr;
            s_Reason.clear();
            Open(slot);
        }
        return RESULT_ASKING;
    }
    // The page's window has to be gone before the file select goes on.
    if (s_Result == RESULT_ASKING || game_ui::IsListOpen()) {
        if (s_Result == RESULT_ASKING && !game_ui::IsListOpen()) {
            s_Result = RESULT_BACK;  // it couldn't open
        }
        return RESULT_ASKING;
    }
    s_IsOpen = false;
    s_BegunSlot = s_Result == RESULT_BEGIN ? slot : -1;
    return s_Result;
}

/** Each frame in which the file select waits for a choice, with the file under its cursor. */
void pce_OnFileSelectFrame(s32 cursor, bool hasData) {
    using namespace pce;
    using namespace pce::adventure_setup;
    static int s_Shown = -1;
    static std::u16string s_Text;
    s_IsOpen = false;
    s_BegunSlot = -1;
    if (pce_GetOption("adventure_setup.chips") == 0 || !hasData) {
        s_Shown = -1;
        return;
    }
    if (s_Shown != cursor) {
        s_Shown = cursor;
        s_Text = Join(shared::ReadLines(GetRecord(cursor)));
        if (const char* const mods = portModNotesChip(shared::GetSaveMark(cursor).c_str())) {
            s_Text += (s_Text.empty() ? u"" : u", ") + features::ToWide(portTr(mods));
        }
        if (const int seals = portSealsCount(cursor)) {
            s_Text += (s_Text.empty() ? u"" : u", ") + features::ToWide(portTrf("Seals: %d", seals));
        }
    }
    if (!s_Text.empty()) {
        GetPlate().set(s_Text, 0.0f, 120.0f);  // over the hint for older saves
    }
}
