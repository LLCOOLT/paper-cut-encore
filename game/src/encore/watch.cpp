// Prints the scene, its step and the number of frames, for finding out where a run stands (PCE_WATCH=1).
#include <stdio.h>
#include <stdlib.h>

#include <algorithm>
#include <chrono>
#include <map>
#include <string>
#include <thread>
#include <vector>

#include "as/context.h"
#include "pce/system.h"
#include "as/manager.h"
#include "as/script.h"
#include "scene/manager.h"
#include "scene/scene.h"
#include "snd/env.h"
#include "snd/manager.h"
#include "snd/group_ctrl.h"
#include "sys/system.h"
#include "wld/res/manager.h"
#include "wld/res/res.h"
#include "encore/battle_kit.h"
#include "encore/camera.h"
#include "encore/features.h"
#include "encore/mode_kit.h"
#include "encore/adventure.h"
#include "encore/pages.h"
#include "encore/pilot_battle.h"
#include "runs/runs.h"
#include "recomp_achievements/recomp_achievements.h"


namespace {

/** The scene's name is the first member of its entry. */
const char* GetSceneName() {
    const scene::Manager* manager = scene::g_Manager;
    return manager != nullptr && manager->m_CurrentEntry != nullptr
               ? *reinterpret_cast<const char* const*>(manager->m_CurrentEntry) : "(none)";
}

struct Watch {
    Watch() {
        if (getenv("PCE_WATCH") == nullptr) {
            return;
        }
        std::thread([] {
            for (int second = 1;; second++) {
                std::this_thread::sleep_for(std::chrono::seconds(1));
                const scene::Manager* manager = scene::g_Manager;
                const scene::Scene* scene = manager != nullptr ? manager->m_Scene : nullptr;
                fprintf(stderr, "[watch] %d s: frame %u, scene %s, step %d\n", second,
                        static_cast<unsigned>(sys::g_Counter), GetSceneName(), scene != nullptr ? scene->m_Step : -1);
            }
        }).detach();
    }
} s_Watch;

/** The first file or script that is not loaded yet; null when all are. */
const void* GetFirstLoading() {
    if (wld::res::g_ResManager != nullptr) {
        for (auto& list : wld::res::g_ResManager->m_Lists) {
            for (wld::res::Res& res : list) {
                if (!res.isLoaded()) {
                    return &res;
                }
            }
        }
    }
    for (as::Script* script = as::g_Manager != nullptr && !as::g_Manager->m_BuildSuspended ? as::g_Manager->m_Scripts : nullptr;
         script != nullptr; script = script->m_Next) {
        if (!script->m_Built && script->m_Deferred) {
            return script;
        }
    }
    return nullptr;
}

/**
 * Whether files or scripts are being loaded. One that has not come after a second of waiting is meant for later, as the
 * scripts of battle maps are, and is not waited for again.
 */
bool IsLoading() {
    static const void* s_Loading = nullptr;
    static int s_Pauses = 0;
    const void* loading = GetFirstLoading();
    if (loading != s_Loading) {
        s_Loading = loading;
        s_Pauses = 0;
    }
    return loading != nullptr && s_Pauses++ < 100;
}

}  // namespace

bool pce_SkipsForSpeed();  // features/fast_forward
bool pce_IsFastForward();

/**
 * For tests: whether to leave out this frame's picture. With PCE_HEADLESS seven of eight are. PCE_DRAW_EVERY=N with PCE_FAST
 * draws one of N: the game runs much faster and pictures can still be taken.
 */
bool pce_SkipsPicture() {
    if (pce_SkipsForSpeed()) {
        return true;
    }
    static const unsigned s_DrawEvery = [] {
        const char* every = getenv("PCE_FAST") != nullptr ? getenv("PCE_DRAW_EVERY") : nullptr;
        if (every != nullptr && atoi(every) > 0) {
            return static_cast<unsigned>(atoi(every));
        }
        return getenv("PCE_HEADLESS") != nullptr && getenv("PCE_ALL_PICTURES") == nullptr ? 8u : 1u;
    }();
    static unsigned s_Frame = 0;
    return s_DrawEvery > 1 && ++s_Frame % s_DrawEvery != 0;
}

/** For tests, PCE_SKIP_TIMES=1: how long each of the game's processes takes while a scene is skipped. */
static std::map<std::string, long long> s_ProcessTimes;
static bool s_TimesProcesses = false;

static long long Nanoseconds() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

long long pce_ProcessBegins() { return s_TimesProcesses ? Nanoseconds() : 0; }

