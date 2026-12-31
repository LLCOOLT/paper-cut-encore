// Records a run: the player's file at its beginning, what every controller gave in each step, and what else decides how the game
// goes on (steady.h). Played from the same beginning, the game goes the same way, step by step; now and then a number made of the
// game's state is kept, and a run that comes to another one says so. The track and the file are Paper Cut's own (port/replay_track.h,
// replay_file.h). Paper Cut starts the whole program again for a run; here the game's scene begins anew, which a phone can do too.
#include "replays.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <SDL3/SDL_stdinc.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "coop/coop.h"
#include "coop/join.h"
#include "device_keys.h"
#include "encore/features.h"
#include "encore/tools.h"
#include "fast_forward/fast_forward.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "hid/manager.h"
#include "hud/hud.h"
#include "math/random.h"
#include "pce/audio.h"
#include "pce/window.h"
#include "pce/steady.h"
#include "port/boards.h"
#include "port/mods.h"
#include "port/online.h"
#include "port/luigi.h"
#include "port/play_as_text.h"
#include "port/playmodes.h"
#include "port/replay_compat.h"
#include "port/replay_track.h"
#include "port/results_data.h"
#include "port/runs_game.h"
#include "port/settings.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "port/versions.h"
#include "pouch/pouch.h"
#include "runs/runs.h"
#include "speedrun_timer/timer.h"
#include "steady.h"
#include "shared/desktop.h"
#include "shared/shared.h"
#include "sys/time/manager.h"
#include "tool_kit/pad.h"
#include "tool_kit/tools.h"
#include "tool_kit/world.h"
#include "video.h"
#include "wld/fld/manager.h"
#include "wld/fld/player/player.h"

void pce_NoteWait();  // features/paper_cut/flight.cpp

extern "C" {
const char* portBuildVersion(void);
int portSettingsIsOpen(void);
void portSettingsToggle(void);
char* portSettingsTextMake(void);
}

