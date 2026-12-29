// What Luigi's partners do on the field where it isn't what the partner does in whose place they stand (Paper Cut's
// luigi_blooey_pc.c, luigi_hayzee_pc.c and luigi_screamy_pc.c). The scripts are in friend_abilities.as.
//
// Blooey squirts ink, which strikes a foe ahead first and makes all who stand dizzy; he has no Tattle on the field. Hayzee sings on a
// tap: the foes near him dance for five seconds, and one who is touched then is struck first; held, his voice blows as Flurrie's breath
// does. Screamy hides Mario on a tap as Vivian does; held, what is hidden near Mario sparkles. Jerry and Torque do just what Bobbery and
// Koops do, so nothing of theirs is here.
#include "encore/friend_abilities.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <vector>

#include "as/context.h"
#include "as/manager.h"
#include "as/register.h"
#include "collision/hit/hit_place.h"
#include "framework/kit.h"
#include "framework/scripts.h"
#include "game_ui/game_ui.h"
#include "hid/manager.h"
#include "linked_field.h"
#include "../gc_scripts/luigi_moves.h"
#include "port/superluigi.h"
#include "linked_health.h"
#include "linked_members.h"
#include "math/angle.h"
#include "pouch/pouch.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/unit/constants.h"
#include "wld/btl/unit/parts.h"
#include "wld/cam/manager.h"
#include "wld/fld/constants.h"
#include "wld/fld/manager.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/npc/state.h"
#include "wld/fld/party/manager.h"
#include "wld/fld/party/party.h"
#include "wld/fld/player/player.h"

