// What the runs' scripts need: questions with a list, the clock, results that are kept, and ghosts.
#include "runs/runs.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include "pcc/leaderboard.h"
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include "as/context.h"
#include "as/register.h"
#include "as/string.h"
#include "encore/steady.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "framework/scripts.h"
#include "game_ui/game_ui.h"
#include "hid/manager.h"
#include "hud/hud.h"
#include "math/vec3.h"
#include "mode_kit/story.h"
#include "online/online.h"
#include "msg/lms.h"
#include "msg/tag.h"
#include "port/course_list.h"
#include "port/echoes.h"
#include "port/field_trials.h"
#include "port/mod_host.h"
#include "port/mode_hud.h"
#include "port/luigi.h"
#include "port/play_as_text.h"
#include "port/playmodes.h"
#include "port/replay.h"
#include "nn/os/os_Tick.h"
#include "pce/files.h"
#include "pouch/gsw_event.h"
#include "pouch/pouch.h"
#include "pouch/serialize.h"
#include "pouch/switch.h"
#include "save/data/archive.h"
#include "tool_kit/pad.h"
#include "ui/hud/hud.h"
#include "wld/btl/battle.h"
#include "wld/fld/data.h"
#include "wld/fld/item/data.h"
#include "wld/fld/manager.h"
#include "wld/fld/maplink/manager.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/player/manager.h"
#include "wld/fld/player/player.h"
#include "wld/fld/state.h"

void pce_RunsForgetFoes();  // battle.cpp

namespace stdfs = std::filesystem;
typedef wld::fld::maplink::Manager Links;

