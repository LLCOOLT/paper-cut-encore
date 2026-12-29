// Audience requests (Paper Cut's setting "audience_requests"): in one battle of six the audience asks for something, and rewards it.
#include "audience_requests.h"

#include <stdio.h>

#include <algorithm>
#include <iterator>
#include <string>

#include "adventure_core/core.h"
#include "paper_cut/fights_rules.h"
#include "port/discover.h"
#include "port/tr.h"
#include "port/ui_kit.h"
#include "pouch/pouch.h"
#include "wld/btl/ac.h"
#include "wld/btl/acrobat/constants.h"
#include "wld/btl/audience.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"

namespace pce {
namespace audience_requests {
namespace {

using namespace adventure;
using wld::btl::BattleWork;

enum Wish { SUPERGUARD, STYLISH, NO_ITEMS, PARTNER, NO_HITS, QUICK, APPEAL, SPECIAL, NONE };

struct WishData {
    const char* words;   // Paper Cut's
    bool isJudgedAtWin;  // else as soon as it is done
    s32 tier;            // the reward: 0 fans, 1 also half a unit of Star Power, 2 a whole one
};
const WishData WISHES[] = {
    {"A Superguard!", false, 2},
    {"Something Stylish!", false, 1},
    {"Win it with no items!", true, 1},
    {"Let's see your partner fight!", false, 0},
    {"Win it without a scratch!", true, 2},
    {"Win it in three turns!", true, 1},
    {"Appeal to us!", false, 0},
    {"A Special move!", false, 1},
};
static_assert(std::size(WISHES) == NONE, "a wish without its data");

const s32 ONE_BATTLE_IN = 6;
const s32 STAR_POWER_UNIT = 100;

/** What the battle has counted of the things the wishes are about. */
struct Record {
    u32 items, hits, partnerMoves, appeals, specials;
};

Record ReadRecord() {
    const BattleWork* work = wld::btl::g_BattleWork;
    return {work->m_MarioAtItemUseCount + work->m_MarioSpItemUseCount + work->m_PartyAtItemUseCount + work->m_PartySpItemUseCount,
            work->m_MarioHitsTaken + work->m_PartyHitsTaken, work->m_PartyAttackMoves, work->m_MarioAppeals + work->m_PartyAppeals,
            work->m_MarioSpecialAttacks + work->m_MarioSpecialSupports};
}

s32 s_Wish = NONE;
bool s_IsDecided = false;  // this battle has had its chance
s32 s_LastTurn = 0;
s32 s_CalledTurn = 0;
Record s_Called;
bool s_IsSuperguard = false;
bool s_WasStylish = false;

const s32 SAY_FRAMES = 120;  // four seconds, for the call and for what came of it
std::string s_Said;
s32 s_SaidFrames = 0;  // left
bool s_IsCall = false;

void Say(const std::string& text, bool isCall) {
    s_Said = text;
    s_SaidFrames = SAY_FRAMES;
    s_IsCall = isCall;
}

void Miss(s32 wish) {
    fprintf(stderr, "[adventure] audience: missed: %s\n", WISHES[wish].words);
    Say(portTrf("The crowd sighs: %s", portTr(WISHES[wish].words)), false);
}

bool IsStylish() {
    return wld::btl::g_BattleWork->m_AC != nullptr &&
           wld::btl::g_BattleWork->m_AC->m_AcrobatResult == wld::btl::acrobat::ACROBAT_SUCCESS;
}

void Grant(s32 wish) {
    BattleWork* work = wld::btl::g_BattleWork;
    pouch::PouchData* pouch = pouch::g_PouchData;
    const s32 tier = WISHES[wish].tier;
    if (wld::btl::AudienceWork* audience = work->m_Audience) {
        audience->addTargetNum(audience->m_BaseNum * 0.1f * static_cast<f32>(tier + 1), 0.0f);
        audience->soundCheer();
    }
    std::string said = portTr("Request granted! New fans.");
    if (tier > 0 && pouch->maxAp > 0) {
        pouch->ap = static_cast<s16>(std::min<s32>(pouch->maxAp, pouch->ap + tier * STAR_POWER_UNIT / 2));
        work->m_StatusWindowAPRecovery = true;
        work->updateStatusWindow();
        said = portTr("Request granted! Star Power and new fans.");
    } else if (tier > 0) {
        // Mario has no Star Power before his first Crystal Star.
        pouch->coin = static_cast<s16>(std::min<s32>(pouch::COIN_MAX, pouch->coin + tier * 5));
        said = portTrf("Request granted! %d coins and new fans.", tier * 5);
    }
    fprintf(stderr, "[adventure] audience: %s granted\n", WISHES[wish].words);
    portDiscoverUsed("audience_requests");
    Say(said, false);
}

bool IsPossible(s32 wish) {
    const pouch::PouchData* pouch = pouch::g_PouchData;
    switch (wish) {
    case PARTNER:
        return wld::btl::GetParty() != nullptr;
    case SPECIAL:
        return pouch->maxAp > 0 && pouch->ap >= STAR_POWER_UNIT;
    case APPEAL:
        return pouch->maxAp > 0;
    default:
        return true;
    }
}

bool IsDone(s32 wish) {
    const Record now = ReadRecord();
    switch (wish) {
    case SUPERGUARD:
        return s_IsSuperguard;
    case STYLISH: {
        const bool wasStylish = s_WasStylish;
        s_WasStylish = IsStylish();
        return s_WasStylish && !wasStylish;
    }
    case PARTNER:
        return now.partnerMoves > s_Called.partnerMoves;
    case APPEAL:
        return now.appeals > s_Called.appeals;
    case SPECIAL:
        return now.specials > s_Called.specials;
    case NO_ITEMS:
        return now.items == s_Called.items;
    case NO_HITS:
        return now.hits == s_Called.hits;
    case QUICK:
        return wld::btl::g_BattleWork->m_Turn <= s_CalledTurn + 2;
    default:
        return false;
    }
}

/** Once a battle, as the first command of a turn is chosen. */
void Decide() {
    const BattleWork* work = wld::btl::g_BattleWork;
    if (s_IsDecided || (work->m_BattleFlags & wld::btl::BATTLEFLAG_COMMAND) == 0) {
        return;
    }
    if (IsLesson() || work->m_Audience == nullptr || work->m_Audience->m_Num <= 0) {
        // The seats may still be filling.
        s_IsDecided = work->m_Turn >= 3;
        return;
    }
    s_IsDecided = true;
    if (Random(ONE_BATTLE_IN) != 0) {
        return;
    }
    s32 possible[NONE];
    s32 count = 0;
    for (s32 wish = 0; wish < NONE; wish++) {
        if (IsPossible(wish)) {
            possible[count++] = wish;
        }
    }
    s_Wish = possible[Random(count)];
    s_CalledTurn = work->m_Turn;
    s_Called = ReadRecord();
    s_IsSuperguard = false;
    s_WasStylish = IsStylish();
    work->m_Audience->soundCheer();
    fprintf(stderr, "[adventure] audience: %s in turn %d\n", WISHES[s_Wish].words, s_CalledTurn);
    Say(portTrf("The crowd calls out: %s", portTr(WISHES[s_Wish].words)), true);
}

void Update() {
    if (!IsInBattle() || !IsOwnFile()) {
        if (s_Wish != NONE && IsOwnFile()) {  // (fled, or lost)
            Miss(s_Wish);
        }
        s_Wish = NONE;
        s_IsDecided = false;
        s_LastTurn = 0;
        s_SaidFrames = 0;
        return;
    }
    const s32 turn = wld::btl::g_BattleWork->m_Turn;
    if (turn < s_LastTurn) {
        // The same battle from its beginning.
        s_Wish = NONE;
        s_IsDecided = false;
        s_SaidFrames = 0;
    }
    s_LastTurn = turn;
    if (fights::GetRule("audience_requests") == 0) {
        s_Wish = NONE;
        return;
    }
    if (s_Wish == NONE) {
        Decide();
    } else if (!WISHES[s_Wish].isJudgedAtWin && IsDone(s_Wish)) {
        Grant(s_Wish);
        s_Wish = NONE;
    }
    if (s_SaidFrames > 0) {
        s_SaidFrames--;
        portUiPostNotice("crowd-request", PORT_UI_AT_TOP, s_IsCall ? PORT_UI_SOUND : 0, s_Said.c_str());
    }
}
FrameFunction s_Update(Update);

}  // namespace

void NoteSuperguard() { s_IsSuperguard = true; }

void EndWon() {
    if (s_Wish == NONE || !IsInBattle()) {
        return;
    }
    if (WISHES[s_Wish].isJudgedAtWin && IsDone(s_Wish)) {
        Grant(s_Wish);
    } else {
        Miss(s_Wish);
    }
    s_Wish = NONE;
}

}  // namespace audience_requests
}  // namespace pce
