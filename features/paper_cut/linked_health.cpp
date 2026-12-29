// The ranks and the HP of the friends who stand in the partners' places (Paper Cut's look_hp_pc.c, members_pc.c and
// luigi_rank_pc.c). The place in the pouch holds the numbers of whoever stands there, so that the battles, the HUD and the menus show his; those of
// the others are kept in the file, in the words Paper Cut keeps them in.
//
// The partners themselves are ranked in Rogueport as ever, for Shine Sprites. Luigi's partners and the Pixls grow with the
// story, Paper Mario 64's by the Super Blocks (linked_super_blocks.cpp).
#include "port/superluigi.h"
#include "linked_health.h"

#include <stdio.h>

#include <algorithm>
#include <string>
#include <vector>

#include "encore/features.h"
#include "encore/members_health.h"
#include "encore/open_world.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "linked_members.h"
#include "mode_kit/kit.h"
#include "port/haven_rivals.h"
#include "port/members.h"
#include "port/open_world.h"
#include "port/save_access.h"
#include "port/save_words.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "shared/shared.h"
#include "snd/snd.h"
#include "story_events/story_events.h"
#include "text_tags.h"

namespace linked {

using namespace pce;

namespace {

const int OWN_BYTES = PORT_MEMBER_LUIGI_FIRST - 1;  // the members whose HP are bytes of the file; those of the others are flags

/** The most HP by rank (pm64_units_pc.c, pixl_units_pc.c). Luigi's partners have those of the partner whose place they take. */
const short PM64_HP[][3] = {{10, 20, 30}, {10, 15, 25}, {15, 25, 35}, {10, 20, 30}, {10, 15, 25}, {15, 20, 30}, {15, 25, 35}, {10, 20, 30}};
const short PIXL_HP[][3] = {{10, 15, 25}, {10, 20, 30}, {15, 20, 30}, {10, 15, 25}, {20, 30, 40}, {15, 25, 35}, {10, 20, 30},
                            {15, 25, 35}, {10, 15, 25}, {15, 25, 35}, {10, 20, 30}, {10, 20, 30}, {10, 20, 30}};
const short PARTNER_HP[][3] = {{10, 20, 30}, {10, 15, 25}, {20, 30, 40}, {10, 20, 30}, {15, 25, 35}, {15, 20, 30}, {15, 20, 25}};

bool IsMember(int member) { return member >= 1 && member < PORT_MEMBER_COUNT; }
bool IsPlace(int place) { return place >= 1 && place < pouch::PARTY_COUNT; }
bool IsShared() { return GetSetting("shared_partner_hp", 0, 0, 1) != 0; }

// ---- What the file keeps ----

enum What { HP_AND_ONE, MOST_HP };  // the HP + 1 while he is put away (0: never yet), and the most HP he had then

int GetFlag(int member, What what) { return PORT_GSWF_LOOK_HP_LUIGI_FIRST + 16 * (member - 1 - OWN_BYTES) + 8 * what; }

int Read(int member, What what) {
    if (member - 1 < OWN_BYTES) {
        return portSaveByte((what == MOST_HP ? PORT_GSW_LOOK_HP_MAX_FIRST : PORT_GSW_LOOK_HP_FIRST) + member - 1);
    }
    int value = 0;
    for (int bit = 0; bit < 8; bit++) {
        value |= portSaveFlag(GetFlag(member, what) + bit) << bit;
    }
    return value;
}

void Write(int member, What what, int value) {
    value = std::clamp(value, 0, 255);
    if (member - 1 < OWN_BYTES) {
        portSaveBytePut((what == MOST_HP ? PORT_GSW_LOOK_HP_MAX_FIRST : PORT_GSW_LOOK_HP_FIRST) + member - 1, value);
        return;
    }
    for (int bit = 0; bit < 8; bit++) {
        portSaveFlagPut(GetFlag(member, what) + bit, value >> bit & 1);
    }
}

/** The flag of his first rank; that of the second is the next one. */
int GetRankFlag(int member) {
    return member < PORT_MEMBER_LUIGI_FIRST ? PORT_GSWF_MEMBER_RANK_FIRST + 2 * (member - 1)
                                            : PORT_GSWF_LUIGI_PARTNERS_FIRST + 6 + 2 * (member - PORT_MEMBER_LUIGI_FIRST);
}

int ReadRank(int member) {
    const int flag = GetRankFlag(member);
    return portSaveFlag(flag + 1) != 0 ? 2 : portSaveFlag(flag);
}

void WriteRank(int member, int rank) {
    portSaveFlagPut(GetRankFlag(member), rank >= 1);
    portSaveFlagPut(GetRankFlag(member) + 1, rank >= 2);
}

/** Whose numbers the place in the pouch holds; 0: nobody else ever stood there. */
int GetHolder(int place) { return portSaveByte(PORT_GSW_LOOK_HP_POUCH_FIRST + place - 1); }
void SetHolder(int place, int member) { portSaveBytePut(PORT_GSW_LOOK_HP_POUCH_FIRST + place - 1, member); }

bool IsHolder(int member) {
    const int place = GetPlace(member), holder = IsPlace(place) ? GetHolder(place) : 0;
    return holder == member || (holder == 0 && GetWorn(place) == member);
}

int GetBadgeHp() { return pouch::g_PouchData->equipCheckBadge("ITEM_BADGE_HEART_FUERU_P") * 5; }
int GetMostNow(int member) { return GetMaxHp(member, GetRank(member)) + GetBadgeHp(); }

/** The HP of one who is put away. What he can have more by now is his at once, as when a partner is ranked. */
int GetKeptHp(int member, int most) {
    const int kept = Read(member, HP_AND_ONE);
    if (kept == 0) {
        return most;
    }
    int hp = kept - 1;
    if (hp > 0) {
        hp += std::max(most - Read(member, MOST_HP), 0);
    }
    return std::clamp(hp, 0, most);
}

void KeepHp(int member, int hp, int most) {
    Write(member, HP_AND_ONE, std::clamp(hp, 0, std::min(most, 254)) + 1);
    Write(member, MOST_HP, most);
}

/** Runs for everybody who is put away and was in his place before; `place` 0: any. */
template <class Function>
void EachKept(int place, Function function) {
    if (pouch::g_PouchData == nullptr || !portSaveOpen() || features::IsModeOn()) {
        return;
    }
    for (int member = 1; member < PORT_MEMBER_COUNT; member++) {
        const int own = GetPlace(member);
        if (IsPlace(own) && (place == 0 || own == place) && GetHolder(own) != 0 && GetHolder(own) != member && Read(member, HP_AND_ONE) != 0) {
            function(member, GetMostNow(member));
        }
    }
}

// ---- Who stands there now ----

/** Puts the numbers of whoever left his place away and takes those of who came. */
void Exchange() {
    pouch::PouchData* const pouch = pouch::g_PouchData;
    if (pouch == nullptr || !portSaveOpen() || !features::IsInGame() || pouch->inBattle || features::IsModeOn()) {
        return;  // (a mode's pouch is its own, and has one number for each place)
    }
    for (int place = 1; place < pouch::PARTY_COUNT; place++) {
        pouch::PouchParty& party = pouch->party[place];
        const int now = GetWorn(place), before = GetHolder(place);
        if (!party.joined || !IsMember(now) || now == before || (before == 0 && now == place)) {
            continue;
        }
        // (somebody who isn't of this place can only be in a file that came from elsewhere)
        const int last = IsMember(before) && GetPlace(before) == place ? before : place;
        if (last == place) {
            WriteRank(place, std::max(ReadRank(place), static_cast<int>(party.lv)));
        }
        if (!IsShared()) {
            KeepHp(last, party.hp, party.maxHp);
        }
        const int rank = ReadRank(now);
        SetHolder(place, now);
        party.lv = static_cast<s16>(rank);
        const int most = GetMostNow(now), hp = IsShared() ? party.hp : GetKeptHp(now, most);
        party.hp = static_cast<s16>(std::min(hp, most));
        pouch->revisePartyParam();
        fprintf(stderr, "[lookhp] place %d: %s put away at %d/%d, %s in at rank %d with %d/%d\n", place, GetName(last).c_str(),
                Read(last, HP_AND_ONE) - 1, Read(last, MOST_HP), GetName(now).c_str(), rank, party.hp, party.maxHp);
    }
}

// ---- The partners' own ranks, in Rogueport ----

std::vector<int> s_Picks;  // who stood in each place before it began
int s_FreeFrames = 0;

void EndRanking() {
    if (s_Picks.empty()) {
        return;
    }
    s_FreeFrames = features::IsFieldFree() ? s_FreeFrames + 1 : 0;
    if (s_FreeFrames < 10 && features::IsInGame()) {
        return;
    }
    for (int place = 1; place < pouch::PARTY_COUNT; place++) {
        if (GetWorn(place) == place) {
            Wear(place, s_Picks[place]);
        }
    }
    s_Picks.clear();
}

// ---- The friends who grow with the story ----

/** The events that bring him his two ranks. */
struct Growth {
    const char* super;
    const char* ultra;
};
const Growth PIXLS[] = {
    {"STG1_END", "STG4_END"}, {"STG2_END", "STG5_END"}, {"STG6_END", "STG7_END"}, {"STG5_END", "STG7_END"},
    {"STG6_END", "STG7_END"}, {"STG4_END", "STG7_END"}, {"STG3_END", "STG6_END"}, {"STG5_END", "STG7_END"},
    {"STG5_END", "STG7_END"}, {"STG2_END", "STG5_END"}, {"STG4_END", "STG7_END"}, {"STG3_END", "STG6_END"},
    {"STG1_END", "STG4_END"},
};
// (as soon as the chapter's boss is beaten)
const Growth LUIGIS[] = {
    {"STG4_15", "STG6_48"}, {"STG5_42", "STG7_20"}, {"STG5_42", "STG7_20"}, {"STG6_48", "STG7_20"}, {"STG7_20", "STG8_00"}, {"STG5_42", "STG7_20"},
};

/** The same moments in the open world, where each chapter counts by itself, and what the Party tab says of them. */
const struct {
    int super, ultra;
    int superChapter, ultraChapter;
    bool isUltraIn;  // as that chapter begins
} LUIGIS_CHAPTERS[] = {
    {PORT_HAVEN_AFTER_CH4, PORT_HAVEN_AFTER_CH6, 4, 6, false}, {PORT_HAVEN_AFTER_CH5, PORT_HAVEN_AFTER_CH7, 5, 7, false},
    {PORT_HAVEN_AFTER_CH5, PORT_HAVEN_AFTER_CH7, 5, 7, false}, {PORT_HAVEN_AFTER_CH6, PORT_HAVEN_AFTER_CH7, 6, 7, false},
    {PORT_HAVEN_AFTER_CH7, STORY_STG8_00_START, 7, 8, true}, {PORT_HAVEN_AFTER_CH5, PORT_HAVEN_AFTER_CH7, 5, 7, false},
};

int GetStoryRank(int member) {
    const int luigis = member - PORT_MEMBER_LUIGI_FIRST;
    if (pce_IsOpenWorld() && luigis >= 0 && luigis < static_cast<int>(std::size(LUIGIS_CHAPTERS))) {
        return !portStoryReached(LUIGIS_CHAPTERS[luigis].super) ? 0 : portStoryReached(LUIGIS_CHAPTERS[luigis].ultra) ? 2 : 1;
    }
    const Growth* growth = nullptr;
    if (member >= PORT_MEMBER_PIXL_FIRST && member < PORT_MEMBER_LUIGI_FIRST) {
        growth = &PIXLS[member - PORT_MEMBER_PIXL_FIRST];
    } else if (member >= PORT_MEMBER_LUIGI_FIRST && member - PORT_MEMBER_LUIGI_FIRST < static_cast<int>(std::size(LUIGIS))) {
        growth = &LUIGIS[member - PORT_MEMBER_LUIGI_FIRST];
    }
    return growth == nullptr || !story_events::IsAtOrPast(growth->super) ? 0 : story_events::IsAtOrPast(growth->ultra) ? 2 : 1;
}

/** "Blooey is now Super rank!" in the game's window, with the jingle of a partner's rank. */
void TellRank(int member, int rank) {
    features::Page page;
    page.text = [member, rank, isPlayed = false]() mutable {
        if (!isPlayed) {
            isPlayed = true;
            snd::ff::Play("FF_Party_LevelUp", 0.0f, 0.0f, 1.0f);
        }
        std::string line = portTrMessage(rank == 2 ? "%s is now Ultra rank!<k>" : "%s is now Super rank!<k>");
        for (size_t at; (at = line.find("<k>")) != std::string::npos;) {
            line.erase(at, 3);
        }
        const size_t at = line.find("%s");
        return paper_cut::ToGameText((at == std::string::npos ? line : line.replace(at, 2, GetName(member))).c_str());
    };
    page.rows = [] { return std::vector<features::Page::Row>(); };
    features::OpenPage(page);
}

void Grow() {
    static int s_Seen[PORT_MEMBER_COUNT];
    static bool s_WasSeen = false;  // the ranks of the story were looked at before in this file: what comes now is new
    static int s_Wait = 0;
    if (!features::IsInGame() || pouch::g_PouchData == nullptr || !portSaveOpen()) {
        s_WasSeen = false;
        return;
    }
    if (features::IsModeOn() || pouch::g_PouchData->inBattle || !features::IsFieldFree() || ++s_Wait < 20) {
        return;
    }
    s_Wait = 0;
    bool isBehind = false;
    for (int member = PORT_MEMBER_PIXL_FIRST; member < PORT_MEMBER_COUNT; member++) {
        const int wanted = GetStoryRank(member), before = s_Seen[member];
        s_Seen[member] = wanted;
        if (wanted == 0 || !IsAvailable(member) || GetRank(member) >= wanted) {
            continue;
        }
        SetRank(member, wanted);
        fprintf(stderr, "[lookhp] %s is now rank %d\n", GetName(member).c_str(), wanted);
        // (Paper Cut tells only of Luigi's partners; the Pixls grow without a word)
        if (member >= PORT_MEMBER_LUIGI_FIRST) {
            if (s_WasSeen && wanted > before) {
                TellRank(member, wanted);
            } else {
                isBehind = true;
            }
        }
    }
    s_WasSeen = true;
    static bool s_IsTold = false;
    if (isBehind && !s_IsTold) {
        s_IsTold = true;
        shared::ShowNotice(paper_cut::ToGameText(portTrMessage("Luigi's partners caught up with the story: their ranks went up.")));
    }
}

features::EachFrame s_Frame([] {
    EndRanking();
    Exchange();
    Grow();
});

}  // namespace

int GetMaxHp(int member, int rank) {
    rank = std::clamp(rank, 0, 2);
    if (member >= PORT_MEMBER_PM64_FIRST && member < PORT_MEMBER_PIXL_FIRST) {
        return PM64_HP[member - PORT_MEMBER_PM64_FIRST][rank];
    }
    if (member >= PORT_MEMBER_PIXL_FIRST && member < PORT_MEMBER_LUIGI_FIRST) {
        return PIXL_HP[member - PORT_MEMBER_PIXL_FIRST][rank];
    }
    const int place = GetPlace(member);
    return IsPlace(place) ? PARTNER_HP[place - 1][rank] : 10;
}

int GetRank(int member) {
    if (!IsMember(member) || pouch::g_PouchData == nullptr || !portSaveOpen()) {
        return 0;
    }
    if (features::IsModeOn() || IsHolder(member)) {
        const int place = GetPlace(member);
        return IsPlace(place) ? std::clamp<int>(pouch::g_PouchData->party[place].lv, 0, 2) : 0;
    }
    return ReadRank(member);
}

std::string GetNextRank(int member) {
    const int luigis = member - PORT_MEMBER_LUIGI_FIRST;
    if (luigis < 0 || luigis >= static_cast<int>(std::size(LUIGIS_CHAPTERS)) || !HasJoined(member) || GetRank(member) >= 2) {
        return "";
    }
    const auto& one = LUIGIS_CHAPTERS[luigis];
    const bool isSuper = GetRank(member) == 0;
    std::string line = portTrMessage(isSuper ? "Super rank after chapter %d" : one.isUltraIn ? "Ultra rank in chapter %d" : "Ultra rank after chapter %d");
    const size_t at = line.find("%d");
    return at == std::string::npos ? line : line.replace(at, 2, std::to_string(isSuper ? one.superChapter : one.ultraChapter));
}

void SetRank(int member, int rank) {
    const int place = GetPlace(member);
    if (!IsMember(member) || !IsPlace(place) || pouch::g_PouchData == nullptr || !portSaveOpen()) {
        return;
    }
    rank = std::clamp(rank, 0, 2);
    if (!features::IsModeOn()) {
        WriteRank(member, rank);
    }
    if (features::IsModeOn() ? GetWorn(place) == member : IsHolder(member)) {
        pouch::PouchParty& party = pouch::g_PouchData->party[place];
        party.lv = static_cast<s16>(rank);
        pouch::g_PouchData->revisePartyParam();
        party.hp = party.maxHp;
    } else if (Read(member, HP_AND_ONE) != 0) {
        const int most = GetMaxHp(member, rank) + GetBadgeHp();
        KeepHp(member, most, most);
    }
}

void GetHp(int member, int* hp, int* maxHp) {
    const int place = GetPlace(member);
    *hp = *maxHp = 0;
    if (!IsMember(member) || !IsPlace(place) || pouch::g_PouchData == nullptr || !portSaveOpen()) {
        return;
    }
    if (IsHolder(member) || IsShared() || features::IsModeOn()) {
        *hp = pouch::g_PouchData->party[place].hp;
        *maxHp = pouch::g_PouchData->party[place].maxHp;
        return;
    }
    *maxHp = GetMostNow(member);
    *hp = GetKeptHp(member, *maxHp);
}

}  // namespace linked