namespace {

using namespace pce;
using wld::fld::npc::Npc;
using wld::fld::party::Party;
using wld::fld::player::Player;

enum { NOBODY, BLOOEY, JERRY, TORQUE, HAYZEE, SCREAMY };

// A unit of the GameCube version is a tenth of one here. Times in frames of 1/60 second.
const f32 INK_REACH = 9.0f, INK_SIDE = 3.0f, INK_HEIGHT = 6.0f;  // (as high as those who fly)
const f32 DANCE_REACH = 22.0f;
const int DANCE_FRAMES = 150, DANCE_BEAT = 10;  // (30 a second)
const int SING_HOLD = 6, LOOK_HOLD = 30;

const as::ScriptHandle& GetScript() {
    static as::ScriptHandle& s_Script = *new as::ScriptHandle;  // (never deleted: the game may be gone first)
    if (s_Script.get() == nullptr) {
        s_Script = features::LoadScript("paper_cut/friend_abilities.as");
    }
    return s_Script;
}

int GetFriend(const Party* party) {
    const s32 place = party != nullptr ? party->m_PartyMemberType : 0;
    return place > 0 && place < pouch::PARTY_COUNT ? linked::GetWornLuigi(place) : NOBODY;
}

/** Runs one of the scripts as the partner's ability, which the game watches and stops as his own. */
bool Run(Party* party, const char* declaration) {
    if (GetScript().get() == nullptr) {
        return false;
    }
    party->m_Command = as::g_Manager->createNamedContext("friend_abilities", GetScript(), declaration, 0, wld::fld::RUN_CTRL_PARTY,
                                                         as::CONTEXT_MAIN_THREAD);
    if (party->m_Command.get() == nullptr) {
        return false;
    }
    as::g_Manager->executeContext(party->m_Command);
    return true;
}

// ----- a tap or a hold -----

struct Press {
    s32 place = 0;  // whose press is being read, 0: none
    int frames = 0;
};
Press s_Press;

void ReadPress() {
    if (s_Press.place == 0) {
        return;
    }
    Party* const party = wld::fld::party::g_Manager != nullptr ? wld::fld::party::g_Manager->m_Following : nullptr;
    if (party == nullptr || party->m_PartyMemberType != s_Press.place || !Player::isRunning(party->m_Command)) {
        s_Press = Press();
        return;
    }
    const int who = GetFriend(party);
    const bool isHeld = (hid::g_Manager->m_PadHold & hid::PAD_X) != 0;
    if (isHeld && ++s_Press.frames < (who == HAYZEE ? SING_HOLD : LOOK_HOLD)) {
        return;
    }
    s_Press = Press();
    as::g_Manager->stopContext(party->m_Command, true);
    fprintf(stderr, "[friend] %s, %s\n", who == HAYZEE ? "Hayzee" : "Screamy", isHeld ? "held" : "tapped");
    if (who == HAYZEE && !isHeld) {
        Run(party, "void friend_abilities::Sing()");
    } else if (who == SCREAMY && isHeld) {
        Run(party, "void friend_abilities::Look()");
    } else {
        party->callParty();
    }
}

// ----- Mario, who waits meanwhile -----

bool IsFoe(Npc* npc);

/** The room's foes stand still as long as Mario waits, as Paper Cut stops the field for a friend's ability. */
struct Waiting {
    wld::fld::npc::NpcHandle npc;
    math::Vec3 place;
};
std::vector<Waiting> s_Waiting;

void StopFoes() {
    for (Npc* npc : wld::fld::npc::g_Manager->getNpcList()) {
        const bool isWaiting = std::any_of(s_Waiting.begin(), s_Waiting.end(), [npc](const Waiting& one) { return one.npc.get() == npc; });
        if (!isWaiting && IsFoe(npc)) {
            npc->pauseMainAction();
            s_Waiting.push_back({wld::fld::npc::NpcHandle(npc), npc->m_Position});
        }
    }
}

void LetFoesGo() {
    for (Waiting& waiting : s_Waiting) {
        if (Npc* const npc = waiting.npc.get()) {
            npc->resumeMainAction();
        }
    }
    s_Waiting.clear();
}

bool s_IsHeld = false;

void KeepFoes() {
    if (!s_IsHeld && s_Waiting.empty()) {
        return;
    }
    if (features::GetPlayer() == nullptr || wld::fld::g_Manager->isBattle()) {
        LetFoesGo();
        return;
    }
    StopFoes();  // (one may have come out meanwhile)
    for (Waiting& waiting : s_Waiting) {
        if (Npc* const npc = waiting.npc.get()) {
            npc->m_Position.set_x(waiting.place.get_x());
            npc->m_Position.set_z(waiting.place.get_z());
        }
    }
}

void SetHeld(bool isHeld) {
    s_IsHeld = isHeld;
    as::Context::current()->done();
    if (isHeld) {
        StopFoes();
    } else {
        LetFoesGo();
    }
}

/** He gets hurt or falls in the middle of it: the script is stopped, and he is given back. */
void GiveBack() {
    if (!s_IsHeld) {
        return;
    }
    const Party* const party = wld::fld::party::g_Manager != nullptr ? wld::fld::party::g_Manager->m_Following : nullptr;
    if (party != nullptr && Player::isRunning(party->m_Command)) {
        return;
    }
    s_IsHeld = false;
    if (features::GetPlayer() == nullptr || GetScript().get() == nullptr) {
        return;
    }
    fprintf(stderr, "[friend] cut short\n");
    const as::ContextHandle context = as::g_Manager->createNamedContext("friend_release", GetScript(), "void friend_abilities::Release()", 0,
                                                                        0, as::CONTEXT_MAIN_THREAD);
    if (context.get() != nullptr) {
        as::g_Manager->executeContext(context);
    }
}

// ----- Blooey's ink -----

struct Ink {
    bool isLeft = false;
    math::Vec3 end;
    const Npc* struck = nullptr;  // the foe that it has reached, until the game asks who touches him
    int frames = 0;
};
Ink s_Ink;
int s_StrikeBy = 0;  // whose first strike opens the battle, 0: nobody's

bool IsFoe(Npc* npc) {
    const auto* const state = npc->m_StateMachine->m_Current;
    return npc->m_IsEnemy && npc->isVisible() && !npc->isHidden() && npc->m_StateReady && npc->m_ReactionCooldown <= 0.0f && state != nullptr &&
           (state->m_Id == wld::fld::npc::NPC_STATE_NORMAL || state->m_Id == wld::fld::npc::NPC_STATE_REACTION ||
            state->m_Id == wld::fld::npc::NPC_STATE_RANGE_ACTION || state->m_Id == wld::fld::npc::NPC_STATE_FIND_PLAYER ||
            state->m_Id == wld::fld::npc::NPC_STATE_LOST_PLAYER || state->m_Id == wld::fld::npc::NPC_STATE_RETURN);
}

/** In which the camera looks, in degrees. */
f32 GetCameraDir() { return -wld::cam::GetCamera()->m_View->m_RotDeg._v[1]; }

/** The way from Mario to `place`, as the camera sees it: x to the right. */
math::Vec3 GetWay(const math::Vec3& from, const math::Vec3& place) {
    math::Vec3 way = place - from;
    math::RotateDir(way, -GetCameraDir());
    return way;
}

const Npc* FindFoeAhead() {
    const Player* const mario = features::GetPlayer();
    const Npc* nearest = nullptr;
    f32 best = INK_REACH;
    for (Npc* npc : wld::fld::npc::g_Manager->getNpcList()) {
        const math::Vec3 way = GetWay(mario->m_Position, npc->m_Position);
        const f32 ahead = s_Ink.isLeft ? -way.get_x() : way.get_x();
        if (IsFoe(npc) && ahead > 0.0f && ahead < best && fabsf(way.get_z()) < INK_SIDE && fabsf(way.get_y()) < INK_HEIGHT) {
            best = ahead;
            nearest = npc;
        }
    }
    return nearest;
}

void AimInk() {
    as::Context::current()->done();
    const Player* const mario = features::GetPlayer();
    s_Ink = Ink();
    if (mario == nullptr) {
        return;
    }
    s_Ink.isLeft = mario->m_Direction.isLeft();
    if (const Npc* const foe = FindFoeAhead()) {
        s_Ink.end = foe->m_Position + math::Vec3(0.0f, foe->m_HitHeight * 0.5f, 0.0f);
        return;
    }
    math::Vec3 ahead(s_Ink.isLeft ? -7.0f : 7.0f, 0.6f, 0.0f);
    math::RotateDir(ahead, GetCameraDir());
    s_Ink.end = mario->m_Position + ahead;
}
bool IsInkLeft() {
    as::Context::current()->done();
    return s_Ink.isLeft;
}
math::Vec3 GetInkEnd() {
    as::Context::current()->done();
    return s_Ink.end;
}
/** The foe who is there as it lands, though he was not aimed at. */
void LandInk() {
    as::Context::current()->done();
    if (features::GetPlayer() == nullptr) {
        return;
    }
    s_Ink.struck = FindFoeAhead();
    s_Ink.frames = 0;
    fprintf(stderr, "[friend] it reaches %s\n", s_Ink.struck != nullptr ? s_Ink.struck->m_Name : "nobody");
}

/** Is somebody there whom Patty can hop onto? AimInk has looked. */
bool HasFoeAhead() {
    as::Context::current()->done();
    return features::GetPlayer() != nullptr && FindFoeAhead() != nullptr;
}

/** His motion in the battle, by the name that Paper Cut gives it. */
void PoseHop(const as::string& name) {
    as::Context::current()->done();
    luigiHostPose(name.empty() ? nullptr : name.c_str());
}

/** In the battle that his hop opens: the foe in front loses 1, or 2 from the Super rank on. */
void LandHop() {
    using namespace wld::btl;
    as::Context* const context = as::Context::current();
    context->done();
    unit::BTLUNIT* const me = g_BattleWork->getUnit(context->m_BattleUnitId);
    const data::WEAPON* const base = data::GetWeapon("PARTY_WEAPON_PKR_NORMAL_JUMP");
    unit::BTLUNIT* foe = nullptr;
    for (s32 i = 0; me != nullptr && i < UNIT_MAX; i++) {
        unit::BTLUNIT* const one = g_BattleWork->getUnit(i);
        if (one != nullptr && one->m_Belong != me->m_Belong && one->m_Hp > 0 && one->getBodyParts() != nullptr &&
            (foe == nullptr || one->m_HomePosition.get_x() < foe->m_HomePosition.get_x())) {
            foe = one;
        }
    }
    if (foe == nullptr || base == nullptr) {
        return;
    }
    static data::WEAPON s_Hit;  // the battle keeps pointers to it
    s_Hit = *base;
    s_Hit.m_Accuracy = 100;
    s_Hit.m_DamageFunction = "weaponGetPowerDefault";
    for (s64& power : s_Hit.m_RawPower) {
        power = linked::GetRank(linked::GetWorn(pouch::PARTY_YOSHI)) > 0 ? 2 : 1;
    }
    s_Hit.m_FPDamageFunction = nullptr;
    const s32 answer = BattleCheckDamage(me, foe, foe->getBodyParts(), &s_Hit, BTL_CODE_FLAG_LASTATTACK | BTL_CODE_FLAG_ATTACK_AC_SUCCESS);
    fprintf(stderr, "[friend] Patty's hop on unit %d: %d\n", foe->m_Id, answer);
}

/** In the battle that it opens: dizzy, and no damage (his Ink Squirt, features/luigis_partners/moves.cpp). */
void SplashInk() {
    using namespace wld::btl;
    as::Context* const context = as::Context::current();
    context->done();
    unit::BTLUNIT* const me = g_BattleWork->getUnit(context->m_BattleUnitId);
    const data::WEAPON* const base = data::GetWeapon("PARTY_WEAPON_PKR_NORMAL_JUMP");
    if (me == nullptr || base == nullptr) {
        return;
    }
    static data::WEAPON s_Hit;  // the battle keeps pointers to it
    s_Hit = *base;
    memset(&s_Hit.m_SleepRate, 0, offsetof(data::WEAPON, m_WakeupRate) - offsetof(data::WEAPON, m_SleepRate));
    s_Hit.m_Accuracy = 100;
    s_Hit.m_DamageFunction = nullptr;
    s_Hit.m_FPDamageFunction = nullptr;
    s_Hit.m_DamagePattern = 0;
    s_Hit.m_Element = 0;
    s_Hit.m_SpecialFlags = data::WEAPON_SPECIAL_FLAG_UNGUARDABLE;
    s_Hit.m_CounterResistFlags = 0x7ff;
    s_Hit.m_GuruguruRate = 100;
    s_Hit.m_GuruguruTurn = 2;
    for (s32 i = 0; i < UNIT_MAX; i++) {
        unit::BTLUNIT* const foe = g_BattleWork->getUnit(i);
        if (foe == nullptr || foe->m_Belong == me->m_Belong || foe->m_Hp <= 0 ||
            (foe->m_Attribute & (unit::UNITATTR_Fly | unit::UNITATTR_Ceil)) != 0) {
            continue;
        }
        for (unit::UNITPARTS* part = foe->m_Parts; part != nullptr; part = part->m_Next) {
            if ((part->m_Attribute & unit::PARTSATTR_Body) != 0) {
                const s32 answer = BattleCheckDamage(me, foe, part, &s_Hit, BTL_CODE_FLAG_LASTATTACK | BTL_CODE_FLAG_ATTACK_AC_SUCCESS);
                fprintf(stderr, "[friend] ink on unit %d: %d\n", i, answer);
                break;
            }
        }
    }
}

// ----- Hayzee's dancers -----

struct Dancer {
    wld::fld::npc::NpcHandle npc;
    math::Vec3 place;
    f32 sight, dir;
};
std::vector<Dancer> s_Dancers;
int s_DanceFrames = 0;
const Npc* s_TouchedDancer = nullptr;

void BeginDance() {
    as::Context::current()->done();
    const Party* const party = wld::fld::party::g_Manager->m_Following;
    if (party == nullptr || !s_Dancers.empty()) {
        s_DanceFrames = 0;
        return;
    }
    for (Npc* npc : wld::fld::npc::g_Manager->getNpcList()) {
        if (IsFoe(npc) && (npc->m_Position - party->m_Position).Length() <= DANCE_REACH) {
            npc->pauseMainAction();
            s_Dancers.push_back({wld::fld::npc::NpcHandle(npc), npc->m_Position, npc->m_View.dist, npc->m_Dir});
            npc->m_View.dist = 0.0f;  // he sees nobody meanwhile
        }
    }
    s_DanceFrames = 0;
    fprintf(stderr, "[friend] %d dance\n", static_cast<int>(s_Dancers.size()));
}

bool IsDancer(const Npc* npc) {
    return std::any_of(s_Dancers.begin(), s_Dancers.end(), [npc](const Dancer& dancer) { return dancer.npc.get() == npc; });
}

void Dance() {
    if (s_Dancers.empty()) {
        return;
    }
    const bool isOver = features::GetPlayer() == nullptr || wld::fld::g_Manager->isBattle() || ++s_DanceFrames > DANCE_FRAMES;
    for (Dancer& dancer : s_Dancers) {
        Npc* const npc = dancer.npc.get();
        if (npc == nullptr) {
            continue;
        }
        if (isOver) {
            npc->m_View.dist = dancer.sight;
            npc->m_Dir = dancer.dir;
            npc->applyDir(false, false);
            npc->resumeMainAction();
            continue;
        }
        // A paper twirl on each beat.
        npc->m_Dir = dancer.dir + ((s_DanceFrames / DANCE_BEAT) % 2 != 0 ? 180.0f : 0.0f);
        npc->applyDir(false, false);
        npc->m_Position.set_x(dancer.place.get_x());
        npc->m_Position.set_z(dancer.place.get_z());
    }
    if (isOver) {
        s_TouchedDancer = nullptr;
        s_Dancers.clear();
        fprintf(stderr, "[friend] the dance is over\n");
    }
}

// ----- Hayzee's belt: Flurrie's gust with his voice and his notes in place of her breath -----

const int PHRASE = 75;  // frames until he sings on
int s_Belt = -1;        // frames into it, -1: he isn't at it

bool IsHayzee(const wld::chr::Chr* chr) {
    Party* const party = wld::fld::party::g_Manager != nullptr ? wld::fld::party::g_Manager->m_Following : nullptr;
    return party != nullptr && party == chr && GetFriend(party) == HAYZEE;
}

void SingOn() {
    if (s_Belt < 0) {
        return;
    }
    Party* const party = wld::fld::party::g_Manager != nullptr ? wld::fld::party::g_Manager->m_Following : nullptr;
    if (!IsHayzee(party) || !Player::isRunning(party->m_Command) || wld::fld::g_Manager->isBattle()) {
        s_Belt = -1;
        return;
    }
    if (++s_Belt % PHRASE == 0 && GetScript().get() != nullptr) {
        const as::ContextHandle context = as::g_Manager->createNamedContext("friend_belt", GetScript(), "void friend_abilities::BeltOn()", 0, 0, as::CONTEXT_MAIN_THREAD);
        if (context.get() != nullptr) {
            as::g_Manager->executeContext(context);
        }
    }
}

features::EachFrame s_Frame([] {
    ReadPress();
    SingOn();
    GiveBack();
    KeepFoes();
    Dance();
    if (s_Ink.struck != nullptr && ++s_Ink.frames > 3) {
        s_Ink.struck = nullptr;
    }
});

void SayHidden(int count) {
    as::Context::current()->done();
    fprintf(stderr, "[friend] Screamy sees %d hidden\n", count);
}

as::RegisterNamespace s_Namespace("friend_abilities");
as::RegisterGlobalFunction s_SetHeld("friend_abilities", asFUNCTION(SetHeld), "void SetHeld(bool is_held)");
as::RegisterGlobalFunction s_AimInk("friend_abilities", asFUNCTION(AimInk), "void AimInk()");
as::RegisterGlobalFunction s_IsInkLeft("friend_abilities", asFUNCTION(IsInkLeft), "bool IsInkLeft()");
as::RegisterGlobalFunction s_GetInkEnd("friend_abilities", asFUNCTION(GetInkEnd), "math::Vec3 GetInkEnd()");
as::RegisterGlobalFunction s_LandInk("friend_abilities", asFUNCTION(LandInk), "void LandInk()");
as::RegisterGlobalFunction s_HasFoeAhead("friend_abilities", asFUNCTION(HasFoeAhead), "bool HasFoeAhead()");
as::RegisterGlobalFunction s_PoseHop("friend_abilities", asFUNCTION(PoseHop), "void PoseHop(const string& name)");
as::RegisterGlobalFunction s_LandHop("friend_abilities", asFUNCTION(LandHop), "void LandHop()");
as::RegisterGlobalFunction s_SplashInk("friend_abilities", asFUNCTION(SplashInk), "void SplashInk()");
as::RegisterGlobalFunction s_BeginDance("friend_abilities", asFUNCTION(BeginDance), "void BeginDance()");
as::RegisterGlobalFunction s_SayHidden("friend_abilities", asFUNCTION(SayHidden), "void SayHidden(int count)");

const u32 TOUCHED = collision::hit::HIT_PLACE_FLAG_HEAD | collision::hit::HIT_PLACE_FLAG_FRONT | collision::hit::HIT_PLACE_FLAG_BACK;

}  // namespace

