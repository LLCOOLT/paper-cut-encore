// Paper Mario 64's partners and the Pixls join: with the partner in whose place they stand, or when the boss who holds them is beaten
// ("They join when"). Each says so once in a file. The Pixls' bosses are those of their own game who wait here after a chapter
// (linked_fights_guests.cpp), in pairs as the story there has them.
#include <stdio.h>

#include <algorithm>
#include <string>
#include <vector>

#include "framework/kit.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "game_ui/game_ui.h"
#include "linked_boss.h"
#include "linked_fights.h"
#include "linked_joining.h"
#include "linked_members.h"
#include "port/members.h"
#include "port/pm64.h"
#include "port/pm64_sfx.h"
#include "port/spm.h"
#include "port/tr.h"
#include "pouch/pouch.h"

namespace linked {

namespace {

using namespace pce;

const char SEEN[] = "joining_seen";

/** Fracktail, O'Chunks, Francis, Mimi, Mr. L, Dimentio, Bonechill, Count Bleck, in the order of the chapters after which they come. */
const signed char PIXL_BOSS[PORT_SPM_PIXLS] = {0, 0, 4, 3, 4, 2, 1, 5, 5, 6, 6, 7, 7};

bool IsPm64ByBoss() { return GetSetting("pm64_join", 1, 0, 1) != 0 && GetSetting("pm64_met_all", 0, 0, 1) == 0 && HasPm64Bosses(); }

const int NOTICE_GAP = 210;  // frames from one to the next
std::vector<int> s_ToTell;   // who has joined and isn't told yet

/** "Kooper joined too!", with the sound that is his own. */
void Tell(int member) {
    std::string text = portTr("%s joined too!");
    const size_t at = text.find("%s");
    if (at != std::string::npos) {
        text.replace(at, 2, GetName(member));
    }
    if (member < PORT_MEMBER_PIXL_FIRST) {
        portPm64SfxGreet(member - PORT_MEMBER_PM64_FIRST + 1);
    }
    game_ui::Notice(features::ToWide(text));
}

features::EachFrame s_Frame([] {
    static int s_Wait = 0, s_Gap = 0;
    s_Gap = std::max(0, s_Gap - 1);
    if (++s_Wait < 30) {
        return;
    }
    s_Wait = 0;
    if (!s_ToTell.empty() && s_Gap == 0 && features::IsFieldFree()) {
        Tell(s_ToTell.front());
        s_ToTell.erase(s_ToTell.begin());
        s_Gap = NOTICE_GAP;
    }
    if (!features::IsFieldFree() || features::IsModeOn() || (!HasPm64Partners() && !HasPixls())) {
        return;
    }
    // A file from before the bosses counted keeps whoever stood in a place.
    const bool isFirst = GetKept(SEEN) == 0;
    if (isFirst) {
        for (int place = 1; place < pouch::PARTY_COUNT; place++) {
            const int member = GetKept("place" + std::to_string(place));
            if (member >= PORT_MEMBER_PM64_FIRST && member < PORT_MEMBER_LUIGI_FIRST && !HasJoined(member)) {
                Join(member);
            }
        }
    }
    for (int member = PORT_MEMBER_PM64_FIRST; member < PORT_MEMBER_LUIGI_FIRST; member++) {
        if (HasJoined(member) || !IsAvailable(member)) {
            continue;
        }
        Join(member);
        const bool isByBoss = member < PORT_MEMBER_PIXL_FIRST ? IsPm64ByBoss() : IsPixlByBoss();
        fprintf(stderr, "[linked] %s joins%s\n", GetName(member).c_str(), isByBoss ? ", the boss beaten" : "");
        // (who was there in an older file already is no news)
        // From the start they come quietly, with the partner of their place.
        const bool isFromStart = GetSetting(member < PORT_MEMBER_PIXL_FIRST ? "pm64_met_all" : "spm_pixl_met_all", 0, 0, 1) != 0;
        if (!isFirst && (isByBoss || !isFromStart)) {
            s_ToTell.push_back(member);
        }
    }
    if (isFirst) {
        Keep(SEEN, 1);
    }
});

}  // namespace

bool IsPixlByBoss() {
    return GetSetting("spm_pixl_join", 1, 0, 1) != 0 && GetSetting("spm_pixl_met_all", 0, 0, 1) == 0 && GetSetting("spm_bosses", 1, 0, 1) != 0;
}

bool IsPixlFree(int pixl) { return IsBossBeaten(fights::FIGHT_SPM + PIXL_BOSS[pixl - 1]); }

int GetHeld(int fight, int members[2]) {
    int count = 0;
    for (int member = PORT_MEMBER_PM64_FIRST; member < PORT_MEMBER_LUIGI_FIRST && count < 2 && !IsBossBeaten(fight); member++) {
        const bool isPixl = member >= PORT_MEMBER_PIXL_FIRST;
        const int number = member - (isPixl ? PORT_MEMBER_PIXL_FIRST : PORT_MEMBER_PM64_FIRST);
        const bool isOn = isPixl ? HasPixls() && IsPixlByBoss() : HasPm64Partners() && IsPm64ByBoss();
        const int boss = isPixl ? fights::FIGHT_SPM + (number < PORT_SPM_PIXLS ? PIXL_BOSS[number] : -1) : portPm64BossOf(number + 1);
        if (isOn && boss == fight && !HasJoined(member)) {
            members[count++] = member;
        }
    }
    return count;
}

}  // namespace linked
