#include "game_link.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <thread>

#include "encore/features.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "linked_cartridge/link.h"
#include "shared/desktop.h"
#include "shared/shared.h"

namespace pce {
namespace spm_guests {
namespace {

namespace stdfs = std::filesystem;

constexpr char LINKS_FILE[] = "spm_guests_links.txt";
constexpr int MAX_SCAN_FILES = 40000;
constexpr int MAX_CANDIDATES = 6;

enum PickTarget { PICK_NONE = 0, PICK_SPM, PICK_SS };
enum PickState { STATE_IDLE = 0, STATE_PICKING, STATE_PROBING, STATE_DONE };

struct ProbeResult {
    PickTarget target = PICK_NONE;
    LinkStatus status = LINK_UNREADABLE;
    LinkedGameInfo info;
};

struct LinkStore {
    std::mutex mutex;
    bool loaded = false;
    LinkedGameInfo spm;
    LinkedGameInfo ss;
};

LinkStore& GetStore() {
    static LinkStore s_Store;
    return s_Store;
}

std::atomic<int> s_PickState{STATE_IDLE};
std::atomic<int> s_PickTarget{PICK_NONE};
std::mutex s_ResultMutex;
ProbeResult s_ProbeResult;

std::string ToLower(std::string value) {
    for (char& c : value) {
        c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    }
    return value;
}

uint32_t ReadBe32(const uint8_t* p) {
    return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
}

uint32_t ReadLe32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

uint64_t ReadLe64(const uint8_t* p) {
    return static_cast<uint64_t>(ReadLe32(p)) | (static_cast<uint64_t>(ReadLe32(p + 4)) << 32);
}

uint64_t AlignUp64(uint64_t value, uint64_t align) { return (value + align - 1) & ~(align - 1); }

bool ReadBytesAt(std::ifstream& file, uint64_t offset, void* out, size_t count) {
    file.clear();
    file.seekg(static_cast<std::streamoff>(offset), std::ios::beg);
    if (!file) {
        return false;
    }
    file.read(static_cast<char*>(out), static_cast<std::streamsize>(count));
    return static_cast<size_t>(file.gcount()) == count;
}

std::string RegionFromCode(char regionChar) {
    switch (toupper(static_cast<unsigned char>(regionChar))) {
    case 'E': return "US";
    case 'P': return "Europe";
    case 'J': return "Japan";
    case 'K': return "Korea";
    default: return "";
    }
}

bool IsSpmGameId(const std::string& id) {
    return id.size() >= 4 && (id.compare(0, 4, "R8PE") == 0 || id.compare(0, 4, "R8PP") == 0 ||
                              id.compare(0, 4, "R8PJ") == 0 || id.compare(0, 4, "R8PK") == 0);
}

bool IsStickerStarProduct(const std::string& product, uint64_t titleId) {
    if (product.find("AG5E") != std::string::npos || product.find("AG5P") != std::string::npos ||
        product.find("AG5J") != std::string::npos || product.find("AG5K") != std::string::npos) {
        return true;
    }
    // Sticker Star public title IDs (US/EU/JP/KR).
    return titleId == 0x00040000000A5E00ull || titleId == 0x00040000000A5F00ull ||
           titleId == 0x00040000000A5D00ull || titleId == 0x00040000000C4F00ull;
}

std::string RegionFromSs(const std::string& product, uint64_t titleId) {
    if (product.find("AG5E") != std::string::npos || titleId == 0x00040000000A5E00ull) return "US";
    if (product.find("AG5P") != std::string::npos || titleId == 0x00040000000A5F00ull) return "Europe";
    if (product.find("AG5J") != std::string::npos || titleId == 0x00040000000A5D00ull) return "Japan";
    if (product.find("AG5K") != std::string::npos || titleId == 0x00040000000C4F00ull) return "Korea";
    return "";
}

bool HasChildCaseInsensitive(const stdfs::path& dir, const std::string& wanted, stdfs::path* outPath = nullptr) {
    std::error_code ec;
    const std::string target = ToLower(wanted);
    for (stdfs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        if (ToLower(it->path().filename().u8string()) == target) {
            if (outPath != nullptr) {
                *outPath = it->path();
            }
            return true;
        }
    }
    return false;
}

int CountFilesCapped(const stdfs::path& root, int cap) {
    int count = 0;
    std::error_code ec;
    for (stdfs::recursive_directory_iterator it(root, stdfs::directory_options::skip_permission_denied, ec), end;
         !ec && it != end && count < cap; it.increment(ec)) {
        if (it->is_regular_file(ec)) {
            count++;
        }
    }
    return count;
}

void EnsureLoaded() {
    LinkStore& store = GetStore();
    std::lock_guard<std::mutex> lock(store.mutex);
    if (store.loaded) {
        return;
    }
    store.loaded = true;
    const std::vector<std::string> lines = shared::ReadLines(shared::GetSaveFolder() / LINKS_FILE);
    for (const std::string& line : lines) {
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = line.substr(0, eq);
        const std::string val = line.substr(eq + 1);
        if (key == "spm.path") store.spm.path = val;
        else if (key == "spm.id") store.spm.gameId = val;
        else if (key == "spm.region") store.spm.region = val;
        else if (key == "spm.kind") store.spm.kind = val;
        else if (key == "spm.files") store.spm.fileCount = atoi(val.c_str());
        else if (key == "ss.path") store.ss.path = val;
        else if (key == "ss.id") store.ss.gameId = val;
        else if (key == "ss.region") store.ss.region = val;
        else if (key == "ss.kind") store.ss.kind = val;
        else if (key == "ss.title") store.ss.titleId = strtoull(val.c_str(), nullptr, 16);
        else if (key == "ss.files") store.ss.fileCount = atoi(val.c_str());
    }
    std::error_code ec;
    store.spm.isPathPresent = !store.spm.path.empty();
    store.spm.isLinked = store.spm.isPathPresent && stdfs::exists(stdfs::u8path(store.spm.path), ec);
    ec.clear();
    store.ss.isPathPresent = !store.ss.path.empty();
    store.ss.isLinked = store.ss.isPathPresent && stdfs::exists(stdfs::u8path(store.ss.path), ec);
}

bool SaveLinks() {
    LinkStore& store = GetStore();
    std::vector<std::string> lines;
    {
        std::lock_guard<std::mutex> lock(store.mutex);
        char hexTitle[32];
        snprintf(hexTitle, sizeof(hexTitle), "%016llx", static_cast<unsigned long long>(store.ss.titleId));
        lines = {
            "# Paper Cut Encore linked guest metadata (paths only; no game data copied)",
            "spm.path=" + store.spm.path,
            "spm.id=" + store.spm.gameId,
            "spm.region=" + store.spm.region,
            "spm.kind=" + store.spm.kind,
            "spm.files=" + std::to_string(store.spm.fileCount),
            "ss.path=" + store.ss.path,
            "ss.id=" + store.ss.gameId,
            "ss.region=" + store.ss.region,
            "ss.kind=" + store.ss.kind,
            std::string("ss.title=") + hexTitle,
            "ss.files=" + std::to_string(store.ss.fileCount),
        };
    }
    return shared::WriteLines(shared::GetSaveFolder() / LINKS_FILE, lines);
}

const char* StatusLabel(LinkStatus status) {
    switch (status) {
    case LINK_OK: return "SPM_GUESTS_LINK_OK";
    case LINK_ENCRYPTED: return "SPM_GUESTS_LINK_ERR_ENCRYPTED";
    case LINK_WRONG_FORMAT: return "SPM_GUESTS_LINK_ERR_WRONG_FORMAT";
    case LINK_WRONG_GAME: return "SPM_GUESTS_LINK_ERR_WRONG_GAME";
    case LINK_UNSUPPORTED_COMPRESSION: return "SPM_GUESTS_LINK_ERR_COMPRESSION";
    case LINK_DAMAGED: return "SPM_GUESTS_LINK_ERR_DAMAGED";
    default: return "SPM_GUESTS_LINK_ERR_READ";
    }
}

std::string FormatLinkSummary(const LinkedGameInfo& info) {
    if (info.isLinked) {
        std::string label = info.region.empty() ? info.kind : info.region + ", " + info.kind;
        if (!info.gameId.empty()) {
            label = info.gameId + " - " + label;
        }
        return shared::ToUtf8(shared::GetText("SPM_GUESTS_LINKED", {features::ToWide(label)}));
    }
    if (info.isPathPresent) {
        return shared::ToUtf8(shared::GetText("SPM_GUESTS_MISSING"));
    }
    return shared::ToUtf8(shared::GetText("SPM_GUESTS_NOT_LINKED"));
}

LinkStatus ProbeNcchHeader(std::ifstream& file, uint64_t ncchOffset, LinkedGameInfo* outInfo) {
    uint8_t header[0x200] = {};
    if (!ReadBytesAt(file, ncchOffset, header, sizeof(header))) {
        return LINK_DAMAGED;
    }
    if (memcmp(header + 0x100, "NCCH", 4) != 0) {
        return LINK_WRONG_FORMAT;
    }
    const uint64_t titleId = ReadLe64(header + 0x108);
    char product[17] = {};
    memcpy(product, header + 0x150, 16);
    const uint8_t cryptoFlag = header[0x18f];
    const bool noCrypto = (cryptoFlag & 0x04) != 0;
    if (!noCrypto) {
        return LINK_ENCRYPTED;
    }
    const std::string prodStr = product;
    if (!IsStickerStarProduct(prodStr, titleId)) {
        return LINK_WRONG_GAME;
    }
    outInfo->gameId = prodStr;
    outInfo->titleId = titleId;
    outInfo->region = RegionFromSs(prodStr, titleId);
    return LINK_OK;
}

void StartPickJob(PickTarget target, bool folder) {
    if (!shared::CanChooseFolder()) {
        shared::OpenMessage(shared::GetText("SPM_GUESTS_WINDOW_NONE"));
        return;
    }
    int expected = STATE_IDLE;
    if (!s_PickState.compare_exchange_strong(expected, STATE_PICKING)) {
        shared::OpenMessage(shared::GetText("SPM_GUESTS_WINDOW_BUSY"));
        return;
    }
    s_PickTarget = target;
    bool started = false;
    if (target == PICK_SPM) {
        started = folder ? shared::StartFolderChoice(shared::ToUtf8(shared::GetText("SPM_GUESTS_WINDOW_SPM_FOLDER")))
                         : shared::StartFileChoice(shared::ToUtf8(shared::GetText("SPM_GUESTS_WINDOW_SPM_FILE")),
                                                   shared::ToUtf8(shared::GetText("SPM_GUESTS_WINDOW_SPM_KIND")),
                                                   "*.rvz;*.wia");
    } else {
        started = folder ? shared::StartFolderChoice(shared::ToUtf8(shared::GetText("SPM_GUESTS_WINDOW_SS_FOLDER")))
                         : shared::StartFileChoice(shared::ToUtf8(shared::GetText("SPM_GUESTS_WINDOW_SS_FILE")),
                                                   shared::ToUtf8(shared::GetText("SPM_GUESTS_WINDOW_SS_KIND")),
                                                   "*.3ds;*.cci;*.cia;*.cxi");
    }
    if (!started) {
        s_PickTarget = PICK_NONE;
        s_PickState = STATE_IDLE;
        shared::OpenMessage(shared::GetText("SPM_GUESTS_WINDOW_BUSY"));
    }
}

void StartProbeAsync(PickTarget target, const std::string& path) {
    s_PickTarget = target;
    s_PickState = STATE_PROBING;
    std::thread([target, path] {
        ProbeResult result;
        result.target = target;
        result.status = target == PICK_SPM ? ProbeSpmPath(path, &result.info) : ProbeSsPath(path, &result.info);
        {
            std::lock_guard<std::mutex> lock(s_ResultMutex);
            s_ProbeResult = std::move(result);
        }
        s_PickState = STATE_DONE;
    }).detach();
}

std::vector<std::string> FindCandidates(PickTarget target) {
    std::vector<std::string> found;
    std::vector<stdfs::path> dirs = {shared::GetSaveFolder()};
    const std::string downloads = shared::GetDownloadsFolder();
    if (!downloads.empty()) {
        dirs.push_back(stdfs::u8path(downloads));
    }
    for (const stdfs::path& dir : dirs) {
        std::error_code ec;
        if (!stdfs::is_directory(dir, ec)) continue;
        if (target == PICK_SPM) {
            const stdfs::path spmDir = dir / "spm_disc";
            LinkedGameInfo info;
            if (stdfs::is_directory(spmDir, ec) && ProbeSpmPath(spmDir.u8string(), &info) == LINK_OK) {
                found.push_back(spmDir.u8string());
            }
        } else {
            const stdfs::path ssDir = dir / "sticker_star_romfs";
            LinkedGameInfo info;
            if (stdfs::is_directory(ssDir, ec) && ProbeSsPath(ssDir.u8string(), &info) == LINK_OK) {
                found.push_back(ssDir.u8string());
            }
        }
        for (stdfs::directory_iterator it(dir, stdfs::directory_options::skip_permission_denied, ec), end;
             !ec && it != end && static_cast<int>(found.size()) < MAX_CANDIDATES; it.increment(ec)) {
            if (!it->is_regular_file(ec)) continue;
            const std::string ext = ToLower(it->path().extension().u8string());
            const bool matchExt = target == PICK_SPM ? (ext == ".rvz" || ext == ".wia")
                                                     : (ext == ".3ds" || ext == ".cci" || ext == ".cia" || ext == ".cxi");
            if (!matchExt) continue;
            LinkedGameInfo info;
            const std::string path = it->path().u8string();
            const LinkStatus st = target == PICK_SPM ? ProbeSpmPath(path, &info) : ProbeSsPath(path, &info);
            if (st == LINK_OK) {
                found.push_back(path);
            }
        }
    }
    return found;
}

void OpenScanResultsPage(PickTarget target) {
    const std::vector<std::string> hits = FindCandidates(target);
    if (hits.empty()) {
        shared::OpenMessage(shared::GetText("SPM_GUESTS_SCAN_NONE"));
        return;
    }
    shared::Page page;
    page.text = [hits] { return shared::GetText("SPM_GUESTS_SCAN_TITLE", {features::ToWide(std::to_string(hits.size()))}); };
    page.rows = [target, hits] {
        std::vector<shared::Row> rows;
        for (const std::string& hit : hits) {
            const std::string base = stdfs::u8path(hit).filename().u8string();
            rows.push_back({features::ToWide(base), [target, hit] {
                shared::ClosePage();
                StartProbeAsync(target, hit);
            }});
        }
        return rows;
    };
    shared::OpenPage(page);
}

void UnlinkGame(PickTarget target) {
    EnsureLoaded();
    {
        std::lock_guard<std::mutex> lock(GetStore().mutex);
        if (target == PICK_SPM) GetStore().spm = LinkedGameInfo{};
        else if (target == PICK_SS) GetStore().ss = LinkedGameInfo{};
    }
    SaveLinks();
    shared::OpenMessage(shared::GetText("SPM_GUESTS_UNLINKED"));
}

void UpdateLinkWorker() {
    const int state = s_PickState.load();
    if (state == STATE_PICKING) {
        std::string picked;
        if (shared::TakeFolderChoice(&picked)) {
            const PickTarget target = static_cast<PickTarget>(s_PickTarget.load());
            if (picked.empty()) {
                s_PickTarget = PICK_NONE;
                s_PickState = STATE_IDLE;
            } else {
                StartProbeAsync(target, picked);
            }
        }
    } else if (state == STATE_DONE) {
        ProbeResult result;
        {
            std::lock_guard<std::mutex> lock(s_ResultMutex);
            result = std::move(s_ProbeResult);
        }
        s_PickTarget = PICK_NONE;
        s_PickState = STATE_IDLE;
        if (result.status != LINK_OK) {
            shared::OpenMessage(shared::GetText(StatusLabel(result.status)));
            return;
        }
        EnsureLoaded();
        {
            std::lock_guard<std::mutex> lock(GetStore().mutex);
            if (result.target == PICK_SPM) GetStore().spm = result.info;
            else if (result.target == PICK_SS) GetStore().ss = result.info;
        }
        if (!SaveLinks()) {
            shared::OpenMessage(shared::GetText("SPM_GUESTS_LINK_ERR_SAVE"));
            return;
        }
        const std::string title = result.target == PICK_SPM ? "Super Paper Mario" : "Sticker Star";
        const std::string detail = result.info.region.empty() ? result.info.kind : result.info.region + ", " + result.info.kind;
        shared::ShowNotice(shared::GetText("SPM_GUESTS_LINK_OK", {features::ToWide(title), features::ToWide(detail)}));
    }
}

shared::EachFrame s_LinkFrame(UpdateLinkWorker);
features::OnButton s_HubButton("spm_guests.hub", OpenLinkHubPage);
features::OnButton s_SpmLinkButton("spm_guests.spm_link", OpenSpmLinkPage);
features::OnButton s_SsLinkButton("spm_guests.ss_link", OpenSsLinkPage);

}  // namespace

LinkStatus ProbeSpmPath(const std::string& path, LinkedGameInfo* outInfo) {
    if (outInfo != nullptr) *outInfo = LinkedGameInfo{};
    if (path.empty()) return LINK_UNREADABLE;

    std::error_code ec;
    const stdfs::path fsPath = stdfs::u8path(path);
    if (!stdfs::exists(fsPath, ec)) {
        return LINK_UNREADABLE;
    }

    if (stdfs::is_directory(fsPath, ec)) {
        stdfs::path dataRoot = fsPath;
        stdfs::path child;
        if (HasChildCaseInsensitive(fsPath, "DATA", &child) && stdfs::is_directory(child, ec)) {
            dataRoot = child;
        }
        std::string gameId;
        stdfs::path sysDir, bootBin;
        if (HasChildCaseInsensitive(dataRoot, "sys", &sysDir) && stdfs::is_directory(sysDir, ec) &&
            HasChildCaseInsensitive(sysDir, "boot.bin", &bootBin)) {
            std::ifstream boot(bootBin, std::ios::binary);
            char idBuf[8] = {};
            if (boot && boot.read(idBuf, 6)) {
                gameId.assign(idBuf, 6);
            }
        }
        stdfs::path filesDir = dataRoot;
        if (HasChildCaseInsensitive(dataRoot, "files", &child) && stdfs::is_directory(child, ec)) {
            filesDir = child;
        }
        stdfs::path relDir, relF;
        const bool hasRelF = HasChildCaseInsensitive(filesDir, "rel", &relDir) && stdfs::is_directory(relDir, ec) &&
                             HasChildCaseInsensitive(relDir, "relF.bin", &relF);
        if (!gameId.empty() && !IsSpmGameId(gameId)) {
            return LINK_WRONG_GAME;
        }
        if (gameId.empty() && !hasRelF) {
            return LINK_WRONG_FORMAT;
        }
        if (outInfo != nullptr) {
            outInfo->isLinked = true;
            outInfo->isPathPresent = true;
            outInfo->path = path;
            outInfo->gameId = gameId;
            outInfo->region = gameId.size() >= 4 ? RegionFromCode(gameId[3]) : "";
            outInfo->kind = "Dolphin folder";
            outInfo->fileCount = CountFilesCapped(filesDir, MAX_SCAN_FILES);
        }
        return LINK_OK;
    }

    const std::string ext = ToLower(fsPath.extension().u8string());
    if (ext == ".iso" || ext == ".wbfs" || ext == ".ciso" || ext == ".gcz" || ext == ".nfs") {
        return LINK_ENCRYPTED;
    }
    std::ifstream file(fsPath, std::ios::binary);
    if (!file) {
        return LINK_UNREADABLE;
    }
    // WIA/RVZ public header layout: 0x00..0x47 file header, 0x48 wia_disc_t (disc_type, compression, level, chunk_size, dhead[0x80]).
    uint8_t header[0x80] = {};
    if (!ReadBytesAt(file, 0, header, sizeof(header))) {
        return LINK_DAMAGED;
    }
    const bool isRvz = memcmp(header, "RVZ\x01", 4) == 0;
    const bool isWia = memcmp(header, "WIA\x01", 4) == 0;
    if (!isRvz && !isWia) {
        return LINK_WRONG_FORMAT;
    }
    const uint32_t discType = ReadBe32(header + 0x48);
    const uint32_t compression = ReadBe32(header + 0x4c);
    // 2 == Wii disc; compression 0 == None, 1 == Purge, 5 == Zstandard.
    if (discType != 2) {
        return LINK_WRONG_GAME;
    }
    if (compression != 0 && compression != 1 && compression != 5) {
        return LINK_UNSUPPORTED_COMPRESSION;
    }
    char idBuf[7] = {};
    memcpy(idBuf, header + 0x58, 6);
    const std::string gameId = idBuf;
    if (!IsSpmGameId(gameId)) {
        return LINK_WRONG_GAME;
    }
    if (outInfo != nullptr) {
        outInfo->isLinked = true;
        outInfo->isPathPresent = true;
        outInfo->path = path;
        outInfo->gameId = gameId;
        outInfo->region = RegionFromCode(gameId[3]);
        outInfo->kind = isRvz ? "RVZ" : "WIA";
        outInfo->fileCount = 0;
    }
    return LINK_OK;
}

LinkStatus ProbeSsPath(const std::string& path, LinkedGameInfo* outInfo) {
    if (outInfo != nullptr) *outInfo = LinkedGameInfo{};
    if (path.empty()) return LINK_UNREADABLE;

    std::error_code ec;
    const stdfs::path fsPath = stdfs::u8path(path);
    if (!stdfs::exists(fsPath, ec)) {
        return LINK_UNREADABLE;
    }

    if (stdfs::is_directory(fsPath, ec)) {
        stdfs::path romfs = fsPath;
        stdfs::path child;
        if (HasChildCaseInsensitive(fsPath, "romfs", &child) && stdfs::is_directory(child, ec)) {
            romfs = child;
        }
        stdfs::path soundDir, bcsar, gfxDir, msgDir;
        const bool hasSound = HasChildCaseInsensitive(romfs, "sound", &soundDir) && stdfs::is_directory(soundDir, ec) &&
                              HasChildCaseInsensitive(soundDir, "554G_sound.bcsar", &bcsar);
        const bool hasGfx = HasChildCaseInsensitive(romfs, "Graphics", &gfxDir) && stdfs::is_directory(gfxDir, ec);
        const bool hasMsg = HasChildCaseInsensitive(romfs, "messages", &msgDir) && stdfs::is_directory(msgDir, ec);
        if (!hasSound || !hasGfx || !hasMsg) {
            return LINK_WRONG_FORMAT;
        }
        if (outInfo != nullptr) {
            outInfo->isLinked = true;
            outInfo->isPathPresent = true;
            outInfo->path = path;
            outInfo->gameId = "CTR-P-AG5";
            outInfo->region = "";
            outInfo->kind = "RomFS folder";
            outInfo->fileCount = CountFilesCapped(romfs, MAX_SCAN_FILES);
        }
        return LINK_OK;
    }

    std::ifstream file(fsPath, std::ios::binary);
    if (!file) {
        return LINK_UNREADABLE;
    }
    file.seekg(0, std::ios::end);
    const uint64_t fileSize = static_cast<uint64_t>(file.tellg());
    if (fileSize < 0x200) {
        return LINK_WRONG_FORMAT;
    }
    uint8_t magicBuf[0x104] = {};
    if (!ReadBytesAt(file, 0, magicBuf, sizeof(magicBuf))) {
        return LINK_DAMAGED;
    }

    LinkedGameInfo parsed;
    parsed.isLinked = true;
    parsed.isPathPresent = true;
    parsed.path = path;

    if (memcmp(magicBuf + 0x100, "NCSD", 4) == 0) {
        uint8_t partEntry[8] = {};
        if (!ReadBytesAt(file, 0x120, partEntry, sizeof(partEntry))) {
            return LINK_DAMAGED;
        }
        const uint64_t partOffset = static_cast<uint64_t>(ReadLe32(partEntry)) * 0x200ull;
        const LinkStatus st = ProbeNcchHeader(file, partOffset, &parsed);
        if (st != LINK_OK) return st;
        parsed.kind = "3DS/CCI";
    } else if (memcmp(magicBuf + 0x100, "NCCH", 4) == 0) {
        const LinkStatus st = ProbeNcchHeader(file, 0, &parsed);
        if (st != LINK_OK) return st;
        parsed.kind = "NCCH";
    } else {
        // Check CIA layout (header size, cert, ticket, TMD, content aligned to 64 bytes).
        const uint32_t hdrSize = ReadLe32(magicBuf);
        const uint32_t certSize = ReadLe32(magicBuf + 0x08);
        const uint32_t ticketSize = ReadLe32(magicBuf + 0x0c);
        const uint32_t tmdSize = ReadLe32(magicBuf + 0x10);
        if (hdrSize != 0x2020u) {
            return LINK_WRONG_FORMAT;
        }
        uint64_t contentOffset = AlignUp64(hdrSize, 64);
        contentOffset = AlignUp64(contentOffset + certSize, 64);
        contentOffset = AlignUp64(contentOffset + ticketSize, 64);
        contentOffset = AlignUp64(contentOffset + tmdSize, 64);
        if (contentOffset + 0x200 > fileSize) {
            return LINK_DAMAGED;
        }
        const LinkStatus st = ProbeNcchHeader(file, contentOffset, &parsed);
        if (st != LINK_OK) return st;
        parsed.kind = "CIA";
    }
    if (outInfo != nullptr) {
        *outInfo = std::move(parsed);
    }
    return LINK_OK;
}

bool IsPm64Linked() { return linked_cartridge::IsLinked(); }

std::string GetPm64ReleaseName() {
    if (!IsPm64Linked()) return "";
    const std::vector<std::string> lines = shared::ReadLines(shared::GetSaveFolder() / "linked_cartridge.txt");
    return lines.empty() ? "PM64" : lines[0];
}

bool IsSpmLinked() {
    EnsureLoaded();
    std::lock_guard<std::mutex> lock(GetStore().mutex);
    return GetStore().spm.isLinked;
}

bool IsSsLinked() {
    EnsureLoaded();
    std::lock_guard<std::mutex> lock(GetStore().mutex);
    return GetStore().ss.isLinked;
}

LinkedGameInfo GetSpmLinkInfo() {
    EnsureLoaded();
    std::lock_guard<std::mutex> lock(GetStore().mutex);
    return GetStore().spm;
}

LinkedGameInfo GetSsLinkInfo() {
    EnsureLoaded();
    std::lock_guard<std::mutex> lock(GetStore().mutex);
    return GetStore().ss;
}

namespace {
std::string DescribeLinkError(LinkStatus status, bool isSpm) {
    switch (status) {
    case LINK_ENCRYPTED:
        return isSpm ? "Plain .iso/.wbfs images are encrypted and cannot be read. Convert to RVZ in Dolphin first (right-click -> Convert File -> RVZ)."
                     : "Encrypted 3DS images cannot be read. Use a decrypted .3ds/.cci/.cia or extracted RomFS folder.";
    case LINK_WRONG_FORMAT:
        return isSpm ? "Choose a Dolphin-extracted folder (with files/ and sys/) or an .rvz/.wia image."
                     : "Choose a Sticker Star RomFS folder or a .3ds/.cci/.cia/.ncch file.";
    case LINK_WRONG_GAME:
        return isSpm ? "That file or folder does not appear to be Super Paper Mario."
                     : "That file or folder does not appear to be Paper Mario: Sticker Star.";
    case LINK_UNSUPPORTED_COMPRESSION:
        return "Unsupported disc compression format. Convert to RVZ (Zstandard) in Dolphin.";
    case LINK_DAMAGED:
        return "That file appears damaged or incomplete.";
    default:
        return "That file or folder could not be read.";
    }
}
}  // namespace

bool LinkSpmPath(const std::string& path, std::string* outError) {
    EnsureLoaded();
    LinkedGameInfo info;
    const LinkStatus status = ProbeSpmPath(path, &info);
    if (status != LINK_OK) {
        if (outError != nullptr) *outError = DescribeLinkError(status, true);
        return false;
    }
    {
        std::lock_guard<std::mutex> lock(GetStore().mutex);
        GetStore().spm = info;
    }
    if (!SaveLinks()) {
        if (outError != nullptr) *outError = "Could not save the linked game path.";
        return false;
    }
    return true;
}

void UnlinkSpm() {
    EnsureLoaded();
    {
        std::lock_guard<std::mutex> lock(GetStore().mutex);
        GetStore().spm = LinkedGameInfo{};
    }
    SaveLinks();
}

bool LinkSsPath(const std::string& path, std::string* outError) {
    EnsureLoaded();
    LinkedGameInfo info;
    const LinkStatus status = ProbeSsPath(path, &info);
    if (status != LINK_OK) {
        if (outError != nullptr) *outError = DescribeLinkError(status, false);
        return false;
    }
    {
        std::lock_guard<std::mutex> lock(GetStore().mutex);
        GetStore().ss = info;
    }
    if (!SaveLinks()) {
        if (outError != nullptr) *outError = "Could not save the linked game path.";
        return false;
    }
    return true;
}

void UnlinkSs() {
    EnsureLoaded();
    {
        std::lock_guard<std::mutex> lock(GetStore().mutex);
        GetStore().ss = LinkedGameInfo{};
    }
    SaveLinks();
}

void StartSpmPick(bool folder) { StartPickJob(PICK_SPM, folder); }
void StartSsPick(bool folder) { StartPickJob(PICK_SS, folder); }

void OpenSpmLinkPage() {
    shared::Page page;
    page.text = [] {
        return shared::GetText("SPM_GUESTS_SPM_LINK_TEXT", {features::ToWide(FormatLinkSummary(GetSpmLinkInfo()))});
    };
    page.rows = [] {
        return std::vector<shared::Row>{
            {shared::GetText("SPM_GUESTS_PICK_FILE"), [] { StartSpmPick(false); }},
            {shared::GetText("SPM_GUESTS_PICK_FOLDER"), [] { StartSpmPick(true); }},
            {shared::GetText("SPM_GUESTS_AUTO_FIND"), [] { OpenScanResultsPage(PICK_SPM); }},
            {shared::GetText("SPM_GUESTS_UNLINK"), [] { UnlinkGame(PICK_SPM); }},
        };
    };
    shared::OpenPage(page);
}

void OpenSsLinkPage() {
    shared::Page page;
    page.text = [] {
        return shared::GetText("SPM_GUESTS_SS_LINK_TEXT", {features::ToWide(FormatLinkSummary(GetSsLinkInfo()))});
    };
    page.rows = [] {
        return std::vector<shared::Row>{
            {shared::GetText("SPM_GUESTS_PICK_FILE"), [] { StartSsPick(false); }},
            {shared::GetText("SPM_GUESTS_PICK_FOLDER"), [] { StartSsPick(true); }},
            {shared::GetText("SPM_GUESTS_AUTO_FIND"), [] { OpenScanResultsPage(PICK_SS); }},
            {shared::GetText("SPM_GUESTS_UNLINK"), [] { UnlinkGame(PICK_SS); }},
        };
    };
    shared::OpenPage(page);
}

void OpenLinkHubPage() {
    shared::Page page;
    page.text = [] {
        const std::string pm64 = IsPm64Linked() ? shared::ToUtf8(shared::GetText("SPM_GUESTS_LINKED",
                                                                                 {features::ToWide(GetPm64ReleaseName())}))
                                                : shared::ToUtf8(shared::GetText("SPM_GUESTS_NOT_LINKED"));
        return shared::GetText("SPM_GUESTS_HUB_TEXT",
                               {features::ToWide(pm64), features::ToWide(FormatLinkSummary(GetSpmLinkInfo())),
                                features::ToWide(FormatLinkSummary(GetSsLinkInfo()))});
    };
    page.rows = [] {
        return std::vector<shared::Row>{
            {shared::GetText("SPM_GUESTS_SPM_LINK"), OpenSpmLinkPage},
            {shared::GetText("SPM_GUESTS_SS_LINK"), OpenSsLinkPage},
            {shared::GetText("SPM_GUESTS_SPM_BOSSES_HUB"), [] { features::PressButton("spm_guests.spm_bosses_hub"); }},
            {shared::GetText("SPM_GUESTS_SS_THINGS_SHOP"), [] { features::PressButton("spm_guests.ss_things_shop"); }},
        };
    };
    shared::OpenPage(page);
}

void RegisterGuests(pcc::guests::Registry* registry) {
    if (registry == nullptr) return;
    registry->isLinkedGamePresent = [](pcc::guests::SourceGame source) {
        switch (source) {
        case pcc::guests::SOURCE_PM64: return IsPm64Linked();
        case pcc::guests::SOURCE_SPM: return IsSpmLinked();
        case pcc::guests::SOURCE_STICKER_STAR: return IsSsLinked();
        default: return false;
        }
    };
    registry->entries.push_back({"spm_pixls", "Pixls (12)", pcc::guests::SOURCE_SPM, IsSpmLinked(),
                                 pce_GetOption("spm_guests.pixls") != 0});
    registry->entries.push_back({"spm_bosses", "SPM Bosses (8)", pcc::guests::SOURCE_SPM, IsSpmLinked(),
                                 pce_GetOption("spm_guests.spm_bosses") != 0});
    registry->entries.push_back({"spm_foes", "SPM Foes", pcc::guests::SOURCE_SPM, IsSpmLinked(),
                                 pce_GetOption("spm_guests.spm_foes") != 0});
    registry->entries.push_back({"ss_kersti", "Kersti", pcc::guests::SOURCE_STICKER_STAR, IsSsLinked(),
                                 pce_GetOption("spm_guests.ss_kersti") != 0});
    registry->entries.push_back({"ss_bosses", "Royal Sticker Bosses (8)", pcc::guests::SOURCE_STICKER_STAR, IsSsLinked(),
                                 pce_GetOption("spm_guests.ss_bosses") != 0});
    registry->entries.push_back({"ss_things", "Sticker Star Things (11)", pcc::guests::SOURCE_STICKER_STAR, IsSsLinked(),
                                 pce_GetOption("spm_guests.ss_things") != 0});
}

}  // namespace spm_guests
}  // namespace pce
