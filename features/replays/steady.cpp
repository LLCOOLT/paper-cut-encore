#include "steady.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <random>
#include <set>

#include "as/context.h"
#include "as/manager.h"
#include "as/script.h"
#include "encore/steady.h"
#include "evt/evt_story.h"
#include "fs/manager.h"
#include "math/random.h"
#include "nn/os/os_Tick.h"
#include "pouch/pouch.h"
#include "tool_kit/tools.h"
#include "tool_kit/world.h"
#include "wld/btl/battle.h"
#include "wld/fld/manager.h"
#include "wld/fld/player/player.h"
#include "wld/res/manager.h"
#include "wld/res/res.h"

// The Moon's random numbers are its own.
namespace muj_20 {
extern std::mt19937 g_Random;
}

namespace pce {
namespace replays {
namespace {

const int STEPS_PER_SECOND = 30;
const s64 TICKS_PER_SECOND = 19200000;
const u8 VERSION = 1;

bool s_IsOn = false;
Start s_Start;
u32 s_Steps = 0;
bool s_HasAnswers = false;
size_t s_Answer = 0;  // where the answers are taken from
u32 s_Taken = 0;      // of that one
u32 s_Asked = 0;

/** A text with what the game is at in every step, for finding what differs between two runs: PCE_REPLAY_TRACE names the file. */
void Trace() {
    static const char* const s_Path = getenv("PCE_REPLAY_TRACE");
    static FILE* s_File = nullptr;
    static int s_Count = 0;
    if (s_Path == nullptr) {
        return;
    }
    if (s_Steps == 0 || s_File == nullptr) {
        if (s_File != nullptr) {
            fclose(s_File);
        }
        s_File = fopen((s_Path + std::to_string(++s_Count) + ".txt").c_str(), "w");
        if (s_File == nullptr) {
            return;
        }
        for (const fs::File& file : fs::g_Manager->m_Files) {
            fprintf(s_File, "file %s %d\n", file.m_Path.m_Name, static_cast<int>(file.m_RefCount));
        }
    }
    int fileCount = 0, resources = 0, scripts = 0;
    static std::set<std::string> s_Files;
    std::set<std::string> files;
    std::string changes;
    for (const fs::File& file : fs::g_Manager->m_Files) {
        fileCount++;
        files.insert(file.m_Path.m_Name);
        if (s_Files.count(file.m_Path.m_Name) == 0) {
            changes += std::string(" +") + file.m_Path.m_Name;
        }
    }
    for (const std::string& name : s_Files) {
        changes += files.count(name) == 0 ? " -" + name : "";
    }
    s_Files.swap(files);
    for (auto& list : wld::res::g_ResManager->m_Lists) {
        for (wld::res::Res& resource : list) {
            if (!resource.isLoaded()) {
                resources++;
                changes += std::string(" ?") + resource.m_Name;
            }
        }
    }
    fprintf(s_File, "at %u%s\n", s_Steps, changes.c_str());
    for (const as::Script* script = as::g_Manager->m_Scripts; script != nullptr; script = script->m_Next) {
        scripts += script->m_BuildState <= 0 ? 1 : 0;
    }
    const pouch::PouchData& pouch = *pouch::g_PouchData;
    f32 place[3] = {};
    if (const wld::fld::player::Player* const mario = tools::GetMario()) {
        place[0] = mario->m_Position.get_x();
        place[1] = mario->m_Position.get_y();
        place[2] = mario->m_Position.get_z();
    }
    fprintf(s_File, "%u f%d l%d b%d r%08x v%u a%u %s %d %.9g %.9g %.9g |", s_Steps, fileCount, resources, scripts, tools::PeekRandom(), pouch.vCount, s_Asked, pouch.mapName.c_str(),
            tools::IsInBattle() ? 1 : 0, place[0], place[1], place[2]);
    for (const as::Context* context : as::g_Manager->m_ContextLists) {
        for (; context != nullptr; context = context->m_Next) {
            if (context->m_State == as::Context::STATE_RUNNING && context->m_Function != nullptr) {
                fprintf(s_File, " %s", context->m_Function->GetName());
            }
        }
    }
    fputc('\n', s_File);
}

template <typename T>
void Put(std::string* out, T value) {
    out->append(reinterpret_cast<const char*>(&value), sizeof(value));
}
template <typename T>
bool Get(const std::string& in, size_t* at, T* value) {
    if (in.size() - *at < sizeof(T)) {
        return false;
    }
    memcpy(value, in.data() + *at, sizeof(T));
    *at += sizeof(T);
    return true;
}

}  // namespace

void BeginSteady(const Start& start, bool hasAnswers) {
    s_Start = start;
    s_HasAnswers = hasAnswers;
    if (!hasAnswers) {
        s_Start.answers.clear();
    }
    s_Answer = 0;
    s_Steps = s_Taken = s_Asked = 0;
    s_IsOn = true;
    pce_FinishLoads();
    pce_ResetClocks();
    tools::SeedRandom(start.seed);
    muj_20::g_Random.seed(1);
}

void EndSteady() { s_IsOn = false; }

void CountStep() {
    Trace();
    s_Steps++;
}

const std::vector<std::pair<s32, u32>>& GetAnswers() { return s_Start.answers; }

unsigned long long GetState() {
    unsigned long long hash = 14695981039346656037ull;
    const auto mix = [&hash](const void* data, size_t size) {
        for (size_t i = 0; i < size; i++) {
            hash = (hash ^ static_cast<const u8*>(data)[i]) * 1099511628211ull;
        }
    };
    const u32 numbers[] = {tools::GetFingerprint(), tools::PeekRandom(), static_cast<u32>(pouch::g_PouchData->vCount)};
    mix(numbers, sizeof(numbers));
    return hash;
}

std::string WriteStart(const Start& start) {
    std::string out;
    Put(&out, VERSION);
    Put(&out, start.seed);
    Put(&out, start.time);
    for (int i = 0; i < 4; i++) {
        Put(&out, static_cast<s8>(start.pads[i]));
        Put(&out, static_cast<s8>(start.players[i]));
    }
    Put(&out, static_cast<u32>(start.answers.size()));
    for (const auto& [answer, count] : start.answers) {
        Put(&out, answer);
        Put(&out, count);
    }
    return out;
}

bool ReadStart(const std::string& bytes, Start* start) {
    size_t at = 0;
    u8 version = 0;
    u32 count = 0;
    bool isGood = Get(bytes, &at, &version) && version == VERSION && Get(bytes, &at, &start->seed) && Get(bytes, &at, &start->time);
    for (int i = 0; i < 4 && isGood; i++) {
        s8 pad = -1, player = -1;
        isGood = Get(bytes, &at, &pad) && Get(bytes, &at, &player);
        start->pads[i] = pad;
        start->players[i] = player;
    }
    isGood = isGood && Get(bytes, &at, &count) && count <= bytes.size() / 8;
    for (u32 i = 0; i < count && isGood; i++) {
        std::pair<s32, u32> answer;
        isGood = Get(bytes, &at, &answer.first) && Get(bytes, &at, &answer.second);
        start->answers.push_back(answer);
    }
    return isGood;
}

}  // namespace replays
}  // namespace pce

