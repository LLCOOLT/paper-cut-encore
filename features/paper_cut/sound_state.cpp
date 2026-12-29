// The game's music and sound effects by their names, its jukebox and the player's own music folder, as Paper Cut's own
// code asks for them (port/include/port/gameplus.h, sound_shuffle.h, music.h, remake_music.h). The names are read from the
// game's sound data as it runs.
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <filesystem>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "device_sounds.h"
#include "framework/kit.h"
#include "hud/hud.h"
#include "linked_music.h"
#include "../../extern/paper_cut/archipelago/ttyd_rando.h"
#include "port/gameplus.h"
#include "port/music.h"
#include "port/remake_music.h"
#include "port/remake_tracks.h"
#include "port/settings.h"
#include "port/sound_shuffle.h"
#include "pouch/pouch.h"
#include "shared/shared.h"
#include "snd/custom_bgm.h"
#include "snd/data/data.h"
#include "snd/gogo_s.h"
#include "snd/proxy.h"
#include "snd/target/base.h"
#include "soundtrack/soundtrack.h"
#include "sys/system.h"
#include "wld/fld/data/ui_data.h"
#include "wld/fld/manager.h"

namespace {

namespace fs = std::filesystem;

const f32 FADE = 500.0f;

struct Names {
    std::set<std::string> texts;  // copies: the game may let go of a sound archive's data
    // The first of each is no sound, as in the GameCube's lists.
    std::vector<const char*> music{""}, effects{""};
};

void Collect(const void* archive, const void* addon, Names* names) {
    for (s32 i = 0; i < snd::data::GetCategoryDataNum(); i++) {
        const auto* list = static_cast<const snd::data::DataList<snd::data::VoiceData>*>(
            snd::g_Target->FindDataList("snd::data::s_voiceDataList", archive, addon, snd::data::GetCategoryData(i)));
        for (s32 k = 0; list != nullptr && k < list->num; k++) {
            const char* const name = list->data[k].name;
            if (name == nullptr || name[0] == '\0') {
                continue;
            }
            const auto [text, isNew] = names->texts.insert(name);
            if (isNew) {
                (strncmp(name, "BGM_", 4) == 0 ? names->music : names->effects).push_back(text->c_str());
            }
        }
        // Many sounds are a row of single ones under a name of its own, such as a coin's and those of the menus.
        const auto* rows = static_cast<const snd::data::DataList<snd::data::SeqVoiceData>*>(
            snd::g_Target->FindDataList("snd::data::s_seqVoiceDataList", archive, addon, snd::data::GetCategoryData(i)));
        for (s32 k = 0; rows != nullptr && k < rows->num; k++) {
            const char* const name = rows->data[k].name;
            if (name == nullptr || name[0] == '\0' || strncmp(name, "BGM_", 4) == 0) {
                continue;
            }
            const auto [text, isNew] = names->texts.insert(name);
            if (isNew) {
                names->effects.push_back(text->c_str());
            }
        }
    }
}

/** The names in the order of the sound data. Empty lists until the game has read it. */
const Names& GetNames() {
    static const Names NONE;
    static Names s_Names;
    static bool s_IsRead = false;
    if (s_IsRead) {
        return s_Names;
    }
    if (snd::g_GogoS == nullptr || snd::g_Target == nullptr || snd::g_Proxy == nullptr || snd::data::GetCategoryDataNum() <= 0) {
        return NONE;
    }
    Names names;
    for (s32 archive = 0; archive < 2; archive++) {
        if (!snd::g_Target->IsArchiveOpen(archive)) {
            continue;
        }
        const char* const id = snd::g_Target->GetArchiveName(archive);
        for (s32 addon = 0; addon < snd::g_Proxy->GetAddonArchiveCount(); addon++) {
            if (snd::g_Target->IsAddonArchiveOpen(archive, addon)) {
                Collect(id, snd::g_Target->GetAddonArchiveName(archive, addon), &names);
            }
        }
        Collect(id, nullptr, &names);
    }
    if (names.music.size() < 2) {
        return NONE;
    }
    s_Names = std::move(names);
    s_IsRead = true;
    return s_Names;
}

/**
 * Paper Cut's numbers of the music: the GameCube game's tracks come first, which the linked games' lists of music go by and
 * which nothing here plays, then this game's own without the empty first one. The first of those has this number.
 */
int GetFirstOwn() { return static_cast<int>(linked::GetTrackNames().size()); }

const char* At(const std::vector<const char*>& names, int i) {
    return i >= 0 && static_cast<size_t>(i) < names.size() ? names[static_cast<size_t>(i)] : "";
}

// The jukebox: the game's own player for its sound gallery. (Its page: settings/features/gameplus2.cpp)
int s_Track = -1;
bool s_IsRoomPaused = false;
std::string s_Map;

snd::CustomBGM* GetPlayer() { return snd::g_GogoS != nullptr ? snd::g_GogoS->GetBGM() : nullptr; }

void Stop() {
    s_Track = -1;
    GetPlayer()->m_KeepMusicBox = false;
    GetPlayer()->StopMusicBox(FADE);
}

/** Lets the room's music go on, once nothing is in its way. */
void ResumeRoom() {
    snd::CustomBGM* const bgm = GetPlayer();
    if (std::none_of(bgm->m_Stack.begin(), bgm->m_Stack.end(), [](const snd::BGM::Entry& entry) { return entry.m_Keep; })) {
        s_IsRoomPaused = false;
        return;
    }
    const snd::BGM::Entry& top = bgm->m_Stack.back();
    if (top.m_Keep && !top.m_IsPaused && !top.m_IsPaused2 && !top.m_IsMuted && !top.m_IsMutedForFF) {
        s_IsRoomPaused = false;
        bgm->ResumeForMusicBox(FADE);
    }
}

pce::features::EachFrame s_Frame([] {
    if ((s_Track < 0 && !s_IsRoomPaused) || GetPlayer() == nullptr || (sys::GetActiveSystemFlags() & sys::SYSTEM_FLAG_MENU) != 0) {
        return;  // (the pause menu's gallery uses the same player)
    }
    if (s_Track >= 0) {
        const auto& stack = GetPlayer()->m_Stack;
        if (pouch::g_PouchData == nullptr || pouch::g_PouchData->mapName != s_Map || wld::fld::g_Manager == nullptr ||
            wld::fld::g_Manager->isBattle() || (!stack.empty() && stack.back().m_IsPaused) || !GetPlayer()->m_MusicBox.isValid()) {
            Stop();
        }
    }
    if (s_Track < 0 && s_IsRoomPaused) {
        ResumeRoom();
    }
});

int s_Rescans = 0;

/** The gallery's tunes, by the track that each is a version of ("SG_" and its name). */
const std::map<std::string, const wld::fld::data::UIGallerySoundData*>& GetGallery() {
    static std::map<std::string, const wld::fld::data::UIGallerySoundData*> s_Tunes;
    if (s_Tunes.empty() && pce::hud::IsInGame()) {
        for (s32 chapter = 0; chapter < 10; chapter++) {
            for (const bool isOld : {false, true}) {
                const wld::fld::data::UIGallerySoundData* tune;
                for (s32 i = 0; i < 100 && (tune = wld::fld::data::GetGallerySound(chapter, isOld, i)) != nullptr; i++) {
                    if (tune->music != nullptr && tune->title != nullptr && strncmp(tune->music, "SG_", 3) == 0) {
                        s_Tunes[tune->music + 3] = tune;
                    }
                }
            }
        }
    }
    return s_Tunes;
}

/** The gallery's tune for a track, or null. Some have another ending in its name there. */
const wld::fld::data::UIGallerySoundData* FindTune(const char* track) {
    for (const char* const ending : {"", "_Dry", "2"}) {
        const auto tune = GetGallery().find(std::string(track) + ending);
        if (tune != GetGallery().end()) {
            return tune->second;
        }
    }
    return nullptr;
}

/** The Sound Gallery's title of a track in the player's language, or null. */
const char* GetGalleryTitle(const char* track) {
    static std::map<std::string, std::string> s_Titles;
    const wld::fld::data::UIGallerySoundData* const tune = FindTune(track);
    if (tune == nullptr) {
        return nullptr;
    }
    std::string& title = s_Titles[track];
    if (title.empty()) {
        title = pce::shared::ToUtf8(pce::hud::GetGameText(tune->title));
    }
    return title.empty() ? nullptr : title.c_str();
}

}  // namespace

