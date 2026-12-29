#include "archive.h"

#include <stdio.h>

#include <algorithm>
#include <fstream>
#include <memory>
#include <system_error>

#include "../shared/desktop.h"
#include "mods_archive.h"
#include "port/safe_path.h"
#include "port/tr.h"
#include "port/zip_read.h"

namespace pce {
namespace mods {
namespace {

namespace stdfs = std::filesystem;

const size_t FILES_MAX = 200000;                // large texture packs have some ten thousands
const uint64_t SIZE_MAX_ALL = 32ull << 30;      // of all files together
const uint64_t ROOM_LEFT = 256ull << 20;        // the disk keeps at least this

std::string ToSmall(std::string text) {
    for (char& c : text) {
        c = c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    }
    return text;
}

bool EndsWith(const std::string& text, const std::string& end) {
    return text.size() >= end.size() && text.compare(text.size() - end.size(), end.size(), end) == 0;
}

bool IsZip(const std::string& name) { return EndsWith(ToSmall(name), ".zip") || EndsWith(ToSmall(name), ".ttydmod"); }

/** The system's own program reads what the shared readers can't: .rar on Windows and on a Mac. */
bool IsForSystem(const std::string& name) { return EndsWith(ToSmall(name), ".rar") && !modarc::archiveName(name); }

bool Refuse(std::string* why, const char* english) {
    *why = portTr(english);
    return false;
}

bool WriteFile(const stdfs::path& path, const std::vector<uint8_t>& bytes) {
    std::error_code error;
    stdfs::create_directories(path.parent_path(), error);
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    file.close();
    return !file.fail();
}

/** Takes out what the system's program may have made beside plain files: links, and what lies behind them. */
void RemoveLinks(const stdfs::path& folder) {
    std::error_code error;
    std::vector<stdfs::path> links;
    for (stdfs::recursive_directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
        std::error_code ignored;
        const stdfs::file_status status = it->symlink_status(ignored);
        if (!stdfs::is_directory(status) && !stdfs::is_regular_file(status)) {
            it.disable_recursion_pending();
            links.push_back(it->path());
        }
    }
    for (const stdfs::path& link : links) {
        stdfs::remove(link, error);
    }
}

}  // namespace

bool IsArchiveName(const std::string& name) { return IsZip(name) || EndsWith(ToSmall(name), ".7z") || EndsWith(ToSmall(name), ".rar"); }

bool ListArchive(const stdfs::path& archive, std::vector<std::pair<std::string, uint64_t>>* files, std::string* why) {
    files->clear();
    const std::string path = archive.u8string();
    std::vector<std::pair<std::string, uint64_t>> all;
    if (IsZip(path)) {
        const std::unique_ptr<portzip::Zip> zip = portzip::Zip::open(path, *why);
        if (zip == nullptr) {
            return false;
        }
        all.assign(zip->files().begin(), zip->files().end());
    } else if (IsForSystem(path)) {
        for (const std::string& name : shared::ListArchive(path)) {
            if (name.back() != '/') {
                all.emplace_back(name, 0);
            }
        }
        if (all.empty()) {
            return Refuse(why, "This kind of archive isn't read: unpack it, then add the folder.");
        }
    } else if (!modarc::list(path, all, *why)) {
        return false;
    }
    uint64_t size = 0;
    for (auto& file : all) {
        size += file.second;
        if (portPathPlain(file.first.c_str()) != 0) {
            files->push_back(std::move(file));
        }
    }
    if (all.size() > FILES_MAX || size > SIZE_MAX_ALL) {
        files->clear();
        return Refuse(why, "It holds more than a mod can.");
    }
    return true;
}

bool ReadFromArchive(const stdfs::path& archive, const std::string& name, size_t limit, std::vector<uint8_t>* bytes) {
    std::string why;
    const std::string path = archive.u8string();
    if (IsZip(path)) {
        const std::unique_ptr<portzip::Zip> zip = portzip::Zip::open(path, why);
        const auto file = zip != nullptr ? zip->files().find(name) : std::map<std::string, uint32_t>::const_iterator();
        return zip != nullptr && file != zip->files().end() && file->second <= limit && zip->read(name, *bytes);
    }
    return !IsForSystem(path) && modarc::readFile(path, name, *bytes, why) && bytes->size() <= limit;
}

bool UnpackArchive(const stdfs::path& archive, const stdfs::path& folder, const std::function<void(uint64_t)>& step, std::string* why) {
    std::vector<std::pair<std::string, uint64_t>> files;
    if (!ListArchive(archive, &files, why)) {
        return false;
    }
    uint64_t size = 0;
    for (const auto& file : files) {
        size += file.second;
    }
    std::error_code error;
    const stdfs::space_info space = stdfs::space(folder, error);
    if (!error && space.available < size + ROOM_LEFT) {
        return Refuse(why, "There isn't enough room for it.");
    }
    const std::string path = archive.u8string();
    if (IsForSystem(path)) {
        // That program leaves out names that lead out of the folder by itself; what it doesn't is not begun at all.
        for (const std::string& name : shared::ListArchive(path)) {
            const std::string plain = name.back() == '/' ? name.substr(0, name.size() - 1) : name;
            if (portPathInside(plain.c_str()) == 0) {
                return Refuse(why, "This archive is damaged.");
            }
        }
        const bool isGood = shared::Unpack(path, folder.u8string());
        RemoveLinks(folder);
        return isGood || Refuse(why, "This archive is damaged.");
    }
    if (!IsZip(path)) {
        return modarc::extract(path, folder.u8string(), [&step](uint64_t done) { step(done); return true; }, *why);
    }
    const std::unique_ptr<portzip::Zip> zip = portzip::Zip::open(path, *why);
    uint64_t done = 0;
    for (const auto& file : files) {
        std::vector<uint8_t> bytes;
        if (zip == nullptr || !zip->read(file.first, bytes)) {
            return Refuse(why, "This archive is damaged.");
        }
        if (!WriteFile(folder / stdfs::u8path(file.first), bytes)) {
            return Refuse(why, "The unpacked files couldn't be written (is the storage full?).");
        }
        done += bytes.size();
        step(done);
    }
    return true;
}

}  // namespace mods
}  // namespace pce