namespace {

void Done() { as::Context::current()->done(); }

// ---------------------------------------------------------------------------------------------------------------------
// Files of our own in the save folder. The player's save is never touched.
// ---------------------------------------------------------------------------------------------------------------------

stdfs::path GetPath(const std::string& name) {
    return stdfs::u8path(pce::files::GetSaveDirectory()) / "runs" / stdfs::u8path(name);
}

bool ReadFile(const std::string& name, std::string* text) {
    std::ifstream file(GetPath(name), std::ios::binary);
    if (!file) {
        return false;
    }
    std::ostringstream all;
    all << file.rdbuf();
    *text = all.str();
    return true;
}

/** Writes another file and puts it in the old one's place, so that there is always a whole one. */
bool WriteFile(const std::string& name, const std::string& text) {
    if (portReplayPlaying() != 0) {
        return true;  // (the run of a replay is none of this player's)
    }
    const stdfs::path path = GetPath(name);
    stdfs::path next = path;
    next += ".new";
    std::error_code error;
    stdfs::create_directories(path.parent_path(), error);
    {
        std::ofstream file(next, std::ios::binary);
        file << text;
        file.close();
        if (!file) {
            fprintf(stderr, "[runs] can't write %s\n", name.c_str());
            return false;
        }
    }
    stdfs::rename(next, path, error);
    return !error;
}

// ---------------------------------------------------------------------------------------------------------------------
// Results: the best of each board, best first
// ---------------------------------------------------------------------------------------------------------------------

const size_t RESULTS_KEPT = 10;
const char RESULTS_FILE[] = "results.txt";

/** The boards by name, backed by extern/core's leaderboard store. */
pcc::leaderboard::Store& GetBoards() {
    static pcc::leaderboard::Store s_Store;
    static bool s_IsRead = false;
    std::string text;
    if (!s_IsRead && ReadFile(RESULTS_FILE, &text)) {
        s_Store.LoadText(text);
    }
    s_IsRead = true;
    return s_Store;
}

std::string GetToday() {
    const time_t now = time(nullptr);
    char text[32] = "";
    strftime(text, sizeof(text), "%Y-%m-%d", localtime(&now));
    return text;
}

/** Keeps a result and says which place it took, 1 for the best; 0 when it is not among those that are kept. */
s32 AddResult(const as::string& board, s32 value, bool isMoreBetter) {
    Done();
    if (portReplayPlaying() != 0) {
        return pcc::leaderboard::Store(GetBoards()).Add(board.c_str(), value, GetToday(), isMoreBetter, RESULTS_KEPT);
    }
    pcc::leaderboard::Store& store = GetBoards();
    const s32 place = store.Add(board.c_str(), value, GetToday(), isMoreBetter, RESULTS_KEPT);
    if (place == 0) {
        return 0;
    }
    WriteFile(RESULTS_FILE, store.SaveText());
    return place;
}

s32 GetResultCount(const as::string& board) {
    Done();
    return static_cast<s32>(GetBoards().Count(board.c_str()));
}

/** The result at `place`, from 0; -1 when there is none. */
s32 GetResult(const as::string& board, s32 place) {
    Done();
    const pcc::leaderboard::Entry* result = place >= 0 ? GetBoards().Get(board.c_str(), static_cast<size_t>(place)) : nullptr;
    return result != nullptr ? result->value : -1;
}

as::string GetResultDay(const as::string& board, s32 place) {
    Done();
    const pcc::leaderboard::Entry* result = place >= 0 ? GetBoards().Get(board.c_str(), static_cast<size_t>(place)) : nullptr;
    return as::string(result != nullptr ? result->day.c_str() : "");
}

// ---------------------------------------------------------------------------------------------------------------------
// A run that is kept, to go on with it another day: a few numbers, and what Mario has
// ---------------------------------------------------------------------------------------------------------------------

/** Mario's HP, items and badges, and his partners', as text in the form of the game's own save. */
std::string WriteBelongings() {
    std::vector<u8> buffer(0x100000);
    nn::nlib::MemoryOutputStream stream(buffer.data(), buffer.size());
    save::data::JsonWriter writer;
    writer.m_Generator = new save::data::JsonWriter::Generator();
    const nn::nlib::msgpack::JsonStreamGeneratorSettings settings = {0x100};
    writer.m_Generator->Init(settings);
    writer.m_Generator->Open(&stream);
    writer.writeRoot(static_cast<pouch::PouchStatus&>(*pouch::g_PouchData));
    if (writer.m_Generator->GetErrorValue() != 0) {
        return "";
    }
    return std::string(reinterpret_cast<const char*>(buffer.data()), stream.Pos());
}

bool KeepRun(const as::string& name, s32 first, s32 second) {
    Done();
    return pce::runs::KeepRun(name.c_str(), first, second);
}

s32 GetKept(const as::string& name, s32 index) {
    Done();
    return pce::runs::GetKept(name.c_str(), index);
}

/**
 * Empties the places whose item this game does not know, as after a change to the file: the game looks up every worn badge
 * and would stop at such a name.
 */
void DropUnknown(std::string* items, s32 count) {
    for (s32 i = 0; i < count; i++) {
        if (items[i] != pouch::ITEM_NULL && wld::fld::item::GetData(items[i].c_str()) == nullptr) {
            items[i] = pouch::ITEM_NULL;
        }
    }
}

bool TakeKept(const as::string& name) {
    Done();
    return pce::runs::TakeKept(name.c_str());
}

void DropKept(const as::string& name) {
    Done();
    pce::runs::DropKept(name.c_str());
}

// ---------------------------------------------------------------------------------------------------------------------
// Mario's things and the story
// ---------------------------------------------------------------------------------------------------------------------

bool HasReached(const as::string& event) {
    Done();
    return pce::modes::HasReached(std::string(event.c_str()));
}

bool HasPartner(s32 partner) {
    Done();
    return partner > 0 && partner < pouch::PARTY_COUNT && pouch::g_PouchData->party[partner].joined && !pouch::g_PouchData->party[partner].away;
}

void ClearFlag(const as::string& name) {
    pouch::g_Switch->setGswf(name.c_str(), false);
    Done();
}
bool IsFlagSet(const as::string& name) {
    Done();
    return pouch::g_Switch->getGswf(name.c_str());
}

bool GiveItem(const as::string& item) {
    Done();
    return pouch::g_PouchData->getItem(item.c_str());
}

/** More HP, FP or BP for the rest of the run. */
void Raise(s32 hp, s32 fp, s32 bp) {
    pouch::PouchData& pouch = *pouch::g_PouchData;
    pouch.maxHpBase = static_cast<s16>(pouch.maxHpBase + hp);
    pouch.maxFpBase = static_cast<s16>(pouch.maxFpBase + fp);
    pouch.maxBp = static_cast<s16>(pouch.maxBp + bp);
    pouch.unallocatedBp = static_cast<s16>(pouch.unallocatedBp + bp);
    pouch.reviseMarioParam();
    pouch.hp = static_cast<s16>(std::min<s32>(pouch.hp + hp, pouch.maxHp));
    pouch.fp = static_cast<s16>(std::min<s32>(pouch.fp + fp, pouch.maxFp));
    Done();
}

/** The partner who walks with Mario from the next map on. */
void TakePartner(s32 partner) {
    pouch::g_PouchData->followingParty = partner;
    pouch::g_PouchData->followerPartyId = partner;
    Done();
}

/** What a run has earned for the player's own file, which has to be back first. */
struct Reward {
    std::string flag, item;
    s32 coins;
};
std::vector<Reward> s_Rewards;

/**
 * Promises the item, or coins when `item` is empty. The flag is set in the player's file when it is given, and a file that
 * has the flag gets nothing.
 */
void Promise(const as::string& flag, const as::string& item, s32 coins) {
    s_Rewards.push_back({flag.c_str(), item.c_str(), coins});
    Done();
}

void GiveRewards() {
    for (const Reward& reward : s_Rewards) {
        if (pouch::g_Switch->getGswf(reward.flag.c_str())) {
            continue;
        }
        if (reward.item.empty()) {
            pouch::g_PouchData->coin = static_cast<s16>(std::min<s32>(pouch::g_PouchData->coin + reward.coins, pouch::COIN_MAX));
        } else if (!pouch::g_PouchData->getItem(reward.item.c_str())) {
            fprintf(stderr, "[runs] no room for %s\n", reward.item.c_str());
            continue;
        }
        pouch::g_Switch->setGswf(reward.flag.c_str(), true);
        fprintf(stderr, "[runs] given: %s %d\n", reward.item.c_str(), reward.coins);
    }
    s_Rewards.clear();
}

// ---------------------------------------------------------------------------------------------------------------------
// A question with a list under it (runs.as)
// ---------------------------------------------------------------------------------------------------------------------

struct Question {
    std::u16string text;
    std::vector<std::u16string> rows;
    std::u16string last;  // the row that B takes
    size_t first = 0;
    s32 answer = -1;
} s_Question;

// The game's list has room for six rows.
const size_t ROWS = 6;

std::u16string GetText(const std::string& label) {
    const std::u16string* text = pce::features::FindText(label.c_str());
    return text != nullptr ? *text : pce::features::ToWide(label);
}

void SetQuestion(const as::string& text, const as::string& last) {
    s_Question = Question();
    s_Question.text = pce::features::ToWide(text.c_str());
    s_Question.last = pce::features::ToWide(last.c_str());
    Done();
}
void AddRow(const as::string& text) {
    s_Question.rows.push_back(pce::features::ToWide(text.c_str()));
    Done();
}
s32 GetAnswer() {
    Done();
    return s_Question.answer;
}

/** The tag that opens a list with the lines of the text RUNS_ROWS. B takes the last. */
std::u16string MakeListTag(s32 count) {
    if (count < 2) {
        return {};  // the game\'s list has no look for a single row: the text alone, and A goes on
    }
    const std::u16string label = u"RUNS_ROWS";
    const u16 labelSize = static_cast<u16>(label.size() * sizeof(char16_t));
    const s32 numbers[] = {count - 1, 0};
    std::u16string tag;
    for (u16 part : {static_cast<u16>(LMS_CHAR_TAG), msg::TAG_GROUP_CONTROL, msg::TAG_SELECT,
                     static_cast<u16>(sizeof(labelSize) + labelSize + sizeof(numbers)), labelSize}) {
        tag.push_back(static_cast<char16_t>(part));
    }
    tag += label;
    tag.append(reinterpret_cast<const char16_t*>(numbers), sizeof(numbers) / sizeof(char16_t));
    return tag;
}

/** How many of the question's rows are shown at once: more than fit leave one place for "more". */
size_t GetRoom() { return s_Question.rows.size() < ROWS ? ROWS - 1 : ROWS - 2; }

void ShowRows() {
    std::u16string lines;
    s32 count = 1;
    for (size_t i = s_Question.first; i < s_Question.rows.size() && i < s_Question.first + GetRoom(); i++, count++) {
        lines += s_Question.rows[i] + u"\n";
    }
    if (s_Question.rows.size() > GetRoom()) {
        lines += GetText("RUNS_MORE") + u"\n";
        count++;
    }
    pce::features::SetText("RUNS_ROWS", lines + s_Question.last);
    pce::features::SetText("RUNS_QUESTION", s_Question.text + MakeListTag(count));
    Done();
}

/** True: the question is answered. False: the next rows have to be shown. */
bool TakeRow(s32 row) {
    Done();
    const size_t shown = std::min(GetRoom(), s_Question.rows.size() - s_Question.first);
    if (row >= 0 && static_cast<size_t>(row) < shown) {
        s_Question.answer = static_cast<s32>(s_Question.first) + row;
        return true;
    }
    if (static_cast<size_t>(row) == shown && s_Question.rows.size() > GetRoom()) {
        s_Question.first += GetRoom();
        if (s_Question.first >= s_Question.rows.size()) {
            s_Question.first = 0;
        }
        return false;
    }
    s_Question.answer = -1;
    return true;
}

/** Says a line in passing, while the game goes on. (The banner of the places' names is only for those.) */
void Notice(const as::string& text, int frames) {
    Done();
    pce::game_ui::Notice(pce::features::ToWide(text.c_str()), frames);
}

// ---------------------------------------------------------------------------------------------------------------------
// The clock: the file's play time, which also runs in menus, in battles and between maps
// ---------------------------------------------------------------------------------------------------------------------

/** A race against a figure of a run that was recorded with its controllers: its clock is the replay's own, which counts steps. */
bool s_IsFileRace = false;

s32 GetMilliseconds() {
    if (s_IsFileRace) {
        return static_cast<s32>(pce_GetSteadyMilliseconds(0));
    }
    const nn::os::Tick tick = {static_cast<int64_t>(pouch::g_PouchData->playTime)};
    // From the first call on, so that the number stays small.
    static s64 s_Start = -1;
    const s64 now = nn::os::ConvertToTimeSpan(tick).m_NanoSeconds / 1000000;
    if (s_Start < 0 || now < s_Start) {
        s_Start = now;
    }
    return static_cast<s32>(now - s_Start);
}
s32 GetClock() {
    Done();
    return GetMilliseconds();
}

as::string GetTimeText(s32 milliseconds) {
    Done();
    char text[32];
    snprintf(text, sizeof(text), "%d:%02d.%02d", milliseconds / 60000, milliseconds / 1000 % 60, milliseconds / 10 % 100);
    return as::string(text);
}

/** A number for a run without a seed, from 1 to 99999. */
s32 MakeSeed() {
    Done();
    static std::random_device s_Device;
    return static_cast<s32>(pce_GetSeed(s_Device()) % 99999) + 1;
}
/** The day as a number, for what is the same for everybody on one day. */
s32 GetDay() {
    Done();
    return static_cast<s32>(pce_GetTime() / 86400);
}

// ---------------------------------------------------------------------------------------------------------------------
// Where Mario is
// ---------------------------------------------------------------------------------------------------------------------

wld::chr::Chr* GetMario() {
    if (wld::fld::player::g_Manager != nullptr) {
        for (wld::chr::Chr& chr : wld::fld::player::g_Manager->m_ChrList) {
            return &chr;
        }
    }
    return nullptr;
}

bool IsOnField() {
    const wld::fld::Manager* field = wld::fld::g_Manager;
    const wld::fld::StateManager* states = field != nullptr ? field->m_StateManager : nullptr;
    return states != nullptr && states->m_Current != nullptr && states->m_Current->m_Id == wld::fld::STATE_FIELD_MAIN &&
           field->m_MaplinkManager->m_Step == Links::STEP_FIELD;
}

as::string GetMap() {
    Done();
    return as::string(pouch::g_PouchData->mapName.c_str());
}
/** Whether Mario is in a map and no way in or out of it runs. */
bool IsSettled() {
    Done();
    return IsOnField() && !wld::fld::g_Manager->isBattle();
}

// ---------------------------------------------------------------------------------------------------------------------
// Ghosts: where Mario was at which time, about ten times a second
// ---------------------------------------------------------------------------------------------------------------------

struct Step {
    s32 time;
    std::string map;
    f32 x, y, z, direction;
    u8 hero, pose;  // PORT_PLAY_AS_*, PORT_ECHO_POSE_*
};
const s32 STEP_TIME = 100;
/** Whether there is a ghost to run; runs::ShowGhost shows it until StopGhost. */
bool s_IsGhostOn = false;
const size_t STEPS_KEPT = 10 * 60 * 10;  // ten minutes

struct Recording {
    bool isOn = false;
    s32 start = 0;
    std::vector<Step> steps;
} s_Recording;
std::vector<Step> s_Ghost;
std::string s_GhostName;

/** How a race goes: each room that both were in, in the same order, is a split. */
struct Race {
    size_t at = 0;    // the ghost's step where he came into the last one
    int splits = 0;
    s32 delta = 0;    // against the ghost in the last one
    s32 finish = -1;  // Mario's time as he came into the ghost's last room
    std::string map;
} s_Race;

void StartRecording() {
    s_Recording = Recording();
    s_Recording.isOn = true;
    s_Recording.start = GetMilliseconds();
    Done();
}
void StopRecording() {
    s_Recording.isOn = false;
    Done();
}

void Record() {
    const wld::chr::Chr* mario = GetMario();
    const s32 now = GetMilliseconds() - s_Recording.start;
    if (mario == nullptr || !IsOnField() || wld::fld::g_Manager->isBattle() || (!s_IsFileRace && s_Recording.steps.size() >= STEPS_KEPT) ||
        (!s_Recording.steps.empty() && now - s_Recording.steps.back().time < STEP_TIME)) {
        return;
    }
    if (s_IsGhostOn && s_Race.map != pouch::g_PouchData->mapName) {
        const bool isFirst = s_Race.map.empty();
        s_Race.map = pouch::g_PouchData->mapName;
        for (size_t i = s_Race.at + 1; !isFirst && i < s_Ghost.size(); i++) {
            if (s_Ghost[i].map == s_Race.map && s_Ghost[i - 1].map != s_Race.map) {
                s_Race.at = i;
                s_Race.splits++;
                s_Race.delta = now - s_Ghost[i].time;
                const bool isLastRoom = std::all_of(s_Ghost.begin() + static_cast<ptrdiff_t>(i), s_Ghost.end(),
                                                    [](const Step& step) { return step.map == s_Race.map; });
                s_Race.finish = isLastRoom && s_Race.finish < 0 ? now : s_Race.finish;
                break;
            }
        }
    }
    u8 pose = PORT_ECHO_POSE_STAND;
    if (!s_Recording.steps.empty() && s_Recording.steps.back().map == pouch::g_PouchData->mapName) {
        const Step& last = s_Recording.steps.back();
        pose = pce::runs::ReadPose(mario->m_Position, math::Vec3(last.x, last.y, last.z));
    }
    if (s_IsFileRace) {
        s_Recording.steps.clear();  // (only the last one is asked for)
    }
    s_Recording.steps.push_back({now, pouch::g_PouchData->mapName.c_str(), mario->m_Position.get_x(), mario->m_Position.get_y(),
                                 mario->m_Position.get_z(), mario->m_Direction.m_Dir, static_cast<u8>(portPlayAs()), pose});
}

/** A race was won: its recording ends at the ghost's goal, so that the goal stays where it is from race to race. */
void EndAtGoal() {
    Done();
    if (!s_Recording.steps.empty() && !s_Ghost.empty()) {
        Step goal = s_Ghost.back();
        goal.time = std::max(GetMilliseconds() - s_Recording.start, s_Recording.steps.back().time);
        s_Recording.steps.push_back(goal);
    }
}

void KeepRecording(const as::string& name) {
    Done();
    // Standing still at the end (while L and R are held) is not a part of the way.
    std::vector<Step>& steps = s_Recording.steps;
    while (steps.size() > 1) {
        const Step &last = steps.back(), &before = steps[steps.size() - 2];
        if (last.map != before.map || fabsf(last.x - before.x) + fabsf(last.y - before.y) + fabsf(last.z - before.z) > 0.01f) {
            break;
        }
        steps.pop_back();
    }
    std::string text;
    for (const Step& step : s_Recording.steps) {
        char line[160];
        snprintf(line, sizeof(line), "%d %s %.2f %.2f %.2f %.1f %d %d\n", step.time, step.map.c_str(), step.x, step.y, step.z, step.direction,
                 step.hero, step.pose);
        text += line;
    }
    WriteFile("ghost_" + std::string(name.c_str()) + ".txt", text);
}

bool LoadGhost(const as::string& name) {
    Done();
    s_Ghost.clear();
    s_GhostName = name.c_str();
    std::string text;
    if (!ReadFile("ghost_" + std::string(name.c_str()) + ".txt", &text)) {
        return false;
    }
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        std::istringstream words(line);
        Step step = {};
        if (!(words >> step.time >> step.map >> step.x >> step.y >> step.z >> step.direction)) {
            break;
        }
        int hero = 0, pose = PORT_ECHO_POSE_STAND;
        if (words >> hero >> pose) {  // (older recordings have neither)
            step.hero = static_cast<u8>(hero > 0 && hero < PORT_PLAY_AS_COUNT ? hero : 0);
            step.pose = static_cast<u8>(pose);
        }
        s_Ghost.push_back(step);
    }
    return !s_Ghost.empty();
}

