#include "pcc/leaderboard.h"

#include <sstream>

namespace pcc {
namespace leaderboard {

void Store::Clear() { m_Boards.clear(); }

void Store::LoadText(const std::string& text) {
    m_Boards.clear();
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);) {
        std::istringstream words(line);
        std::string board;
        Entry entry;
        if (words >> board >> entry.value) {
            words >> entry.day;
            m_Boards[board].push_back(std::move(entry));
        }
    }
}

std::string Store::SaveText() const {
    std::string text;
    for (const auto& pair : m_Boards) {
        for (const Entry& entry : pair.second) {
            text += pair.first + " " + std::to_string(entry.value) + " " + entry.day + "\n";
        }
    }
    return text;
}

int32_t Store::Add(const std::string& board, int32_t value, const std::string& day, bool moreIsBetter, size_t maxKept) {
    if (board.empty() || maxKept == 0) {
        return 0;
    }
    std::vector<Entry>& results = m_Boards[board];
    size_t place = 0;
    while (place < results.size() && (moreIsBetter ? results[place].value >= value : results[place].value <= value)) {
        place++;
    }
    if (place >= maxKept) {
        return 0;
    }
    results.insert(results.begin() + static_cast<ptrdiff_t>(place), {value, day});
    if (results.size() > maxKept) {
        results.resize(maxKept);
    }
    return static_cast<int32_t>(place) + 1;
}

size_t Store::Count(const std::string& board) const {
    const auto found = m_Boards.find(board);
    return found != m_Boards.end() ? found->second.size() : 0;
}

const Entry* Store::Get(const std::string& board, size_t place) const {
    const auto found = m_Boards.find(board);
    if (found == m_Boards.end() || place >= found->second.size()) {
        return nullptr;
    }
    return &found->second[place];
}

std::vector<std::string> Store::GetBoardNames() const {
    std::vector<std::string> names;
    names.reserve(m_Boards.size());
    for (const auto& pair : m_Boards) {
        names.push_back(pair.first);
    }
    return names;
}

}  // namespace leaderboard
}  // namespace pcc
