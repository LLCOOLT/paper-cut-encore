// The menu's pages for mods with code: which run, their options, and what they have written.
#include <algorithm>
#include <string>
#include <vector>

#include "encore/features.h"
#include "framework/kit.h"
#include "game.h"
#include "lua_host.h"
#include "mod_list.h"
#include "native.h"

namespace pce {
namespace code_mods {
namespace {

using features::GetText;
using features::Page;
using game::ToWide;
typedef std::vector<Page::Row> Rows;

const size_t ROW_LENGTH = 34;   // letters that fit into a row
const size_t LINE_LENGTH = 48;  // and into a line of the window
const size_t LINES_MAX = 3;

void Open(std::function<std::u16string()> text, std::function<Rows()> rows) {
    Page page;
    page.text = std::move(text);
    page.rows = std::move(rows);
    features::OpenPage(page);
}

void OpenText(const std::u16string& text) {
    Open([text] { return text; }, [] { return Rows(); });
}

std::u16string Shorten(const std::string& text) {
    std::u16string wide = ToWide(text);
    std::replace(wide.begin(), wide.end(), u'\t', u' ');
    return wide.size() > ROW_LENGTH ? wide.substr(0, ROW_LENGTH - 3) + u"..." : wide;
}

/** Breaks a text into as many lines as the window has. */
std::u16string Break(const std::string& text) {
    std::u16string wide = ToWide(text), broken;
    for (size_t line = 0; line < LINES_MAX && !wide.empty(); line++) {
        size_t end = std::min(wide.size(), LINE_LENGTH);
        if (end < wide.size()) {
            const size_t space = wide.rfind(u' ', end);
            end = space != std::u16string::npos && space > LINE_LENGTH / 2 ? space : end;
        }
        broken += (line > 0 ? u"\n" : u"") + wide.substr(0, end);
        wide.erase(0, end + (end < wide.size() && wide[end] == u' '));
    }
    return broken;
}

/** Why the mod's code does not run although it should; empty if all is well. */
std::string GetProblem(const Mod& mod) {
    std::string reason;
    if (mod.hasLua && lua::GetState(mod.id) == lua::STATE_STOPPED) {
        return lua::GetError(mod.id);
    }
    if (!mod.library.empty() && native::IsRunning(mod.id, &reason)) {
        return "";
    }
    return reason;
}

std::u16string GetStateText(const Mod& mod) {
    std::string reason;
    const bool isRunning = lua::GetState(mod.id) == lua::STATE_RUNNING || native::IsRunning(mod.id, &reason);
    return GetText(!GetProblem(mod).empty() ? "CODE_MODS_STOPPED" : isRunning ? "CODE_MODS_RUNNING" : "CODE_MODS_OFF");
}

std::u16string GetValueText(const ModOption& option, int value) {
    return option.kind == ModOption::KIND_SWITCH ? GetText(value != 0 ? "FRAMEWORK_ON" : "FRAMEWORK_OFF")
           : option.kind == ModOption::KIND_CHOICE && value >= 0 && value < static_cast<int>(option.choices.size())
               ? ToWide(option.choices[value]) : ToWide(std::to_string(value));
}

void OpenOption(const std::string& id, const ModOption& option) {
    const auto getValue = [id, option] { return GetModOption(id, option.key, option.standard); };
    const auto set = [id, option](int value) { SetModOption(id, option.key, std::min(std::max(value, option.minimum), option.maximum)); };
    Open([option, getValue] { return GetText("CODE_MODS_OPTION", {Break(option.label), GetValueText(option, getValue())}); },
         [option, getValue, set] {
             Rows rows;
             if (option.kind != ModOption::KIND_NUMBER) {
                 for (int value = option.minimum; value <= option.maximum; value++) {
                     rows.push_back({GetValueText(option, value), [set, value] { set(value); features::ClosePage(); }});
                 }
                 return rows;
             }
             // Steps that lead from one end to the other in a reasonable number of presses.
             for (int step = 1; step == 1 || step <= (option.maximum - option.minimum) / 5; step *= 10) {
                 const std::u16string size = step == 1 ? u"" : u" (" + ToWide(std::to_string(step)) + u")";
                 rows.push_back({GetText("CODE_MODS_MORE") + size, [set, getValue, step] { set(getValue() + step); }});
                 rows.push_back({GetText("CODE_MODS_LESS") + size, [set, getValue, step] { set(getValue() - step); }});
             }
             rows.push_back({GetText("CODE_MODS_STANDARD"), [set, option] { set(option.standard); }});
             return rows;
         });
}

void OpenMod(const std::string& id) {
    Open([id] {
        const Mod& mod = *FindMod(id);
        const std::string problem = GetProblem(mod);
        if (!problem.empty()) {
            return GetText("CODE_MODS_WHY", {ToWide(mod.name), Break(problem)});
        }
        if (mod.hasOtherLibraries && !mod.hasLua) {
            return GetText("CODE_MODS_ROW", {ToWide(mod.name), GetText("CODE_MODS_OTHER_SYSTEM")});
        }
        return GetText("CODE_MODS_ABOUT", {ToWide(mod.name), ToWide(mod.version)}) + (mod.author.empty() ? u"" : u"\n" + ToWide(mod.author));
    }, [id] {
        Rows rows;
        for (const ModOption& option : FindMod(id)->options) {
            const std::u16string value = GetValueText(option, GetModOption(id, option.key, option.standard));
            rows.push_back({GetText("CODE_MODS_OPTION", {Shorten(option.label), value}), [id, option] { OpenOption(id, option); }});
        }
        return rows;
    });
}

features::OnButton s_List("code_mods.list", [] {
    Open([] { return GetText(GetMods().empty() ? "CODE_MODS_NONE" : "CODE_MODS_ALL"); }, [] {
        Rows rows;
        for (const Mod& mod : GetMods()) {
            const std::string id = mod.id;
            rows.push_back({GetText("CODE_MODS_ROW", {Shorten(mod.name), GetStateText(mod)}), [id] { OpenMod(id); }});
        }
        return rows;
    });
});

features::OnButton s_Console("code_mods.console", [] {
    Open([] { return GetText(lua::GetConsole().empty() ? "CODE_MODS_EMPTY" : "CODE_MODS_LINES"); }, [] {
        Rows rows;
        const std::vector<lua::Line>& lines = lua::GetConsole();
        for (size_t i = lines.size(); i-- > 0;) {
            if (!lines[i].text.empty()) {
                const std::string text = lines[i].text;
                rows.push_back({(lines[i].isError ? u"! " : u"") + Shorten(text), [text] { OpenText(Break(text)); }});
            }
        }
        if (!rows.empty()) {
            rows.push_back({GetText("CODE_MODS_CLEAR"), [] { lua::ClearConsole(); }});
        }
        return rows;
    });
});

features::OnButton s_Reload("code_mods.reload", [] {
    if (!lua::IsOn()) {
        OpenText(GetText("CODE_MODS_LUA_OFF"));
        return;
    }
    lua::Start();
    std::u16string stopped;
    for (const Mod& mod : GetMods()) {
        if (mod.hasLua && lua::GetState(mod.id) == lua::STATE_STOPPED) {
            stopped += (stopped.empty() ? u"" : u", ") + ToWide(mod.name);
        }
    }
    OpenText(stopped.empty() ? GetText("CODE_MODS_RELOADED") : GetText("CODE_MODS_RELOADED_ERRORS", {stopped}));
});

}  // namespace
}  // namespace code_mods
}  // namespace pce