const char* pce::paper_cut::GetGalleryMusic(const char* track) {
    const wld::fld::data::UIGallerySoundData* const tune = FindTune(track);
    return tune != nullptr ? tune->music : track;
}

const char* pce::paper_cut::RemapSound(const char* name) {
    if (GetNames().music.size() < 2) {
        return name;
    }
    struct Place {
        int index;
        bool isMusic;
    };
    static const std::map<std::string, Place> s_Places = [] {
        std::map<std::string, Place> places;
        const Names& names = GetNames();
        for (size_t i = 1; i < names.music.size(); i++) {
            places[names.music[i]] = {GetFirstOwn() + static_cast<int>(i) - 1, true};
        }
        for (size_t i = 1; i < names.effects.size(); i++) {
            places[names.effects[i]] = {static_cast<int>(i), false};
        }
        // The shuffle and the sound editor's choices are by name: at the start of the program there were no names yet.
        portRandoApplySound(portSettingsUserPath());
        return places;
    }();
    const auto place = s_Places.find(name);
    if (place == s_Places.end()) {
        return name;
    }
    const int index = place->second.index;
    const int other = place->second.isMusic ? portSoundRemapBgm(index) : portSoundRemapSfx(index);
    const char* const text = other == index ? "" : place->second.isMusic ? portPsndBgmName(other) : portPsndSfxName(other);
    return text[0] != '\0' ? text : name;
}