bool pce_FriendActs(Party* party) {
    s_Press = Press();
    const int who = GetFriend(party);
    if (who == BLOOEY) {
        return Run(party, "void friend_abilities::Ink()");
    }
    // Patty hops onto a foe ahead, or in place where he can't give the ride of a Yoshi who hasn't joined yet.
    if (who == PORT_SL_FRIEND_PATTY && features::GetPlayer() != nullptr && !features::GetPlayer()->isYoshiRide() && (hid::g_Manager->m_PadHold & hid::PAD_X) != 0) {
        s_Ink = Ink();
        s_Ink.isLeft = features::GetPlayer()->m_Direction.isLeft();
        if (FindFoeAhead() != nullptr || linked::IsLent(party->m_PartyMemberType)) {
            return Run(party, "void friend_abilities::Hop()");
        }
    }
    // What only the partner himself can open stays shut until he has joined.
    if (who != NOBODY && linked::IsLent(party->m_PartyMemberType) && !(who == HAYZEE && (hid::g_Manager->m_PadHold & hid::PAD_X) == 0)) {
        fprintf(stderr, "[friend] his ability waits for the partner of his place\n");
        game_ui::Play(game_ui::SOUND_CANT);
        return Run(party, "void friend_abilities::Nothing()");
    }
    // A script that has the partner use his ability means the partner's own.
    if ((who == HAYZEE || who == SCREAMY) && (hid::g_Manager->m_PadHold & hid::PAD_X) != 0 && Run(party, "void friend_abilities::Wait()")) {
        s_Press.place = party->m_PartyMemberType;
        return true;
    }
    return false;
}

