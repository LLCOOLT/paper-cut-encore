#include "packs.h"

#include <stdio.h>
#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#include <algorithm>
#include <condition_variable>
#include <fstream>
#include <map>
#include <mutex>
#include <set>
#include <thread>

#include "../shared/shared.h"
#include "archive.h"
#include "hd/hd_core.h"
#include "hd/pack_compress.h"
#include "mods.h"
#include "pictures.h"
#include "port/json.h"
#include "port/settings.h"

namespace pce {
namespace mods {
namespace {

namespace stdfs = std::filesystem;

const char LIST_NAME[] = "texture_packs.txt";  // of the save folder: "+NAME" or "-NAME" in their order; "+" alone for the loose pictures

/** What a file is now, for whatever was made of it. */
std::string GetStamp(const stdfs::path& file) {
    std::error_code error;
    const auto size = stdfs::file_size(file, error);
    return std::to_string(size) + "-" + std::to_string(static_cast<long long>(stdfs::last_write_time(file, error).time_since_epoch().count()));
}

/** Where a .zip's files are, unpacked once and again when it is another one. Empty, with why: it can't be read. */
stdfs::path Unpack(const stdfs::path& file, std::string* why) {
    static std::mutex& s_Mutex = *new std::mutex;
    static auto& s_Failed = *new std::map<std::string, std::string>;  // (one that is still being copied is another one later)
    const std::lock_guard<std::mutex> lock(s_Mutex);
    std::error_code error;
    const std::string stamp = GetStamp(file);
    const stdfs::path all = shared::GetSaveFolder() / "cache" / "texture_packs" / file.filename(), place = all / stamp;
    if (stdfs::is_directory(place, error)) {
        return place;
    }
    const std::string key = file.u8string() + stamp;
    const auto failed = s_Failed.find(key);
    if (failed != s_Failed.end()) {
        *why = failed->second;
        return stdfs::path();
    }
    stdfs::remove_all(all, error);  // (of the older one; all of it was made here)
    const stdfs::path next = all / ".new";
    stdfs::create_directories(next, error);
    if (!UnpackArchive(file, next, [](uint64_t) {}, why)) {
        stdfs::remove_all(next, error);
        s_Failed[key] = *why;
        return stdfs::path();
    }
    stdfs::rename(next, place, error);
    fprintf(stderr, "[mods] texture pack %s: unpacked\n", file.filename().u8string().c_str());
    return error ? stdfs::path() : place;
}

/** What pack.json says, in the folder or in the only folder in it, as many archives have it. */
void ReadAbout(Pack* pack) {
    std::error_code error;
    stdfs::path folder = pack->folder;
    if (!stdfs::exists(folder / "pack.json", error)) {
        for (stdfs::directory_iterator it(pack->folder, error); !error && it != stdfs::directory_iterator(); it.increment(error)) {
            if (stdfs::exists(it->path() / "pack.json", error)) {
                folder = it->path();
                break;
            }
        }
    }
    std::string text;
    for (const std::string& line : shared::ReadLines(folder / "pack.json")) {
        text += line + "\n";
    }
    if (text.empty()) {
        return;
    }
    port_json::Json about;
    std::string why;
    if (!port_json::parseJson(std::vector<uint8_t>(text.begin(), text.end()), about, why)) {
        fprintf(stderr, "[mods] texture pack %s: pack.json: %s\n", pack->id.c_str(), why.c_str());
        return;
    }
    const std::string name = about.str("name"), thumbnail = about.str("thumbnail");
    pack->name = name.empty() ? pack->name : name.substr(0, 60);
    pack->author = about.str("author").substr(0, 60);
    pack->description = about.str("description").substr(0, 400);
    // (nothing outside the pack)
    const stdfs::path inside = stdfs::u8path(thumbnail).lexically_normal();
    if (!thumbnail.empty() && inside.is_relative() && *inside.begin() != ".." && !inside.has_root_name() && IsPicture(inside)) {
        pack->thumbnail = folder / inside;
    }
}

std::vector<std::pair<std::string, bool>> ReadList() {
    std::vector<std::pair<std::string, bool>> list;
    for (const std::string& line : shared::ReadLines(shared::GetSaveFolder() / LIST_NAME)) {
        if (!line.empty() && (line[0] == '+' || line[0] == '-')) {
            list.push_back({line.substr(1), line[0] == '+'});
        }
    }
    return list;
}

/** Turns pictures into their packed form, one after another. Never deleted: its thread runs until the program is gone. */
struct Packer {
    std::mutex mutex;
    std::condition_variable wake;
    std::vector<stdfs::path> asked;
    std::set<std::string> known;  // asked for before, by file and stamp
    std::vector<stdfs::path> done;
    bool isStarted = false;
};
Packer& GetPacker() {
    static Packer& s_Packer = *new Packer;
    return s_Packer;
}

stdfs::path GetPackedPath(const stdfs::path& file) {
    const std::string key = file.u8string() + "|" + GetStamp(file);
    char name[40];
    snprintf(name, sizeof(name), "%016llx.dds", static_cast<unsigned long long>(hd::hashTexels(reinterpret_cast<const uint8_t*>(key.data()), key.size())));
    return shared::GetSaveFolder() / "cache" / "texture_packs_packed" / name;
}

void Pack1(const stdfs::path& file) {
    Picture plain;
    if (!ReadPicture(file, &plain) || plain.blockSize != 1 || plain.levels.empty()) {
        return;
    }
    hd::Image image;
    image.w = static_cast<int>(plain.width);
    image.h = static_cast<int>(plain.height);
    image.px.assign(plain.levels[0].begin(), plain.levels[0].end());
    const bool isCutOut = hd::hasTransparency(image) && hd::binaryAlpha(image);
    // Phones and tablets read the one kind, computers the other.
#if defined(__ANDROID__) || (defined(__APPLE__) && TARGET_OS_IPHONE)
    const std::vector<uint8_t> bytes = hd::encodeDdsAstc(image, isCutOut);
#else
    const std::vector<uint8_t> bytes = hd::encodeDdsBc7(image, isCutOut);
#endif
    if (bytes.empty()) {
        return;  // (a side that isn't a multiple of four)
    }
    const stdfs::path to = GetPackedPath(file), unfinished = stdfs::path(to).concat(".new");
    std::error_code error;
    stdfs::create_directories(to.parent_path(), error);
    bool isWritten;
    {
        std::ofstream stream(unfinished, std::ios::binary);
        stream.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        isWritten = static_cast<bool>(stream.flush());
    }
    if (isWritten) {
        stdfs::rename(unfinished, to, error);
        Packer& packer = GetPacker();
        const std::lock_guard<std::mutex> lock(packer.mutex);
        packer.done.push_back(file);
    } else {
        stdfs::remove(unfinished, error);
    }
}

void RunPacker() {
    Packer& packer = GetPacker();
    while (true) {
        stdfs::path file;
        {
            std::unique_lock<std::mutex> lock(packer.mutex);
            packer.wake.wait(lock, [&] { return !packer.asked.empty(); });
            file = packer.asked.front();
            packer.asked.erase(packer.asked.begin());
        }
        Pack1(file);
    }
}

}  // namespace

std::vector<Pack> ReadPacks() {
    std::vector<Pack> packs;
    const stdfs::path all = GetTexturesFolder();
    std::error_code error;
    Pack loose;
    loose.folder = all;
    for (stdfs::directory_iterator it(all, error); !error && it != stdfs::directory_iterator(); it.increment(error)) {
        std::error_code ignored;
        const std::string id = it->path().filename().u8string();
        if (id.empty() || id[0] == '.') {
            continue;
        }
        Pack pack;
        pack.id = pack.name = id;
        if (it->is_directory(ignored)) {
            pack.folder = it->path();
        } else if (it->path().extension() == ".zip" || it->path().extension() == ".ZIP") {
            pack.name = it->path().stem().u8string();
            pack.folder = Unpack(it->path(), &pack.problem);
        } else {
            loose.count += IsPicture(it->path()) ? 1 : 0;
            continue;
        }
        if (pack.problem.empty()) {
            ReadAbout(&pack);
            for (stdfs::recursive_directory_iterator file(pack.folder, ignored); !ignored && file != stdfs::recursive_directory_iterator(); file.increment(ignored)) {
                pack.count += IsPicture(file->path()) && file->path() != pack.thumbnail ? 1 : 0;
            }
        }
        packs.push_back(std::move(pack));
    }
    if (loose.count > 0) {
        packs.push_back(std::move(loose));
    }
    const auto list = ReadList();
    const auto getPlace = [&list](const Pack& pack) {
        return std::find_if(list.begin(), list.end(), [&pack](const auto& entry) { return entry.first == pack.id; }) - list.begin();
    };
    for (Pack& pack : packs) {
        const size_t place = static_cast<size_t>(getPlace(pack));
        pack.isOn = place >= list.size() || list[place].second;
    }
    std::sort(packs.begin(), packs.end(), [&](const Pack& a, const Pack& b) {
        if (a.id.empty() != b.id.empty()) {
            return a.id.empty();  // (what the player has put there by hand wins)
        }
        const auto placeA = getPlace(a), placeB = getPlace(b);
        return placeA != placeB ? placeA < placeB : a.id < b.id;
    });
    return packs;
}

void ChangePack(const std::string& id, int step) {
    std::vector<Pack> packs = ReadPacks();
    for (size_t i = 0; i < packs.size(); i++) {
        if (packs[i].id != id) {
            continue;
        }
        const size_t to = i + static_cast<size_t>(step);
        if (step == 0) {
            packs[i].isOn = !packs[i].isOn;
        } else if (to < packs.size() && !packs[to].id.empty() && !id.empty()) {
            std::swap(packs[i], packs[to]);
        }
        break;
    }
    std::vector<std::string> lines;
    for (const Pack& pack : packs) {
        lines.push_back((pack.isOn ? "+" : "-") + pack.id);
    }
    // (one that is away for now keeps its choice)
    for (const auto& entry : ReadList()) {
        if (std::none_of(packs.begin(), packs.end(), [&entry](const Pack& pack) { return pack.id == entry.first; })) {
            lines.push_back((entry.second ? "+" : "-") + entry.first);
        }
    }
    shared::WriteLines(shared::GetSaveFolder() / LIST_NAME, lines);
}

bool ReadPacked(const stdfs::path& file, Picture* picture) {
    static const int* const s_IsWanted = portSettingsFind("texture_packs_compress");
    if (s_IsWanted == nullptr || *s_IsWanted == 0 || file.extension() != ".png") {
        return false;
    }
    std::error_code error;
    const stdfs::path packed = GetPackedPath(file);
    if (stdfs::exists(packed, error)) {
        return ReadPicture(packed, picture);
    }
    Packer& packer = GetPacker();
    const std::lock_guard<std::mutex> lock(packer.mutex);
    if (packer.known.insert(packed.filename().u8string()).second) {
        packer.asked.push_back(file);
        packer.wake.notify_one();
        if (!packer.isStarted) {
            packer.isStarted = true;
            std::thread(RunPacker).detach();
        }
    }
    return false;
}

std::vector<stdfs::path> TakePacked() {
    Packer& packer = GetPacker();
    const std::lock_guard<std::mutex> lock(packer.mutex);
    std::vector<stdfs::path> done;
    // (a few at a time: they are put in between two frames)
    while (!packer.done.empty() && done.size() < 4) {
        done.push_back(packer.done.back());
        packer.done.pop_back();
    }
    return done;
}

}  // namespace mods
}  // namespace pce
