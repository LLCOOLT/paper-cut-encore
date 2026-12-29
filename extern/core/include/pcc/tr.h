#pragma once
// Shared translation table loader for Paper Cut's alternating-line .txt format:
//   # comment
//   English key
//   Translated text
//
// Also supports optional key=value files. Returns the input key verbatim when no translation is loaded.

#include <string>
#include <unordered_map>

namespace pcc {
namespace tr {

class Table {
public:
    void Clear();

    /** Loads all alternating-line .txt entries from a file's UTF-8 text. Returns count added. */
    size_t LoadPairText(const std::string& text);

    /** Loads a .txt file from disk in alternating-line format. Returns count added. */
    size_t LoadPairFile(const std::string& path);

    /** Loads all .txt files inside a directory (non-recursive). Returns total count added. */
    size_t LoadDirectory(const std::string& dirPath);

    /** Looks up a key; returns `key` unchanged if absent. */
    const char* Get(const char* key) const;
    std::string GetString(const std::string& key) const;

    size_t Size() const { return m_Entries.size(); }

private:
    std::unordered_map<std::string, std::string> m_Entries;
};

}  // namespace tr
}  // namespace pcc