/** The two steps around `time`: where the ghost is between them. False when it is in another map then. */
bool FindGhost(s32 time, math::Vec3* position, f32* direction, const Step** step = nullptr) {
    const auto next = std::upper_bound(s_Ghost.begin(), s_Ghost.end(), time, [](s32 at, const Step& step) { return at < step.time; });
    if (next == s_Ghost.begin() || next == s_Ghost.end()) {
        return false;
    }
    const Step& from = *(next - 1);
    if (from.map != pouch::g_PouchData->mapName.c_str()) {
        return false;
    }
    const bool isSameMap = next->map == from.map && next->time > from.time;
    const f32 part = isSameMap ? static_cast<f32>(time - from.time) / static_cast<f32>(next->time - from.time) : 0.0f;
    *position = math::Vec3(from.x + (next->x - from.x) * part, from.y + (next->y - from.y) * part, from.z + (next->z - from.z) * part);
    *direction = from.direction;
    if (step != nullptr) {
        *step = isSameMap ? &*next : &from;
    }
    return true;
}
bool IsGhostHere(s32 time) {
    Done();
    math::Vec3 position;
    f32 direction;
    return FindGhost(time, &position, &direction);
}
math::Vec3 GetGhostPosition(s32 time) {
    Done();
    math::Vec3 position(0.0f, 0.0f, 0.0f);
    f32 direction;
    FindGhost(time, &position, &direction);
    return position;
}
f32 GetGhostDirection(s32 time) {
    Done();
    math::Vec3 position;
    f32 direction = 0.0f;
    FindGhost(time, &position, &direction);
    return direction;
}

