#include "mapper.h"

#include <ctype.h>
#include <string.h>

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <vector>

#include "disc_audio.h"
#include "encore/features.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "pouch/pouch.h"
#include "shared/desktop.h"
#include "shared/shared.h"
#include "soundtrack/soundtrack.h"

namespace pce {
namespace other_soundtracks {
namespace {

namespace stdfs = std::filesystem;

constexpr char PLACES_FILE[] = "other_soundtracks_places.txt";
constexpr char FOLDERS_FILE[] = "other_soundtracks_folders.txt";
constexpr char CODE_PREFIX[] = "OST1:";

struct AreaDef {
    const char* code;
    const char* label;
};

const AreaDef kAreas[] = {
    {"gor", "Rogueport"},         {"tik", "Rogueport Underground"}, {"hei", "Petal Meadows"},
    {"nok", "Petalburg"},         {"gon", "Hooktail Castle"},   {"win", "Boggly Woods"},
    {"mri", "The Great Tree"},    {"tou", "Glitzville"},        {"usu", "Twilight Town"},
    {"gra", "Twilight Trail"},    {"jin", "Creepy Steeple"},    {"muj", "Keelhaul Key"},
    {"dou", "Pirate's Grotto"},   {"hom", "Riverside Station"}, {"rsh", "Excess Express"},
    {"pik", "Poshley Heights"},   {"bom", "Fahr Outpost"},      {"moo", "The Moon"},
    {"aji", "X-Naut Fortress"},   {"las", "Palace of Shadow"},  {"jon", "Pit of 100 Trials"},
};
constexpr int AREA_COUNT = static_cast<int>(sizeof(kAreas) / sizeof(kAreas[0]));

const char* const kSourceFolders[] = {"", "color_splash", "origami_king", "sticker_star"};
const char* const kSourceNames[] = {"Off", "Color Splash", "The Origami King", "Sticker Star"};

struct MapperStore {
    std::mutex mutex;
    bool initialized = false;
    std::atomic<int> scannedSource{-1};
    std::map<std::string, std::string> exactMap;     // lowercase track stem -> full path
    std::vector<std::string> fieldPool;
    std::vector<std::string> battlePool;
    std::map<std::string, std::string> placeChoices; // area code -> "" (game's own) or file path / stem
};

MapperStore& GetStore() {
    static MapperStore s_Store;
    return s_Store;
}

std::atomic<bool> s_IsPickingDiscFolder{false};
bool s_HooksArmed = false;

std::string ToLower(std::string s) {
    for (char& c : s) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string Trim(std::string s) {
    while (!s.empty() && isspace(static_cast<unsigned char>(s.front()))) s.erase(s.begin());
    while (!s.empty() && isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    return s;
}

bool IsSupportedAudioExt(const std::string& extLower) {
    static const char* const kExts[] = {".mp3", ".flac", ".wav", ".m4a", ".aac", ".ogg", ".opus",
                                        ".bfstm", ".bcstm", ".bwav", ".brstm", ".dsp", ".stm"};
    for (const char* valid : kExts) {
        if (extLower == valid) return true;
    }
    return false;
}

bool IsBattleName(const std::string& lowerPath) {
    return lowerPath.find("battle") != std::string::npos || lowerPath.find("boss") != std::string::npos ||
           lowerPath.find("_btl") != std::string::npos || lowerPath.find("/btl") != std::string::npos ||
           lowerPath.find("fight") != std::string::npos;
}

uint32_t HashFnv1a(const std::string& text) {
    uint32_t hash = 2166136261u;
    for (unsigned char c : text) {
        hash = (hash ^ c) * 16777619u;
    }
    return hash;
}

std::string ExtractStemLower(const std::string& stream) {
    const size_t slash = stream.find_last_of("/\\");
    std::string name = slash == std::string::npos ? stream : stream.substr(slash + 1);
    const size_t dot = name.find('.');
    if (dot != std::string::npos) name.resize(dot);
    name = ToLower(name);
    const std::string opusSuffix = "_opus";
    if (name.size() > opusSuffix.size() &&
        name.compare(name.size() - opusSuffix.size(), opusSuffix.size(), opusSuffix) == 0) {
        name.resize(name.size() - opusSuffix.size());
    }
    return name;
}

std::string CurrentAreaCode() {
    if (pouch::g_PouchData == nullptr || pouch::g_PouchData->mapName.size() < 3) return "";
    return ToLower(pouch::g_PouchData->mapName.substr(0, 3));
}

void LoadPlacesLocked(MapperStore* store) {
    store->placeChoices.clear();
    const std::vector<std::string> lines = shared::ReadLines(shared::GetSaveFolder() / PLACES_FILE);
    for (const std::string& line : lines) {
        if (line.empty() || line[0] == '#') continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string area = ToLower(Trim(line.substr(0, eq)));
        const std::string target = Trim(line.substr(eq + 1));
        if (!area.empty()) {
            store->placeChoices[area] = target;
        }
    }
}

void SavePlacesLocked(const MapperStore& store) {
    std::vector<std::string> lines = {"# Paper Cut Encore per-place music overrides (<area>=<track|game>)"};
    for (const auto& kv : store.placeChoices) {
        lines.push_back(kv.first + "=" + kv.second);
    }
    shared::WriteLines(shared::GetSaveFolder() / PLACES_FILE, lines);
}

void WriteStarterTracksTxt(const stdfs::path& folder, const char* gameName) {
    const stdfs::path filePath = folder / "tracks.txt";
    std::error_code ec;
    if (stdfs::exists(filePath, ec)) return;
    stdfs::create_directories(folder, ec);
    std::ofstream out(filePath);
    if (!out) return;
    out << "# " << gameName << " soundtrack mapping for Paper Cut Encore\n"
        << "# Place files extracted from your own copy in this folder.\n"
        << "# Pair a track with a file like:\n"
        << "#   BGM_FLD_Plain_S1 = my_field_track.ogg\n"
        << "# Unmapped field/battle tracks pick deterministically from this folder.\n";
}

void EnsureInitialized() {
    MapperStore& store = GetStore();
    bool needScan = false;
    {
        std::lock_guard<std::mutex> lock(store.mutex);
        if (!store.initialized) {
            store.initialized = true;
            LoadPlacesLocked(&store);
            needScan = true;
        }
    }
    if (needScan) {
        RescanExternalSoundtracks();
    }
}

bool FindExternalMusic(const std::string& stream, audio::MusicReplacement* replacement) {
    return ResolveStream(stream, replacement);
}

void UpdateAudioHooksAndPicker() {
    const bool anyActive = pce_GetOption("other_soundtracks.source") != SOURCE_OFF ||
                           pce_GetOption("other_soundtracks.place_music") != 0 ||
                           pce_GetOption("other_soundtracks.gc_disc_music") != 0;
    if (anyActive && !s_HooksArmed) {
        s_HooksArmed = true;
        soundtrack::AddSource(FindExternalMusic);
    }

    const int src = pce_GetOption("other_soundtracks.source");
    if (src != GetStore().scannedSource) {
        RescanExternalSoundtracks();
    }

    if (!s_IsPickingDiscFolder.load()) return;
    std::string chosen;
    if (!shared::TakeFolderChoice(&chosen)) return;
    s_IsPickingDiscFolder = false;
    if (chosen.empty()) return;

    const int count = SetDiscFolder(chosen);
    if (count > 0) {
        shared::ShowNotice(shared::GetText("OTHER_SOUNDTRACKS_DISC_LINKED", {features::ToWide(std::to_string(count))}));
    } else {
        shared::OpenMessage(shared::GetText("OTHER_SOUNDTRACKS_DISC_EMPTY"));
    }
}

void CopyShareCode() {
    EnsureInitialized();
    std::string code = CODE_PREFIX;
    int count = 0;
    {
        std::lock_guard<std::mutex> lock(GetStore().mutex);
        for (const auto& kv : GetStore().placeChoices) {
            if (count > 0) code += ';';
            code += kv.first + "=" + kv.second;
            count++;
        }
    }
    if (count == 0) {
        shared::OpenMessage(shared::GetText("OTHER_SOUNDTRACKS_CODE_EMPTY"));
        return;
    }
    shared::SetClipboard(code);
    shared::ShowNotice(shared::GetText("OTHER_SOUNDTRACKS_CODE_COPIED", {features::ToWide(std::to_string(count))}));
}

void PasteShareCode() {
    const std::string clip = Trim(shared::GetClipboard());
    if (clip.compare(0, strlen(CODE_PREFIX), CODE_PREFIX) != 0) {
        shared::OpenMessage(shared::GetText("OTHER_SOUNDTRACKS_CODE_INVALID"));
        return;
    }
    EnsureInitialized();
    std::stringstream ss(clip.substr(strlen(CODE_PREFIX)));
    std::string entry;
    int applied = 0;
    {
        std::lock_guard<std::mutex> lock(GetStore().mutex);
        while (std::getline(ss, entry, ';')) {
            const size_t eq = entry.find('=');
            if (eq == std::string::npos) continue;
            const std::string area = ToLower(Trim(entry.substr(0, eq)));
            const std::string val = Trim(entry.substr(eq + 1));
            bool validArea = false;
            for (const AreaDef& def : kAreas) {
                if (area == def.code) {
                    validArea = true;
                    break;
                }
            }
            if (validArea && !val.empty()) {
                GetStore().placeChoices[area] = val;
                applied++;
            }
        }
        if (applied > 0) {
            SavePlacesLocked(GetStore());
        }
    }
    if (applied > 0) {
        shared::ShowNotice(shared::GetText("OTHER_SOUNDTRACKS_CODE_PASTED", {features::ToWide(std::to_string(applied))}));
    } else {
        shared::OpenMessage(shared::GetText("OTHER_SOUNDTRACKS_CODE_INVALID"));
    }
}

void OpenAreaPickerPage(int areaIndex) {
    const AreaDef& area = kAreas[areaIndex];
    shared::Page page;
    page.text = [area] { return features::ToWide(area.label); };
    page.rows = [area] {
        std::vector<shared::Row> rows;
        rows.push_back({shared::GetText("OTHER_SOUNDTRACKS_PLACE_DEFAULT"), [area] {
            std::lock_guard<std::mutex> lock(GetStore().mutex);
            GetStore().placeChoices.erase(area.code);
            SavePlacesLocked(GetStore());
            shared::ClosePage();
        }});
        rows.push_back({shared::GetText("OTHER_SOUNDTRACKS_PLACE_GAME"), [area] {
            std::lock_guard<std::mutex> lock(GetStore().mutex);
            GetStore().placeChoices[area.code] = "game";
            SavePlacesLocked(GetStore());
            shared::ClosePage();
        }});
        std::vector<std::string> choices;
        {
            std::lock_guard<std::mutex> lock(GetStore().mutex);
            choices = GetStore().fieldPool;
        }
        for (size_t i = 0; i < choices.size() && i < 24; i++) {
            const std::string path = choices[i];
            const std::string name = stdfs::u8path(path).stem().u8string();
            rows.push_back({features::ToWide(name), [area, path] {
                std::lock_guard<std::mutex> lock(GetStore().mutex);
                GetStore().placeChoices[area.code] = path;
                SavePlacesLocked(GetStore());
                shared::ClosePage();
            }});
        }
        return rows;
    };
    shared::OpenPage(page);
}

void OnRescanButton() {
    const int extCount = RescanExternalSoundtracks();
    const int discCount = RescanDiscFolder();
    shared::ShowNotice(shared::GetText("OTHER_SOUNDTRACKS_RESCAN_DONE",
                                       {features::ToWide(std::to_string(extCount)),
                                        features::ToWide(std::to_string(discCount))}));
}

shared::EachFrame s_FrameUpdater(UpdateAudioHooksAndPicker);
features::OnButton s_PlacesButton("other_soundtracks.places_menu", OpenPlacesMusicPage);
features::OnButton s_GcPickButton("other_soundtracks.gc_disc_pick", StartPickGcDiscFolder);
features::OnButton s_RescanButton("other_soundtracks.rescan", OnRescanButton);

}  // namespace

std::unique_ptr<audio::MusicFile> OpenExternalOrHostMusicFile(const std::string& path) {
    if (IsDiscAudioPath(path)) {
        return OpenDiscMusicFile(path);
    }
    return audio::OpenHostMusicFile(path);
}

bool ResolveStream(const std::string& stream, audio::MusicReplacement* replacement) {
    if (replacement == nullptr) return false;
    EnsureInitialized();

    // 1. Per-place override.
    if (pce_GetOption("other_soundtracks.place_music") != 0) {
        const std::string area = CurrentAreaCode();
        if (!area.empty()) {
            std::lock_guard<std::mutex> lock(GetStore().mutex);
            const auto it = GetStore().placeChoices.find(area);
            if (it != GetStore().placeChoices.end()) {
                if (it->second == "game") {
                    return false;  // Explicitly keep the game's original stream.
                }
                std::error_code ec;
                if (stdfs::is_regular_file(stdfs::u8path(it->second), ec)) {
                    replacement->path = it->second;
                    replacement->loopStart = 0;
                    replacement->loopEnd = 0;
                    return true;
                }
            }
        }
    }

    const std::string stem = ExtractStemLower(stream);

    // 2. Original GameCube disc audio catalog (X31).
    if (pce_GetOption("other_soundtracks.gc_disc_music") != 0) {
        if (FindDiscTrack(stem, replacement)) {
            return true;
        }
    }

    // 3. External soundtrack folder mapping.
    const int source = pce_GetOption("other_soundtracks.source");
    if (source == SOURCE_OFF) return false;

    std::lock_guard<std::mutex> lock(GetStore().mutex);
    const auto exact = GetStore().exactMap.find(stem);
    if (exact != GetStore().exactMap.end()) {
        replacement->path = exact->second;
        replacement->loopStart = 0;
        replacement->loopEnd = 0;
        return true;
    }

    const bool battle = IsBattleName(ToLower(stream));
    const std::vector<std::string>& pool = (battle && !GetStore().battlePool.empty()) ? GetStore().battlePool
                                                                                       : GetStore().fieldPool;
    if (pool.empty()) return false;
    replacement->path = pool[HashFnv1a(stem) % pool.size()];
    replacement->loopStart = 0;
    replacement->loopEnd = 0;
    return true;
}

int RescanExternalSoundtracks() {
    const int source = pce_GetOption("other_soundtracks.source");
    std::map<std::string, std::string> exact;
    std::vector<std::string> fieldPool;
    std::vector<std::string> battlePool;

    if (source > SOURCE_OFF && source <= SOURCE_STICKER_STAR) {
        const std::string configured = GetSoundtrackFolder(source);
        const stdfs::path folder = !configured.empty()
                                       ? stdfs::u8path(configured)
                                       : (shared::GetSaveFolder() / "music" / kSourceFolders[source]);
        if (configured.empty()) {
            WriteStarterTracksTxt(folder, kSourceNames[source]);
        }
        std::map<std::string, std::string> filesByName;
        std::error_code ec;
        for (stdfs::recursive_directory_iterator it(folder, stdfs::directory_options::skip_permission_denied, ec), end;
             !ec && it != end && filesByName.size() < 2048; it.increment(ec)) {
            if (!it->is_regular_file(ec)) continue;
            const std::string ext = ToLower(it->path().extension().u8string());
            if (!IsSupportedAudioExt(ext)) continue;
            const std::string full = it->path().u8string();
            filesByName[ToLower(it->path().filename().u8string())] = full;
            exact[ToLower(it->path().stem().u8string())] = full;
            if (IsBattleName(ToLower(full))) battlePool.push_back(full);
            else fieldPool.push_back(full);
        }
        // Parse tracks.txt explicit pairings (BGM_NAME = file.ext).
        std::ifstream tracks(folder / "tracks.txt");
        std::string line;
        while (std::getline(tracks, line)) {
            line = Trim(line);
            if (line.empty() || line[0] == '#') continue;
            const size_t eq = line.find('=');
            if (eq == std::string::npos) continue;
            const std::string key = ToLower(Trim(line.substr(0, eq)));
            const std::string val = ToLower(Trim(line.substr(eq + 1)));
            const auto found = filesByName.find(val);
            if (!key.empty() && found != filesByName.end()) {
                exact[key] = found->second;
            }
        }
    }

    std::lock_guard<std::mutex> lock(GetStore().mutex);
    GetStore().scannedSource = source;
    GetStore().exactMap.swap(exact);
    GetStore().fieldPool.swap(fieldPool);
    GetStore().battlePool.swap(battlePool);
    return static_cast<int>(GetStore().exactMap.size());
}

int GetExternalTrackCount() {
    EnsureInitialized();
    std::lock_guard<std::mutex> lock(GetStore().mutex);
    return static_cast<int>(GetStore().exactMap.size());
}

int GetPlaceOverrideCount() {
    EnsureInitialized();
    std::lock_guard<std::mutex> lock(GetStore().mutex);
    return static_cast<int>(GetStore().placeChoices.size());
}

void OpenPlacesMusicPage() {
    EnsureInitialized();
    shared::Page page;
    page.text = [] {
        const int src = std::max(0, std::min(pce_GetOption("other_soundtracks.source"), 3));
        return shared::GetText("OTHER_SOUNDTRACKS_PLACES_HEADER",
                               {features::ToWide(std::to_string(GetPlaceOverrideCount())),
                                features::ToWide(kSourceNames[src]),
                                features::ToWide(std::to_string(GetExternalTrackCount()))});
    };
    page.rows = [] {
        std::vector<shared::Row> rows;
        rows.push_back({shared::GetText("OTHER_SOUNDTRACKS_COPY_CODE"), CopyShareCode});
        rows.push_back({shared::GetText("OTHER_SOUNDTRACKS_PASTE_CODE"), PasteShareCode});
        rows.push_back({shared::GetText("OTHER_SOUNDTRACKS_PLACE_CLEAR"), [] {
            std::lock_guard<std::mutex> lock(GetStore().mutex);
            GetStore().placeChoices.clear();
            SavePlacesLocked(GetStore());
            shared::ShowNotice(shared::GetText("OTHER_SOUNDTRACKS_PLACE_CLEARED"));
        }});
        for (int i = 0; i < AREA_COUNT; i++) {
            std::string chosen;
            {
                std::lock_guard<std::mutex> lock(GetStore().mutex);
                const auto it = GetStore().placeChoices.find(kAreas[i].code);
                if (it != GetStore().placeChoices.end()) chosen = it->second;
            }
            const std::u16string valueText =
                chosen.empty() ? shared::GetText("OTHER_SOUNDTRACKS_PLACE_DEFAULT")
                               : (chosen == "game" ? shared::GetText("OTHER_SOUNDTRACKS_PLACE_GAME")
                                                   : features::ToWide(stdfs::u8path(chosen).stem().u8string()));
            rows.push_back({shared::GetText("OTHER_SOUNDTRACKS_PLACE_ROW",
                                            {features::ToWide(kAreas[i].label), valueText}),
                            [i] { OpenAreaPickerPage(i); }});
        }
        return rows;
    };
    shared::OpenPage(page);
}

void SetSoundtrackFolder(int source, const std::string& folder) {
    if (source <= SOURCE_OFF || source > SOURCE_STICKER_STAR) return;
    std::map<std::string, std::string> entries;
    for (const std::string& line : shared::ReadLines(shared::GetSaveFolder() / FOLDERS_FILE)) {
        if (line.empty() || line[0] == '#') continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        entries[Trim(line.substr(0, eq))] = Trim(line.substr(eq + 1));
    }
    const std::string key = kSourceFolders[source];
    if (folder.empty()) {
        entries.erase(key);
    } else {
        entries[key] = folder;
    }
    std::vector<std::string> out = {"# Paper Cut Encore linked soundtrack folders"};
    for (const auto& kv : entries) {
        out.push_back(kv.first + "=" + kv.second);
    }
    shared::WriteLines(shared::GetSaveFolder() / FOLDERS_FILE, out);
    GetStore().scannedSource = -1;
}

std::string GetSoundtrackFolder(int source) {
    if (source <= SOURCE_OFF || source > SOURCE_STICKER_STAR) return "";
    const std::string key = kSourceFolders[source];
    for (const std::string& line : shared::ReadLines(shared::GetSaveFolder() / FOLDERS_FILE)) {
        if (line.empty() || line[0] == '#') continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        if (Trim(line.substr(0, eq)) == key) {
            return Trim(line.substr(eq + 1));
        }
    }
    const stdfs::path fallback = shared::GetSaveFolder() / "music" / key;
    std::error_code ec;
    if (stdfs::is_directory(fallback, ec)) {
        for (stdfs::recursive_directory_iterator it(fallback, stdfs::directory_options::skip_permission_denied, ec), end;
             !ec && it != end; it.increment(ec)) {
            if (it->is_regular_file(ec) && IsSupportedAudioExt(ToLower(it->path().extension().u8string()))) {
                return fallback.u8string();
            }
        }
    }
    return "";
}

int CountSoundtrackTracks(int source) {
    const std::string folder = GetSoundtrackFolder(source);
    if (folder.empty()) return 0;
    std::error_code ec;
    const stdfs::path root = stdfs::u8path(folder);
    if (!stdfs::is_directory(root, ec)) return 0;
    int count = 0;
    for (stdfs::recursive_directory_iterator it(root, stdfs::directory_options::skip_permission_denied, ec), end;
         !ec && it != end && count < 2048; it.increment(ec)) {
        if (it->is_regular_file(ec) && IsSupportedAudioExt(ToLower(it->path().extension().u8string()))) {
            count++;
        }
    }
    return count;
}

void StartPickGcDiscFolder() {
    if (!shared::CanChooseFolder()) {
        shared::OpenMessage(shared::GetText("OTHER_SOUNDTRACKS_PICK_NONE"));
        return;
    }
    bool expected = false;
    if (!s_IsPickingDiscFolder.compare_exchange_strong(expected, true)) {
        shared::OpenMessage(shared::GetText("OTHER_SOUNDTRACKS_PICK_BUSY"));
        return;
    }
    if (!shared::StartFolderChoice(shared::ToUtf8(shared::GetText("OTHER_SOUNDTRACKS_PICK_TITLE")))) {
        s_IsPickingDiscFolder = false;
        shared::OpenMessage(shared::GetText("OTHER_SOUNDTRACKS_PICK_BUSY"));
    }
}

}  // namespace other_soundtracks
}  // namespace pce
