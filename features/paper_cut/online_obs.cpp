// What Paper Cut's page for streaming programs (port/obs_overlay.h) shows of the run. The page has a thread of its own and
// asks from there, so each frame leaves it a copy.
#include <stdio.h>
#include <string.h>

#include <mutex>
#include <string>

#include "framework/kit.h"
#include "hud/hud.h"
#include "pcc/story_events.h"
#include "port/obs_overlay.h"
#include "port/practice_tools.h"
#include "pouch/gsw_event.h"
#include "pouch/pouch.h"
#include "snd/fnd/string_find.h"
#include "travel/travel.h"

namespace pouch {
extern __attribute__((visibility("hidden"))) snd::fnd::StringFind<s32> s_GswEventTable;  // script.cpp
}  // namespace pouch

extern "C" const char* portAreaName(const char* area);  // places.cpp

namespace {

std::mutex s_Mutex;
PortObsRun s_Run = {};

/** The story's number in the GameCube version: its events have the same names here, and numbers of this game's own. */
int GetStory() {
    static std::string s_Event;
    static int s_Number = 0;
    const char* const event = pouch::g_PouchData->gswEvent;
    if (s_Event == event) {
        return s_Number;
    }
    s_Event = event;
    s_Number = 0;
    const s32 now = pouch::GswEvent().get_no();
    for (const pcc::story::StoryEvent& known : pcc::story::STORY_EVENTS) {
        if (strcmp(known.name, event) == 0) {
            s_Number = known.number;
            break;
        }
        // (an event that only this game has: the last one before it that both have)
        const s32* const place = pouch::s_GswEventTable.Find(known.name);
        if (place != nullptr && *place <= now) {
            s_Number = known.number;
        }
    }
    return s_Number;
}

/** Copies as much as there is room for, never a part of a letter. */
template <size_t SIZE>
void Copy(char (&out)[SIZE], const std::string& text) {
    size_t length = text.size() < SIZE ? text.size() : SIZE - 1;
    while (length < text.size() && length > 0 && (text[length] & 0xC0) == 0x80) {
        length--;
    }
    memcpy(out, text.data(), length);
    out[length] = '\0';
}

pce::features::EachFrame s_Frame([] {
    PortObsRun run = {};
    if (portPracticeInGame()) {
        const pouch::PouchData& pouch = *pouch::g_PouchData;
        run.in = 1;
        run.battle = pce::hud::IsInBattle() ? 1 : 0;
        Copy(run.map, pce::travel::GetRoom());
        const char* const area = portAreaName(run.map);
        Copy(run.area, area != nullptr ? area : "");
        run.story = GetStory();
        run.coins = pouch.coin;
        run.hp = pouch.hp;
        run.fp = pouch.fp;
        run.maxHp = pouch.maxHp;
        run.maxFp = pouch.maxFp;
        run.level = pouch.level;
        run.starPoints = pouch.starPoint;
        run.starPieces = pouch.starPiece;
        run.shines = pouch.superCoin;
        // (the partners have the same numbers in both games)
        run.partner = pouch.followingParty > 0 && pouch.followingParty < pouch::PARTY_COUNT ? pouch.followingParty : 0;
    }
    std::lock_guard<std::mutex> lock(s_Mutex);
    s_Run = run;
});

}  // namespace

extern "C" void portObsRun(PortObsRun* out) {
    std::lock_guard<std::mutex> lock(s_Mutex);
    *out = s_Run;
}