/** Shows whom the recording is of, half see-through and pale blue, so that nobody takes him for Mario. False: he is not in this map now. */
bool ShowRacer(s32 time) {
    Done();
    pce::online::Walk walk;
    const Step* step = nullptr;
    if (!FindGhost(time, &walk.place, &walk.turn, &step) || !pce::online::ReadPoseWalk(step->pose, &walk)) {
        pce::online::HideWalker(pce::online::RACER);
        return false;
    }
    FindGhost(time, &walk.place, &walk.turn);
    walk.hero = step->hero;
    walk.tint = 0x8cbfffc0;
    return pce::online::ShowWalker(pce::online::RACER, walk, 0.5f);
}
void HideRacer() {
    Done();
    pce::online::HideWalker(pce::online::RACER);
}

std::string FormatMs(s32 milliseconds) {
    const s32 ms = std::max<s32>(0, milliseconds);
    char text[32];
    snprintf(text, sizeof(text), "%d:%02d.%02d", ms / 60000, ms / 1000 % 60, ms / 10 % 100);
    return text;
}

/** The clock of a run that is recorded, and how far it is from the ghost's, in the modes' box at the top right (port/mode_hud.h). */
void ShowClock(void*) {
    // (a race and a time trial have the time in their own box; the pause menu has its tabs here)
    if (!s_Recording.isOn || !pce::hud::IsInGame() || portGhostRacing() != 0 || portCourseActive() >= 0 || portFieldTrialActive() >= 0 ||
        ui::hud::g_WinWork.openStep != ui::hud::WIN_OPEN_STEP_CLOSED) {
        return;
    }
    const s32 elapsed = std::max<s32>(0, GetMilliseconds() - s_Recording.start);
    portModeHudBox(PORT_MODE_HUD_RIGHT, 0.0f);
    if (s_IsGhostOn && !s_Ghost.empty()) {
        const s32 delta = elapsed - s_Ghost.back().time;
        const bool isAhead = delta <= 0;
        portModeHudRow(FormatMs(elapsed).c_str(), PORT_MODE_HUD_INK, ((isAhead ? "-" : "+") + FormatMs(isAhead ? -delta : delta)).c_str(),
                       isAhead ? PORT_MODE_HUD_GOOD : PORT_MODE_HUD_BAD, PORT_MODE_HUD_NORMAL);
    } else {
        portModeHudRow("REC", PORT_MODE_HUD_GOLD, FormatMs(elapsed).c_str(), PORT_MODE_HUD_INK, PORT_MODE_HUD_NORMAL);
    }
}

