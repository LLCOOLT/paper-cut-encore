// Mod sets: which mods are on, kept under one row and used again with one press. "mod_sets.txt" in the save folder has a
// line for each, the names of its mods in their order with tabs between them.
#include <algorithm>
#include <set>
#include <string>
#include <vector>

#include "../framework/package.h"
#include "../shared/desktop.h"
#include "../shared/shared.h"
#include "mods.h"

namespace pce {
namespace mods {
namespace {

using shared::GetText;
typedef std::vector<std::string> Set;

const char FILE_NAME[] = "mod_sets.txt";
const char LIST_TITLE[] = "Paper Cut Encore mods:";  // the first line of a list to share; then "- NAME"

std::vector<Set> ReadSets() {
    std::vector<Set> sets;
    for (const std::string& line : shared::ReadLines(shared::GetSaveFolder() / FILE_NAME)) {
        Set set;
        for (size_t at = 0; at <= line.size();) {
            const size_t end = std::min(line.find('\t', at), line.size());
            if (end > at) {
                set.push_back(line.substr(at, end - at));
            }
            at = end + 1;
        }
        if (!set.empty()) {
            sets.push_back(set);
        }
    }
    return sets;
}

void WriteSets(const std::vector<Set>& sets) {
    std::vector<std::string> lines;
    for (const Set& set : sets) {
        std::string line;
        for (const std::string& name : set) {
            line += (line.empty() ? "" : "\t") + name;
        }
        lines.push_back(line);
    }
    shared::WriteLines(shared::GetSaveFolder() / FILE_NAME, lines);
}

void AddSet(const Set& set) {
    std::vector<Set> sets = ReadSets();
    if (std::find(sets.begin(), sets.end(), set) == sets.end()) {
        sets.push_back(set);
        WriteSets(sets);
    }
}

/** The set's mods on and first, in its order; the others off. */
void Use(const Set& set) {
    std::vector<Entry> list = GetNextList(), next;
    Set missing;
    for (const std::string& name : set) {
        const auto found = std::find_if(list.begin(), list.end(), [&name](const Entry& entry) { return entry.name == name; });
        if (found == list.end()) {
            missing.push_back(name);
        } else {
            next.push_back({name, true});
            list.erase(found);
        }
    }
    for (const Entry& entry : list) {
        next.push_back({entry.name, false});
    }
    SetNextList(next);
    Refresh();
    shared::ClosePage();
    shared::OpenText(missing.empty() ? GetText("MODS_SETS_USED") : GetText("MODS_SETS_MISSING", {JoinNames(missing)}));
}

void Copy(const Set& set) {
    std::string text = std::string(LIST_TITLE) + "\n";
    for (const std::string& name : set) {
        text += "- " + name + "\n";
    }
    if (shared::SetClipboard(text)) {
        shared::ShowNotice(GetText("MODS_SETS_COPIED"));
    }
    shared::ClosePage();
}

void Paste() {
    const std::string text = shared::GetClipboard();
    Set set;
    for (size_t at = text.find(LIST_TITLE); at != std::string::npos && (at = text.find('\n', at)) != std::string::npos;) {
        at++;
        if (text.compare(at, 2, "- ") != 0) {
            break;
        }
        std::string name = text.substr(at + 2, text.find_first_of("\r\n", at) - at - 2);
        name.erase(std::remove(name.begin(), name.end(), '\t'), name.end());
        if (!name.empty()) {
            set.push_back(name);
        }
    }
    if (set.empty()) {
        shared::OpenText(GetText("MODS_SETS_NO_LIST"));
    } else {
        AddSet(set);
    }
}

void Keep() {
    Set set;
    for (const Entry& entry : GetNextList()) {
        if (entry.isOn) {
            set.push_back(entry.name);
        }
    }
    if (set.empty()) {
        shared::OpenText(GetText("MODS_SETS_EMPTY"));
    } else {
        AddSet(set);
    }
}

void OpenSet(const Set& set) {
    shared::Page page;
    page.text = [set] { return GetText("MODS_SETS_ASK", {JoinNames(set)}); };
    page.rows = [set] {
        return std::vector<shared::Row>{
            {GetText("MODS_SETS_USE"), [set] { Use(set); }},
            {GetText("MODS_SETS_COPY"), [set] { Copy(set); }},
            {GetText("MODS_SETS_DELETE"), [set] {
                std::vector<Set> sets = ReadSets();
                sets.erase(std::remove(sets.begin(), sets.end(), set), sets.end());
                WriteSets(sets);
                shared::ClosePage();
            }}};
    };
    shared::OpenPage(page);
}

void Update() {
    if (!shared::TakeAction("mods.sets")) {
        return;
    }
    shared::Page page;
    page.text = [] { return GetText("MODS_SETS_LIST"); };
    page.rows = [] {
        std::vector<shared::Row> rows;
        for (const Set& set : ReadSets()) {
            rows.push_back({JoinNames(set), [set] { OpenSet(set); }});
        }
        rows.push_back({GetText("MODS_SETS_KEEP"), Keep});
        rows.push_back({GetText("MODS_SETS_PASTE"), Paste});
        return rows;
    };
    shared::OpenPage(page);
}

shared::EachFrame s_EachFrame(Update);

}  // namespace

std::u16string JoinNames(const std::vector<std::string>& names) {
    // Two names are what a line has room for.
    const size_t shown = names.size() > 3 ? 2 : names.size();
    std::u16string text;
    for (size_t i = 0; i < shown; i++) {
        text += (i > 0 ? u", " : u"") + features::ToWide(names[i]);
    }
    return shown == names.size() ? text : GetText("MODS_SETS_MORE", {text, features::ToWide(std::to_string(names.size() - shown))});
}

}  // namespace mods
}  // namespace pce