using namespace linked;

s32 pce_GetPartnerMaxHp(s32 party, s32 rank, s32 own) {
    if (!IsPlace(party) || rank > 2 || !portSaveOpen()) {
        return own;
    }
    // (in a mode the numbers in the pouch are those of who stands there, too)
    const int member = features::IsModeOn() ? GetWorn(party) : GetHolder(party);
    return member >= PORT_MEMBER_PM64_FIRST && member < PORT_MEMBER_COUNT ? GetMaxHp(member, rank) : own;
}

void pce_PartnersHealed(s32 party) {
    EachKept(party, [](int member, int most) { KeepHp(member, most, most); });
}

void pce_PartnersGetHp(s32 hp) {
    if (hp > 0) {
        EachKept(0, [hp](int member, int most) { KeepHp(member, GetKeptHp(member, most) + hp, most); });
    }
}

void pce_PartnersGetUp() {
    EachKept(0, [](int member, int most) {
        if (GetKeptHp(member, most) <= 0) {
            KeepHp(member, 1, most);
        }
    });
}

void pce_PartnersAreRanked() {
    if (pouch::g_PouchData == nullptr || !portSaveOpen() || features::IsModeOn()) {
        return;
    }
    s_FreeFrames = 0;
    if (s_Picks.empty()) {
        std::vector<int> picks(pouch::PARTY_COUNT);
        bool isFriendThere = false;
        for (int place = 1; place < pouch::PARTY_COUNT; place++) {
            picks[place] = GetWorn(place);
            isFriendThere |= picks[place] != place;
        }
        if (!isFriendThere) {
            return;
        }
        s_Picks = picks;
    }
    for (int place = 1; place < pouch::PARTY_COUNT; place++) {
        Wear(place, place);
    }
    Exchange();
}