const bool s_IsClockSet = (portModHostAddDraw(ShowClock, nullptr), true);
bool StartGhost() {
    Done();
    s_IsGhostOn = !s_Ghost.empty();
    s_Race = Race();
    return s_IsGhostOn;
}
void StopGhost() {
    s_IsGhostOn = false;
    Done();
}
bool IsGhostOn() {
    Done();
    return s_IsGhostOn;
}

/** The first or the last step of the loaded ghost: its map, its place, and the time of the last. */
const Step& GetEnd(bool isLast) {
    static const Step s_None = {};
    return s_Ghost.empty() ? s_None : isLast ? s_Ghost.back() : s_Ghost.front();
}
as::string GetGhostMap(bool isLast) {
    Done();
    return as::string(GetEnd(isLast).map.c_str());
}
math::Vec3 GetGhostEnd(bool isLast) {
    Done();
    const Step& step = GetEnd(isLast);
    return math::Vec3(step.x, step.y, step.z);
}
/** Where the ghost begins, in the form in which mode::GoTo takes a place. */
as::string GetGhostStart() {
    Done();
    const Step& step = GetEnd(false);
    char place[120];
    snprintf(place, sizeof(place), "*%.2f,%.2f,%.2f,%.1f", step.x, step.y, step.z, step.direction);
    return as::string(place);
}
s32 GetGhostTime() {
    Done();
    return GetEnd(true).time;
}

