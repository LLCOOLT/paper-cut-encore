#include "dumps.h"

#include <stdint.h>
#include <string.h>

#include <algorithm>
#include <fstream>
#include <memory>
#include <vector>

#include "pce/rom_files.h"

namespace pce {
namespace game_files {
namespace {

namespace stdfs = std::filesystem;
typedef std::vector<uint8_t> Bytes;

const size_t HEAD_SIZE = 0x300;  // as much as the headers below need

/** As many bytes from the start of the file as there are, at most HEAD_SIZE. False: it can't be read. */
bool ReadHead(const stdfs::path& file, Bytes* head) {
    std::ifstream stream(file, std::ios::binary);
    head->assign(HEAD_SIZE, 0);
    if (!stream) {
        return false;
    }
    stream.read(reinterpret_cast<char*>(head->data()), static_cast<std::streamsize>(head->size()));
    const bool isRead = !stream.bad();
    head->resize(static_cast<size_t>(stream.gcount()));
    return isRead;
}

bool Has(const Bytes& head, size_t at, const char* text, size_t size) { return head.size() >= at + size && memcmp(&head[at], text, size) == 0; }

/** A number as discs have it, the highest byte first. */
uint32_t GetNumber(const Bytes& head, size_t at) {
    return head.size() < at + 4 ? 0 : static_cast<uint32_t>(head[at]) << 24 | head[at + 1] << 16 | head[at + 2] << 8 | head[at + 3];
}

/** The header at the start of every GameCube and Wii disc: the game's number, and further on a fixed one for each console. */
bool ReadDisc(const Bytes& head, size_t at, bool isDecrypted, Dump* dump) {
    const bool isWii = GetNumber(head, at + 0x18) == 0x5d1c9ea3;
    const bool isGameCube = GetNumber(head, at + 0x1c) == 0xc2339f3d;
    if (!isWii && !isGameCube) {
        return false;
    }
    for (size_t i = at; i < at + 6; i++) {
        dump->id += head[i] >= '0' && head[i] <= 'Z' ? static_cast<char>(head[i]) : '?';
    }
    const std::string game = dump->id.substr(0, 3);
    if (isWii && game == "R8P") {
        dump->kind = isDecrypted ? KIND_SPM : KIND_SPM_PLAIN;
    } else {
        dump->kind = isGameCube && game == "G8M" ? KIND_TTYD : KIND_DISC;
    }
    return true;
}

/** A cartridge's file begins with the same four bytes always, in one of the three orders that tools write them in. */
bool ReadCartridge(Bytes head, uint64_t size, Dump* dump) {
    const uint32_t start = GetNumber(head, 0);
    if (start != 0x80371240 && start != 0x37804012 && start != 0x40123780) {
        return false;
    }
    const size_t group = start == 0x80371240 ? 1 : start == 0x37804012 ? 2 : 4;
    for (size_t i = 0; i + group <= head.size(); i += group) {
        std::reverse(head.begin() + static_cast<long>(i), head.begin() + static_cast<long>(i + group));
    }
    // The game's number is at 0x3b. Every cartridge has at least 4 MB, and Paper Mario's 40.
    if (head.size() < 0x40 || size < 4 << 20 || size % 4 != 0) {
        dump->kind = KIND_DAMAGED;
        return true;
    }
    dump->id.assign(reinterpret_cast<const char*>(&head[0x3b]), 4);
    const bool isPaperMario = dump->id == "NMQE" || dump->id == "NMQJ" || dump->id == "NMQP";
    dump->kind = !isPaperMario ? KIND_CARTRIDGE : size < 40 << 20 ? KIND_DAMAGED : KIND_PM64;
    return true;
}

/** The game's own files, a folder or an image, by the same signs as when it is started. */
bool IdentifyFiles(const stdfs::path& place, Dump* dump) {
    const std::shared_ptr<files::RomFiles> opened = files::RomFiles::Open({place.u8string(), ""});
    switch (opened != nullptr ? files::GetRomVersion(*opened) : files::ROM_OTHER_GAME) {
    case files::ROM_OTHER_GAME: return false;
    case files::ROM_UPDATE_ONLY: dump->kind = KIND_UPDATE; break;
    case files::ROM_INCOMPLETE:
    case files::ROM_UNKNOWN_VERSION: dump->kind = KIND_OTHER_VERSION; break;
    case files::ROM_100: dump->kind = KIND_OLD_VERSION; break;
    case files::ROM_101: dump->kind = KIND_THIS_GAME; break;
    }
    return true;
}

Dump IdentifyFile(const stdfs::path& file) {
    Dump dump;
    std::error_code error;
    const uint64_t size = stdfs::file_size(file, error);
    Bytes head;
    if (error || !ReadHead(file, &head)) {
        dump.kind = KIND_DAMAGED;
        return dump;
    }
    if (files::IsGamePackage(file.u8string())) {
        dump.kind = KIND_CONSOLE_PACKAGE;
        return dump;
    }
    if (files::IsRomContainer(file.u8string()) && IdentifyFiles(file, &dump)) {
        return dump;
    }
    if (ReadCartridge(head, size, &dump)) {
        return dump;
    }
    // RVZ and WIA have a copy of the disc's header behind two of their own (Dolphin's description of the formats).
    if (Has(head, 0, "RVZ\x01", 4) || Has(head, 0, "WIA\x01", 4)) {
        if (!ReadDisc(head, 0x58, true, &dump)) {
            dump.kind = KIND_DAMAGED;
        }
        return dump;
    }
    // WBFS keeps the disc's header in its second sector of 512 bytes.
    ReadDisc(head, Has(head, 0, "WBFS", 4) ? 0x200 : 0, false, &dump);
    return dump;
}

bool IsFolder(const stdfs::path& path) {
    std::error_code error;
    return stdfs::is_directory(path, error);
}

Dump IdentifyFolder(const stdfs::path& folder) {
    Dump dump;
    for (const stdfs::path& place : {folder, folder / "romfs"}) {
        if ((IsFolder(place / "msg") || IsFolder(place / "sound")) && IdentifyFiles(place, &dump)) {
            break;
        }
    }
    return dump;
}

}  // namespace

Dump Identify(const stdfs::path& path) { return IsFolder(path) ? IdentifyFolder(path) : IdentifyFile(path); }

}  // namespace game_files
}  // namespace pce
