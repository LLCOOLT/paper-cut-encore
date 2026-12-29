#include "pcc/tr.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <vector>

namespace pcc {
namespace tr {
namespace {

std::string StripCr(std::string s) {
    if (!s.empty() && s.back() == '\r') {
        s.pop_back();
    }
    return s;
}

std::string Unescape(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '\\' && i + 1 < s.size()) {
            const char next = s[i + 1];
            if (next == 'n') {
                out += '\n';
                i++;
                continue;
            }
            if (next == 't') {
                out += '\t';
                i++;
                continue;
            }
            if (next == '\\') {
                out += '\\';
                i++;
                continue;
            }
        }
        out += s[i];
    }
    return out;
}

}  // namespace

void Table::Clear() { m_Entries.clear(); }

size_t Table::LoadPairText(const std::string& text) {
    size_t added = 0;
    std::vector<std::string> group;
    const size_t start = text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;
    std::istringstream stream(text.substr(start));
    std::string line;
    const auto flush = [&] {
        if (group.size() >= 2) {
            m_Entries[Unescape(group[0])] = Unescape(group[1]);
            added++;
        }
        group.clear();
    };
    while (std::getline(stream, line)) {
        line = StripCr(std::move(line));
        if (line.empty()) {
            flush();
            continue;
        }
        if (line[0] == '#') {
            continue;
        }
        group.push_back(std::move(line));
        if (group.size() == 2) {
            flush();
        }
    }
    flush();
    return added;
}

size_t Table::LoadPairFile(const std::string& path) {
    std::ifstream file(std::filesystem::u8path(path), std::ios::binary);
    if (!file) {
        return 0;
    }
    std::ostringstream buffer;
    buffer << file.rdbuf();
    return LoadPairText(buffer.str());
}

size_t Table::LoadDirectory(const std::string& dirPath) {
    size_t total = 0;
    std::error_code ec;
    const auto root = std::filesystem::u8path(dirPath);
    if (!std::filesystem::is_directory(root, ec)) {
        return 0;
    }
    std::vector<std::string> paths;
    for (const auto& entry : std::filesystem::directory_iterator(root, ec)) {
        if (ec) {
            break;
        }
        if (entry.is_regular_file(ec) && entry.path().extension() == ".txt") {
            paths.push_back(entry.path().generic_u8string());
        }
    }
    std::sort(paths.begin(), paths.end());
    for (const std::string& path : paths) {
        total += LoadPairFile(path);
    }
    return total;
}

const char* Table::Get(const char* key) const {
    if (key == nullptr) {
        return "";
    }
    const auto it = m_Entries.find(key);
    return it != m_Entries.end() ? it->second.c_str() : key;
}

std::string Table::GetString(const std::string& key) const {
    const auto it = m_Entries.find(key);
    return it != m_Entries.end() ? it->second : key;
}

}  // namespace tr
}  // namespace pcc
