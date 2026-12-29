// Rules that hold for a whole file, by Paper Cut's settings: partner permadeath, one partner, no level-ups, no badges.
#include "adventure_core/core.h"
#include "audience_requests/audience_requests.h"
#include "encore/adventure.h"
#include "encore/features.h"
#include "paper_cut/fights_recap.h"
#include "paper_cut/fights_rules.h"
#include "port/discover.h"
#include "port/tr.h"
#include "versus/sides.h"
#include "../../extern/paper_cut/archipelago/ttyd_rando.h"
#include "pouch/pouch.h"
#include "wld/btl/battle.h"
#include "wld/btl/unit/btlunit.h"

namespace {

using namespace pce::adventure;

// The file's record. GONE, BENCHED and CHAPTERS hold a bit for each partner or chapter.
const char GONE[] = "RUN_GONE";          // knocked out under permadeath
const char BENCHED[] = "RUN_BENCHED";    // joined in a chapter that had its first partner
const char CHAPTERS[] = "RUN_CHAPTERS";  // the chapters whose first partner has joined
const char ONE[] = "RUN_ONE";            // the file's one partner, while that rule is on
const char KNOWN[] = "RUN_KNOWN";        // 1 once the record has begun

bool s_IsFileKnown = false;
s32 s_Joined = 0;      // the partners who have joined, as last seen
bool s_IsBattleSeen = false;
s32 s_StartedAlive = 0;  // the partners with HP as the battle began
s32 s_KnockedOut = 0;
s32 s_ToldAlone = 0;   // partners of whom the player has been told that they may not fight
bool s_IsBadgesTold = false;

using pce::fights::IsRunRule;

s32 GetJoined() {
    s32 joined = 0;
    for (s32 i = 1; i < pouch::PARTY_COUNT; i++) {
        joined |= pouch::g_PouchData->party[i].joined ? 1 << i : 0;
    }
    return joined;
}

void ForgetBattle() {
    s_IsBattleSeen = false;
    s_StartedAlive = 0;
    s_KnockedOut = 0;
}

void WatchBattle() {
    const pouch::PouchData* pouch = pouch::g_PouchData;
    if (!s_IsBattleSeen) {
        ForgetBattle();
        s_IsBattleSeen = true;
        for (s32 i = 1; i < pouch::PARTY_COUNT; i++) {
            s_StartedAlive |= pouch->party[i].joined && pouch->party[i].hp > 0 ? 1 << i : 0;
        }
    }
    wld::btl::BattleWork* work = wld::btl::g_BattleWork;
    s32 out = 0;
    if (const wld::btl::unit::BTLUNIT* unit = work->getParty()) {
        out = work->getPartyId(unit->m_Kind);
        // The unit has its HP only once the battle runs.
        if (work->m_Running && unit->m_Hp <= 0) {
            s_KnockedOut |= s_StartedAlive & (1 << out);
        }
    }
    for (s32 i = 1; i < pouch::PARTY_COUNT; i++) {
        if (i != out && pouch->party[i].hp <= 0) {
            s_KnockedOut |= s_StartedAlive & (1 << i);
        }
    }
}

/** Mario walks again after a battle. After a game over it doesn't come to this, and the file is as it was. */
void EndBattle() {
    if (IsRunRule("challenge_permadeath")) {
        for (s32 i = 1; i < pouch::PARTY_COUNT; i++) {
            if ((s_KnockedOut & ~GetRecord(GONE) & (1 << i)) != 0) {
                SetRecord(GONE, GetRecord(GONE) | (1 << i));
                pce::fights::Notice(portTr("Goodbye"), portTrf("%s was knocked out and goes home for the rest of this file. "
                                                                 "Thank you for everything!",
                                                                 pce::fights::GetPartnerName(i).c_str()));
                portDiscoverUsed("partner_permadeath");
            }
        }
    }
    const s32 partner = pouch::g_PouchData->followingParty;
    if (partner > 0 && partner < pouch::PARTY_COUNT && !pce_MayPartnerFight(partner) && (s_ToldAlone & (1 << partner)) == 0) {
        s_ToldAlone |= 1 << partner;
        pce::fights::Notice(portTr("Challenges"), portTrf("%s can't fight under your rules, so Mario fights alone. Take out a "
                                                          "partner who still may.",
                                                          pce::fights::GetPartnerName(partner).c_str()));
    }
    ForgetBattle();
}

/** The one partner is chosen as the rule is first seen on: who follows Mario then, else the first who has joined. */
void ChooseOnePartner() {
    if (!IsRunRule("challenge_one_partner")) {
        SetRecord(ONE, 0);
    } else if (GetRecord(ONE) == 0) {
        const s32 partner = pouch::g_PouchData->followingParty;
        const s32 joined = GetJoined();
        s32 one = partner > 0 && partner < pouch::PARTY_COUNT && (joined & (1 << partner)) != 0 ? partner : 0;
        for (s32 i = 1; i < pouch::PARTY_COUNT && one == 0; i++) {
            one = (joined & (1 << i)) != 0 ? i : 0;
        }
        SetRecord(ONE, one);
    }
}

void OnJoined(s32 partner) {
    if (GetRecord(KNOWN) == 0) {
        return;
    }
    const s32 chapter = 1 << GetChapter();
    if ((GetRecord(CHAPTERS) & chapter) == 0) {
        SetRecord(CHAPTERS, GetRecord(CHAPTERS) | chapter);
    } else if (IsRunRule("challenge_permadeath") && IsRunRule("challenge_first_partner")) {
        SetRecord(BENCHED, GetRecord(BENCHED) | (1 << partner));
        pce::fights::Notice(portTr("Partner permadeath"),
                            portTrf("%s joined, but this chapter's first partner came before. Only "
                                    "each chapter's first partner may fight.",
                                    pce::fights::GetPartnerName(partner).c_str()));
    }
}

void TakeBadgesOff() {
    if (!IsRunRule("challenge_no_badges")) {
        s_IsBadgesTold = false;
        return;
    }
    pouch::PouchData* pouch = pouch::g_PouchData;
    bool isAnyWorn = false;
    for (s32 i = 0; i < pouch::BADGE_COUNT; i++) {
        isAnyWorn = pouch->unequipBadgeIndex(i) || isAnyWorn;
    }
    if (isAnyWorn) {
        pouch->reviseMarioParam();
        pouch->revisePartyParam();
        if (!s_IsBadgesTold) {
            s_IsBadgesTold = true;
            pce::fights::Notice(portTr("Challenges"), portTr("No badges: the badges you wore were taken off."));
        }
    }
}

void Update() {
    if (!IsOwnFile()) {
        s_IsFileKnown = false;
        s_ToldAlone = 0;
        ForgetBattle();
        return;
    }
    if (IsInBattle()) {
        WatchBattle();
        return;
    }
    if (!IsFieldFree()) {
        return;
    }
    if (!s_IsFileKnown) {
        s_IsFileKnown = true;
        s_Joined = GetJoined();
    }
    // Nothing goes into a file that never had the rule. One that gets it part way begins here: everyone it has may fight.
    if (GetRecord(KNOWN) == 0 && IsRunRule("challenge_permadeath")) {
        SetRecord(KNOWN, 1);
        SetRecord(CHAPTERS, s_Joined != 0 ? 1 << GetChapter() : 0);
        // A new file has taken its randomizer seed as it began: the next one gets another.
        if (s_Joined == 0 && IsRunRule("challenge_fresh_seed")) {
            portRandoNewSeed();
            fprintf(stderr, "[run_rules] a fresh seed for the next new file\n");
        }
    }
    if (s_IsBattleSeen) {
        EndBattle();
    }
    const s32 joined = GetJoined();
    for (s32 i = 1; i < pouch::PARTY_COUNT; i++) {
        if ((joined & ~s_Joined & (1 << i)) != 0) {
            OnJoined(i);
        }
    }
    s_Joined = joined;
    ChooseOnePartner();
    TakeBadgesOff();
}
FrameFunction s_Update(Update);

}  // namespace

bool pce_MayPartnerFight(s32 partner) {
    const s32 bit = 1 << partner;
    if (IsRunRule("challenge_permadeath") &&
        ((GetRecord(GONE) & bit) != 0 || (IsRunRule("challenge_first_partner") && (GetRecord(BENCHED) & bit) != 0))) {
        return false;
    }
    return !IsRunRule("challenge_one_partner") || GetRecord(ONE) == 0 || GetRecord(ONE) == partner;
}

s32 pce_ChangeStarPoints(s32 points) {
    pce::audience_requests::EndWon();
    if (pce::versus::HasSides()) {
        return 0;  // (as on Paper Cut: a match between two players teaches nobody)
    }
    points = IsRunRule("challenge_no_levels") || IsRunRule("challenge_luigi") ? 0 : pce_RunEvent("star_points", points);
    pce::fights::NoteWon(points);
    return points;
}
