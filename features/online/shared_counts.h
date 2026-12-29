#pragma once
// Coins and lists of items in a shared adventure. Two players can change them in the same moment, so a game tells by how much
// its own changed and not what they are now: everybody adds everybody's differences and comes to the same.

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>

#include "file_fields.h"
#include "pouch/pouch.h"

namespace pce {
namespace online {

/** Stands before the name of a value of which only the difference is told. It is in none of the names. */
const char DIFFERENCE_MARK = '\x1e';
const int COUNT_MOST = 999;

/** Numbers that both sides may change. Star Points aren't here: they come from battles, whose leader tells them. */
inline bool IsSharedCount(const std::string& name) {
    static const std::string s_Names[] = {std::string("mario") + FIELD_SEPARATOR + "coin", std::string("mario") + FIELD_SEPARATOR + "starPiece",
                                          std::string("mario") + FIELD_SEPARATOR + "powerUpPiece"};
    return std::find(std::begin(s_Names), std::end(s_Names), name) != std::end(s_Names);
}

/** The list that the value `name` is a place of; "" for any other value. */
inline std::string GetSharedList(const std::string& name) {
    static const std::string s_Names[] = {std::string("mario") + FIELD_SEPARATOR + "key_item_str", std::string("mario") + FIELD_SEPARATOR + "have_item_str",
                                          std::string("mario") + FIELD_SEPARATOR + "keep_item_str", std::string("mario") + FIELD_SEPARATOR + "have_badge_str"};
    for (const std::string& list : s_Names) {
        if (name.compare(0, list.size(), list) == 0 && (name.size() == list.size() || name[list.size()] == FIELD_SEPARATOR)) {
            return list;
        }
    }
    return "";
}

inline bool IsCounted(const std::string& name) { return IsSharedCount(name) || !GetSharedList(name).empty(); }

inline s16 ReadCount(const Fields& fields, const std::string& name) {
    s16 value = 0;
    const auto it = fields.find(name);
    if (it != fields.end() && it->second.size() == sizeof(value)) {
        memcpy(&value, it->second.data(), sizeof(value));
    }
    return value;
}

/** What the list holds, in its order, without the empty places. */
inline std::vector<std::string> ReadList(const Fields& fields, const std::string& list) {
    std::vector<std::string> items;
    for (int i = 0;; i++) {
        const auto it = fields.find(list + FIELD_SEPARATOR + std::to_string(i));
        if (it == fields.end()) {
            return items;
        }
        if (!it->second.empty() && it->second != pouch::ITEM_NULL) {
            items.push_back(it->second);
        }
    }
}

/** Only into the places that `fields` has already: what doesn't fit is left out. */
inline void WriteList(Fields* fields, const std::string& list, const std::vector<std::string>& items) {
    for (size_t i = 0;; i++) {
        const auto it = fields->find(list + FIELD_SEPARATOR + std::to_string(i));
        if (it == fields->end()) {
            return;
        }
        it->second = i < items.size() ? items[i] : pouch::ITEM_NULL;
    }
}

/** Puts differences in the place of the counted values among `changes`, which have led from `before` to `now`. */
inline void MakeDifferences(const Fields& before, const Fields& now, Fields* changes) {
    Fields made;
    for (auto it = changes->begin(); it != changes->end();) {
        const std::string list = GetSharedList(it->first);
        if (IsSharedCount(it->first)) {
            made[DIFFERENCE_MARK + it->first] = std::to_string(ReadCount(now, it->first) - ReadCount(before, it->first));
        } else if (!list.empty() && made.count(DIFFERENCE_MARK + list) == 0) {
            std::vector<std::string> old = ReadList(before, list), all = ReadList(now, list);
            std::sort(old.begin(), old.end());
            std::sort(all.begin(), all.end());
            std::vector<std::string> gone, come;
            std::set_difference(old.begin(), old.end(), all.begin(), all.end(), std::back_inserter(gone));
            std::set_difference(all.begin(), all.end(), old.begin(), old.end(), std::back_inserter(come));
            std::string& text = made[DIFFERENCE_MARK + list];  // (empty when only the order is another)
            for (const std::string& id : gone) {
                text += "-" + id + "\n";
            }
            for (const std::string& id : come) {
                text += "+" + id + "\n";
            }
        } else if (list.empty()) {
            ++it;
            continue;
        }
        it = changes->erase(it);
    }
    for (const auto& one : made) {
        if (!one.second.empty() && one.second != "0") {
            changes->insert(one);
        }
    }
}

/** Adds one difference that has arrived to `fields`; `name` is without the mark. Unknown names do nothing. */
inline void AddDifference(const std::string& name, const std::string& text, Fields* fields) {
    if (IsSharedCount(name)) {
        const long difference = std::clamp(strtol(text.c_str(), nullptr, 10), -static_cast<long>(COUNT_MOST), static_cast<long>(COUNT_MOST));
        const s16 value = static_cast<s16>(std::clamp<long>(ReadCount(*fields, name) + difference, 0, COUNT_MOST));
        (*fields)[name].assign(reinterpret_cast<const char*>(&value), sizeof(value));
        return;
    }
    if (GetSharedList(name) != name) {
        return;
    }
    std::vector<std::string> items = ReadList(*fields, name);
    for (size_t at = 0; at < text.size();) {
        const size_t end = std::min(text.find('\n', at), text.size());
        const std::string id = end > at + 1 ? text.substr(at + 1, end - at - 1) : "";
        if (!id.empty() && text[at] == '+') {
            items.push_back(id);
        } else if (!id.empty() && text[at] == '-') {
            const auto it = std::find(items.begin(), items.end(), id);
            if (it != items.end()) {
                items.erase(it);
            }
        }
        at = end + 1;
    }
    WriteList(fields, name, items);
}

/** The lists sorted: their order may differ between games. */
inline void SortLists(Fields* fields) {
    for (const char* second : {"key_item_str", "have_item_str", "keep_item_str", "have_badge_str"}) {
        const std::string list = std::string("mario") + FIELD_SEPARATOR + second;
        std::vector<std::string> items = ReadList(*fields, list);
        std::sort(items.begin(), items.end());
        WriteList(fields, list, items);
    }
}

}  // namespace online
}  // namespace pce
