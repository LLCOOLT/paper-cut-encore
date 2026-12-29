#include "music_comfort.h"

#include <string.h>

#include <map>
#include <string>

#include "bindings/bindings.h"
#include "hud/hud.h"
#include "paper_cut/device_sounds.h"
#include "pce/testing.h"
#include "port/gameplus.h"
#include "port/settings.h"
#include "pouch/pouch.h"
#include "snd/custom_bgm.h"
#include "snd/gogo_s.h"
#include "snd/snd.h"
#include "snd/voice.h"
#include "wld/fld/manager.h"
#include "wld/fld/maplink/manager.h"

extern "C" {
int portStateSyncOn(void);
int portReplayActive(void);
}

// Paper Cut's "Music carries on" and "Music on the map" (Audio > Soundtrack; port/src/common/niceties_pc.c has its game's half).
namespace pce {
namespace music_comfort {
namespace {

bool CarriesOn() {
    static const int* const s_Setting = portSettingsDeclare("music_carry_on", 0, 0, 1);
    return *s_Setting != 0;
}

/** Not over a track of the jukebox's, nor while the music is shuffled, others are here or a replay runs. */
bool MapHasMusic() {
    static const int* const s_Setting = portSettingsDeclare("music_map_preview", 0, 0, 1);
    return *s_Setting != 0 && hud::IsInGame() && !hud::IsInBattle() && portStateSyncOn() == 0 && portReplayActive() == 0 &&
           portJukeboxPlaying() < 0 && portGameplus("music_shuffle") == 0;
}

const u32 CARRY_FRAMES = 5 * 60 * 30;  // five minutes
const u32 REST_FRAMES = 12;            // the cursor stays on a place so long before its music plays
const f32 FADE = 500.0f;
const f32 MAP_VOLUME = 0.45f;

struct Stopped {
    s32 time;    // milliseconds into the music
    u32 frame;   // when it was
    u32 visits;  // s_Visits then
};
std::map<std::string, Stopped> s_Stopped;
u32 s_Visits = 0;  // how often another map was entered
std::string s_Map;

/** The music of the areas. Which track is whose follows from the tracks' names and wasn't compared with the maps' data. */
const struct {
    const char* area;
    const char* music;
} AREAS[] = {
    {"gor", "BGM_FLD_Town_S0_A"}, {"tik", "BGM_FLD_Town_Under_1st"}, {"hei", "BGM_FLD_Plain_S1"}, {"nok", "BGM_FLD_Village_S1"},
    {"gon", "BGM_FLD_Castle_S1_A"}, {"win", "BGM_FLD_Forest_S2"}, {"mri", "BGM_FLD_Big_Tree_S2"}, {"tou", "BGM_FLD_Town_S3"},
    {"usu", "BGM_FLD_Town_S4"}, {"gra", "BGM_FLD_Plain_S4"}, {"jin", "BGM_FLD_Temple_S4"}, {"muj", "BGM_FLD_Island_S5_A"},
    {"dou", "BGM_FLD_Cave_S5"}, {"rsh", "BGM_FLD_Train_Noon_S6"}, {"hom", "BGM_FLD_Station_Home_S6"}, {"eki", "BGM_FLD_Station_Inside_S6_A"},
    {"pik", "BGM_FLD_Hill_S6_A"}, {"bom", "BGM_FLD_Village_S7_A"}, {"moo", "BGM_FLD_Plain_S7_A"}, {"aji", "BGM_FLD_Dungeon_1_S7"},
    {"las", "BGM_FLD_Dungeon_1_S8_A"},
};

const char* s_Wanted = nullptr;  // the music of the place the cursor is on
const char* s_Heard = nullptr;   // what the map plays
u32 s_WantedFrames = 0;
u32 s_MapFrame = 0;              // the last with the map up
bool s_IsRoomPaused = false;
u32 s_ClosedFrame = 0;           // the map was closed then, and its music goes on in case a trip begins
u32 s_ClosedVisits = 0;          // and s_Visits then
bool s_IsArrived = false;        // the music of the place that the trip leads to has begun

bool IsFieldMusic(const char* music) { return strncmp(music, "BGM_FLD_", 8) == 0 || strncmp(music, "BGM_O_stg_", 10) == 0; }

const char* FindMusic(const char* area) {
    for (const auto& entry : AREAS) {
        if (area != nullptr && strncmp(area, entry.area, 3) == 0) {
            return entry.music;
        }
    }
    return nullptr;
}

void PlayMapMusic() {
    snd::CustomBGM* bgm = snd::g_GogoS->GetBGM();
    if (!s_IsRoomPaused) {
        if (bgm->m_MusicBox.isValid() || bgm->m_Stack.empty() || strcmp(bgm->m_Stack.back().m_Channels[0].m_FlagName, s_Wanted) == 0) {
            return;  // the player has put on a track, or this is the room's own music
        }
        bgm->PauseForMusicBox(FADE);
        s_IsRoomPaused = true;
    }
    bgm->m_KeepMusicBox = true;  // round and round
    bgm->PlayMusicBox(paper_cut::GetGalleryMusic(s_Wanted), FADE);
    if (snd::Voice* voice = bgm->m_MusicBox.Get<snd::Voice>()) {
        voice->SetVolume(MAP_VOLUME, snd::Fade(0.0f));
    }
    s_Heard = s_Wanted;
}

void LeaveMap() {
    snd::CustomBGM* bgm = snd::g_GogoS->GetBGM();
    s_IsRoomPaused = false;
    s_ClosedFrame = 0;
    s_IsArrived = false;
    s_Heard = nullptr;
    bgm->m_KeepMusicBox = false;
    if (!bgm->m_Stack.empty() && bgm->m_Stack.back().m_Keep) {
        bgm->ResumeForMusicBox(FADE);
    } else {
        bgm->StopMusicBox(FADE);
    }
}

/** A way out of the room is being taken. */
bool IsLeavingRoom() {
    const wld::fld::Manager* const field = wld::fld::g_Manager;
    if (!hud::IsInGame() || field->m_MaplinkManager == nullptr) {
        return true;  // (between two rooms)
    }
    const s32 step = field->m_MaplinkManager->m_Step;
    return (field->m_MaplinkManager->m_Flags & wld::fld::maplink::Manager::FLAG_EXIT) != 0 ||
           (step >= wld::fld::maplink::Manager::STEP_EXIT_START && step <= wld::fld::maplink::Manager::STEP_EXIT_END);
}

/** After the map: its music goes on to the end of a trip, and otherwise the room's comes back. */
void WaitForTrip() {
    const u32 START_FRAMES = 45, TRIP_FRAMES = 30 * 20;  // so long until a trip has begun, and until it has ended at the most
    const u32 frames = bindings::GetFrame() - s_ClosedFrame;
    if (s_IsArrived || frames > TRIP_FRAMES || (frames > START_FRAMES && s_Visits == s_ClosedVisits && !IsLeavingRoom())) {
        LeaveMap();
    }
}

}  // namespace

void Update() {
    if (pouch::g_PouchData == nullptr || !hud::IsInGame()) {
        s_Stopped.clear();  // the next file's music is another story
        if (pouch::g_PouchData == nullptr) {
            return;
        }
    }
    if (pouch::g_PouchData->mapName != s_Map) {
        s_Map = pouch::g_PouchData->mapName;
        s_Visits++;
    }
    if (s_MapFrame != 0 && bindings::GetFrame() - s_MapFrame > 2) {
        s_MapFrame = 0;
        s_Wanted = nullptr;
        s_WantedFrames = 0;
        if (s_IsRoomPaused) {
            s_ClosedFrame = bindings::GetFrame();
            s_ClosedVisits = s_Visits;
        }
    }
    if (s_IsRoomPaused && s_ClosedFrame != 0 && s_MapFrame == 0) {
        WaitForTrip();
    }
}

}  // namespace music_comfort
}  // namespace pce