namespace {

/** Mario stands against the dancer: he doesn't come on himself, and without that the game sees no touch. */
bool IsMarioAt(const Npc* npc) {
    const Player* const mario = features::GetPlayer();
    if (mario == nullptr || !mario->isOnGround()) {
        return false;
    }
    const math::Vec3 way = npc->m_Position - mario->m_Position;
    const f32 reach = (npc->m_HitWidth + mario->m_HitWidth) * 0.5f + 0.5f;
    return way.get_x() * way.get_x() + way.get_z() * way.get_z() < reach * reach && fabsf(way.get_y()) < 3.0f;
}

}  // namespace

u32 pce_FriendTouches(Npc* npc, u32 flags) {
    if (s_Ink.struck == npc) {
        s_StrikeBy = GetFriend(wld::fld::party::g_Manager != nullptr ? wld::fld::party::g_Manager->m_Following : nullptr);
        return flags | collision::hit::HIT_PLACE_FLAG_KOURAHIT;
    }
    if (!s_Dancers.empty() && IsDancer(npc) && ((flags & TOUCHED) != 0 || IsMarioAt(npc))) {
        s_TouchedDancer = npc;  // (nothing of Mario's hit him from above, so the game would take it for nobody's strike)
        return (flags & ~TOUCHED) | collision::hit::HIT_PLACE_FLAG_STAMP;
    }
    if (s_TouchedDancer == npc) {
        s_TouchedDancer = nullptr;
    }
    return flags;
}

