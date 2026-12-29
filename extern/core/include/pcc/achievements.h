#pragma once
// Shared per-save achievement state, progress counters, worn-item tracking, persistence, and unlock queue.

#include <stddef.h>
#include <stdint.h>

#include <deque>
#include <map>
#include <set>
#include <string>

namespace pcc {
namespace achievements {

class Record {
public:
    void Clear();
    void LoadText(const std::string& text);
    std::string SaveText() const;

    bool IsEarned(const std::string& id) const;
    std::string GetEarnedDate(const std::string& id) const;
    /** Marks an achievement earned; returns true if newly unlocked and queues it for display. */
    bool Earn(const std::string& id, const std::string& date);
    size_t EarnedCount() const { return m_Earned.size(); }

    int32_t GetCounter(const std::string& key) const;
    void AddCounter(const std::string& key, int32_t delta);
    void SetCounter(const std::string& key, int32_t value);

    bool AddWorn(const std::string& item);
    bool HasWorn(const std::string& item) const;
    size_t WornCount() const { return m_Worn.size(); }

    /** Pops the next newly earned achievement id; false when none are waiting. */
    bool TakeUnlocked(std::string* outId);

    bool IsDirty() const { return m_Dirty; }
    void ClearDirty() { m_Dirty = false; }

private:
    std::map<std::string, std::string> m_Earned;
    std::map<std::string, int32_t> m_Counters;
    std::set<std::string> m_Worn;
    std::deque<std::string> m_UnlockedQueue;
    bool m_Dirty = false;
};

}  // namespace achievements
}  // namespace pcc
