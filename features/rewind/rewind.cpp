// What Paper Cut's "Rewind" (settings/features/rewind.cpp) does here: on the field everyone steps back through the last seconds
// while its key is held; in a battle a press goes back to the beginning of the turn, and another to that of the one before.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <deque>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "code_mods/lua_host.h"
#include "encore/features.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "paper_cut/comfort_setting.h"
#include "port/ap_native.h"
#include "port/playmodes.h"
#include "port/replay.h"
#include "port/rewind.h"
#include "port/statesync.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "tool_kit/tools.h"
#include "wld/btl/battle.h"
#include "wld/btl/seq/steps.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"
#include "wld/btl/unit/status.h"
#include "wld/chr/style_mode.h"
#include "wld/fld/item/manager.h"
#include "wld/fld/manager.h"
#include "wld/fld/mobj/manager.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/party/manager.h"
#include "wld/fld/party/party.h"
#include "wld/fld/player/player.h"

namespace pce {
namespace rewind {
namespace {

using wld::chr::Chr;
using wld::fld::player::Player;

const int FRAMES_BETWEEN = 2;
const int MOMENTS_PER_SECOND = 30 / FRAMES_BETWEEN;

const paper_cut::Setting s_IsOn("rewind"), s_Length("rewind_seconds");
bool s_IsDown = false;  // Paper Cut's binding for it (portRewindHold)

const char STOP_NAME[] = "rewind";

// ---------------------------------------------------------------------------------------------------------------------
// The field
// ---------------------------------------------------------------------------------------------------------------------

struct Place {
    Chr* chr;
    f32 x, y, z, dir;
};
struct Moment {
    std::vector<Place> places;  // Mario's first
    s16 hp, fp;
    std::map<std::string, std::string> mods;  // what the Lua mods keep (ttyd.keep)
};

std::deque<Moment> s_Moments;
size_t s_Mark = 0;
Player* s_Mario = nullptr;
int s_Frame = 0;
bool s_IsHeld = false;

void Mix(size_t* mark, size_t value) { *mark = (*mark ^ value) * 0x100000001b3ull; }
void Mix(size_t* mark, const std::string& text) { Mix(mark, std::hash<std::string>()(text)); }

template <class Table>
size_t MarkTable(const Table& table) {
    size_t sum = 0;
    for (const auto& entry : table) {
        if (strstr(entry.first.c_str(), "_PCE_") != nullptr) {
            continue;  // the features' own, such as how long was played: nothing in the room comes from them
        }
        size_t mark = std::hash<std::string>()(std::string(entry.first.c_str()));
        Mix(&mark, static_cast<size_t>(entry.second));
        sum += mark;
    }
    return sum;
}

template <class Manager>
void MarkCharacters(size_t* mark, Manager* manager) {
    if (manager != nullptr) {
        for (Chr& chr : manager->m_ChrList) {
            Mix(mark, reinterpret_cast<size_t>(&chr));
        }
    }
}

size_t GetMark() {
    const pouch::PouchData& data = *pouch::g_PouchData;
    size_t mark = 0xcbf29ce484222325ull;
    Mix(&mark, std::string(data.gswEvent));
    Mix(&mark, data.mapName);
    for (int value : {static_cast<int>(data.coin), static_cast<int>(data.starPiece), static_cast<int>(data.superCoin),
                      static_cast<int>(data.starPoint), static_cast<int>(data.level), static_cast<int>(data.starStones),
                      static_cast<int>(data.maxHp), static_cast<int>(data.maxFp), static_cast<int>(data.followingParty)}) {
        Mix(&mark, static_cast<size_t>(value));
    }
    for (const std::string& item : data.keyItems) Mix(&mark, item);
    for (const std::string& item : data.haveItems) Mix(&mark, item);
    for (const std::string& badge : data.haveBadges) Mix(&mark, badge);
    for (const std::string& badge : data.equipBadges) Mix(&mark, badge);
    const pouch::Switch& flags = *pouch::g_Switch;
    Mix(&mark, MarkTable(flags.m_Gsw));
    Mix(&mark, MarkTable(flags.m_Gswf));
    size_t groups = 0;
    for (const auto& group : flags.m_Lsw) {
        groups += MarkTable(group.second.words) * 3 + std::hash<std::string>()(std::string(group.first.c_str()));
    }
    for (const auto& group : flags.m_Lswf) {
        groups += MarkTable(group.second.flags) * 5 + std::hash<std::string>()(std::string(group.first.c_str()));
    }
    Mix(&mark, groups);
    const wld::fld::Manager* field = wld::fld::g_Manager;
    MarkCharacters(&mark, field->m_NpcManager);
    MarkCharacters(&mark, field->m_PartyManager);
    MarkCharacters(&mark, field->m_ItemManager);
    MarkCharacters(&mark, field->m_MobjManager);
    return mark;
}

void AddPlace(std::vector<Place>* places, Chr* chr) {
    const math::Vec3 at = chr->getPos();
    places->push_back({chr, at.get_x(), at.get_y(), at.get_z(), chr->m_Dir});
}

bool IsOwnShape(const Player* mario) { return mario->m_Pera == nullptr || mario->m_Pera->m_Type == 0; }

void Forget() {
    s_Moments.clear();
    s_Mario = nullptr;
}

void Keep(Player* mario) {
    const pouch::PouchData& data = *pouch::g_PouchData;
    const size_t mark = GetMark();
    const bool isHealed = !s_Moments.empty() && (data.hp > s_Moments.back().hp || data.fp > s_Moments.back().fp);
    if (mark != s_Mark || mario != s_Mario || isHealed || !IsOwnShape(mario)) {
        Forget();
        s_Mark = mark;
        s_Mario = mario;
    }
    if (!IsOwnShape(mario)) {
        return;
    }
    Moment moment;
    moment.hp = data.hp;
    moment.fp = data.fp;
    moment.mods = code_mods::lua::KeepValues();
    AddPlace(&moment.places, mario);
    for (Chr& chr : wld::fld::g_Manager->m_PartyManager->m_ChrList) {
        AddPlace(&moment.places, &chr);
    }
    for (Chr& chr : wld::fld::g_Manager->m_NpcManager->m_ChrList) {
        AddPlace(&moment.places, &chr);
    }
    s_Moments.push_back(std::move(moment));
    const size_t limit = static_cast<size_t>(s_Length.Get() * MOMENTS_PER_SECOND);
    while (s_Moments.size() > limit) {
        s_Moments.pop_front();
    }
}

void Show(const Moment& moment) {
    for (const Place& place : moment.places) {
        const math::Vec3 first = place.chr->m_FirstPos;
        place.chr->setPos(place.x, place.y, place.z);
        place.chr->m_FirstPos = first;
        place.chr->m_Dir = place.dir;
    }
    pouch::g_PouchData->hp = moment.hp;
    pouch::g_PouchData->fp = moment.fp;
    if (s_Mario->m_GroundInfo != nullptr) s_Mario->m_GroundInfo->isResolved = false;
    if (s_Mario->m_HitObj != nullptr) s_Mario->m_HitObj->isResolved = false;
    s_Mario->m_GroundHitIndex = -1;
}

void Begin() {
    s_Mario->m_StopWait->requestStop(s_Mario, STOP_NAME, as::ContextHandle(), false, true, 800, false, true, false, true);
    s_IsHeld = true;
}

void End() {
    s_IsHeld = false;
    if (s_Mario != nullptr && s_Mario == tools::GetMario()) {
        s_Mario->m_StopWait->restart(s_Mario, STOP_NAME, false);
    }
}

void UpdateHeld(bool isWanted) {
    if (!isWanted || tools::GetMario() != s_Mario || tools::IsInBattle() || tools::IsLoadingMap() || GetMark() != s_Mark) {
        End();
        if (tools::GetMario() == s_Mario && !s_Moments.empty()) {
            code_mods::lua::GiveValues(s_Moments.back().mods, "rewind");
        }
        return;
    }
    if (s_Moments.size() > 1) {
        s_Moments.pop_back();
    }
    Show(s_Moments.back());
}

// ---------------------------------------------------------------------------------------------------------------------
// Battles: the beginnings of the last turns
// ---------------------------------------------------------------------------------------------------------------------

struct UnitSnap {
    wld::btl::unit::BTLUNIT* ptr = nullptr;
    s32 id = -1;
    s32 kindId = 0;
    s32 hp = 0;
    s32 maxHp = 0;
    s32 turnStartHp = 0;
    s32 fp = 0;
    s32 maxFp = 0;
    s32 turnStartFp = 0;
    wld::btl::unit::UnitStatus status = {};
    wld::btl::unit::UnitStatus dispStatus = {};
    wld::btl::unit::UnitStatus prevStatus = {};
    u32 statusFlags = 0;
    math::Vec3 pos;
    math::Vec3 homePos;
    math::Vec3 scale;
    math::Vec3 baseScale;
    u32 unitFlags = 0;
    u32 attribute = 0;
    s32 moveCount = 0;
    s32 thisTurnMaxMoveCount = 0;
    s32 slowWaitTurn = 0;
    s32 skillDisableTurn = 0;
    s32 itemDisableTurn = 0;
    s32 skillDisableDisp = 0;
    s32 protectId = -1;
    std::string heldItem;
    std::string stolenItem;
    s32 stolenCoin = 0;
};

struct BattleTurnSnap {
    std::map<std::string, std::string> mods;
    s32 turn = 0;
    u32 turnCount = 0;
    s32 storedExp = 0;
    s32 shownExp = 0;
    s32 marioJumpDisableTurn = 0;
    s32 marioHammerDisableTurn = 0;
    s32 marioItemDisableTurn = 0;
    s32 marioJumpDisableDisp = 0;
    s32 marioHammerDisableDisp = 0;
    s32 majinaiDone = 0;
    u32 marioDamageTaken = 0;
    u32 partyDamageTaken = 0;
    u32 marioHitsTaken = 0;
    u32 partyHitsTaken = 0;
    u32 marioFpSpent = 0;
    u32 partyFpSpent = 0;
    s32 successCountAC = 0;
    s32 failedCountAC = 0;
    wld::btl::BattlePartyKeep partyKeep[wld::btl::PARTY_KEEP_MAX] = {};

