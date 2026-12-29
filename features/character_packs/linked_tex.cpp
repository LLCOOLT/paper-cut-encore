#include "linked_tex.h"

#include <ctype.h>

#include <algorithm>
#include <filesystem>
#include <mutex>
#include <set>

#include "encore/features.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "shared/shared.h"
#include "spm_guests/game_link.h"

namespace pce {
namespace character_packs {
namespace {

namespace stdfs = std::filesystem;

constexpr char TEX_OFF_FILE[] = "character_packs_tex_off.txt";
const char* const kGameDirs[TEX_GAME_COUNT] = {"pm64", "spm", "ss"};
const char* const kGameLabels[TEX_GAME_COUNT] = {"PM64", "SPM", "Sticker Star"};

struct TexStore {
    std::mutex mutex;
    bool initialized = false;
    std::vector<LinkedTexPack> packs;
    std::set<std::string> disabledKeys;  // "<game>/<name>"
};

TexStore& GetTexStore() {
    static TexStore s_Store;
    return s_Store;
}

std::string ToLower(std::string s) {
    for (char& c : s) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string PackKey(TexGame game, const std::string& name) {
    return std::string(kGameDirs[game]) + "/" + name;
}

void LoadDisabledLocked(TexStore* store) {
    store->disabledKeys.clear();
    const std::vector<std::string> lines = shared::ReadLines(shared::GetSaveFolder() / TEX_OFF_FILE);
    for (const std::string& line : lines) {
        if (!line.empty() && line[0] != '#') {
            store->disabledKeys.insert(line);
        }
    }
}

void SaveDisabledLocked(const TexStore& store) {
    std::vector<std::string> lines = {"# Disabled linked-game texture packs (<game>/<pack>)"};
    for (const std::string& key : store.disabledKeys) {
        lines.push_back(key);
    }
    shared::WriteLines(shared::GetSaveFolder() / TEX_OFF_FILE, lines);
}

void EnsureTexInitialized() {
    TexStore& store = GetTexStore();
    bool needScan = false;
    {
        std::lock_guard<std::mutex> lock(store.mutex);
        if (!store.initialized) {
            store.initialized = true;
            LoadDisabledLocked(&store);
            needScan = true;
        }
    }
    if (needScan) {
        RescanLinkedTex();
    }
}

void TogglePack(size_t index) {
    std::lock_guard<std::mutex> lock(GetTexStore().mutex);
    if (index >= GetTexStore().packs.size()) return;
    LinkedTexPack& pack = GetTexStore().packs[index];
    pack.enabled = !pack.enabled;
    const std::string key = PackKey(pack.game, pack.name);
    if (pack.enabled) GetTexStore().disabledKeys.erase(key);
    else GetTexStore().disabledKeys.insert(key);
    SaveDisabledLocked(GetTexStore());
}

features::OnButton s_TexListButton("character_packs.linked_tex_list", OpenLinkedTexPage);

}  // namespace

void RescanLinkedTex() {
    TexStore& store = GetTexStore();
    std::set<std::string> disabled;
    {
        std::lock_guard<std::mutex> lock(store.mutex);
        if (!store.initialized) {
            store.initialized = true;
            LoadDisabledLocked(&store);
        }
        disabled = store.disabledKeys;
    }

    std::vector<LinkedTexPack> found;
    std::error_code ec;
    const stdfs::path base = shared::GetSaveFolder() / "textures";
    for (int g = 0; g < TEX_GAME_COUNT; g++) {
        const stdfs::path gameDir = base / kGameDirs[g];
        if (!stdfs::is_directory(gameDir, ec)) continue;
        for (stdfs::directory_iterator it(gameDir, stdfs::directory_options::skip_permission_denied, ec), end;
             !ec && it != end && found.size() < 256; it.increment(ec)) {
            const std::string name = it->path().filename().u8string();
            if (name.empty() || name[0] == '.') continue;
            const bool isDir = it->is_directory(ec);
            const bool isZip = it->is_regular_file(ec) && ToLower(it->path().extension().u8string()) == ".zip";
            if (!isDir && !isZip) continue;
            LinkedTexPack pack;
            pack.game = static_cast<TexGame>(g);
            pack.name = name;
            pack.path = it->path().u8string();
            pack.isZip = isZip;
            pack.enabled = disabled.count(PackKey(pack.game, pack.name)) == 0;
            found.push_back(std::move(pack));
        }
    }

    std::sort(found.begin(), found.end(), [](const LinkedTexPack& a, const LinkedTexPack& b) {
        if (a.game != b.game) return a.game < b.game;
        return ToLower(a.name) < ToLower(b.name);
    });

    std::lock_guard<std::mutex> lock(store.mutex);
    store.packs = std::move(found);
}

int GetLinkedTexCount() {
    EnsureTexInitialized();
    std::lock_guard<std::mutex> lock(GetTexStore().mutex);
    return static_cast<int>(GetTexStore().packs.size());
}

int GetEnabledTexCount(TexGame game) {
    if (pce_GetOption("character_packs.linked_tex") == 0) {
        return 0;
    }
    EnsureTexInitialized();
    std::lock_guard<std::mutex> lock(GetTexStore().mutex);
    int n = 0;
    for (const LinkedTexPack& p : GetTexStore().packs) {
        if (p.game == game && p.enabled) n++;
    }
    return n;
}

std::vector<LinkedTexPack> GetLinkedTexPacks() {
    EnsureTexInitialized();
    std::lock_guard<std::mutex> lock(GetTexStore().mutex);
    return GetTexStore().packs;
}

void OpenLinkedTexPage() {
    RescanLinkedTex();
    shared::Page page;
    page.text = [] {
        const std::u16string linked = shared::GetText("CHARACTER_PACKS_TEX_LINKED");
        const std::u16string unlinked = shared::GetText("CHARACTER_PACKS_TEX_UNLINKED");
        const int count = GetLinkedTexCount();
        if (count == 0) {
            return shared::GetText("CHARACTER_PACKS_TEX_EMPTY");
        }
        return shared::GetText("CHARACTER_PACKS_TEX_HEADER",
                               {spm_guests::IsPm64Linked() ? linked : unlinked,
                                spm_guests::IsSpmLinked() ? linked : unlinked,
                                spm_guests::IsSsLinked() ? linked : unlinked,
                                features::ToWide(std::to_string(count))});
    };
    page.rows = [] {
        std::vector<shared::Row> rows;
        const std::vector<LinkedTexPack> packs = GetLinkedTexPacks();
        for (size_t i = 0; i < packs.size(); i++) {
            const LinkedTexPack& p = packs[i];
            const std::u16string state = shared::GetText(p.enabled ? "CHARACTER_PACKS_TEX_ON" : "CHARACTER_PACKS_TEX_OFF");
            rows.push_back({shared::GetText("CHARACTER_PACKS_TEX_ROW",
                                            {state, features::ToWide(kGameLabels[p.game]), features::ToWide(p.name)}),
                            [i] { TogglePack(i); }});
        }
        return rows;
    };
    shared::OpenPage(page);
}

}  // namespace character_packs
}  // namespace pce
