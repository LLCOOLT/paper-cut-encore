// The setup page in the game's own list: Paper Cut's Presets row opens it over the Settings tab (port/presets.h, as in
// port/src/aurora/pause_presets_aurora.c). Three steps, each choice a row with the game's tick: a base, rules, packs. Every pick
// applies at once; Undo puts back what was set as the page opened.
#include <stdio.h>

#include <string>
#include <vector>

#include "framework/kit.h"
#include "framework/package.h"
#include "game_ui/game_ui.h"
#include "port/presets.h"
#include "port/restart.h"
#include "port/settings.h"
#include "port/tr.h"

namespace {

using namespace pce;

const int PAGE = PORT_SETUP_PAGE_START_MENU;
const int AWAY_SHOWN = 4;  // that many settings are named one by one

PortSetup s_Chosen;      // what is ticked and picked here: in place, as every pick applies at once
unsigned s_Touched = 0;  // the packs that were ticked or unticked since the page opened

std::u16string Tr(const char* text) { return features::ToWide(portTrGame(text)); }

template <typename... Args>
std::string Format(const char* text, Args... args) {
    char line[640];
    snprintf(line, sizeof(line), portTrGame(text), args...);
    return line;
}

void Join(std::string* text, const std::string& more) {
    if (!more.empty()) {
        *text += (text->empty() ? "" : " ") + more;
    }
}

/** Which kind portSetupPartly calls it. */
enum Kind { KIND_BASE, KIND_RULES, KIND_PACK, KIND_OTHER };

bool IsOn(Kind kind, int index) {
    return kind == KIND_BASE    ? s_Chosen.base == index
           : kind == KIND_RULES ? s_Chosen.rules == index
           : kind == KIND_PACK  ? portSetupPackAvailable(index) != 0 && (s_Chosen.packs & (1u << index)) != 0
                                : false;
}

/** How much of a choice is on when not all of it is. */
std::string GetPartly(Kind kind, int index, const char* name) {
    int total = 0;
    const int on = kind == KIND_OTHER ? 0 : portSetupPartly(kind, index, &total);
    if (on <= 0) {
        return "";
    }
    std::string text = kind == KIND_PACK ? Format("Some of this pack is on: %d of %d.", on, total)
                                         : Format("%s is partly on: %d of %d.", portTrGame(name), on, total);
    if (!IsOn(kind, index)) {
        Join(&text, portTrGame(kind == KIND_PACK ? "Tick it to turn all of it on." : "Pick it to turn all of it on."));
    }
    return text;
}

std::u16string GetHelp(Kind kind, int index, const char* name, const char* line) {
    std::string text;
    if (const char* const why = portSetupWhyNot()) {
        text = portTrGame(why);
    } else {
        text = GetPartly(kind, index, name);
        Join(&text, portTrGame(line));
    }
    if (portSetupRestartWanted() != 0) {
        Join(&text, portTrGame(portRestartSupported() != 0 ? "Applies after Restart now." : "Applies when the app reopens."));
    }
    return features::ToWide(text);
}

/** Puts it in place: a quick pick as a whole, any other only where it differs from what the page had. */
void Put(const PortSetup& to, bool isWhole) {
    if (isWhole) {
        portSetupUse(&to);
        s_Touched = 0;
    } else {
        portSetupPick(&s_Chosen, &to);
    }
    s_Chosen = to;
}

game_ui::ListRow MakeRow(const char* step, const char* name, Kind kind, int index, const char* line, const std::function<void()>& choose) {
    game_ui::ListRow row = {Tr(step) + u": " + Tr(name), u"", GetHelp(kind, index, name, line), choose};
    row.isChecked = IsOn(kind, index);
    row.isDim = portSetupWhyNot() != nullptr;
    return row;
}

/** Custom: the settings that differ from the setup next to them. */
std::u16string GetAway(int differ) {
    std::string text = differ == 1 ? portTrGame("1 setting differs:") : Format("%d settings differ:", differ);
    char name[96], is[48], want[48];
    int i = 0;
    for (; i < AWAY_SHOWN && portSetupAway(i, name, sizeof(name), is, sizeof(is), want, sizeof(want), 2) != 0; i++) {
        Join(&text, Format("%s: %s (this setup: %s)", name, is, want) + ".");
    }
    if (i == AWAY_SHOWN && differ > AWAY_SHOWN) {
        Join(&text, portTrGame("And more: the full list is in Settings > Presets."));
    }
    return features::ToWide(text);
}

std::vector<game_ui::ListRow> MakeRows() {
    std::vector<game_ui::ListRow> rows;
    for (int i = 0; i < PORT_SETUP_BASES; i++) {
        rows.push_back(MakeRow("1. Base", portSetupBaseName(i), KIND_BASE, i, portSetupBaseLine(i), [i] {
            PortSetup to = s_Chosen;
            to.base = i;
            Put(to, false);
        }));
    }
    for (int slot = 0; slot < portSetupRulesCount(); slot++) {
        const int i = portSetupRulesAt(slot);
        rows.push_back(MakeRow("2. Rules", portSetupRulesName(i), KIND_RULES, i, portSetupRulesLine(i), [i] {
            PortSetup to = s_Chosen;
            to.rules = i;
            Put(to, false);
        }));
    }
    const unsigned all = portSetupTickAll();
    const bool isAllOn = all != 0 && (s_Chosen.packs & all) == all;
    rows.push_back(MakeRow("3. Packs", "Tick all (Paper Cut)", KIND_OTHER, 0,
                           "Every pack of things to play that you can tick now. Accessible and the Speedrun timer are yours to tick.", [all, isAllOn] {
                               PortSetup to = s_Chosen;
                               to.packs = isAllOn ? to.packs & ~all : to.packs | all;
                               Put(to, false);
                           }));
    rows.back().isChecked = isAllOn;
    for (int slot = 0; slot < PORT_SETUP_PACKS; slot++) {
        const int i = portSetupPackAt(slot);
        rows.push_back(MakeRow("3. Packs", portSetupPackName(i), KIND_PACK, i, portSetupPackLine(i), [i] {
            PortSetup to = s_Chosen;
            to.packs ^= 1u << i;
            s_Touched |= 1u << i;
            Put(to, false);
        }));
        int total = 0;
        const int on = !IsOn(KIND_PACK, i) && (s_Touched & (1u << i)) == 0 ? portSetupPartly(KIND_PACK, i, &total) : 0;
        if (portSetupPackAvailable(i) == 0) {
            rows.back().isDim = true;
        } else if (on > 0) {
            rows.back().value = features::ToWide(std::to_string(on) + "/" + std::to_string(total));
        }
    }
    for (int i = 0; i < PORT_SETUP_QUICK; i++) {
        rows.push_back(MakeRow("Quick picks", portSetupQuickName(i), KIND_OTHER, i, "Fills in all three steps. Change any after.",
                               [i] { Put(portSetupQuick(i), true); }));
        rows.back().isChecked = portSetupQuickOf(&s_Chosen) == i;
    }
    const bool canUndo = portSetupWhyNot() == nullptr && portSetupChanged(PAGE) > 0;
    game_ui::ListRow undo = {Tr("Undo"), u"",
                             GetHelp(KIND_OTHER, 0, "", canUndo ? "Puts back the settings you had when you opened this page." : "Nothing to undo yet."), [] {
                                 portSetupUndo(PAGE);
                                 portSetupNow(&s_Chosen);
                                 s_Touched = 0;
                             }};
    undo.isDim = !canUndo;
    rows.push_back(undo);
    PortSetup now;
    const int differ = portSetupNow(&now);
    game_ui::ListRow away = {Tr("What differs"), differ > 0 ? features::ToWide(std::to_string(differ)) : u"",
                             differ > 0 ? GetAway(differ) : Tr("Your settings match this setup.")};
    away.isDim = differ == 0;
    rows.push_back(away);
    return rows;
}

std::u16string GetTitle() {
    PortSetup now;
    char summary[160];
    if (portSetupNow(&now) == 0) {
        portSetupSummary(&now, summary, sizeof(summary), 2);
        return features::ToWide(Format("Now: %s", summary));
    }
    portSetupCustomSummary(summary, sizeof(summary), 2);
    return features::ToWide(Format("Custom: %s", summary));
}

}  // namespace

extern "C" void portPresetsPageOpen(void) {
    portSetupNow(&s_Chosen);
    s_Touched = 0;
    portSetupMark(PAGE);
    game_ui::ListPage page;
    page.title = GetTitle;
    page.rows = MakeRows;
    page.closed = [] { portSettingsSaveSoon(); };
    page.cursor = static_cast<size_t>(s_Chosen.base);  // (on the base that is in place)
    game_ui::OpenList(page);
}