namespace pce {
namespace replays {
namespace {

using features::GetText;
using features::Page;
using features::ToWide;
using port_replay_file::Replay;
namespace stdfs = std::filesystem;

const char EXTENSION[] = ".pcreplay", GHOST_EXTENSION[] = ".ghost";
const unsigned STEPS_PER_SECOND = 30;
// A step is two 60ths, however long it took.
const s32 FIXED_STEP = 2;
const int KEY_END = 0x77;  // F8
const u32 BUTTONS_END = input::Button_L | input::Button_Plus;

enum State {
    STATE_OFF,
    STATE_ASKED,     // it begins once every page is closed
    STATE_PREPARING,  // the file is loaded, and then the scene starts anew once more
    STATE_STARTING,
    STATE_ON,
    STATE_ENDING,  // a replay or a race is over, and the player's own game comes back
};
enum Kind { KIND_RECORD, KIND_PLAY, KIND_RACE };
State s_State = STATE_OFF;
Kind s_Kind = KIND_RECORD;
bool s_IsFilmed = false;
bool s_IsStopAsked = false;
int s_StepsOver = 0;
// How long a leaderboard's run is recorded past its end: whoever watches it sees how it ended.
const int STEPS_AFTER = 30;
bool s_IsTold = false;  // that it went out of step
std::string s_Path;
std::string s_Home;  // the player's own file from before a replay or a race
std::string s_Variable;
int s_StepsHome = 0;  // since the player's own game came back
std::string s_SkippedPlace;  // where R was pressed to go on to the next room; empty: nothing is skipped
Replay s_Replay;
Start s_Start;
s32 s_OldStep = 0;
bool s_IsNextFileAsked = false, s_HasSeenTitle = false;  // the next new file is recorded, under this name
std::string s_NextFileName;

std::u16string FormatTime(unsigned steps) {
    const unsigned seconds = steps / STEPS_PER_SECOND;
    char text[32];
    snprintf(text, sizeof(text), "%u:%02u", seconds / 60, seconds % 60);
    return ToWide(text);
}

std::string GetDate(const char* format) {
    char date[40];
    const time_t now = time(nullptr);
    strftime(date, sizeof(date), format, localtime(&now));
    return date;
}

std::string GetGame() { return std::string(portVersionSelf()->id).substr(0, 6); }

void DropVariable() {
    if (!s_Variable.empty()) {
        SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), s_Variable.c_str());
        s_Variable.clear();
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// The figure of a run, for a race: Paper Cut's own bytes (its ghost_aurora.c), where Mario was in every few steps
// ---------------------------------------------------------------------------------------------------------------------

const unsigned FIGURE_EVERY = 3;
const size_t MAP_NAME = 16, ANIMATION_NAME = 32;
const unsigned NOWHERE = 0xffff;  // the map of a sample without Mario: a battle, a way to another map

struct Sample {
    unsigned map;
    f32 direction, x, y, z;
    unsigned hero = 0, pose = 0;  // PORT_PLAY_AS_*, PORT_ECHO_POSE_*
};
const unsigned HAS_HERO = 0x8000;  // in a step's third number, before the pose and the hero
std::vector<std::string> s_Maps;
std::vector<Sample> s_Samples;

void AddFigure() {
    // (a run that was kept without its figure gets one while it is watched)
    if ((s_Kind != KIND_RECORD && (s_Kind != KIND_PLAY || !s_Replay.ghost.empty() || portReplayFinished() != 0)) || portReplayFrame() % FIGURE_EVERY != 0) {
        return;
    }
    const wld::fld::player::Player* const mario = tools::IsInBattle() || tools::IsLoadingMap() ? nullptr : tools::GetMario();
    if (mario == nullptr) {
        s_Samples.push_back({NOWHERE, 0.0f, 0.0f, 0.0f, 0.0f});
        return;
    }
    const std::string map = pouch::g_PouchData->mapName.c_str();
    const auto known = std::find(s_Maps.begin(), s_Maps.end(), map);
    const unsigned index = static_cast<unsigned>(known - s_Maps.begin());
    if (known == s_Maps.end()) {
        s_Maps.push_back(map);
    }
    Sample sample = {index, mario->m_Direction.m_Dir, mario->m_Position.get_x(), mario->m_Position.get_y(), mario->m_Position.get_z()};
    sample.hero = static_cast<unsigned>(portPlayAs());
    if (!s_Samples.empty() && s_Samples.back().map == index) {
        const Sample& last = s_Samples.back();
        sample.pose = runs::ReadPose(mario->m_Position, math::Vec3(last.x, last.y, last.z));
    }
    s_Samples.push_back(sample);
}

std::string TakeFigure() {
    port_replay_file::Writer out;
    if (!s_Samples.empty()) {
        out.b = "GHST";
        out.u32(FIGURE_EVERY);
        out.u32(static_cast<unsigned>(s_Maps.size()));
        for (std::string map : s_Maps) {
            map.resize(MAP_NAME);
            out.b += map;
        }
        out.u32(0);  // (no names of animations)
        out.u32(static_cast<unsigned>(s_Samples.size()));
        for (const Sample& sample : s_Samples) {
            const unsigned yaw = static_cast<unsigned>(static_cast<int>(sample.direction * 10.0f)) & 0xffff;
            for (const unsigned half : {sample.map, 0u, HAS_HERO | sample.pose << 8 | sample.hero, yaw}) {
                out.u8(half & 0xff);
                out.u8(half >> 8 & 0xff);
            }
            for (const f32 place : {sample.x, sample.y, sample.z}) {
                u32 bits;
                memcpy(&bits, &place, sizeof(bits));
                out.u32(bits);
            }
        }
    }
    s_Maps.clear();
    s_Samples.clear();
    return out.b;
}

std::vector<runs::FigureStep> ReadFigure(const std::string& bytes) {
    std::vector<runs::FigureStep> steps;
    if (portGhostHasTrack(reinterpret_cast<const unsigned char*>(bytes.data()), bytes.size()) == 0) {
        return steps;
    }
    port_replay_file::Reader in{reinterpret_cast<const unsigned char*>(bytes.data()) + 4, bytes.size() - 4};
    const auto skip = [&in](size_t size) {
        const size_t has = std::min(size, in.left);
        in.ok = in.ok && has == size;
        in.p += has;
        in.left -= has;
    };
    const unsigned every = in.u32();
    std::vector<std::string> maps(std::min<size_t>(in.u32(), in.left / MAP_NAME));
    for (std::string& map : maps) {
        const char* const name = reinterpret_cast<const char*>(in.p);
        map.assign(name, strnlen(name, MAP_NAME));
        skip(MAP_NAME);
    }
    skip(static_cast<size_t>(in.u32()) * ANIMATION_NAME);
    const unsigned count = in.u32();
    for (unsigned i = 0; i < count && in.ok; i++) {
        unsigned halves[4];
        for (unsigned& half : halves) {
            half = in.u8();
            half |= in.u8() << 8;
        }
        f32 place[3];
        for (f32& number : place) {
            const u32 bits = in.u32();
            memcpy(&number, &bits, sizeof(number));
        }
        if (in.ok && halves[0] < maps.size()) {
            steps.push_back({static_cast<s32>(static_cast<s64>(i) * every * 1000 / STEPS_PER_SECOND), maps[halves[0]], place[0], place[1], place[2],
                             static_cast<f32>(static_cast<s16>(halves[3])) / 10.0f});
            if (const unsigned hero = halves[2] & 0xff; (halves[2] & HAS_HERO) != 0) {
                steps.back().hero = static_cast<u8>(hero < PORT_PLAY_AS_COUNT ? hero : 0);
                steps.back().pose = static_cast<u8>(halves[2] >> 8 & 0x7f);
            }
        }
    }
    return steps;
}

void BeginRace() { runs::BeginFigureRace(s_Replay.name, ReadFigure(s_Replay.ghost)); }
void EndRace() { runs::EndFigureRace(); }

// ---------------------------------------------------------------------------------------------------------------------
// The settings of the run
// ---------------------------------------------------------------------------------------------------------------------

typedef std::map<std::string, std::string> Values;

Values ReadValues(const std::string& text) {
    Values values;
    size_t at = 0;
    while (at < text.size()) {
        const size_t end = std::min(text.find('\n', at), text.size());
        const std::string line = text.substr(at, end - at);
        const size_t equals = line.find('=');
        if (equals != std::string::npos && equals > 0 && !portdevice::owns(line.substr(0, equals))) {
            values[line.substr(0, equals)] = line.substr(equals + 1);
        }
        at = end + 1;
    }
    return values;
}

Values GetValues() {
    char* const made = portSettingsTextMake();
    const Values values = ReadValues(made != nullptr ? made : "");
    free(made);
    return values;
}

std::string WriteValues(const Values& values) {
    std::string text;
    for (const auto& [key, value] : values) {
        text += key + "=" + value + "\n";
    }
    return text;
}

/** Puts `values` in the place of this player's own. A setting that isn't among them has its first value. */
void TakeValues(const Values& values) {
    for (const auto& [key, value] : GetValues()) {
        int standard = 0;
        if (values.count(key) == 0 && portSettingsDefault(key.c_str(), &standard) != 0 && std::to_string(standard) != value) {
            portSettingsSetForRun(key.c_str(), std::to_string(standard).c_str());
        }
    }
    const Values now = GetValues();
    for (const auto& [key, value] : values) {
        const auto same = now.find(key);
        if (same == now.end() || same->second != value) {
            portSettingsSetForRun(key.c_str(), value.c_str());
        }
    }
    portSettingsApply();
}

/** This player's own, while a replay has those of its recording. Nothing of them is written to the player's file meanwhile. */
struct OwnValues {
    Values values;
    explicit OwnValues(const Values& others) : values(GetValues()) {
        portSettingsSave();
        portSettingsHoldSavesFor(PORT_HOLD_SAVES_REPLAY, 1);
        TakeValues(others);
    }
    ~OwnValues() {
        TakeValues(values);
        portSettingsHoldSavesFor(PORT_HOLD_SAVES_REPLAY, 0);
    }
};
std::unique_ptr<OwnValues> s_OwnValues;

// ---------------------------------------------------------------------------------------------------------------------
// The controllers of a step
// ---------------------------------------------------------------------------------------------------------------------

typedef unsigned char PackedPads[PORT_REPLAY_PADS][PORT_REPLAY_PAD_BYTES];
const int NO_PAD = 0xff;  // the byte where Paper Cut's own say so (replay_file.h, usesMorePads)

void Pack(const input::PlayerState& state, unsigned char* out) {
    memset(out, 0, PORT_REPLAY_PAD_BYTES);
    out[10] = state.connected ? 0 : NO_PAD;
    if (!state.connected) {
        return;
    }
    const u16 buttons = static_cast<u16>(state.buttons);
    const s16 sticks[4] = {static_cast<s16>(state.leftX), static_cast<s16>(state.leftY), static_cast<s16>(state.rightX), static_cast<s16>(state.rightY)};
    memcpy(out, &buttons, sizeof(buttons));
    memcpy(out + 2, sticks, sizeof(sticks));
}

input::PlayerState Unpack(const unsigned char* in) {
    input::PlayerState state = {};
    state.connected = in[10] != NO_PAD;
    u16 buttons;
    s16 sticks[4];
    memcpy(&buttons, in, sizeof(buttons));
    memcpy(sticks, in + 2, sizeof(sticks));
    state.buttons = buttons;
    state.leftX = sticks[0];
    state.leftY = sticks[1];
    state.rightX = sticks[2];
    state.rightY = sticks[3];
    return state;
}

/** Which controllers belong to the run besides player 1's: the players' first, then the others that are there, who may still join. */
void ChoosePads(Start* start) {
    int count = 1;
    for (int player = 1; player < 4; player++) {
        const int pad = coop::IsPlaying(player) ? coop::GetPlayerController(player) : -1;
        if (pad >= 0 && pad < input::PAD_COUNT) {
            start->players[player] = count;
            start->pads[count++] = pad;
        }
    }
    for (int pad = 0; pad < input::PAD_COUNT && count < 4; pad++) {
        if (pad != input::GetHostPad() && input::GetPad(pad).connected && std::find(start->pads, start->pads + count, pad) == start->pads + count) {
            start->pads[count++] = pad;
        }
    }
}

/** The players of the recording take their places, and everybody else has none. */
void SeatPlayers() {
    for (int player = 1; player < 4; player++) {
        coop::Leave(player);
        if (const int place = s_Start.players[player]; place > 0 && place < 4 && s_Start.pads[place] >= 0) {
            coop::Join(player, s_Start.pads[place]);
        }
    }
}

/** What everybody holds in the next step: it is written down, or comes from the recording. */
void NextStep() {
    PackedPads packed;
    portReplayTrackCheck();
    input::Hands hands = input::ReadHands();
    if (s_Kind == KIND_RECORD) {
        if ((hands.player.buttons & BUTTONS_END) == BUTTONS_END) {
            hands.player.buttons &= ~BUTTONS_END;
        }
        Pack(hands.player, packed[0]);
        for (int i = 1; i < PORT_REPLAY_PADS; i++) {
            Pack(s_Start.pads[i] >= 0 ? hands.pads[s_Start.pads[i]] : input::PlayerState(), packed[i]);
        }
    }
    const bool isOn = portReplayTrackStep(packed) != 0;
    input::Hands held;
    if (isOn) {  // (what was kept, also while it is recorded: the bytes hold a little less than the controller gives)
        held.player = Unpack(packed[0]);
        for (int i = 1; i < PORT_REPLAY_PADS; i++) {
            if (s_Start.pads[i] >= 0) {
                held.pads[s_Start.pads[i]] = Unpack(packed[i]);
            }
        }
    }
    held.player.connected = true;
    input::HoldHands(held);
}

// ---------------------------------------------------------------------------------------------------------------------
// Beginning and ending
// ---------------------------------------------------------------------------------------------------------------------

/**
 * The file is loaded twice, and the run begins with the second time. What the game was at before decides which files and scripts are in
 * memory already, and with that how many steps the way into the map takes: after the first time that is the same for everybody.
 */
void Prepare() {
    if (!tools::PutFile(s_Replay.save)) {
        fprintf(stderr, "[replay] the file of the run can't be read\n");
        s_IsStopAsked = true;
    }
    if (s_Kind != KIND_RECORD) {
        s_OwnValues = std::make_unique<OwnValues>(ReadValues(s_Replay.settings));
        SeatPlayers();
    }
}

/** Nothing of the map before is left. */
void BeginRun() {
    tools::PutFile(s_Replay.save);
    s_Maps.clear();
    s_Samples.clear();
    BeginSteady(s_Start, s_Kind == KIND_PLAY);  // (a race, too: both have the same luck, and loading takes both as long)
    if (s_Kind != KIND_RACE) {
        input::HoldHands(input::Hands());
        if (s_Kind == KIND_RECORD) {
            portReplayRecordBegin();
        } else {
            portReplayPlayBegin(s_Replay.runs.data(), s_Replay.runs.size(), s_Replay.checks.data(), s_Replay.checks.size());
        }
    }
    if (s_Replay.board >= 0) {
        portBoardRunArm(s_Replay.board);
    }
    sys::time::g_TimeManager->m_MaxFrameStep = FIXED_STEP;
}

/** The controllers, the clock and the settings are the player's own again. */
void EndRun() {
    // (a replay counts as played until the player's own game is back: what its mode still ends with is none of theirs)
    if (s_Kind != KIND_PLAY) {
        portReplayTrackEnd();
    }
    EndSteady();
    input::LetHandsGo();
    s_OwnValues.reset();
    sys::time::g_TimeManager->m_MaxFrameStep = s_OldStep;
    DropVariable();
}

/** The place of a file: its name and when it was recorded. */
std::string MakePath(const Replay& replay) {
    std::string name = replay.name + " " + replay.date;
    for (char& c : name) {
        if (c == ':') {
            c = '.';
        } else if (static_cast<unsigned char>(c) < ' ' || strchr("<>\"/\\|?*", c) != nullptr) {
            c = '_';
        }
    }
    return GetFolder() + "/" + name + EXTENSION;
}

void EndRecording() {
    size_t runs = 0, checks = 0;
    const PortReplayRun* const track = portReplayRuns(&runs);
    const PortReplayCheck* const numbers = portReplayChecks(&checks);
    s_Replay.runs.assign(track, track + runs);
    s_Replay.checks.assign(numbers, numbers + checks);
    s_Replay.frames = portReplayFrame();
    s_Start.answers = GetAnswers();
    s_Replay.host = WriteStart(s_Start);
    s_Replay.ghost = TakeFigure();
    const int state = portBoardRunState();
    const bool isDone = s_Replay.board >= 0 && state == PORT_BOARD_RUN_DONE;
    s_Replay.boardDone = isDone ? 1 : 0;
    s_Replay.boardFrames = s_Replay.board >= 0 ? portBoardRunFrames() : 0;
    s_Path = MakePath(s_Replay);
    const bool isSaved = s_Replay.frames > 0 && WriteFile(s_Path, s_Replay);
    fprintf(stderr, "[replay] %u steps %s: %s\n", s_Replay.frames, isSaved ? "saved" : "not saved", s_Path.c_str());
    if (!isSaved || s_Replay.board < 0) {
        tools::Notify(isSaved ? GetText("REPLAYS_SAVED", {ToWide(s_Replay.name)}) : GetText("REPLAYS_NOT_SAVED"));
    } else {
        tools::Notify(ToWide(portTr(isDone ? "Run finished and saved: check and upload it in Modes > Leaderboards."
                                           : "The run ended before its end: saved as a replay, not for the board.")));
    }
    portBoardRunDisarm();
    EndRun();
    s_State = STATE_OFF;
}

bool Ask(Kind kind) {
    s_Kind = kind;
    s_State = STATE_ASKED;
    s_IsStopAsked = s_IsTold = false;
    s_SkippedPlace.clear();
    s_StepsOver = 0;
    features::CloseAllPages();
    if (portSettingsIsOpen() != 0) {
        portSettingsToggle();
    }
    tools::WhenFree([] {
        if (s_State != STATE_ASKED) {
            return;
        }
        if (s_Kind == KIND_RECORD) {
            s_Replay.save = tools::KeepFile();
            s_Replay.settings = WriteValues(GetValues());
            s_Start = Start();
            s_Start.seed = static_cast<u32>(math::g_RandomEngine());
            s_Start.time = time(nullptr);
            s_Replay.base = static_cast<unsigned long long>(s_Start.time);
            ChoosePads(&s_Start);
        } else {
            s_Home = tools::KeepFile();
        }
        s_OldStep = sys::time::g_TimeManager->m_MaxFrameStep;
        if (!tools::IsFile(s_Replay.save) || !tools::Restart(Prepare)) {
            tools::Notify(GetText("REPLAYS_FAILED"));
            s_State = STATE_OFF;
            DropVariable();
            return;
        }
        s_State = STATE_PREPARING;
        fprintf(stderr, "[replay] %s %s\n", s_Kind == KIND_RECORD ? "recording" : s_Kind == KIND_PLAY ? "playing" : "racing",
                s_Kind == KIND_RECORD ? s_Replay.name.c_str() : s_Path.c_str());
    });
    return true;
}

/** The file of a run that can be played here, with what it says of its start. */
bool Load(const std::string& path) {
    Replay replay;
    Start start;
    if (GetRefusal() != nullptr || !ReadFile(path, &replay) || replay.game != GetGame() || !ReadStart(replay.host, &start)) {
        return false;
    }
    s_Path = path;
    s_Replay = std::move(replay);
    s_Start = std::move(start);
    return true;
}

void Film() {
    static bool s_IsVideoOn = false;
    if (s_IsFilmed && s_State == STATE_ON) {
        // From the first frame that is played: what loads before it is no part of the replay.
        if (portReplayFrame() == 0) {
            return;
        }
        if (!s_IsVideoOn) {
            s_IsVideoOn = true;
            char date[32];
            const time_t now = time(nullptr);
            strftime(date, sizeof(date), " %Y%m%d_%H%M%S.mp4", localtime(&now));
            std::error_code error;
            stdfs::create_directories(stdfs::u8path(tools::GetUserPath("videos")), error);
            StartVideo(tools::GetUserPath("videos/" + s_Replay.name + date), pce_GetOption("replays.video_size") != 0 ? 1080 : 720);
        }
        AddVideoFrame();
        return;
    }
    s_IsVideoOn = false;
    StopVideo();
    if (const VideoResult result = TakeVideoResult(); result != VIDEO_NOTHING) {
        tools::Notify(GetText(result == VIDEO_SAVED ? "REPLAYS_VIDEO_SAVED" : "REPLAYS_VIDEO_FAILED", {ToWide(s_Replay.name)}));
    }
}


bool IsOver() {
    PortRunPlace place;
    portRunPlace(&place);
    return place.at == PORT_RUN_AT_TITLE || place.at == PORT_RUN_AT_OVER;
}

void ShowLine() {
    static tools::ScreenLine s_Line;  // one row up: the game writes what its buttons do in the corner
    if (s_State != STATE_ON || s_IsFilmed || s_Kind == KIND_RACE) {
        s_Line.hide();
    } else if (s_Kind == KIND_RECORD) {
        s_Line.show(GetText("REPLAYS_RECORDING", {FormatTime(portReplayFrame())}), tools::CORNER_BOTTOM_RIGHT, 1);
    } else {
        s_Line.show(portReplayFinished() != 0 ? GetText("REPLAYS_FINISHED")
                                              : GetText("REPLAYS_PLAYING", {FormatTime(portReplayFrame()), FormatTime(portReplayLength())}),
                    tools::CORNER_BOTTOM_RIGHT, 1);
    }
    s_Line.update();
}

/** Whether the player's own hands ask for the end. */
bool WantsToEnd() {
    static tools::Press s_End;
    const input::Hands hands = input::ReadHands();
    const bool isDown = s_Kind == KIND_RECORD ? tools::IsKeyDown(KEY_END) || (hands.player.buttons & BUTTONS_END) == BUTTONS_END
                        : s_Kind == KIND_PLAY ? (hands.player.buttons & input::Button_B) != 0
                                              : tools::IsKeyDown(KEY_END) || (hands.player.buttons & BUTTONS_END) == BUTTONS_END;
    return s_End.update(isDown && s_State == STATE_ON);
}

// Plus holds a replay still and lets it go on; ZL (and ZR) plays it fast; R plays it fast to the next room or battle, or out of one.
const int FAST = 8;

std::string GetPlaceName() { return std::string(pouch::g_PouchData->mapName.c_str()) + (tools::IsInBattle() ? " battle" : ""); }

/** The picture stands. A step that isn't made is in nobody's way. */
void HoldStill() {
    tools::Press plus;
    audio::SetPaused(true);
    tools::Notify(GetText("REPLAYS_PAUSED"));
    while (!gfx::IsWindowClosing()) {
        pce_NoteWait();
        const u32 buttons = input::ReadHands().player.buttons;
        if (plus.update((buttons & input::Button_Plus) != 0) || (buttons & input::Button_B) != 0) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    tools::HideNotice();
    audio::SetPaused(false);
}

void ControlReplay() {
    static tools::Press s_Plus, s_Next;
    const u32 buttons = input::ReadHands().player.buttons;
    if (s_Next.update((buttons & input::Button_R) != 0)) {
        s_SkippedPlace = GetPlaceName();
    }
    if (!s_SkippedPlace.empty() && (portReplayFinished() != 0 || (!tools::IsLoadingMap() && s_SkippedPlace != GetPlaceName()))) {
        s_SkippedPlace.clear();
    }
    if ((buttons & (input::Button_ZL | input::Button_ZR)) != 0 || !s_SkippedPlace.empty()) {
        features::RequestSpeed(FAST);
    }
    if (s_Plus.update((buttons & input::Button_Plus) != 0)) {
        HoldStill();
    }
}

void UpdateRun() {
    const bool isEnd = WantsToEnd() || s_IsStopAsked;
    if (s_Kind == KIND_RECORD) {
        const int state = portBoardRunState();
        const bool isRunOver = s_Replay.board >= 0 && (state == PORT_BOARD_RUN_DONE || state == PORT_BOARD_RUN_FAILED);
        s_StepsOver = isRunOver ? s_StepsOver + 1 : 0;
        if (isEnd || s_StepsOver > STEPS_AFTER || IsOver()) {
            EndRecording();
            return;
        }
    } else {
        wld::fld::Manager* const field = wld::fld::g_Manager;
        const bool isLost = field->m_GameOverEnd && !features::IsModeOn();
        if (isLost) {
            field->m_GameOverEnd = false;  // the scene is ending already; it comes again instead of the game over
            field->m_ExitRequest = true;
        }
        if (s_Kind == KIND_PLAY && portReplayOutOfStep() >= 0 && !s_IsTold) {
            s_IsTold = true;
            tools::Notify(GetText("REPLAYS_OUT_OF_STEP"));
        }
        // A film ends with the run; else it stands there until the player has seen it.
        if (isEnd || isLost || IsOver() || (s_IsFilmed && portReplayFinished() != 0)) {
            if (s_Kind == KIND_PLAY && s_Replay.ghost.empty() && portReplayFinished() != 0 && portReplayOutOfStep() < 0) {
                s_Replay.ghost = TakeFigure();
                std::ofstream(stdfs::u8path(s_Path + GHOST_EXTENSION), std::ios::binary | std::ios::trunc) << s_Replay.ghost;
            }
            fprintf(stderr, "[replay] over at step %u, %s\n", portReplayFrame(), portReplayOutOfStep() >= 0 ? "out of step" : "in step");
            portBoardRunDisarm();
            EndRace();
            EndRun();
            s_State = STATE_ENDING;
            return;
        }
    }
    if (s_Kind == KIND_PLAY && !s_IsFilmed) {
        ControlReplay();
    }
    CountStep();
    AddFigure();
    if (s_Kind != KIND_RACE) {
        NextStep();
    }
}

/** The player's own game is back. */
void LeaveReplay() {
    s_StepsHome = 0;
    if (portReplayPlaying() != 0) {
        portReplayTrackEnd();
        if (portResultsUp() != 0) {
            gPortResults.act = nullptr;  // the results of the replay's run
            portResultsClosed(PORT_RESULTS_LEAVE);
        }
    }
    s_State = STATE_OFF;
}

/**
 * "Restart and record a hardcore run": the game is back at the title, and the hardcore file that begins next is recorded. Paper Cut
 * starts its program again and records from the title on; here a run begins with a file, so it begins as soon as Mario can walk in it.
 */
void WatchNextFile() {
    if (!s_IsNextFileAsked) {
        return;
    }
    if (!tools::IsInGame()) {
        s_HasSeenTitle = true;
    } else if (s_HasSeenTitle && tools::IsFieldFree()) {
        const int* const next = portSettingsFind("hardcore_next");
        if (portHardcoreActive() != 0 && next != nullptr && *next == 0) {
            AskRecord(s_NextFileName, -1);
        }
        s_IsNextFileAsked = false;  // (another file was chosen: nothing is recorded)
    }
}

void Update() {
    WatchNextFile();
    if (s_State == STATE_PREPARING && !tools::IsRestarting() && tools::IsFieldFree() && tools::Restart(BeginRun)) {
        s_State = STATE_STARTING;
    }
    if (s_State == STATE_STARTING && !tools::IsRestarting()) {
        s_State = STATE_ON;
        if (s_Kind == KIND_RACE) {
            BeginRace();
        }
    }
    if (s_State == STATE_ON) {
        UpdateRun();
    } else if (s_State == STATE_ENDING && !tools::IsRestarting()) {
        // Again and again until the game can leave: it may be loading, or a scene runs.
        if (IsOver()) {
            tools::PutFile(s_Home);  // (the title has no field to go back to)
            LeaveReplay();
        } else if (features::IsModeOn()) {
            features::LeaveMode();
        } else if (!s_Home.empty()) {
            const std::string home = s_Home;
            if (tools::Restart([home] { tools::PutFile(home); })) {
                s_Home.clear();
            }
        } else if (tools::IsInGame() && !tools::IsLoadingMap() && ++s_StepsHome > 2) {
            LeaveReplay();
        }
    }
    ShowLine();
    Film();
}
tools::Task s_Task(Update);

// ---------------------------------------------------------------------------------------------------------------------
// The menu
// ---------------------------------------------------------------------------------------------------------------------

void Open(std::function<std::u16string()> text, std::function<std::vector<Page::Row>()> rows) {
    Page page;
    page.text = std::move(text);
    page.rows = std::move(rows);
    features::OpenPage(page);
}

}  // namespace

std::vector<std::string> GetFiles() {
    std::vector<stdfs::directory_entry> files;
    std::error_code error;
    for (const stdfs::directory_entry& file : stdfs::directory_iterator(stdfs::u8path(GetFolder()), error)) {
        if (file.path().extension() == EXTENSION) {
            files.push_back(file);
        }
    }
    std::sort(files.begin(), files.end(), [](const auto& a, const auto& b) {
        std::error_code none;
        return a.last_write_time(none) > b.last_write_time(none);
    });
    std::vector<std::string> paths;
    for (const stdfs::directory_entry& file : files) {
        paths.push_back(file.path().u8string());
    }
    return paths;
}

namespace {

void SayIfNot(bool isAsked) {
    if (!isAsked) {
        tools::Notify(GetText("REPLAYS_FAILED"));
    }
}

features::OnButton s_Record("replays.record", [] {
    std::string name;
    if (GetRefusal() != nullptr) {
        tools::Notify(ToWide(portTr(GetRefusal())));
    } else if (tools::AskText(GetText("REPLAYS_NAME"), 32, &name)) {
        SayIfNot(AskRecord(name, -1));
    }
});

void OpenReplay(const std::string& path) {
    Replay replay;
    if (!ReadFile(path, &replay)) {
        tools::Notify(GetText("REPLAYS_NOT_READ"));
        return;
    }
    const std::u16string text = GetText("REPLAYS_ONE", {ToWide(replay.name), FormatTime(replay.frames)});
    const bool hasFigure = !replay.ghost.empty();
    Open([text] { return text; }, [path, hasFigure] {
        std::vector<Page::Row> rows;
        rows.push_back({GetText("REPLAYS_PLAY"), [path] { SayIfNot(AskPlay(path, false, nullptr, nullptr)); }});
        if (hasFigure) {
            rows.push_back({GetText("REPLAYS_RACE"), [path] { SayIfNot(AskRace(path)); }});
        }
        rows.push_back({GetText("REPLAYS_VIDEO"), [path] {
            if (IsVideoBusy()) {
                tools::Notify(GetText("REPLAYS_VIDEO_BUSY"));
            } else {
                SayIfNot(AskPlay(path, true, nullptr, nullptr));
            }
        }});
        rows.push_back({GetText("REPLAYS_RENAME"), [path] {
            std::string name;
            Replay named;
            if (s_State == STATE_OFF && tools::AskText(GetText("REPLAYS_NAME"), 32, &name) && !name.empty() && ReadFile(path, &named)) {
                named.name = name;
                features::ClosePage();
                const bool isSaved = WriteFile(MakePath(named), named);
                std::error_code error;
                if (isSaved && MakePath(named) != path) {
                    stdfs::remove(stdfs::u8path(path), error);
                }
                tools::Notify(isSaved ? GetText("REPLAYS_SAVED", {ToWide(name)}) : GetText("REPLAYS_NOT_SAVED"));
            }
        }});
        rows.push_back({GetText("REPLAYS_SHOW"), [path] { SayIfNot(shared::ShowFile(path)); }});
        rows.push_back({GetText("REPLAYS_DELETE"), [path] {
            std::error_code error;
            if (s_State == STATE_OFF) {
                stdfs::remove(stdfs::u8path(path), error);
                features::ClosePage();
            }
        }});
        return rows;
    });
}

bool s_IsFileAsked = false;

/** A friend's replay is copied to the player's own; its figure can be raced then, too. */
void TakeFile() {
    std::string path;
    if (!s_IsFileAsked || !shared::TakeFolderChoice(&path)) {
        return;
    }
    s_IsFileAsked = false;
    Replay replay;
    Start start;
    if (path.empty()) {
        return;
    }
    if (!ReadFile(path, &replay) || replay.game != GetGame() || !ReadStart(replay.host, &start)) {
        tools::Notify(GetText("REPLAYS_NOT_READ"));
        return;
    }
    const stdfs::path place = stdfs::u8path(GetFolder()) / stdfs::u8path(path).filename();
    std::error_code error;
    stdfs::create_directories(place.parent_path(), error);
    stdfs::copy_file(stdfs::u8path(path), place, stdfs::copy_options::skip_existing, error);
    tools::Notify(error ? GetText("REPLAYS_NOT_SAVED") : GetText("REPLAYS_TAKEN", {ToWide(replay.name)}));
}
tools::Task s_TakeFile(TakeFile);

features::OnButton s_List("replays.list", [] {
    Open([] { return GetText(GetFiles().empty() ? "REPLAYS_NONE" : "REPLAYS_WHICH"); }, [] {
        std::vector<Page::Row> rows;
        for (const std::string& path : GetFiles()) {
            rows.push_back({ToWide(stdfs::u8path(path).stem().u8string()), [path] { OpenReplay(path); }});
        }
        if (shared::CanChooseFolder()) {
            rows.push_back({GetText("REPLAYS_FOLDER"), [] { SayIfNot(shared::ShowFolder(GetFolder())); }});
            rows.push_back({GetText("REPLAYS_TAKE"), [] {
                s_IsFileAsked = shared::StartFileChoice(portTr("Replays"), portTr("Replays"), std::string("*") + EXTENSION);
            }});
        }
        return rows;
    });
});

}  // namespace

// ---------------------------------------------------------------------------------------------------------------------
// What the others ask
// ---------------------------------------------------------------------------------------------------------------------

std::string GetFolder() { return std::string(portSettingsUserPath()) + "/replays"; }

bool ReadFile(const std::string& path, Replay* replay) {
    std::ifstream file(stdfs::u8path(path), std::ios::binary);
    const std::string bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    if (!port_replay_file::decode(bytes, *replay) || replay->newerFile) {
        return false;
    }
    if (replay->ghost.empty()) {
        // One that was made as the run was watched, beside the file.
        std::ifstream beside(stdfs::u8path(path + GHOST_EXTENSION), std::ios::binary);
        replay->ghost.assign((std::istreambuf_iterator<char>(beside)), std::istreambuf_iterator<char>());
    }
    return true;
}

bool WriteFile(const std::string& path, const Replay& replay) {
    std::error_code error;
    stdfs::create_directories(stdfs::u8path(path).parent_path(), error);
    // Beside its place first, so that no half of a file is ever there.
    const std::string bytes = port_replay_file::encode(replay);
    const stdfs::path place = stdfs::u8path(path), whole = stdfs::u8path(path + ".new");
    std::ofstream file(whole, std::ios::binary | std::ios::trunc);
    const bool isWritten = file.write(bytes.data(), static_cast<std::streamsize>(bytes.size())).flush().good();
    file.close();
    stdfs::rename(whole, place, error);
    return isWritten && !error;
}

bool AskRecordFromTitle(const std::string& name) {
    if (s_State != STATE_OFF || portStateSyncOn() != 0 || features::IsModeOn() || portGhostRacing() != 0) {
        return false;
    }
    s_NextFileName = name;
    s_IsNextFileAsked = true;
    s_HasSeenTitle = false;
    features::CloseAllPages();
    if (portSettingsIsOpen() != 0) {
        portSettingsToggle();
    }
    if (tools::IsInGame()) {
        shared::GoToTitle();
    }
    return true;
}

const char* GetRefusal() {
    return s_State != STATE_OFF                          ? "Not during a replay."
           : !tools::IsInGame() || tools::IsInBattle()   ? "Start it in the field, with a file loaded."
           : portStateSyncOn() != 0                      ? "Not online or in a replay."
           : features::IsModeOn() || portGhostRacing() != 0 ? "Another mode is running: finish it first."
           : portHardcoreActive() != 0 && !s_IsNextFileAsked ? "Not in a hardcore file."
                                                         : nullptr;
}

bool AskRecord(const std::string& name, int board) {
    if (GetRefusal() != nullptr) {
        return false;
    }
    s_Replay = Replay();
    s_Replay.version = portBuildVersion();
    s_Replay.game = GetGame();
    s_Replay.name = name.empty() ? GetDate("%Y-%m-%d %H-%M-%S") : name;
    s_Replay.date = GetDate("%Y-%m-%d %H:%M:%S");
    s_Replay.start = 1;
    s_Replay.board = board;
    s_Path.clear();
    s_IsFilmed = false;
    return Ask(KIND_RECORD);
}

bool AskPlay(const std::string& path, bool isFilmed, const char* variable, const char* value) {
    if (!Load(path)) {
        return false;
    }
    if (s_Replay.version != portBuildVersion()) {
        tools::Notify(GetText("REPLAYS_OTHER_VERSION"));  // (it plays all the same, as in Paper Cut)
    }
    s_IsFilmed = isFilmed;
    if (variable != nullptr) {
        s_Variable = variable;
        SDL_SetEnvironmentVariable(SDL_GetEnvironment(), variable, value != nullptr ? value : "1", true);
    }
    return Ask(KIND_PLAY);
}

bool AskRace(const std::string& path) {
    s_IsFilmed = false;
    return HasFigure(path) && Load(path) && Ask(KIND_RACE);
}

void Stop() { s_IsStopAsked = s_State != STATE_OFF && s_State != STATE_ENDING; }

const Replay* GetReplay() { return s_State != STATE_OFF ? &s_Replay : nullptr; }
const std::string& GetPath() { return s_Path; }
bool IsEnding() { return s_State == STATE_ENDING; }
bool IsRacing() { return s_State == STATE_ON && s_Kind == KIND_RACE; }
bool IsFilmed() { return s_IsFilmed && s_State != STATE_OFF; }

bool HasFigure(const std::string& path) {
    Replay replay;
    return ReadFile(path, &replay) && !replay.ghost.empty();
}

}  // namespace replays
}  // namespace pce

using namespace pce::replays;

// (a race is the player's own game in another file: like a replay it keeps nothing)
bool pce_IsReplayOff() { return s_State == STATE_OFF || s_State == STATE_ASKED || s_Kind == KIND_RECORD; }
bool pce_IsReplayActive() { return s_State != STATE_OFF; }

extern "C" unsigned long long portOnlineFingerprint(void) { return GetState(); }
extern "C" int portGhostHasTrack(const unsigned char* data, size_t size) { return data != nullptr && size >= 8 && memcmp(data, "GHST", 4) == 0; }