void pce_ProcessEnds(const char* name, long long began) {
    if (s_TimesProcesses && began != 0) {
        s_ProcessTimes[name != nullptr ? name : "?"] += Nanoseconds() - began;
    }
}

void pce_TimeProcesses(bool isOn, int frames) {
    static const bool s_IsWanted = getenv("PCE_SKIP_TIMES") != nullptr;
    if (!s_IsWanted) {
        return;
    }
    if (!isOn && s_TimesProcesses) {
        std::vector<std::pair<long long, std::string>> order;
        for (const auto& [name, time] : s_ProcessTimes) {
            order.emplace_back(time, name);
        }
        std::sort(order.rbegin(), order.rend());
        for (size_t i = 0; i < order.size() && i < 40; i++) {
            fprintf(stderr, "[skip times] %-28s %7.1f ms, %.3f ms a frame\n", order[i].second.c_str(), order[i].first / 1e6,
                    order[i].first / 1e6 / std::max(frames, 1));
        }
    }
    s_ProcessTimes.clear();
    s_TimesProcesses = isOn;
}

void pce_PilotFrame();
void pce_ToolsFrame();  // features/tool_kit
void pce_HudFrame();  // features/hud
void pce_SharedFrame();  // features/shared

template <typename Function>
static void Timed(const char* name, Function function) {
    const long long began = pce_ProcessBegins();
    function();
    pce_ProcessEnds(name, began);
}

/** Called by the main loop after each frame: every five seconds it lists what is still being waited for. */
void pce_OnFrame() {
    const long long pilotBegan = pce_ProcessBegins();
    pce_PilotFrame();
    pce_ProcessEnds("(the test driver)", pilotBegan);
    pce::StepClock(1000000000 / 30);
    static const bool s_IsFast = getenv("PCE_FAST") != nullptr || getenv("PCE_HEADLESS") != nullptr;
    if ((s_IsFast || pce_IsFastForward()) && IsLoading()) {
        // Files load in real time: without this, thousands of the game's frames would pass meanwhile.
        const long long waitBegan = pce_ProcessBegins();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        pce_ProcessEnds("(waiting for files)", waitBegan);
    }
    Timed("pce_BattleFrame", pce_BattleFrame);
    Timed("pce_BattleKitFrame", pce_BattleKitFrame);
    Timed("pce_FeatureFrame", pce_FeatureFrame);
    Timed("pce_RunsFrame", pce_RunsFrame);
    Timed("pce_ToolsFrame", pce_ToolsFrame);
    Timed("pce_PagesFrame", pce_PagesFrame);
    Timed("pce_RecompAchievementsFrame", pce_RecompAchievementsFrame);
    Timed("pce_ModeKitFrame", pce_ModeKitFrame);
    Timed("pce_AdventureFrame", pce_AdventureFrame);
    Timed("pce_HudFrame", pce_HudFrame);
    Timed("pce_SharedFrame", pce_SharedFrame);
    static const bool s_IsOn = getenv("PCE_WATCH") != nullptr;
    static auto s_Last = std::chrono::steady_clock::now();
    const auto now = std::chrono::steady_clock::now();
    if (!s_IsOn || now - s_Last < std::chrono::seconds(5)) {
        return;
    }
    s_Last = now;
    if (wld::res::g_ResManager != nullptr) {
        int count = 0;
        for (auto& list : wld::res::g_ResManager->m_Lists) {
            for (wld::res::Res& res : list) {
                if (!res.isLoaded() && count++ < 6) {
                    fprintf(stderr, "[wait] resource %s\n", res.m_Name);
                }
            }
        }
        fprintf(stderr, "[wait] %d resources not loaded\n", count);
    }
    if (as::g_Manager != nullptr) {
        int count = 0, total = 0;
        for (as::Script* script = as::g_Manager->m_Scripts; script != nullptr; script = script->m_Next) {
            total++;
            if (!script->m_Built && count++ < 6) {
                fprintf(stderr, "[wait] script %s, state %d, deferred %d\n", script->m_Name, script->m_BuildState, script->m_Deferred);
            }
        }
        fprintf(stderr, "[wait] %d of %d scripts not built; thread build %d, building %d, suspended %d\n", count, total,
                as::g_Manager->m_ThreadBuild, as::g_Manager->m_Building, as::g_Manager->m_BuildSuspended);
    }
    if (snd::Manager::GetInstance() != nullptr) {
        fprintf(stderr, "[wait] sound groups loaded: %d\n", snd::IsGroupLoaded());
    }
}
