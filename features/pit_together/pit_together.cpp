// The Pit of 100 Trials in co-op: the floor and the time of a run, and the best of all, which is kept in the save folder.

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <chrono>

#include "as/context.h"
#include "as/register.h"
#include "coop/coop.h"
#include "encore/pilot_battle.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "hud/hud.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"

namespace {

using pce::hud::GetText;
using pce::hud::ToText;
typedef std::chrono::steady_clock Clock;

const char BEST_FILE[] = "pit_together.txt";
const char FLOOR[] = "GSW_JON_FLOOR";  // the floor Mario is on, from 0
const s32 FLOORS = 100;

struct Run {
    bool isOn = false;
    s32 floor = 0;  // from 1
    Clock::time_point start;
};
Run s_Run;

struct Best {
    int floor = 0, seconds = 0;  // the time is that of the fastest run to the bottom
};

Best ReadBest() {
    Best best;
    for (const std::string& line : pce::features::ReadLines(BEST_FILE)) {
        sscanf(line.c_str(), "floor %d", &best.floor);
        sscanf(line.c_str(), "seconds %d", &best.seconds);
    }
    return best;
}

int GetSeconds() { return static_cast<int>(std::chrono::duration_cast<std::chrono::seconds>(Clock::now() - s_Run.start).count()); }

std::u16string GetTime(int seconds) {
    char text[32];
    if (seconds >= 3600) {
        snprintf(text, sizeof(text), "%d:%02d:%02d", seconds / 3600, seconds / 60 % 60, seconds % 60);
    } else {
        snprintf(text, sizeof(text), "%d:%02d", seconds / 60, seconds % 60);
    }
    return pce::features::ToWide(text);
}

/** Keeps a new best at once: a game over ends the mode without a word to its script. */
void KeepBest(bool isBottom) {
    Best best = ReadBest();
    const int seconds = GetSeconds();
    const bool isFaster = isBottom && (best.seconds == 0 || seconds < best.seconds);
    if (s_Run.floor <= best.floor && !isFaster) {
        return;
    }
    best.floor = std::max(best.floor, static_cast<int>(s_Run.floor));
    best.seconds = isFaster ? seconds : best.seconds;
    pce::features::WriteLines(BEST_FILE, {"floor " + std::to_string(best.floor), "seconds " + std::to_string(best.seconds)});
}

bool IsPitMap() { return pouch::g_PouchData->mapName.compare(0, 4, "jon_") == 0; }

pce::features::EachFrame s_Frame([] {
    if (!s_Run.isOn) {
        return;
    }
    if (!pce::features::IsModeOn()) {
        s_Run.isOn = false;
        return;
    }
    if (!pce::features::IsInGame() || !IsPitMap()) {
        return;
    }
    const s32 floor = std::clamp<s32>(pouch::g_Switch->getGsw(FLOOR) + 1, 1, FLOORS);
    if (floor > s_Run.floor) {
        s_Run.floor = floor;
        KeepBest(false);
    }
});

pce::hud::Painter s_Painter([](pce::hud::Canvas& canvas) {
    if (s_Run.isOn && pce::features::IsInGame() && !pce_IsBattleOn()) {
        canvas.plate(pce::hud::WIDTH - 40.0f, 40.0f, GetText("PIT_TOGETHER_STATUS", {ToText(s_Run.floor), GetTime(GetSeconds())}),
                     {.size = 30, .align = pce::hud::ALIGN_RIGHT});
    }
});

// The script functions, in the namespace "pit_together".

s32 GetPlayers() {
    as::Context::current()->done();
    return pce::coop::GetPlayerCount();
}

void SetIntro() {
    as::Context::current()->done();
    const Best best = ReadBest();
    pce::features::SetText("PIT_TOGETHER_INTRO", best.floor > 0 ? GetText("PIT_TOGETHER_INTRO_BEST", {ToText(best.floor)})
                                                                : GetText("PIT_TOGETHER_INTRO_NEW"));
}

/** The first floor, as for somebody who comes down the pipe. */
void Reset() {
    as::Context::current()->done();
    pouch::g_Switch->setGsw(FLOOR, 0);
}

void Begin() {
    as::Context::current()->done();
    s_Run = Run();
    s_Run.isOn = true;
    s_Run.start = Clock::now();
}

bool IsInPit() {
    as::Context::current()->done();
    return IsPitMap();
}

bool IsAtBottom() {
    as::Context::current()->done();
    return s_Run.floor >= FLOORS;
}

void Finish() {
    as::Context::current()->done();
    const bool isBottom = s_Run.floor >= FLOORS;
    const std::u16string time = GetTime(GetSeconds());
    KeepBest(isBottom);
    s_Run.isOn = false;
    const Best best = ReadBest();
    pce::features::SetText("PIT_TOGETHER_RESULT",
                           isBottom ? GetText("PIT_TOGETHER_BOTTOM", {time}) + u"\n" + GetText("PIT_TOGETHER_FASTEST", {GetTime(best.seconds)})
                                    : GetText("PIT_TOGETHER_REACHED", {ToText(s_Run.floor), time}) + u"\n" +
                                          GetText("PIT_TOGETHER_DEEPEST", {ToText(best.floor)}));
    fprintf(stderr, "[pit] together to floor %d\n", s_Run.floor);
}

as::RegisterNamespace s_Namespace("pit_together");
as::RegisterGlobalFunction s_GetPlayers("pit_together", asFUNCTION(GetPlayers), "int GetPlayers()");
as::RegisterGlobalFunction s_SetIntro("pit_together", asFUNCTION(SetIntro), "void SetIntro()");
as::RegisterGlobalFunction s_Reset("pit_together", asFUNCTION(Reset), "void Reset()");
as::RegisterGlobalFunction s_Begin("pit_together", asFUNCTION(Begin), "void Begin()");
as::RegisterGlobalFunction s_IsInPit("pit_together", asFUNCTION(IsInPit), "bool IsInPit()");
as::RegisterGlobalFunction s_IsAtBottom("pit_together", asFUNCTION(IsAtBottom), "bool IsAtBottom()");
as::RegisterGlobalFunction s_Finish("pit_together", asFUNCTION(Finish), "void Finish()");

}  // namespace
