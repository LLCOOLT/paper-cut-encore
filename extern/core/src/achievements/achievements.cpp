#include "pcc/achievements.h"

#include <stdlib.h>

#include <sstream>

namespace pcc {
namespace achievements {

void Record::Clear() {
    m_Earned.clear();
    m_Counters.clear();
    m_Worn.clear();
    m_UnlockedQueue.clear();
    m_Dirty = false;
}

void Record::LoadText(const std::string& text) {
    Clear();
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);) {
        std::istringstream words(line);
        std::string what, name, value;
        if (!(words >> what >> name)) {
            continue;
        }
        words >> value;
        if (what == "earned") {
            m_Earned[name] = value;
        } else if (what == "count") {
            m_Counters[name] = static_cast<int32_t>(strtol(value.c_str(), nullptr, 10));
        } else if (what == "worn") {
            m_Worn.insert(name);
        }
    }
}

std::string Record::SaveText() const {
    std::string out;
    for (const auto& pair : m_Earned) {
        out += "earned " + pair.first + " " + pair.second + "\n";
    }
    for (const auto& pair : m_Counters) {
        out += "count " + pair.first + " " + std::to_string(pair.second) + "\n";
    }
    for (const std::string& item : m_Worn) {
        out += "worn " + item + "\n";
    }
    return out;
}

bool Record::IsEarned(const std::string& id) const { return m_Earned.find(id) != m_Earned.end(); }

std::string Record::GetEarnedDate(const std::string& id) const {
    const auto found = m_Earned.find(id);
    return found != m_Earned.end() ? found->second : std::string();
}

bool Record::Earn(const std::string& id, const std::string& date) {
    if (id.empty() || IsEarned(id)) {
        return false;
    }
    m_Earned[id] = date;
    m_UnlockedQueue.push_back(id);
    m_Dirty = true;
    return true;
}

int32_t Record::GetCounter(const std::string& key) const {
    const auto found = m_Counters.find(key);
    return found != m_Counters.end() ? found->second : 0;
}

void Record::AddCounter(const std::string& key, int32_t delta) {
    if (key.empty() || delta == 0) {
        return;
    }
    m_Counters[key] += delta;
    m_Dirty = true;
}

void Record::SetCounter(const std::string& key, int32_t value) {
    if (key.empty()) {
        return;
    }
    const auto found = m_Counters.find(key);
    if (found == m_Counters.end() || found->second != value) {
        m_Counters[key] = value;
        m_Dirty = true;
    }
}

bool Record::AddWorn(const std::string& item) {
    if (item.empty()) {
        return false;
    }
    if (m_Worn.insert(item).second) {
        m_Dirty = true;
        return true;
    }
    return false;
}

bool Record::HasWorn(const std::string& item) const { return m_Worn.find(item) != m_Worn.end(); }

bool Record::TakeUnlocked(std::string* outId) {
    if (m_UnlockedQueue.empty()) {
        return false;
    }
    if (outId != nullptr) {
        *outId = m_UnlockedQueue.front();
    }
    m_UnlockedQueue.pop_front();
    return true;
}

}  // namespace achievements
}  // namespace pcc