// ---------------------------------------------------------------------------------------------------------------------

/** While it is on, a lost battle with an enemy of the field brings Mario back to the field: no game over in a run. */
bool s_IsSafe = false;
void SetSafe(bool isSafe) {
    s_IsSafe = isSafe;
    Done();
}
void KeepSafe() {
    if (wld::fld::npc::g_Manager == nullptr || wld::fld::g_Manager->isBattle()) {
        return;
    }
    for (wld::chr::Chr& chr : wld::fld::npc::g_Manager->m_ChrList) {
        static_cast<wld::fld::npc::Npc&>(chr).m_BattleSetData.m_Flags |= wld::btl::BATTLESET_FLAG_LOSS_ALLOWED;
    }
}

// While a script asks for L and R, the two together are for it alone: L by itself opens the partner ring in the game.
s32 s_StopAskedFrames = 0;
bool s_AreBothHeld = false;
pce::tools::PadFilter s_StopFilter(pce::tools::PAD_ORDER_REPLAY, [](pce::tools::Pad* pad) {
    const u32 both = hid::PAD_L | hid::PAD_R;
    s_AreBothHeld = (pad->hold & both) == both;
    if (s_StopAskedFrames > 0) {
        s_StopAskedFrames--;
        pad->hold &= s_AreBothHeld ? ~both : ~0u;
    }
});

/** Whether L and R have been held for a second: Mario wants to stop. For a script that asks in every frame. */
bool WantsToStop() {
    Done();
    static s32 s_Since = -1;  // when both went down; -2 once this press has been answered
    s_StopAskedFrames = 3;
    if (!s_AreBothHeld) {
        s_Since = -1;
        return false;
    }
    const s32 now = GetMilliseconds();
    if (s_Since == -1 || s_Since > now) {
        s_Since = now;
    }
    if (s_Since < 0 || now - s_Since < 1000) {
        return false;
    }
    s_Since = -2;
    return true;
}

/** A character of the game by its name, or the plain Goomba when there is none: the game would stop at a wrong name. */
as::string ChooseFigure(const as::string& id) {
    Done();
    if (wld::fld::data::FindNpcData(id.c_str()) != nullptr) {
        return id;
    }
    fprintf(stderr, "[runs] no figure is called %s\n", id.c_str());
    return as::string("NPCクリボー");
}

/** Whether the figure can be shown and moved. Unlike npc::WaitIsReady it may be asked when the figure's map is gone. */
bool IsReady(wld::fld::npc::NpcHandle handle) {
    Done();
    const wld::fld::npc::Npc* npc = handle.get();
    return npc != nullptr && npc->m_StateReady;
}

