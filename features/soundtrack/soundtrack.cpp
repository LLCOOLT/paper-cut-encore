#include "soundtrack.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <map>
#include <mutex>
#include <vector>

#include "hud/hud.h"
#include "mods/mods.h"
#include "paper_cut/device_music_files.h"
#include "paper_cut/device_sounds.h"
#include "pce/music.h"
#include "port/gameplus.h"
#include "port/sound_shuffle.h"
#include "port/music.h"
#include "port/music_names.h"
#include "port/pm64_music.h"
#include "port/remake_names.h"
#include "port/remake_tracks.h"
#include "port/settings.h"
#include "port/spm.h"
#include "pouch/pouch.h"
#include "shared/shared.h"
#include "snd/custom_bgm.h"
#include "snd/gogo_s.h"
#include "snd/voice.h"

// Paper Cut's Soundtrack (Audio > Soundtrack; port/include/port/music.h): its settings choose, and this puts the player's
// files and the shuffled tracks in the place of the game's streams. The linked games' music comes in by AddSource.
namespace pce {
namespace soundtrack {
namespace {

namespace fs = std::filesystem;

struct Settings {
    const int* shuffle = portSettingsDeclare("music_shuffle", 0, 0, 1);
    const int* yours = portSettingsDeclare("custom_music", 1, 0, 1);
    const int* shuffleYours = portSettingsDeclare("music_shuffle_custom", 0, 0, 1);
};
const Settings& GetSettings() {
    static const Settings s_Settings;
    return s_Settings;
}

bool HasYours() { return *GetSettings().yours != 0; }
bool ShufflesYours() { return *GetSettings().shuffle != 0 && *GetSettings().shuffleYours != 0; }

/** The areas' music. What is heard only in one of Bowser's stages isn't here, for its length fits the stage. */
const char* const FIELD_MUSIC[] = {
    "BGM_FLD_Town_S0_A", "BGM_FLD_Town_Harbor_S0", "BGM_FLD_Town_Under_1st", "BGM_FLD_Amusement_S0", "BGM_FLD_Dungeon_S0_A",
    "BGM_FLD_Plain_S1", "BGM_FLD_Village_S1", "BGM_FLD_Fort_Under_S1_A", "BGM_FLD_Castle_S1_A", "BGM_FLD_Forest_S2",
    "BGM_FLD_Big_Tree_S2", "BGM_FLD_Town_S3", "BGM_FLD_Arena_S3", "BGM_FLD_Town_S4", "BGM_FLD_Plain_S4", "BGM_FLD_Temple_S4",
    "BGM_FLD_Island_S5_A", "BGM_FLD_Cave_S5", "BGM_FLD_Train_Noon_S6", "BGM_FLD_Train_Evening_S6", "BGM_FLD_Train_Night_S6",
    "BGM_FLD_Station_Home_S6", "BGM_FLD_Station_Inside_S6_A", "BGM_FLD_Hill_S6_A", "BGM_FLD_Temple_S6_A", "BGM_FLD_Village_S7_A", "BGM_FLD_Plain_S7_A",
    "BGM_FLD_Dungeon_1_S7", "BGM_FLD_Dungeon_2_S7_A", "BGM_FLD_Dungeon_1_S8_A", "BGM_FLD_Dungeon_2_S8",
};
/** The same for the GameCube version's music, which a badge brings back. */
const char* const OLD_FIELD_MUSIC[] = {
    "BGM_O_stg_gor2", "BGM_O_stg_gor1", "BGM_O_stg_tik1", "BGM_O_stg_tik2", "BGM_O_stg_dor1", "BGM_O_stg_nok1", "BGM_O_stg_stn1",
    "BGM_O_stg_gnb1", "BGM_O_stg_fsg1", "BGM_O_stg_okk1", "BGM_O_stg_tog1", "BGM_O_stg_tgm1", "BGM_O_stg_ugt1", "BGM_O_stg_gra1",
    "BGM_O_stg_dim1", "BGM_O_stg_mjn1", "BGM_O_stg_duk1", "BGM_O_stg_rsh_a1", "BGM_O_stg_rsh_b1", "BGM_O_stg_rsh_c1",
    "BGM_O_stg_hom1", "BGM_O_stg_pik1", "BGM_O_stg_snd1", "BGM_O_stg_bmm1", "BGM_O_stg_gtm1", "BGM_O_stg_tkd1", "BGM_O_stg_tkd2",
    "BGM_O_stg_ldn1", "BGM_O_stg_ldn2", "BGM_O_stg_ldn3",
};

/** The player's files. Every thread may ask; it stays until the process ends, for the threads that use it. */
struct Folder {
    std::mutex mutex;
    std::map<std::string, std::string> files;   // by the game's track, in small letters
    std::vector<std::string> others;            // named after no track: only the shuffle plays them
    std::vector<std::string> battles;           // the same, from a folder "battle": for battles
    std::map<std::string, std::string> chosen;  // of the shuffle's: the track that carries it, and the file
    std::map<std::string, std::string> linked;  // for the linked games' songs, by their names in small letters
    std::map<std::string, std::string> mods;    // the mods' files, by the game's track; they play whatever the settings say
    int count = 0;
};
Folder& GetFolder() {
    static Folder* folder = new Folder;
    return *folder;
}
bool s_IsRead = false;
int s_ModsNumber = 0;      // of the list of mods that was read with it
bool s_KnewNames = false;  // whether the remake's names were known when the folder was read

std::vector<bool (*)(const std::string&, audio::MusicReplacement*)>& Sources() {
    static std::vector<bool (*)(const std::string&, audio::MusicReplacement*)> s_Sources;
    return s_Sources;
}

std::string ToSmall(std::string text) {
    for (char& c : text) {
        c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    }
    return text;
}

/** The game's track in the file "sound/stream/.../NAME_opus.opus". */
std::string GetTrack(const std::string& stream) {
    std::string name = stream.substr(stream.find_last_of("/\\") + 1);
    name = ToSmall(name.substr(0, name.find('.')));
    const std::string END = "_opus";
    if (name.size() > END.size() && name.compare(name.size() - END.size(), END.size(), END) == 0) {
        name.resize(name.size() - END.size());
    }
    return name;
}

/** Tells the player what a file can be called: by the game's own name, by its title or by the GameCube's name. */
void WriteNames(const std::vector<std::string>& tracks) {
    std::string text =
        "The names a music file can take. Put a file into this folder (WAV, OGG, OPUS, MP3 or FLAC) and it plays in place of\n"
        "the track it is named after: BGM_FLD_Plain_S1.ogg, for example. The names behind a track work too.\n"
        "A file loops at its LOOPSTART and LOOPLENGTH tags, at those of a .loop file of the same name, or as a whole.\n"
        "Soundtrack \"Yours and the game's, shuffled\" also picks files with other names.\n\n";
    for (const std::string& track : tracks) {
        text += track;
        const PortRemakeTrack* const entry = portRemakeTrackTitled(track.c_str());
        if (entry != nullptr && entry->title != nullptr) {
            text += std::string("  =  ") + entry->title;
        }
        if (entry != nullptr && entry->bgm != nullptr) {
            const char* const plain = portMusicNameOf(entry->bgm);
            text += std::string("  =  ") + entry->bgm + (plain != nullptr ? std::string("  =  ") + plain : std::string());
        }
        text += "\n";
    }
    text += "\nWith Paper Mario 64 or Super Paper Mario linked, a file with one of these names plays in place of that game's song:\n\n";
    for (int i = 0; i < portPm64SongCount(); i++) {
        char name[80];
        if (portPm64SongFileName(portPm64SongAt(i), name, sizeof(name))) {
            text += std::string(name) + "\n";
        }
    }
    for (int i = 0; i < portSpmMusicFileNameCount(); i++) {
        text += std::string(portSpmMusicFileNameAt(i, nullptr)) + "\n";
    }
    const fs::path path = fs::u8path(portMusicFolder()) / "tracks.txt";
    std::string old;
    for (const std::string& line : shared::ReadLines(path)) {
        old += line + "\n";
    }
    if (old != text) {
        std::vector<std::string> lines;
        for (size_t at = 0; at < text.size();) {
            const size_t end = text.find('\n', at);
            lines.push_back(text.substr(at, end - at));
            at = end + 1;
        }
        shared::WriteLines(path, lines);
    }
}

void ReadFolder() {
    s_IsRead = true;
    s_KnewNames = portPsndBgmCount() > 1;
    std::map<std::string, std::string> own;  // the files by their names
    std::error_code error;
    int count = 0;
    for (fs::recursive_directory_iterator it(fs::u8path(portMusicFolder()), error), end; !error && it != end; it.increment(error)) {
        // (folders of their own: the other games' music, which "Other soundtracks" plays)
        static const char* const FOLDERS[] = {"color_splash", "origami_king", "sticker_star"};
        if (it.depth() == 0 && it->is_directory(error) &&
            std::find(std::begin(FOLDERS), std::end(FOLDERS), it->path().filename().u8string()) != std::end(FOLDERS)) {
            it.disable_recursion_pending();
            continue;
        }
        static const char* const ENDINGS[] = {".mp3", ".flac", ".wav", ".ogg", ".opus", ".m4a", ".aac", ".wma"};
        const std::string ending = ToSmall(it->path().extension().u8string());
        if (std::find(std::begin(ENDINGS), std::end(ENDINGS), ending) != std::end(ENDINGS)) {
            own[it->path().stem().u8string()] = it->path().u8string();
            count++;
        }
    }
    std::map<std::string, std::string> files;
    std::vector<std::string> tracks;
    for (int i = 1; i < portPsndBgmCount(); i++) {
        if (portPsndBgmName(i)[0] != '\0') {  // (one of the GameCube game's)
            tracks.push_back(portPsndBgmName(i));
        }
    }
    std::vector<std::string> others, battles;
    const auto sort = [&tracks, &others, &battles](const std::pair<const std::string, std::string>& file, std::map<std::string, std::string>& files) {
        const std::string name = ToSmall(file.first);
        bool isTrack = std::any_of(tracks.begin(), tracks.end(), [&](const std::string& track) { return ToSmall(track) == name; });
        if (isTrack || !s_KnewNames) {
            files.insert({name, file.second});
            return;
        }
        // By a title, or by the GameCube's name: every track of the remake that stands for it.
        const char* const old = portMusicTrackOfFile(file.first.c_str());
        for (int i = 0; i < portRemakeTrackCount(); i++) {
            const PortRemakeTrack* const entry = portRemakeTrackAt(i);
            if (entry == nullptr || entry->file == nullptr) {
                continue;
            }
            const std::string track = ToSmall(rtNameOf(entry->file));
            if (rtNameHasKey(track.c_str())) {
                continue;  // the game's names aren't known yet
            }
            if (portRemakeNameIs(entry, file.first.c_str()) || (old != nullptr && entry->bgm != nullptr && strcmp(old, entry->bgm) == 0)) {
                files.insert({track, file.second});
                isTrack = true;
            }
        }
        if (!isTrack) {
            const bool isForBattles = ToSmall(fs::u8path(file.second).parent_path().filename().u8string()) == "battle";
            (isForBattles ? battles : others).push_back(file.second);
        }
    };
    std::map<std::string, std::string> linked;
    for (const auto& file : own) {
        const std::string name = ToSmall(file.first);
        if (name.compare(0, 5, "pm64_") == 0 || name.compare(0, 4, "spm_") == 0) {
            linked.insert({name, file.second});
        } else {
            sort(file, files);
        }
    }
    std::map<std::string, std::string> ofMods;
    s_ModsNumber = mods::GetListNumber();
    for (const mods::Mod& mod : mods::GetMods()) {
        for (const fs::path& path : mod.isOn && mods::AreModsUsed() ? mods::FindMusic(mod) : std::vector<fs::path>()) {
            sort({path.stem().u8string(), path.u8string()}, ofMods);  // (the upper mod's file is the first and stays)
        }
    }
    if (!tracks.empty()) {
        WriteNames(tracks);
    }
    std::lock_guard<std::mutex> lock(GetFolder().mutex);
    GetFolder().files.swap(files);
    GetFolder().others.swap(others);
    GetFolder().battles.swap(battles);
    GetFolder().linked.swap(linked);
    GetFolder().mods.swap(ofMods);
    GetFolder().chosen.clear();
    GetFolder().count = count;
}

/** The path of a mod's file for a track; empty: none. Any thread. */
std::string FindOfMods(const std::string& track) {
    std::lock_guard<std::mutex> lock(GetFolder().mutex);
    const auto file = GetFolder().mods.find(track);
    return file != GetFolder().mods.end() ? file->second : std::string();
}

bool HasEnding(const char* text, const char* end);

/** The path of the player's file for a track; empty: none. Any thread. */
std::string FindYours(const std::string& track) {
    const std::string ofMod = FindOfMods(track);
    if (!ofMod.empty()) {
        return ofMod;
    }
    std::lock_guard<std::mutex> lock(GetFolder().mutex);
    if (ShufflesYours()) {
        // A battle's song has streams of its own for its beginning and for while a move is chosen: they are that song, too.
        static const char* const PARTS[] = {"", "_think", "_intro", "_intro_enemy", "_intro_mario"};
        for (const char* const part : PARTS) {
            const size_t length = strlen(part);
            if (length != 0 && (track.compare(0, 8, "bgm_btl_") != 0 || !HasEnding(track.c_str(), part))) {
                continue;
            }
            const auto chosen = GetFolder().chosen.find(track.substr(0, track.size() - length));
            if (chosen != GetFolder().chosen.end()) {
                return chosen->second;
            }
        }
    }
    const auto file = HasYours() ? GetFolder().files.find(track) : GetFolder().files.end();
    return file != GetFolder().files.end() ? file->second : std::string();
}

bool FindFile(const std::string& stream, audio::MusicReplacement* replacement) {
    std::string path = FindOfMods(GetTrack(stream));
    for (bool (*const find)(const std::string&, audio::MusicReplacement*) : Sources()) {
        if (path.empty() && find(stream, replacement)) {
            return true;
        }
    }
    path = path.empty() ? FindYours(GetTrack(stream)) : path;
    if (path.empty()) {
        return false;
    }
    replacement->path = path;
    paper_cut::GetMusicLoop(path, &replacement->loopStart, &replacement->loopEnd);
    return true;
}

/** The theme `music` belongs to: the tracks of one theme play at once or change into each other, so they stay together. */
std::string GetTheme(std::string music) {
    static const char* const ENDS[] = {"_A", "_B", "_C", "_D", "_E", "_F", "_Tansaku", "_Dry", "_Filter", "_NoIntro", "_1st", "_2nd", "_3rd"};
    for (bool isCut = true; isCut;) {
        isCut = false;
        for (const char* end : ENDS) {
            const size_t length = strlen(end);
            if (music.size() > length && music.compare(music.size() - length, length, end) == 0) {
                music.resize(music.size() - length);
                isCut = true;
            }
        }
    }
    return music;
}

template <size_t N>
const char* Pick(const char* const (&list)[N], const char* music) {
    const std::string theme = GetTheme(music);
    const char* picked = list[Shuffle(theme, static_cast<int>(N))];
    return GetTheme(picked) != theme ? picked : list[(Shuffle(theme, static_cast<int>(N)) + 1) % N];
}

bool HasEnding(const char* text, const char* end) {
    const size_t length = strlen(text), endLength = strlen(end);
    return length >= endLength && strcmp(text + length - endLength, end) == 0;
}

/** The room's music begins again, from where a changed setting takes it now. */
void PlayAgain() {
    snd::CustomBGM* const bgm = snd::g_GogoS != nullptr ? snd::g_GogoS->GetBGM() : nullptr;
    if (bgm == nullptr || bgm->m_Stack.empty() || bgm->m_MusicBox.isValid()) {
        return;
    }
    const snd::BGM::Entry& top = bgm->m_Stack.back();
    // What waits, counts down or changes with the scene keeps its sound until the game asks for the next.
    if (top.m_IsMutedForFF || top.m_IsMuted || top.m_IsPaused || top.m_IsPaused2 || top.m_IsTimer || top.m_IsBeat || top.m_IsTrain ||
        top.m_Keep || top.m_CtrlData != nullptr) {
        return;
    }
    const f32 FADE = 500.0f;
    for (s32 i = 0; i < snd::BGM::CHANNEL_COUNT; i++) {
        snd::BGM::Channel& channel = bgm->m_Stack.back().m_Channels[i];
        snd::Voice* const voice = channel.m_Voice.Get<snd::Voice>();
        if (voice == nullptr || channel.m_FlagName[0] == '\0') {
            continue;
        }
        const std::string name = channel.m_FlagName;
        const f32 volume = channel.m_Volume, trackVolume = channel.m_TrackVolume;
        voice->Stop(snd::Fade(FADE), false);
        bgm->PlayAddNew(i, name.c_str(), FADE, 0.0f, volume, 0);
        if (trackVolume != 1.0f) {
            bgm->SetTrackVolume(i, trackVolume, 0.0f);
        }
    }
}

}  // namespace

bool IsShuffled() { return *GetSettings().shuffle != 0; }

int Shuffle(const std::string& music, int count) {
    // Not the game's random numbers: nothing it does may depend on this.
    static const uint32_t SEED = static_cast<uint32_t>(std::chrono::system_clock::now().time_since_epoch().count() / 1000);
    uint32_t hash = SEED ^ 2166136261u;
    const auto add = [&hash](const std::string& text) {
        for (const char c : text) {
            hash = (hash ^ static_cast<unsigned char>(c)) * 16777619u;
        }
    };
    add(music);
    if (pouch::g_PouchData != nullptr) {
        add(pouch::g_PouchData->mapName);  // another choice in each room
    }
    hash ^= hash >> 15;
    return static_cast<int>(hash % static_cast<uint32_t>(count));
}

bool ChooseBattleFile(const char* music, int own) {
    if (!ShufflesYours()) {
        return false;
    }
    std::lock_guard<std::mutex> lock(GetFolder().mutex);
    Folder& folder = GetFolder();
    folder.chosen.erase(ToSmall(music));
    const int others = static_cast<int>(folder.battles.size()), pick = Shuffle(std::string(music) + "+", own + others);
    if (pick >= others) {
        return false;
    }
    folder.chosen[ToSmall(music)] = folder.battles[static_cast<size_t>(pick)];
    return true;
}

std::string FindLinked(const std::string& name) {
    std::lock_guard<std::mutex> lock(GetFolder().mutex);
    const auto file = HasYours() ? GetFolder().linked.find(ToSmall(name)) : GetFolder().linked.end();
    return file != GetFolder().linked.end() ? file->second : std::string();
}

void AddSource(bool (*find)(const std::string& stream, audio::MusicReplacement* replacement)) { Sources().push_back(find); }

int Rescan() {
    const std::string before = GetPlaying();
    ReadFolder();
    if (GetPlaying() != before) {
        PlayAgain();
    }
    return GetFolder().count;
}

std::string GetPlaying() {
    snd::CustomBGM* const bgm = snd::g_GogoS != nullptr ? snd::g_GogoS->GetBGM() : nullptr;
    if (bgm == nullptr || bgm->m_Stack.empty() || bgm->m_Stack.back().m_Channels[0].m_FlagName[0] == '\0') {
        return std::string();
    }
    const char* const name = bgm->m_Stack.back().m_Channels[0].m_FlagName;
    const std::string path = FindYours(ToSmall(pce_GetMusic("BGM", name)));
    return path.empty() ? std::string() : fs::u8path(path).filename().u8string();
}

void PlayFromNow() { PlayAgain(); }

void Update() {
    static bool s_IsStarted = false;
    static int s_Was = -1;
    if (!s_IsStarted) {
        s_IsStarted = true;
        audio::SetMusicFinder(FindFile);
        audio::SetMusicOpener(paper_cut::OpenMusicFile);
    }
    // The titles and names are read out of the game's files, a while after it began.
    if (!s_IsRead || (!s_KnewNames && portPsndBgmCount() > 1)) {
        ReadFolder();
    }
    if (s_ModsNumber != mods::GetListNumber()) {
        Rescan();
    }
    const int now = (IsShuffled() ? 1 : 0) | (HasYours() ? 2 : 0) | (ShufflesYours() ? 4 : 0);
    if (now != s_Was) {
        const bool isFirst = s_Was < 0;
        s_Was = now;
        if (!isFirst) {
            {
                std::lock_guard<std::mutex> lock(GetFolder().mutex);
                GetFolder().chosen.clear();
            }
            PlayAgain();
        }
    }
}

}  // namespace soundtrack
}  // namespace pce