const char* pce_GetFriendEffect(const char* label, const wld::chr::Chr* chr) {
    if (strcmp(label, "Eff_chCLDA_FLD_Windbreath") != 0 || !IsHayzee(chr)) {
        return label;
    }
    s_Belt = 0;
    fprintf(stderr, "[friend] Hayzee belts\n");
    return "Eff_enPNS_BTL_Attack";
}

const char* pce_GetFriendSound(const char* label, const wld::chr::Chr* chr) {
    return strcmp(label, "SE_CLDA_Wind_lp") == 0 && IsHayzee(chr) ? "SE_BTL_PNS_Attack" : label;
}

bool pce_HasFriendTouched(const wld::chr::Chr* npc) { return npc != nullptr && (s_Ink.struck == npc || s_TouchedDancer == npc); }

as::ContextHandle pce_StartFriendStrike(wld::btl::unit::BTLUNIT* unit, s32 kind) {
    const int by = s_StrikeBy;
    s_StrikeBy = 0;
    if (const as::ContextHandle strike = linked::StartPixlStrike(unit, kind); strike.get() != nullptr) {
        return strike;
    }
    const s32 place = by == BLOOEY ? pouch::PARTY_CHRISTINE : by == PORT_SL_FRIEND_PATTY ? pouch::PARTY_YOSHI : 0;
    if (place == 0 || kind != wld::btl::FIRSTATTACK_PARTY_KOURA_ATTACK || linked::GetWornLuigi(place) != by || GetScript().get() == nullptr) {
        return as::ContextHandle();
    }
    fprintf(stderr, "[friend] %s strikes first\n", by == BLOOEY ? "Blooey" : "Patty");
    const as::ContextHandle context = as::g_Manager->createNamedContext("friend_strike", GetScript(), by == BLOOEY ? "void friend_abilities::Strike()" : "void friend_abilities::FirstHop()", 0, 0,
                                                                        as::CONTEXT_MAIN_THREAD);
    return context;
}