void pce_MusicStopped(const char* music, f32 time) {
    using namespace pce::music_comfort;
    if (CarriesOn() && IsFieldMusic(music) && time > 0.0f) {
        s_Stopped[music] = {static_cast<s32>(time), pce::bindings::GetFrame(), s_Visits};
    }
}

s32 pce_GetMusicStart(const char* music, s32 time) {
    using namespace pce::music_comfort;
    if (s_IsRoomPaused && s_ClosedFrame != 0 && IsFieldMusic(music)) {
        // The end of a trip: the music that the map played for this place goes on where it is.
        snd::Voice* const voice = snd::g_GogoS->GetBGM()->m_MusicBox.Get<snd::Voice>();
        s_IsArrived = true;
        if (time == 0 && voice != nullptr && s_Heard != nullptr && strcmp(music, s_Heard) == 0) {
            return static_cast<s32>(voice->GetPlayTime(0));
        }
    }
    if (!CarriesOn() || time != 0) {
        return time;
    }
    const auto stopped = s_Stopped.find(music);
    if (stopped == s_Stopped.end()) {
        return time;
    }
    const Stopped was = stopped->second;
    s_Stopped.erase(stopped);
    // A scene that starts the room's music again wants its beginning.
    if (was.visits == s_Visits || pce::bindings::GetFrame() - was.frame >= CARRY_FRAMES) {
        return time;
    }
    const std::string note = std::string(music) + " from " + std::to_string(was.time);
    pce::testing::Say("music", std::u16string(note.begin(), note.end()));
    return was.time;
}

void pce_MapFrame(const char* area) {
    using namespace pce::music_comfort;
    if (!MapHasMusic()) {
        return;
    }
    s_MapFrame = pce::bindings::GetFrame();
    const char* music = FindMusic(area);
    s_WantedFrames = music == s_Wanted ? s_WantedFrames + 1 : 0;
    s_Wanted = music;
    if (s_Wanted != nullptr && s_Wanted != s_Heard && s_WantedFrames == REST_FRAMES) {
        PlayMapMusic();
    }
}
