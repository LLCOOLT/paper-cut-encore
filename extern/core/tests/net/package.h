#pragma once
// Made-up release packages, and folders to look at.

#include <stdint.h>

#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "pcc/file.h"
#include "pcc/update.h"

struct Item {
    std::string name;
    std::string text = {};
    unsigned mode = 0100644;     // a Unix file's
    std::string packed = {};        // the deflated text; empty: stored
    bool isWrong = false;        // a checksum that isn't the text's
};

inline uint32_t GetCrc(const std::string& text) {
    uint32_t crc = 0xFFFFFFFF;
    for (const char c : text) {
        crc ^= uint8_t(c);
        for (int i = 0; i < 8; i++) {
            crc = (crc >> 1) ^ ((crc & 1) != 0 ? 0xEDB88320 : 0);
        }
    }
    return ~crc;
}

inline std::string MakeZip(const std::vector<Item>& items) {
    std::string zip, list;
    const auto add = [](std::string* to, uint32_t value, int bytes) {
        for (int i = 0; i < bytes; i++) {
            *to += char(value >> (8 * i));
        }
    };
    for (const Item& item : items) {
        const std::string& data = item.packed.empty() ? item.text : item.packed;
        std::string common;  // both heads have it
        add(&common, 20, 2);
        add(&common, 0, 2);
        add(&common, item.packed.empty() ? 0 : 8, 2);
        add(&common, 0, 4);
        add(&common, GetCrc(item.text) + (item.isWrong ? 1 : 0), 4);
        add(&common, uint32_t(data.size()), 4);
        add(&common, uint32_t(item.text.size()), 4);
        add(&common, uint32_t(item.name.size()), 2);
        add(&common, 0, 2);
        add(&list, 0x02014B50, 4);
        add(&list, 3 << 8 | 20, 2);
        list += common;
        add(&list, 0, 4);
        add(&list, 0, 2);
        add(&list, item.mode << 16, 4);
        add(&list, uint32_t(zip.size()), 4);
        list += item.name;
        add(&zip, 0x04034B50, 4);
        zip += common + item.name + data;
    }
    const uint32_t offset = uint32_t(zip.size());
    zip += list;
    add(&zip, 0x06054B50, 4);
    add(&zip, 0, 4);
    add(&zip, uint32_t(items.size()), 2);
    add(&zip, uint32_t(items.size()), 2);
    add(&zip, uint32_t(list.size()), 4);
    add(&zip, offset, 4);
    add(&zip, 0, 2);
    return zip;
}

/** The SHA-256 of a text. */
inline std::string GetSum(const std::string& text) {
    pcc::WriteFile("sum.txt", text);
    return pcc::update::GetFileSum("sum.txt");
}

/** The package's list of files; an item with a link's mode is a link. */
inline std::string MakeManifest(const std::string& version, const std::vector<Item>& items) {
    std::string text = "{\"format\":1,\"version\":\"" + version + "\",\"files\":[";
    for (size_t i = 0; i < items.size(); i++) {
        text += std::string(i > 0 ? "," : "") + "{\"path\":\"" + items[i].name + "\",";
        text += (items[i].mode & 0170000) == 0120000 ? "\"link\":\"" + items[i].text + "\"}"
                                                     : "\"sha256\":\"" + GetSum(items[i].text) + "\",\"mode\":420}";
    }
    return text + "]}";
}

using Files = std::map<std::string, std::string>;

/** Every file under the folder, by its path in it. */
inline Files ReadFolder(const std::string& folder) {
    Files files;
    std::error_code error;
    const std::filesystem::path root = std::filesystem::u8path(folder);
    for (std::filesystem::recursive_directory_iterator at(root, error), end; !error && at != end; at.increment(error)) {
        if (!at->is_directory()) {
            std::vector<uint8_t> bytes;
            pcc::ReadFile(at->path().u8string(), &bytes);
            files[at->path().lexically_relative(root).generic_u8string()] = std::string(bytes.begin(), bytes.end());
        }
    }
    return files;
}

/** An empty folder with these files. */
inline void MakeFiles(const std::string& folder, const Files& files) {
    std::error_code error;
    std::filesystem::remove_all(std::filesystem::u8path(folder), error);
    pcc::MakeFolder(folder);
    for (const auto& file : files) {
        const std::string path = folder + "/" + file.first;
        pcc::MakeFolder(path.substr(0, path.rfind('/')));
        pcc::WriteFile(path, file.second);
    }
}