using namespace pce::replays;

bool pce_IsSteady() { return s_IsOn; }

s64 pce_GetSteadyTick(s64 live) { return s_IsOn ? s_Start.time % (24 * 60 * 60) * TICKS_PER_SECOND + s_Steps * (TICKS_PER_SECOND / STEPS_PER_SECOND) : live; }
s64 pce_GetSteadyMilliseconds(s64 live) { return s_IsOn ? static_cast<s64>(s_Steps) * 1000 / STEPS_PER_SECOND : live; }
time_t pce_GetTime() { return s_IsOn ? static_cast<time_t>(s_Start.time + s_Steps / STEPS_PER_SECOND) : time(nullptr); }
u32 pce_GetSeed(u32 live) { return s_IsOn ? static_cast<u32>(math::g_RandomEngine()) : live; }
bool pce_HasTimeLeft(bool isLeft) { return s_IsOn || isLeft; }

s32 pce_KeepAnswer(s32 live) {
    if (!s_IsOn) {
        return live;
    }
    s_Asked++;
    std::vector<std::pair<s32, u32>>& answers = s_Start.answers;
    if (!s_HasAnswers) {
        if (answers.empty() || answers.back().first != live || answers.back().second == 0xffffffffu) {
            answers.push_back({live, 0});
        }
        answers.back().second++;
        return live;
    }
    if (s_Answer >= answers.size()) {
        return live;  // the recording ended before
    }
    const s32 answer = answers[s_Answer].first;
    if (++s_Taken >= answers[s_Answer].second) {
        s_Taken = 0;
        s_Answer++;
    }
    return answer;
}