as::RegisterNamespace s_Namespace("runs");
as::RegisterGlobalFunction s_IsReady("runs", asFUNCTION(IsReady), "bool IsReady(npc::Handle figure)");
as::RegisterGlobalFunction s_WantsToStop("runs", asFUNCTION(WantsToStop), "bool WantsToStop()");
as::RegisterGlobalFunction s_ChooseFigure("runs", asFUNCTION(ChooseFigure), "string ChooseFigure(const string& id)");
as::RegisterGlobalFunction s_AddResult("runs", asFUNCTION(AddResult), "int AddResult(const string& board, int value, bool is_more_better)");
as::RegisterGlobalFunction s_GetResultCount("runs", asFUNCTION(GetResultCount), "int GetResultCount(const string& board)");
as::RegisterGlobalFunction s_GetResult("runs", asFUNCTION(GetResult), "int GetResult(const string& board, int place)");
as::RegisterGlobalFunction s_GetResultDay("runs", asFUNCTION(GetResultDay), "string GetResultDay(const string& board, int place)");
as::RegisterGlobalFunction s_KeepRun("runs", asFUNCTION(KeepRun), "bool KeepRun(const string& name, int first, int second)");
as::RegisterGlobalFunction s_GetKept("runs", asFUNCTION(GetKept), "int GetKept(const string& name, int index)");
as::RegisterGlobalFunction s_TakeKept("runs", asFUNCTION(TakeKept), "bool TakeKept(const string& name)");
as::RegisterGlobalFunction s_DropKept("runs", asFUNCTION(DropKept), "void DropKept(const string& name)");
as::RegisterGlobalFunction s_HasReached("runs", asFUNCTION(HasReached), "bool HasReached(const string& event)");
as::RegisterGlobalFunction s_HasPartner("runs", asFUNCTION(HasPartner), "bool HasPartner(int partner)");
as::RegisterGlobalFunction s_ClearFlag("runs", asFUNCTION(ClearFlag), "void ClearFlag(const string& name)");
as::RegisterGlobalFunction s_IsFlagSet("runs", asFUNCTION(IsFlagSet), "bool IsFlagSet(const string& name)");
as::RegisterGlobalFunction s_GiveItem("runs", asFUNCTION(GiveItem), "bool GiveItem(const string& item)");
as::RegisterGlobalFunction s_Raise("runs", asFUNCTION(Raise), "void Raise(int hp, int fp, int bp)");
as::RegisterGlobalFunction s_TakePartner("runs", asFUNCTION(TakePartner), "void TakePartner(int partner)");
as::RegisterGlobalFunction s_Promise("runs", asFUNCTION(Promise), "void Promise(const string& flag, const string& item, int coins)");
as::RegisterGlobalFunction s_SetQuestion("runs", asFUNCTION(SetQuestion), "void SetQuestion(const string& text, const string& last)");
as::RegisterGlobalFunction s_AddRow("runs", asFUNCTION(AddRow), "void AddRow(const string& text)");
as::RegisterGlobalFunction s_GetAnswer("runs", asFUNCTION(GetAnswer), "int GetAnswer()");
as::RegisterGlobalFunction s_ShowRows("runs", asFUNCTION(ShowRows), "void ShowRows()");
as::RegisterGlobalFunction s_TakeRow("runs", asFUNCTION(TakeRow), "bool TakeRow(int row)");
as::RegisterGlobalFunction s_Notice("runs", asFUNCTION(Notice), "void Notice(const string& text, int frames)");
as::RegisterGlobalFunction s_GetClock("runs", asFUNCTION(GetClock), "int GetClock()");
as::RegisterGlobalFunction s_GetTimeText("runs", asFUNCTION(GetTimeText), "string GetTimeText(int milliseconds)");
as::RegisterGlobalFunction s_MakeSeed("runs", asFUNCTION(MakeSeed), "int MakeSeed()");
as::RegisterGlobalFunction s_GetDay("runs", asFUNCTION(GetDay), "int GetDay()");
as::RegisterGlobalFunction s_GetMap("runs", asFUNCTION(GetMap), "string GetMap()");
as::RegisterGlobalFunction s_IsSettled("runs", asFUNCTION(IsSettled), "bool IsSettled()");
as::RegisterGlobalFunction s_StartRecording("runs", asFUNCTION(StartRecording), "void StartRecording()");
as::RegisterGlobalFunction s_StopRecording("runs", asFUNCTION(StopRecording), "void StopRecording()");
as::RegisterGlobalFunction s_KeepRecording("runs", asFUNCTION(KeepRecording), "void KeepRecording(const string& name)");
as::RegisterGlobalFunction s_EndAtGoal("runs", asFUNCTION(EndAtGoal), "void EndAtGoal()");
as::RegisterGlobalFunction s_LoadGhost("runs", asFUNCTION(LoadGhost), "bool LoadGhost(const string& name)");
as::RegisterGlobalFunction s_IsGhostHere("runs", asFUNCTION(IsGhostHere), "bool IsGhostHere(int time)");
as::RegisterGlobalFunction s_GetGhostPosition("runs", asFUNCTION(GetGhostPosition), "math::Vec3 GetGhostPosition(int time)");
as::RegisterGlobalFunction s_GetGhostDirection("runs", asFUNCTION(GetGhostDirection), "f32 GetGhostDirection(int time)");
as::RegisterGlobalFunction s_StartGhost("runs", asFUNCTION(StartGhost), "bool StartGhost()");
as::RegisterGlobalFunction s_ShowRacer("runs", asFUNCTION(ShowRacer), "bool ShowRacer(int time)");
as::RegisterGlobalFunction s_HideRacer("runs", asFUNCTION(HideRacer), "void HideRacer()");
as::RegisterGlobalFunction s_StopGhost("runs", asFUNCTION(StopGhost), "void StopGhost()");
as::RegisterGlobalFunction s_IsGhostOnFunction("runs", asFUNCTION(IsGhostOn), "bool IsGhostOn()");
as::RegisterGlobalFunction s_GetGhostMap("runs", asFUNCTION(GetGhostMap), "string GetGhostMap(bool is_last)");
as::RegisterGlobalFunction s_GetGhostEnd("runs", asFUNCTION(GetGhostEnd), "math::Vec3 GetGhostEnd(bool is_last)");
as::RegisterGlobalFunction s_GetGhostStart("runs", asFUNCTION(GetGhostStart), "string GetGhostStart()");
as::RegisterGlobalFunction s_GetGhostTime("runs", asFUNCTION(GetGhostTime), "int GetGhostTime()");
as::RegisterGlobalFunction s_SetSafe("runs", asFUNCTION(SetSafe), "void SetSafe(bool is_safe)");

}  // namespace