extern "C" {

int portBgmCount(void) { return GetFirstOwn() + static_cast<int>(GetNames().music.size()) - 1; }
const char* portBgmName(int id) { return id < GetFirstOwn() ? At(linked::GetTrackNames(), id) : At(GetNames().music, id - GetFirstOwn() + 1); }
int portBgmOnDisc(int id) { return id >= GetFirstOwn() && portBgmName(id)[0] != '\0'; }

// By the same numbers, as the shuffle asks portBgmOnDisc about them; the GameCube game's have no name here, so no list shows
// them.
int portPsndBgmCount(void) { return GetNames().music.size() > 1 ? portBgmCount() : 0; }
const char* portPsndBgmName(int i) { return i >= GetFirstOwn() ? portBgmName(i) : ""; }
int portPsndSfxCount(void) { return static_cast<int>(GetNames().effects.size()); }
const char* portPsndSfxName(int i) { return At(GetNames().effects, i); }

int portJukeboxPlaying(void) { return s_Track; }

void portJukeboxPlay(int id) {
    if (GetPlayer() == nullptr) {
        return;
    }
    if (id < 0) {
        if (s_Track >= 0) {
            Stop();  // (the room's music comes back in the next frame)
        }
        return;
    }
    if (!portBgmOnDisc(id) || !pce::hud::IsInGame() || pce::hud::IsInBattle()) {
        return;
    }
    snd::CustomBGM* const bgm = GetPlayer();
    if (!bgm->m_Stack.empty() && !bgm->m_Stack.back().m_Keep) {
        bgm->PauseForMusicBox(FADE);
    }
    s_IsRoomPaused = true;
    bgm->m_KeepMusicBox = true;  // round and round
    bgm->PlayMusicBox(pce::paper_cut::GetGalleryMusic(portBgmName(id)), 0.0f);
    s_Track = id;
    s_Map = pouch::g_PouchData->mapName;
}

// The remake's tracks are the game's own here. From 0 on, without the empty first one.
int portRemakeMusicTrackCount(void) { return portBgmCount() - GetFirstOwn(); }
const char* portRemakeMusicTrackKey(int i) { return i >= 0 ? portBgmName(GetFirstOwn() + i) : ""; }
const char* portRemakeMusicTrackName(int i) {
    const char* const key = portRemakeMusicTrackKey(i);
    const char* const title = GetGalleryTitle(key);
    if (title != nullptr) {
        return title;
    }
    // What the gallery hasn't goes by the title of the shared list, or its name.
    const PortRemakeTrack* const track = portRemakeTrackTitled(key);
    return track != nullptr && track->title != nullptr ? track->title : key;
}

void portRemakeMusicCheck(PortRemakeCheck* out) {
    const int count = portRemakeMusicTrackCount();
    *out = {};
    out->state = PORT_REMAKE_OK;
    out->files = out->playable = out->matched = out->tracks = count;
}

// The folder that features/soundtrack plays from.
const char* portMusicFolder(void) {
    // Made here, as Paper Cut does: the page opens it.
    static const std::string s_Folder = [] {
        const std::filesystem::path folder = pce::shared::GetSaveFolder() / "music";
        std::error_code error;
        std::filesystem::create_directories(folder, error);
        return folder.u8string();
    }();
    return s_Folder.c_str();
}

int portMusicRescan(void) {
    s_Rescans++;
    return pce::soundtrack::Rescan();
}
int portMusicRescans(void) { return s_Rescans; }

const char* portMusicPlaying(void) {
    static std::string s_Playing;
    s_Playing = pce::soundtrack::GetPlaying();
    return s_Playing.empty() ? nullptr : s_Playing.c_str();
}

// Missing: music that a mod brings under the names of the music folder; a mod here has the game's own files.
int portMusicModFileCount(void) { return 0; }

void portMusicSfxLog(const char* name, int delayMs) {
    static const char* const s_Wants = getenv("TTYD_SFX_LOG");
    if (s_Wants != nullptr && s_Wants[0] == '1' && name != nullptr) {
        printf("[sfx log] %s, delay %d ms\n", name, delayMs);
        fflush(stdout);
    }
}

// Missing: whether this game's own badge for the old music is worn, which Paper Mario 64's music gives way to.
int portNostalgicWorn(void) { return 0; }

}  // extern "C"
