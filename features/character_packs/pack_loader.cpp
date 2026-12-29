#include "pack_loader.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>

#include "encore/features.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "hud/hud.h"
#include "linked_tex.h"
#include "mods/pictures.h"
#include "shared/desktop.h"
#include "shared/shared.h"

namespace pce {
namespace character_packs {
namespace {

namespace stdfs = std::filesystem;

constexpr char CHOICE_FILE[] = "character_packs_choice.txt";
constexpr u32 FORMAT_RGBA8 = 0x0b;
constexpr u32 MAX_SHEET_SIDE = 4096;
constexpr size_t MAX_SHEET_BYTES = 64u << 20;

struct PackStore {
    std::mutex mutex;
    bool initialized = false;
    std::string activeId;
    std::vector<std::string> extraFolders;
    std::vector<CharacterPack> packs;
    u64 nextCacheId = 1;
};

PackStore& GetStore() {
    static PackStore s_Store;
    return s_Store;
}

std::atomic<bool> s_IsPickingFolder{false};
float s_AnimClock = 0.0f;

std::string Trim(std::string s) {
    while (!s.empty() && isspace(static_cast<unsigned char>(s.front()))) s.erase(s.begin());
    while (!s.empty() && isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    return s;
}

std::string ToLower(std::string s) {
    for (char& c : s) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    return s;
}

bool IsValidId(const std::string& id) {
    if (id.empty() || id.size() > 64) return false;
    for (unsigned char c : id) {
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-')) {
            return false;
        }
    }
    return true;
}

bool IsSafeRelativePath(const std::string& rel) {
    if (rel.empty() || rel.size() > 260) return false;
    if (rel[0] == '/' || rel[0] == '\\') return false;
    if (rel.size() >= 2 && isalpha(static_cast<unsigned char>(rel[0])) && rel[1] == ':') return false;
    std::string norm = rel;
    for (char& c : norm) {
        if (c == '\\') c = '/';
    }
    size_t pos = 0;
    while (pos <= norm.size()) {
        size_t slash = norm.find('/', pos);
        if (slash == std::string::npos) slash = norm.size();
        const std::string part = norm.substr(pos, slash - pos);
        if (part == "..") return false;
        if (slash == norm.size()) break;
        pos = slash + 1;
    }
    return true;
}

bool IsValidBase(const std::string& base) {
    static const char* const kBases[] = {
        "mario", "luigi", "peach", "bowser",
        "goombella", "koops", "flurrie", "yoshi", "vivian", "bobbery", "mowz",
    };
    const std::string b = ToLower(base);
    for (const char* valid : kBases) {
        if (b == valid) return true;
    }
    return false;
}

bool SliceSheetFrames(const stdfs::path& pngPath, CharacterPack* pack, u64* nextCacheId) {
    mods::Picture picture;
    if (!mods::ReadPicture(pngPath, &picture)) {
        pack->error = "PNG sheet could not be decoded";
        return false;
    }
    if (picture.channels != FORMAT_RGBA8 || picture.levels.empty()) {
        pack->error = "Sheet must be a valid RGBA PNG";
        return false;
    }
    if (picture.width == 0 || picture.height == 0 || picture.width > MAX_SHEET_SIDE || picture.height > MAX_SHEET_SIDE) {
        pack->error = "Sheet dimensions out of range (max 4096x4096)";
        return false;
    }
    const std::vector<u8>& src = picture.levels[0];
    const size_t expected = static_cast<size_t>(picture.width) * picture.height * 4;
    if (src.size() < expected || expected > MAX_SHEET_BYTES) {
        pack->error = "Decoded sheet buffer exceeds safety limits";
        return false;
    }

    const int fw = pack->frameWidth > 0 ? std::min<int>(pack->frameWidth, static_cast<int>(picture.width))
                                        : static_cast<int>(picture.width);
    const int fh = pack->frameHeight > 0 ? std::min<int>(pack->frameHeight, static_cast<int>(picture.height))
                                         : static_cast<int>(picture.height);
    if (fw <= 0 || fh <= 0) {
        pack->error = "Invalid frame dimensions";
        return false;
    }
    const int cols = std::max(1, static_cast<int>(picture.width) / fw);
    const int rows = std::max(1, static_cast<int>(picture.height) / fh);
    const int maxFrames = std::min(cols * rows, 64);
    const int wantedFrames = pack->frameCount > 0 ? std::min(pack->frameCount, maxFrames) : maxFrames;

    pack->frames.clear();
    for (int f = 0; f < wantedFrames; f++) {
        const int col = f % cols;
        const int row = f / cols;
        std::shared_ptr<std::vector<u8>> frameData = std::make_shared<std::vector<u8>>(static_cast<size_t>(fw) * fh * 4);
        for (int y = 0; y < fh; y++) {
            const size_t srcOffset = (static_cast<size_t>(row * fh + y) * picture.width + col * fw) * 4;
            const size_t dstOffset = static_cast<size_t>(y) * fw * 4;
            memcpy(frameData->data() + dstOffset, src.data() + srcOffset, static_cast<size_t>(fw) * 4);
        }
        PackFrame frame;
        frame.width = fw;
        frame.height = fh;
        frame.cacheId = (*nextCacheId)++;
        frame.rgba = std::move(frameData);
        pack->frames.push_back(std::move(frame));
    }
    return !pack->frames.empty();
}

CharacterPack ParsePackDirectory(const stdfs::path& dir, u64* nextCacheId) {
    CharacterPack pack;
    pack.folderPath = dir.u8string();
    pack.id = ToLower(dir.filename().u8string());
    pack.name = dir.filename().u8string();
    pack.base = "mario";

    std::error_code ec;
    stdfs::path manifest = dir / "pack.ini";
    const bool isIni = stdfs::is_regular_file(manifest, ec);
    if (!isIni) {
        manifest = dir / "character.txt";
        if (!stdfs::is_regular_file(manifest, ec)) {
            pack.error = "Missing pack.ini or character.txt";
            return pack;
        }
    }

    std::ifstream file(manifest);
    if (!file) {
        pack.error = "Could not open manifest file";
        return pack;
    }
    std::string line;
    std::string section;
    std::string format;
    while (std::getline(file, line)) {
        line = Trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        if (line.front() == '[' && line.back() == ']') {
            section = ToLower(Trim(line.substr(1, line.size() - 2)));
            continue;
        }
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = ToLower(Trim(line.substr(0, eq)));
        const std::string val = Trim(line.substr(eq + 1));

        if (key == "format") format = val;
        else if (key == "id") pack.id = ToLower(val);
        else if (key == "name") pack.name = val;
        else if (key == "author") pack.author = val;
        else if (key == "version") pack.version = val;
        else if (key == "description") pack.description = val;
        else if (key == "base") pack.base = ToLower(val);
        else if (key == "sheet" || key == "hud_face" || key == "portrait" || key == "sprite") pack.sheetRelPath = val;
        else if (key == "frame_width" || key == "cell_width") pack.frameWidth = atoi(val.c_str());
        else if (key == "frame_height" || key == "cell_height") pack.frameHeight = atoi(val.c_str());
        else if (key == "frame_count" || key == "frames") pack.frameCount = atoi(val.c_str());
        else if (key == "fps") pack.fps = static_cast<float>(atof(val.c_str()));
        else if (key == "smooth") pack.smooth = (val == "1" || ToLower(val) == "true" || ToLower(val) == "yes");
        (void)section;
    }

    if (!format.empty() && format != "1") {
        pack.error = "Unsupported pack format version: " + format;
        return pack;
    }
    if (!IsValidId(pack.id)) {
        pack.error = "Invalid pack id (use lowercase letters, digits, ., _, -)";
        return pack;
    }
    if (!IsValidBase(pack.base)) {
        pack.error = "Invalid base character: " + pack.base;
        return pack;
    }
    if (pack.fps <= 0.0f || pack.fps > 60.0f) {
        pack.fps = 6.0f;
    }

    // Locate a PNG sprite sheet or face portrait inside the pack directory.
    stdfs::path sheetPath;
    if (!pack.sheetRelPath.empty()) {
        if (!IsSafeRelativePath(pack.sheetRelPath)) {
            pack.error = "Sheet path leaves the pack folder";
            return pack;
        }
        sheetPath = dir / stdfs::u8path(pack.sheetRelPath);
    } else {
        static const char* const kDefaults[] = {"sheet.png", "faces/hud.png", "faces/head.png", "portrait.png"};
        for (const char* candidate : kDefaults) {
            const stdfs::path tryPath = dir / stdfs::u8path(candidate);
            if (stdfs::is_regular_file(tryPath, ec)) {
                pack.sheetRelPath = candidate;
                sheetPath = tryPath;
                break;
            }
        }
    }

    if (!sheetPath.empty() && stdfs::is_regular_file(sheetPath, ec)) {
        if (!SliceSheetFrames(sheetPath, &pack, nextCacheId)) {
            return pack;
        }
    } else if (!pack.sheetRelPath.empty()) {
        pack.error = "Declared PNG sheet not found: " + pack.sheetRelPath;
        return pack;
    }

    pack.isLoaded = true;
    return pack;
}

void LoadChoiceLocked(PackStore* store) {
    const std::vector<std::string> lines = shared::ReadLines(shared::GetSaveFolder() / CHOICE_FILE);
    store->activeId = "";
    store->extraFolders.clear();
    for (const std::string& line : lines) {
        if (line.compare(0, 7, "active=") == 0) {
            store->activeId = line.substr(7);
        } else if (line.compare(0, 6, "extra=") == 0) {
            const std::string folder = line.substr(6);
            if (!folder.empty()) store->extraFolders.push_back(folder);
        }
    }
}

void SaveChoiceLocked(const PackStore& store) {
    std::vector<std::string> lines = {"active=" + store.activeId};
    for (const std::string& extra : store.extraFolders) {
        lines.push_back("extra=" + extra);
    }
    shared::WriteLines(shared::GetSaveFolder() / CHOICE_FILE, lines);
}

void EnsureInitialized() {
    PackStore& store = GetStore();
    bool needScan = false;
    {
        std::lock_guard<std::mutex> lock(store.mutex);
        if (!store.initialized) {
            store.initialized = true;
            LoadChoiceLocked(&store);
            needScan = true;
        }
    }
    if (needScan) {
        RescanPacks();
    }
}

void UpdatePacks() {
    s_AnimClock += 1.0f / 60.0f;
    if (s_AnimClock > 3600.0f) s_AnimClock = 0.0f;

    if (!s_IsPickingFolder.load()) return;
    std::string chosen;
    if (!shared::TakeFolderChoice(&chosen)) return;
    s_IsPickingFolder = false;
    if (chosen.empty()) return;

    PackStore& store = GetStore();
    u64 cacheIdCopy = 1;
    {
        std::lock_guard<std::mutex> lock(store.mutex);
        cacheIdCopy = store.nextCacheId;
    }
    CharacterPack parsed = ParsePackDirectory(stdfs::u8path(chosen), &cacheIdCopy);
    if (!parsed.isLoaded) {
        shared::OpenMessage(shared::GetText("CHARACTER_PACKS_IMPORT_FAIL", {features::ToWide(parsed.error)}));
        return;
    }
    {
        std::lock_guard<std::mutex> lock(store.mutex);
        store.nextCacheId = cacheIdCopy;
        if (std::find(store.extraFolders.begin(), store.extraFolders.end(), chosen) == store.extraFolders.end()) {
            store.extraFolders.push_back(chosen);
        }
        store.activeId = parsed.id;
        SaveChoiceLocked(store);
    }
    RescanPacks();
    shared::ShowNotice(shared::GetText("CHARACTER_PACKS_IMPORT_OK", {features::ToWide(parsed.name)}));
}

void PaintPackPortrait(hud::Canvas& canvas) {
    if (!hud::IsInGame() || pce_GetOption("character_packs.enabled") == 0 ||
        pce_GetOption("character_packs.show_hud_preview") == 0) {
        return;
    }
    EnsureInitialized();
    PackFrame frame;
    std::string name;
    bool smooth = false;
    {
        std::lock_guard<std::mutex> lock(GetStore().mutex);
        if (GetStore().activeId.empty()) return;
        for (const CharacterPack& pack : GetStore().packs) {
            if (pack.isLoaded && pack.id == GetStore().activeId && !pack.frames.empty()) {
                const size_t idx = static_cast<size_t>(floorf(s_AnimClock * pack.fps)) % pack.frames.size();
                frame = pack.frames[idx];
                name = pack.name;
                smooth = pack.smooth;
                break;
            }
        }
    }
    if (!frame.rgba || frame.width <= 0 || frame.height <= 0) return;

    const float boxSize = 84.0f;
    const float x = 1806.0f;
    const float y = 96.0f;
    canvas.box(x - 6.0f, y - 6.0f, boxSize + 12.0f, boxSize + 36.0f, 10.0f, hud::DARK, hud::YELLOW, 2.5f);
    hud::ImageStyle style;
    style.smooth = smooth;
    style.flipX = false;
    style.tint = hud::WHITE;
    style.cacheId = frame.cacheId;
    canvas.image(x, y, boxSize, boxSize, frame.width, frame.height, frame.rgba, style);
    canvas.text(x + boxSize * 0.5f, y + boxSize + 4.0f,
                shared::GetText("CHARACTER_PACKS_HUD_TAG", {features::ToWide(name)}),
                {.size = 16.0f, .color = hud::WHITE, .align = hud::ALIGN_CENTER, .maxWidth = boxSize + 8.0f});
}

void OnRescanButton() {
    RescanPacks();
    RescanLinkedTex();
    shared::ShowNotice(shared::GetText("CHARACTER_PACKS_RESCAN_DONE",
                                       {features::ToWide(std::to_string(GetLoadedPackCount())),
                                        features::ToWide(std::to_string(GetLinkedTexCount()))}));
}

hud::Updater s_PackUpdater(UpdatePacks);
hud::Painter s_PackPainter(PaintPackPortrait);
features::OnButton s_ChooseButton("character_packs.choose", OpenChoosePackPage);
features::OnButton s_ImportButton("character_packs.import_folder", StartImportPackFolder);
features::OnButton s_RescanButton("character_packs.rescan", OnRescanButton);

}  // namespace

void RescanPacks() {
    PackStore& store = GetStore();
    std::vector<std::string> extras;
    u64 cacheId = 1;
    {
        std::lock_guard<std::mutex> lock(store.mutex);
        if (!store.initialized) {
            store.initialized = true;
            LoadChoiceLocked(&store);
        }
        extras = store.extraFolders;
        cacheId = store.nextCacheId;
    }

    std::vector<stdfs::path> roots = {shared::GetSaveFolder() / "character_packs", shared::GetSaveFolder() / "mods"};
    std::vector<CharacterPack> found;
    std::error_code ec;

    for (const stdfs::path& root : roots) {
        if (!stdfs::is_directory(root, ec)) continue;
        for (stdfs::directory_iterator it(root, stdfs::directory_options::skip_permission_denied, ec), end;
             !ec && it != end && found.size() < 64; it.increment(ec)) {
            if (!it->is_directory(ec)) continue;
            const std::string base = it->path().filename().u8string();
            if (base.empty() || base[0] == '.') continue;
            if (stdfs::is_regular_file(it->path() / "pack.ini", ec) ||
                stdfs::is_regular_file(it->path() / "character.txt", ec)) {
                found.push_back(ParsePackDirectory(it->path(), &cacheId));
            }
        }
    }
    for (const std::string& extra : extras) {
        const stdfs::path p = stdfs::u8path(extra);
        if (stdfs::is_directory(p, ec)) {
            found.push_back(ParsePackDirectory(p, &cacheId));
        }
    }

    std::lock_guard<std::mutex> lock(store.mutex);
    store.nextCacheId = cacheId;
    store.packs = std::move(found);
}

int GetPackCount() {
    EnsureInitialized();
    std::lock_guard<std::mutex> lock(GetStore().mutex);
    return static_cast<int>(GetStore().packs.size());
}

int GetLoadedPackCount() {
    EnsureInitialized();
    std::lock_guard<std::mutex> lock(GetStore().mutex);
    int n = 0;
    for (const CharacterPack& p : GetStore().packs) {
        if (p.isLoaded) n++;
    }
    return n;
}

bool IsPackActive() {
    if (pce_GetOption("character_packs.enabled") == 0) return false;
    EnsureInitialized();
    std::lock_guard<std::mutex> lock(GetStore().mutex);
    if (GetStore().activeId.empty()) return false;
    for (const CharacterPack& p : GetStore().packs) {
        if (p.isLoaded && p.id == GetStore().activeId) return true;
    }
    return false;
}

std::string GetActivePackId() {
    EnsureInitialized();
    std::lock_guard<std::mutex> lock(GetStore().mutex);
    return GetStore().activeId;
}

std::string GetActivePackName() {
    EnsureInitialized();
    std::lock_guard<std::mutex> lock(GetStore().mutex);
    for (const CharacterPack& p : GetStore().packs) {
        if (p.isLoaded && p.id == GetStore().activeId) return p.name;
    }
    return "";
}

std::string GetActivePackBase() {
    EnsureInitialized();
    std::lock_guard<std::mutex> lock(GetStore().mutex);
    for (const CharacterPack& p : GetStore().packs) {
        if (p.isLoaded && p.id == GetStore().activeId) return p.base;
    }
    return "";
}

bool SelectPack(const std::string& id) {
    EnsureInitialized();
    {
        std::lock_guard<std::mutex> lock(GetStore().mutex);
        GetStore().activeId = id;
        SaveChoiceLocked(GetStore());
    }
    return true;
}

void OpenChoosePackPage() {
    EnsureInitialized();
    shared::Page page;
    page.text = [] {
        std::lock_guard<std::mutex> lock(GetStore().mutex);
        if (GetStore().packs.empty()) {
            return shared::GetText("CHARACTER_PACKS_EMPTY");
        }
        int ok = 0, bad = 0;
        std::string activeName = "None";
        for (const CharacterPack& p : GetStore().packs) {
            if (p.isLoaded) ok++;
            else bad++;
            if (p.isLoaded && p.id == GetStore().activeId) activeName = p.name;
        }
        return shared::GetText("CHARACTER_PACKS_HEADER",
                               {features::ToWide(activeName), features::ToWide(std::to_string(ok)),
                                features::ToWide(std::to_string(bad))});
    };
    page.rows = [] {
        std::vector<shared::Row> rows;
        rows.push_back({shared::GetText("CHARACTER_PACKS_NONE"), [] {
            SelectPack("");
            shared::ShowNotice(shared::GetText("CHARACTER_PACKS_CLEARED"));
            shared::ClosePage();
        }});
        std::vector<CharacterPack> copy;
        {
            std::lock_guard<std::mutex> lock(GetStore().mutex);
            copy = GetStore().packs;
        }
        for (const CharacterPack& p : copy) {
            if (p.isLoaded) {
                const std::string id = p.id;
                const std::string name = p.name;
                rows.push_back({shared::GetText("CHARACTER_PACKS_ROW_OK",
                                                {features::ToWide(p.name), features::ToWide(p.base)}),
                                [id, name] {
                                    SelectPack(id);
                                    shared::ShowNotice(shared::GetText("CHARACTER_PACKS_PICKED", {features::ToWide(name)}));
                                    shared::ClosePage();
                                }});
            } else {
                const std::string name = p.name;
                const std::string err = p.error;
                rows.push_back({shared::GetText("CHARACTER_PACKS_ROW_BAD",
                                                {features::ToWide(p.name), features::ToWide(p.error)}),
                                [name, err] {
                                    shared::OpenMessage(shared::GetText("CHARACTER_PACKS_BAD_DETAIL",
                                                                        {features::ToWide(name), features::ToWide(err)}));
                                }});
            }
        }
        return rows;
    };
    shared::OpenPage(page);
}

void StartImportPackFolder() {
    if (!shared::CanChooseFolder()) {
        shared::OpenMessage(shared::GetText("CHARACTER_PACKS_PICK_NONE"));
        return;
    }
    bool expected = false;
    if (!s_IsPickingFolder.compare_exchange_strong(expected, true)) {
        shared::OpenMessage(shared::GetText("CHARACTER_PACKS_PICK_BUSY"));
        return;
    }
    if (!shared::StartFolderChoice(shared::ToUtf8(shared::GetText("CHARACTER_PACKS_PICK_TITLE")))) {
        s_IsPickingFolder = false;
        shared::OpenMessage(shared::GetText("CHARACTER_PACKS_PICK_BUSY"));
    }
}

}  // namespace character_packs
}  // namespace pce