    s16 pouchHp = 0;
    s16 pouchFp = 0;
    s16 pouchAp = 0;
    s16 pouchCoin = 0;
    s16 pouchStarPoint = 0;
    s8 majinaiLeft = 0;
    u8 majinaiEffect = 0;
    std::string haveItems[pouch::HAVE_ITEM_COUNT];
    std::string keepItems[pouch::KEEP_ITEM_COUNT];
    pouch::PouchParty party[pouch::PARTY_COUNT] = {};

    std::vector<UnitSnap> units;
};

const size_t RING_LIMIT = 5;  // turns
std::deque<BattleTurnSnap> s_BattleRing;
wld::btl::BattleWork* s_LastBattlePtr = nullptr;
s32 s_LastCapturedTurn = -1;

void ClearBattleRing() {
    s_BattleRing.clear();
    s_LastBattlePtr = nullptr;
    s_LastCapturedTurn = -1;
}

void CaptureBattleTurn(wld::btl::BattleWork* btl) {
    if (btl == nullptr || pouch::g_PouchData == nullptr) {
        return;
    }
    BattleTurnSnap snap;
    snap.turn = btl->m_Turn;
    snap.turnCount = btl->m_TurnCount;
    snap.mods = code_mods::lua::KeepValues();
    snap.storedExp = btl->m_StoredExp;
    snap.shownExp = btl->m_ShownExp;
    snap.marioJumpDisableTurn = btl->m_MarioJumpDisableTurn;
    snap.marioHammerDisableTurn = btl->m_MarioHammerDisableTurn;
    snap.marioItemDisableTurn = btl->m_MarioItemDisableTurn;
    snap.marioJumpDisableDisp = btl->m_MarioJumpDisableDisp;
    snap.marioHammerDisableDisp = btl->m_MarioHammerDisableDisp;
    snap.majinaiDone = btl->m_MajinaiDone;
    snap.marioDamageTaken = btl->m_MarioDamageTaken;
    snap.partyDamageTaken = btl->m_PartyDamageTaken;
    snap.marioHitsTaken = btl->m_MarioHitsTaken;
    snap.partyHitsTaken = btl->m_PartyHitsTaken;
    snap.marioFpSpent = btl->m_MarioFpSpent;
    snap.partyFpSpent = btl->m_PartyFpSpent;
    snap.successCountAC = btl->m_SuccessCountAC;
    snap.failedCountAC = btl->m_FailedCountAC;
    for (s32 i = 0; i < wld::btl::PARTY_KEEP_MAX; i++) {
        snap.partyKeep[i] = btl->m_PartyKeep[i];
    }

    const pouch::PouchData& p = *pouch::g_PouchData;
    snap.pouchHp = p.hp;
    snap.pouchFp = p.fp;
    snap.pouchAp = p.ap;
    snap.pouchCoin = p.coin;
    snap.pouchStarPoint = p.starPoint;
    snap.majinaiLeft = p.majinaiLeft;
    snap.majinaiEffect = p.majinaiEffect;
    for (s32 i = 0; i < pouch::HAVE_ITEM_COUNT; i++) snap.haveItems[i] = p.haveItems[i];
    for (s32 i = 0; i < pouch::KEEP_ITEM_COUNT; i++) snap.keepItems[i] = p.keepItems[i];
    for (s32 i = 0; i < pouch::PARTY_COUNT; i++) snap.party[i] = p.party[i];

    for (s32 i = 0; i < wld::btl::UNIT_MAX; i++) {
        wld::btl::unit::BTLUNIT* u = btl->m_Units[i];
        if (u == nullptr) continue;
        UnitSnap us;
        us.ptr = u;
        us.id = u->m_Id;
        us.kindId = u->m_KindId;
        us.hp = u->m_Hp;
        us.maxHp = u->m_MaxHp;
        us.turnStartHp = u->m_TurnStartHp;
        us.fp = u->m_Fp;
        us.maxFp = u->m_MaxFp;
        us.turnStartFp = u->m_TurnStartFp;
        us.status = u->m_Status;
        us.dispStatus = u->m_DispStatus;
        us.prevStatus = u->m_PrevStatus;
        us.statusFlags = u->m_StatusFlags;
        us.pos = u->m_Position;
        us.homePos = u->m_HomePosition;
        us.scale = u->m_Scale;
        us.baseScale = u->m_BaseScale;
        us.unitFlags = u->m_UnitFlags;
        us.attribute = u->m_Attribute;
        us.moveCount = u->m_MoveCount;
        us.thisTurnMaxMoveCount = u->m_ThisTurnMaxMoveCount;
        us.slowWaitTurn = u->m_SlowWaitTurn;
        us.skillDisableTurn = u->m_SkillDisableTurn;
        us.itemDisableTurn = u->m_ItemDisableTurn;
        us.skillDisableDisp = u->m_SkillDisableDisp;
        us.protectId = u->m_ProtectId;
        us.heldItem = u->m_HeldItem;
        us.stolenItem = u->m_StolenItem;
        us.stolenCoin = u->m_StolenCoin;
        snap.units.push_back(std::move(us));
    }

    s_BattleRing.push_back(std::move(snap));
    while (s_BattleRing.size() > RING_LIMIT) {
        s_BattleRing.pop_front();
    }
    s_LastCapturedTurn = btl->m_Turn;
}

void RestoreBattleTurn(wld::btl::BattleWork* btl) {
    if (btl == nullptr || pouch::g_PouchData == nullptr || s_BattleRing.empty()) {
        tools::Notify(tools::GetText("REWIND_BATTLE_EMPTY"));
        return;
    }
    // If the newest snapshot matches the current turn and we have an earlier one, pop to the previous turn first.
    if (s_BattleRing.size() > 1 && s_BattleRing.back().turn == btl->m_Turn) {
        s_BattleRing.pop_back();
    }
    const BattleTurnSnap& snap = s_BattleRing.back();

    btl->m_Turn = snap.turn;
    btl->m_TurnCount = snap.turnCount;
    btl->m_StoredExp = snap.storedExp;
    btl->m_ShownExp = snap.shownExp;
    btl->m_MarioJumpDisableTurn = snap.marioJumpDisableTurn;
    btl->m_MarioHammerDisableTurn = snap.marioHammerDisableTurn;
    btl->m_MarioItemDisableTurn = snap.marioItemDisableTurn;
    btl->m_MarioJumpDisableDisp = snap.marioJumpDisableDisp;
    btl->m_MarioHammerDisableDisp = snap.marioHammerDisableDisp;
    btl->m_MajinaiDone = snap.majinaiDone;
    btl->m_MarioDamageTaken = snap.marioDamageTaken;
    btl->m_PartyDamageTaken = snap.partyDamageTaken;
    btl->m_MarioHitsTaken = snap.marioHitsTaken;
    btl->m_PartyHitsTaken = snap.partyHitsTaken;
    btl->m_MarioFpSpent = snap.marioFpSpent;
    btl->m_PartyFpSpent = snap.partyFpSpent;
    btl->m_SuccessCountAC = snap.successCountAC;
    btl->m_FailedCountAC = snap.failedCountAC;
    for (s32 i = 0; i < wld::btl::PARTY_KEEP_MAX; i++) {
        btl->m_PartyKeep[i] = snap.partyKeep[i];
    }

    pouch::PouchData& p = *pouch::g_PouchData;
    p.hp = snap.pouchHp;
    p.fp = snap.pouchFp;
    p.ap = snap.pouchAp;
    p.coin = snap.pouchCoin;
    p.starPoint = snap.pouchStarPoint;
    p.majinaiLeft = snap.majinaiLeft;
    p.majinaiEffect = snap.majinaiEffect;
    for (s32 i = 0; i < pouch::HAVE_ITEM_COUNT; i++) p.haveItems[i] = snap.haveItems[i];
    for (s32 i = 0; i < pouch::KEEP_ITEM_COUNT; i++) p.keepItems[i] = snap.keepItems[i];
    for (s32 i = 0; i < pouch::PARTY_COUNT; i++) p.party[i] = snap.party[i];

    s32 restored = 0;
    for (const UnitSnap& us : snap.units) {
        if (us.id < 0 || us.id >= wld::btl::UNIT_MAX) continue;
        wld::btl::unit::BTLUNIT* u = btl->m_Units[us.id];
        if (u == nullptr || u != us.ptr || u->m_KindId != us.kindId) continue;
        u->m_Hp = us.hp;
        u->m_MaxHp = us.maxHp;
        u->m_TurnStartHp = us.turnStartHp;
        u->m_Fp = us.fp;
        u->m_MaxFp = us.maxFp;
        u->m_TurnStartFp = us.turnStartFp;
        u->m_Status = us.status;
        u->m_DispStatus = us.dispStatus;
        u->m_PrevStatus = us.prevStatus;
        u->m_StatusFlags = us.statusFlags;
        u->m_Position = us.pos;
        u->m_HomePosition = us.homePos;
        u->m_Scale = us.scale;
        u->m_BaseScale = us.baseScale;
        u->m_UnitFlags = us.unitFlags;
        u->m_Attribute = us.attribute;
        u->m_MoveCount = us.moveCount;
        u->m_ThisTurnMaxMoveCount = us.thisTurnMaxMoveCount;
        u->m_SlowWaitTurn = us.slowWaitTurn;
        u->m_SkillDisableTurn = us.skillDisableTurn;
        u->m_ItemDisableTurn = us.itemDisableTurn;
        u->m_SkillDisableDisp = us.skillDisableDisp;
        u->m_ProtectId = us.protectId;
        u->m_HeldItem = us.heldItem;
        u->m_StolenItem = us.stolenItem;
        u->m_StolenCoin = us.stolenCoin;
        u->m_MoveFrame = 0.0f;
        if (us.hp > 0) {
            u->m_Attribute &= ~static_cast<u32>(wld::btl::unit::UNITATTR_Corpse);
            u->m_UnitFlags &= ~static_cast<u32>(wld::btl::unit::UNITFLAG_PreDead);
        }
        restored++;
    }
    btl->m_SeqWaitTimer = 0.0f;
    s_LastCapturedTurn = snap.turn;
    tools::Notify(tools::Format(tools::GetText("REWIND_BATTLE_RESTORED"),
                                {features::ToWide(std::to_string(snap.turn)), features::ToWide(std::to_string(restored))}));
}

void UpdateBattle(bool isBattlePressed) {
    const bool isBattleOn = s_IsOn.IsOn() && tools::IsInBattle() && !features::IsModeOn();
    wld::btl::BattleWork* btl = wld::btl::g_BattleWork;
    if (!isBattleOn || btl == nullptr || !btl->m_Active) {
        ClearBattleRing();
        return;
    }
    if (btl != s_LastBattlePtr) {
        ClearBattleRing();
        s_LastBattlePtr = btl;
    }
    while (s_BattleRing.size() > RING_LIMIT) {
        s_BattleRing.pop_front();
    }
    if (btl->m_SeqStage == wld::btl::BATTLE_STAGE_TURN && btl->m_Turn != s_LastCapturedTurn) {
        CaptureBattleTurn(btl);
    }
    if (isBattlePressed) {
        const size_t before = s_BattleRing.size();
        RestoreBattleTurn(btl);
        if (before > 0 && !s_BattleRing.empty()) {
            code_mods::lua::GiveValues(s_BattleRing.back().mods, "rewind");
        }
    }
}

void Update() {
    static bool s_WasWanted = false;
    const bool inBattle = tools::IsInBattle();
    const bool anyOn = s_IsOn.IsOn() &&
                       tools::IsInGame() && !features::IsModeOn() && portRewindSupported() != 0;
    const bool isWanted = anyOn && s_IsDown;
    const bool isPressed = isWanted && !s_WasWanted;
    s_WasWanted = isWanted;

    if (inBattle) {
        if (s_IsHeld) End();
        Forget();
        UpdateBattle(isPressed);
        return;
    }

    ClearBattleRing();

    const bool isFieldOn = s_IsOn.IsOn() && tools::IsInGame() && !features::IsModeOn();
    const bool isFieldWanted = isFieldOn && isWanted;
    const bool isFieldPressed = isFieldOn && isPressed;
    if (s_IsHeld) {
        UpdateHeld(isFieldWanted);
    } else if (!isFieldOn || tools::IsLoadingMap()) {
        Forget();
    } else if (tools::IsFieldFree()) {
        if (isFieldPressed) {
            Player* mario = tools::GetMario();
            if (s_Moments.size() > 1 && mario == s_Mario && GetMark() == s_Mark && IsOwnShape(mario)) {
                Begin();
            } else {
                tools::Notify(tools::GetText("REWIND_NOTHING"));
            }
        } else if (++s_Frame % FRAMES_BETWEEN == 0) {
            Keep(tools::GetMario());
        }
    }
}
tools::Task s_Task(Update);

}  // namespace
}  // namespace rewind
}  // namespace pce

extern "C" {

void portRewindHold(int down) { pce::rewind::s_IsDown = down != 0; }
int portRewindActive(void) { return pce::rewind::s_IsHeld ? 1 : 0; }

float portRewindSeconds(void) {
    using namespace pce::rewind;
    return s_Moments.empty() ? 0.0f : static_cast<float>(s_Moments.size() - 1) / MOMENTS_PER_SECOND;
}

int portRewindSupported(void) { return portStateSyncOn() || portReplayActive() || portHardcoreActive() || portApSessionOn() ? 0 : 1; }

void portRewindCosts(float* statesMiB, float* mirrorMiB, float* avgMs, float* maxMs) {
    using namespace pce::rewind;
    size_t size = 0;
    for (const Moment& moment : s_Moments) {
        size += sizeof(moment) + moment.places.capacity() * sizeof(Place);
    }
    *statesMiB = static_cast<float>(size) / (1024.0f * 1024.0f);
    *mirrorMiB = *avgMs = *maxMs = 0.0f;  // places alone are kept, no picture of the memory
}

}  // extern "C"