const char* pce_GetMusic(const char* name, const char* music) {
    using namespace pce::soundtrack;
    if (name == nullptr || music == nullptr) {
        return music;
    }
    const char* const other = pce::paper_cut::RemapSound(music);
    if (other != music || strcmp(name, "BGM") != 0 || !IsShuffled()) {
        return other;
    }
    const bool isField = strncmp(music, "BGM_FLD_", 8) == 0;
    const bool isStage = HasEnding(music, "_K") || HasEnding(music, "_K_S5") || HasEnding(music, "_K_NotWarning");
    const bool isOld = strncmp(music, "BGM_O_stg_", 10) == 0 && strncmp(music, "BGM_O_stg_kpa", 13) != 0;
    if ((!isField || isStage) && !isOld) {
        return music;
    }
    if (ShufflesYours()) {
        // The player's files that belong to no track take their turns with the game's, each carried by the room's own track.
        std::lock_guard<std::mutex> lock(GetFolder().mutex);
        Folder& folder = GetFolder();
        const std::string theme = GetTheme(music);
        const int own = static_cast<int>(sizeof(FIELD_MUSIC) / sizeof(FIELD_MUSIC[0])), others = static_cast<int>(folder.others.size());
        const int pick = Shuffle(theme + "+", own + others);
        folder.chosen.erase(ToSmall(music));
        if (pick < others) {
            folder.chosen[ToSmall(music)] = folder.others[static_cast<size_t>(pick)];
            return music;
        }
    }
    return isField ? Pick(FIELD_MUSIC, music) : Pick(OLD_FIELD_MUSIC, music);
}
