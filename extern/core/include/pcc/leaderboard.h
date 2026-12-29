#pragma once
// Shared local leaderboard storage, ranking, tie-breaking, and text serialization.

#include <stddef.h>
#include <stdint.h>

#include <map>
#include <string>
#include <vector>

namespace pcc {
namespace leaderboard {

struct Entry {
    int32_t value = 0;
    std::string day;
};

class Store {
public:
    static constexpr size_t DEFAULT_MAX_KEPT = 10;

    void Clear();
    void LoadText(const std::string& text);
    std::string SaveText() const;

    /** Inserts a result sorted best-first; returns 1-based place if kept, 0 otherwise. */
    int32_t Add(const std::string& board, int32_t value, const std::string& day, bool moreIsBetter,
                size_t maxKept = DEFAULT_MAX_KEPT);

    size_t Count(const std::string& board) const;
    const Entry* Get(const std::string& board, size_t place) const;
    std::vector<std::string> GetBoardNames() const;

private:
    std::map<std::string, std::vector<Entry>> m_Boards;
};

}  // namespace leaderboard
}  // namespace pcc