namespace pce {
namespace runs {

/** `name`.txt holds the numbers and the partners' HP, `name`.json the rest. */
bool KeepRun(const std::string& name, int first, int second) {
    if (portReplayPlaying() != 0) {
        return true;  // (the kept run is the player's, not the replay's)
    }
    const std::string belongings = WriteBelongings();
    if (belongings.empty()) {
        return false;
    }
    std::string numbers = std::to_string(first) + " " + std::to_string(second);
    for (const pouch::PouchParty& member : pouch::g_PouchData->party) {
        numbers += " " + std::to_string(member.hp);
    }
    // The numbers come last: without them there is no run.
    return WriteFile(name + ".json", belongings) && WriteFile(name + ".txt", numbers + "\n");
}

/** Number `index` of the kept run; -1 when none is kept. */
int GetKept(const std::string& name, int index) {
    std::string text;
    if (!ReadFile(name + ".txt", &text)) {
        return -1;
    }
    std::istringstream words(text);
    s32 value = -1;
    for (s32 i = 0; i <= index; i++) {
        if (!(words >> value)) {
            return -1;
        }
    }
    return value;
}

/** Gives Mario what he had. Only for a mode, which puts the player's own things back afterwards. */
bool TakeKept(const std::string& name) {
    std::string numbers, belongings;
    if (!pce::features::IsModeOn() || !ReadFile(name + ".txt", &numbers) ||
        !ReadFile(name + ".json", &belongings)) {
        return false;
    }
    nn::nlib::MemoryInputStream stream(reinterpret_cast<u8*>(&belongings[0]), belongings.size());
    save::data::JsonReader reader(&stream);
    pouch::PouchStatus status = static_cast<pouch::PouchStatus&>(*pouch::g_PouchData);
    reader.readRoot(status);
    if (reader.error() != 0) {
        fprintf(stderr, "[runs] the kept run %s can't be read\n", name.c_str());
        return false;
    }
    DropUnknown(status.haveItems, pouch::HAVE_ITEM_COUNT);
    DropUnknown(status.haveBadges, pouch::BADGE_COUNT);
    DropUnknown(status.equipBadges, pouch::BADGE_COUNT);
    status.hp = std::max<s16>(status.hp, 1);
    static_cast<pouch::PouchStatus&>(*pouch::g_PouchData) = status;
    std::istringstream words(numbers);
    s32 first, second;
    words >> first >> second;
    for (pouch::PouchParty& member : pouch::g_PouchData->party) {
        s32 hp;
        if (words >> hp) {
            member.hp = static_cast<s16>(std::min<s32>(std::max(hp, 1), member.maxHp));
        }
    }
    return true;
}

void DropKept(const std::string& name) {
    if (portReplayPlaying() != 0) {
        return;
    }
    std::error_code error;
    stdfs::remove(GetPath(name + ".txt"), error);
    stdfs::remove(GetPath(name + ".json"), error);
}

}  // namespace runs
}  // namespace pce

void pce::runs::BeginFigureRace(const std::string& name, const std::vector<FigureStep>& steps) {
    static as::ScriptHandle s_Script;
    s_Ghost.clear();
    for (const FigureStep& step : steps) {
        s_Ghost.push_back({step.time, step.map, step.x, step.y, step.z, step.direction, step.hero, step.pose});
    }
    s_GhostName = name;
    s_IsFileRace = true;
    s_IsGhostOn = true;
    s_Race = Race();
    s_Recording = Recording();
    s_Recording.isOn = true;
    if (s_Script.get() == nullptr) {
        s_Script = pce::features::LoadScript("runs/runs.as");
    }
    if (s_Script.get() != nullptr) {
        as::g_Manager->createNamedContext("figure", s_Script, "void runs::ShowGhost()", 0, 0, as::CONTEXT_MAIN_THREAD);
    }
}

u8 pce::runs::ReadPose(const math::Vec3& now, const math::Vec3& last) {
    const f32 LEAST = 0.3f;
    const f32 up = now.get_y() - last.get_y();
    if (fabsf(up) > LEAST) {
        return up > 0.0f ? PORT_ECHO_POSE_JUMP : PORT_ECHO_POSE_FALL;
    }
    return hypotf(now.get_x() - last.get_x(), now.get_z() - last.get_z()) > LEAST ? PORT_ECHO_POSE_RUN : PORT_ECHO_POSE_STAND;
}

void pce::runs::EndFigureRace() {
    if (s_IsFileRace) {
        s_IsFileRace = s_IsGhostOn = s_Recording.isOn = false;
        s_Recording = Recording();
        s_Ghost.clear();
    }
}

void pce_RunsFrame() {
    if (s_IsFileRace) {
        Record();
    }
    if (!pce::features::IsModeOn()) {
        if (s_IsFileRace) {
            return;
        }
        // However the mode ended, nothing of it stays.
        s_Recording.isOn = false;
        s_IsSafe = false;
        s_IsGhostOn = false;
        pce_RunsForgetFoes();
        if (!s_Rewards.empty() && pouch::g_PouchData != nullptr && pouch::g_Switch != nullptr) {
            GiveRewards();
        }
        return;
    }
    if (s_IsSafe) {
        KeepSafe();
    }
    if (s_Recording.isOn && !s_IsFileRace) {
        Record();
    }
}

// A ghost race for Paper Cut's box over the game (port/playmodes.h): only the races of features/ghost_races, not the best run
// that goes along in a time trial.
extern "C" {

int portGhostRacing(void) { return s_IsGhostOn && s_Recording.isOn && (s_IsFileRace || s_GhostName.compare(0, 6, "route_") == 0) ? 1 : 0; }
const char* portGhostRaceName(void) { return s_GhostName.c_str(); }
double portGhostRaceSeconds(void) { return portGhostRacing() != 0 ? (GetMilliseconds() - s_Recording.start) / 1000.0 : 0.0; }
int portGhostDelta(float* seconds) {
    *seconds = static_cast<float>(s_Race.delta) / 1000.0f;
    return portGhostRacing() != 0 ? s_Race.splits : 0;
}
int portGhostSplits(void) { return portGhostRacing() != 0 ? s_Race.splits : 0; }
int portGhostDone(double* seconds) {
    *seconds = s_Ghost.empty() ? 0.0 : s_Ghost.back().time / 1000.0;
    return portGhostRacing() != 0 && portGhostRaceSeconds() >= *seconds ? 1 : 0;
}
int portGhostFinished(double* seconds, float* delta) {
    *seconds = s_Race.finish / 1000.0;
    *delta = static_cast<float>(s_Race.delta) / 1000.0f;
    return portGhostRacing() != 0 && s_Race.finish >= 0 ? 1 : 0;
}

}  // extern "C"
