#include "flag_names.h"

#include <algorithm>
#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "field_numbers.h"
#include "framework/kit.h"
#include "port/practice.h"
#include "pouch/switch.h"

namespace {

// The names stay for good: the page shows a list while the game may be making the next one.
struct Names {
    std::mutex mutex;
    std::set<std::string> texts;
    std::map<std::string, int> numbers;     // of those from FIRST on
    std::vector<const std::string*> added;  // the same, by their numbers
    std::vector<PortNamedValue> rows;       // as they were asked for last, on the page's side only
    std::vector<PortNamedValue> next;
    bool isNew = false;
};
Names& GetNames(int which) {
    static Names* const s_Names = new Names[2];
    return s_Names[which != 0 ? 1 : 0];
}
std::atomic<int> s_Asked[2] = {{0}, {0}};  // frames for which the list is still kept up

const int GAMECUBE_COUNT[2] = {8192, 2048};  // more than it has of either

/** The game's thread: every flag or word that the file has. */
template <class Map>
void Collect(int which, const Map& map) {
    Names& names = GetNames(which);
    std::set<std::string> all;
    for (const auto& entry : map) {
        all.insert(std::string(entry.first.c_str()));
    }
    std::vector<PortNamedValue> rows;
    std::lock_guard<std::mutex> lock(names.mutex);
    for (int number = 1 - which; number < GAMECUBE_COUNT[which]; number++) {
        const char* const name = which == 0 ? pce::field::GetFlagName(number) : pce::field::GetWordName(number);
        if (name != nullptr) {
            rows.push_back({number, names.texts.insert(name).first->c_str(), ""});
            all.erase(name);
        }
    }
    for (const std::string& name : all) {
        const std::string* const text = &*names.texts.insert(name).first;
        const auto [entry, isNew] = names.numbers.emplace(name, pce::flag_names::FIRST + static_cast<int>(names.added.size()));
        if (isNew) {
            names.added.push_back(text);
        }
        rows.push_back({entry->second, text->c_str(), ""});
    }
    std::sort(rows.begin(), rows.end(), [](const PortNamedValue& a, const PortNamedValue& b) { return std::string(a.name) < b.name; });
    names.next = std::move(rows);
    names.isNew = true;
}

pce::features::EachFrame s_Frame([] {
    static int s_Wait = 0;
    if (s_Wait > 0) {
        s_Wait--;
        return;
    }
    for (int which = 0; which < 2; which++) {
        if (s_Asked[which] <= 0 || pouch::g_Switch == nullptr) {
            continue;
        }
        s_Asked[which]--;
        s_Wait = 30;
        if (which == 0) {
            Collect(0, pouch::g_Switch->m_Gswf);
        } else {
            Collect(1, pouch::g_Switch->m_Gsw);
        }
    }
});

const PortNamedValue* GetRows(int which, int* count, const char** hint) {
    Names& names = GetNames(which);
    s_Asked[which != 0 ? 1 : 0] = 2;
    std::lock_guard<std::mutex> lock(names.mutex);
    if (names.isNew) {
        names.rows.swap(names.next);
        names.isNew = false;
    }
    *count = static_cast<int>(names.rows.size());
    *hint = "The game's own names: those Paper Cut knows, and all others that this file has set.";
    return names.rows.data();
}

struct Tell {
    Tell() { portPracticeOwnNames = GetRows; }
} s_Tell;

}  // namespace

const char* pce::flag_names::Get(int which, int number) {
    Names& names = GetNames(which);
    std::lock_guard<std::mutex> lock(names.mutex);
    const size_t index = static_cast<size_t>(number - FIRST);
    return number >= FIRST && index < names.added.size() ? names.added[index]->c_str() : nullptr;
}
