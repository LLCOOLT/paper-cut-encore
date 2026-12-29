// What the characters of players 2 to 4 (Luigi of features/brothers with them) meet on the field: items they touch are
// picked up, enemies see and touch them, and B strikes an enemy first or works a block or a switch. The game does all of it
// for Mario alone, by the places at which something was hit (Chr::m_HitPlaceFlags). So a character of theirs hits at the
// same places, and everything after that is the game's own: the sounds, the "You got" box, the battle.
//
// Left to Mario, as in Paper Cut (port/partner_grab.h): the important things and items with a scene of their own, which
// expect him beside them.

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "as/context.h"
#include "as/manager.h"
#include "brothers/brothers.h"
#include "collision/hit/hit_place.h"
#include "coop.h"
#include "quarry.h"
#include "struck.h"
#include "encore/coop.h"
#include "encore/coop_strike.h"
#include "encore/pilot_battle.h"
#include "hid/manager.h"
#include "snd/snd.h"
#include "sys/system.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/chr/chr.h"
#include "wld/fld/item/data.h"
#include "wld/fld/item/item.h"
#include "wld/fld/manager.h"
#include "wld/fld/mobj/manager.h"
#include "wld/fld/mobj/mobj.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/npc/state.h"
#include "wld/fld/party/party.h"
#include "wld/fld/player/player.h"

namespace pce {
namespace coop {
namespace {

namespace hit = ::collision::hit;
namespace fld = ::wld::fld;
using fld::item::Item;
using fld::mobj::Mobj;
using fld::npc::Npc;
using wld::chr::Chr;

const f32 REACH = 5.5f;         // of B, from the character's middle to the thing's side
const f32 REACH_UP = 8.0f;      // a block over the head
const f32 FRONT_REACH = 3.5f, HAMMER_REACH = 2.4f, HEAD_REACH = 0.8f;  // of Luigi, from where his blow lands
const int STRIKE_FRAMES = 12;   // a strike waits so long for its enemy to look
const int GRAB_REST_FRAMES = 90;

struct Struck {
    const Npc* foe = nullptr;
    int player = 0;
    int frames = 0;
};
Struck s_Strike;

/** Who hit the enemy whose battle begins next, and how: that one makes the first strike on the stage. */
struct Opening {
    int player = 0;
    bool isLuigi = false;
    int frames = 0;  // on the field, until it is forgotten
};
Opening s_Opening;
const int OPENING_FRAMES = 60;

/** The item that a player's character is picking up, whose box that player may close. */
struct Grab {
    const Item* item = nullptr;
    int player = 0;
    int frames = 0;
};
Grab s_Grab;

int s_GrabRest = 0;  // frames in which the item's script may still pose its character after the box

const Npc* s_Touched = nullptr;  // until its script has asked, and at which place
u32 s_TouchedAt = 0;

/** The block, chest or switch that a player has struck: its script asks at which place, and would find nobody there. */
struct StruckThing {
    const Chr* thing = nullptr;
    u32 place = 0;
    int frames = 0;
} s_Thing;
const int THING_FRAMES = 10;

/** Mario's size counts for what he touches; theirs is the same kind of box. */
bool Meets(const Chr* one, const Chr* other) {
    const math::Vec3 way = one->m_Position - other->m_Position;
    const f32 reach = (one->m_HitWidth + other->m_HitWidth) * 0.5f;
    return hypotf(way.get_x(), way.get_z()) < reach && way.get_y() < other->m_HitHeight && -way.get_y() < one->m_HitHeight;
}

bool IsKeyThing(s32 kind) {
    return kind >= fld::item::ITEM_KIND_KEY_NORMAL && kind <= fld::item::ITEM_KIND_KEY_STARSTONE;
}

/** Whether `npc` can be met now: the enemies that Mario could. */
bool IsFoe(Npc* npc) {
    return npc->m_IsEnemy && npc->isVisible() && !npc->isHidden() && npc->m_StateReady && npc->m_ReactionCooldown <= 0.0f &&
           npc->m_StateMachine->m_Current != nullptr &&
           (npc->m_StateMachine->m_Current->m_Id == fld::npc::NPC_STATE_NORMAL ||
            npc->m_StateMachine->m_Current->m_Id == fld::npc::NPC_STATE_FIND_PLAYER ||
            npc->m_StateMachine->m_Current->m_Id == fld::npc::NPC_STATE_LOST_PLAYER ||
            npc->m_StateMachine->m_Current->m_Id == fld::npc::NPC_STATE_RETURN);
}

/** A character that enemies take notice of: one that somebody plays, not a partner who only follows Mario. */
Chr* GetPrey(int player) {
    Chr* const body = GetBody(player);
    return body != nullptr && (IsWalking(player) || GetInterludeFigure(player) != nullptr || (player == 1 && brothers::GetFigure(nullptr))) ? body : nullptr;
}

math::Vec3 s_Aim;  // of the last blow

/** The partner of a player who strikes: he turns to it with the first of these that he has, for as many frames. */
const char* const BLOW_POSES[] = {"攻撃", "攻撃(ジャンプ)", "攻撃(パンチ)", "怒り", "会話(怒り)", "静止(怒り)"};
const int BLOW_FRAMES = 20;
const char STANDS[] = "静止";
struct Posed {
    const fld::party::Party* party = nullptr;
    int frames = 0;
} s_Posed[PLAYER_COUNT];

void PoseBlow(int player) {
    fld::party::Party* const party = GetPartnerOf(player);
    if (party == nullptr) {
        return;
    }
    party->m_Dir = s_Aim.get_x() < party->m_Position.get_x() ? 270.0f : 90.0f;
    for (const char* pose : BLOW_POSES) {
        if (party->hasTalkAnime(pose)) {
            party->startTalk(pose);
            s_Posed[player] = {party, BLOW_FRAMES};
            return;
        }
    }
}

void UpdateBlowPoses() {
    for (int player = 1; player < PLAYER_COUNT; player++) {
        Posed& posed = s_Posed[player];
        if (posed.frames > 0 && --posed.frames == 0 && GetPartnerOf(player) == posed.party && IsFieldFree()) {
            GetPartnerOf(player)->startTalkLoop(STANDS);
        }
    }
}

/** An enemy within `best` of `place`. */
bool StrikeFoe(int player, const math::Vec3& place, f32 best) {
    Npc* nearest = nullptr;
    for (Chr& chr : fld::npc::g_Manager->m_ChrList) {
        Npc* const npc = static_cast<Npc*>(&chr);
        const math::Vec3 way = npc->m_Position - place;
        const f32 distance = hypotf(way.get_x(), way.get_z()) - npc->m_HitWidth * 0.5f;
        if (IsFoe(npc) && distance < best && way.get_y() < REACH && -way.get_y() < npc->m_HitHeight + 2.0f) {
            best = distance;
            nearest = npc;
        }
    }
    if (nearest == nullptr) {
        return false;
    }
    fprintf(stderr, "[coop] player %d strikes %s\n", player + 1, nearest->m_Name);
    s_Strike = {nearest, player, STRIKE_FRAMES};
    s_Aim = nearest->m_Position;
    return true;
}

/**
 * One of the two blue switches that count down together: Mario's and his partner's puzzle. As in Paper Cut no other character works
 * them (port/coop_mobj_hit.h), or a player alone would open what the room keeps for two.
 */
bool IsPairSwitch(const Mobj* mobj) {
    const char* const id = const_cast<Mobj*>(mobj)->getId();
    return id != nullptr && strstr(id, "タイマースイッチ") != nullptr;
}

/**
 * A block or a switch in reach of `from`: as Mario's A in front of it, else as his head from below, else as his hammer. The Heart
 * Block and the switches in the air only shake under a hammer.
 */
const u32 ANY_PLACE[] = {hit::HIT_PLACE_FLAG_BUTTON, hit::HIT_PLACE_FLAG_KNOCKUP, hit::HIT_PLACE_FLAG_HAMMER, 0};
const u32 FRONT_PLACE[] = {hit::HIT_PLACE_FLAG_BUTTON, 0};
const u32 HAMMER_PLACE[] = {hit::HIT_PLACE_FLAG_HAMMER, 0};
const u32 BELOW_PLACE[] = {hit::HIT_PLACE_FLAG_KNOCKUP, 0};

bool HitThing(int player, const math::Vec3& from, const u32* places, f32 best, f32 above) {
    Mobj* nearest = nullptr;
    u32 place = 0;
    for (Chr& chr : fld::g_Manager->m_MobjManager->m_ChrList) {
        Mobj* const mobj = static_cast<Mobj*>(&chr);
        const math::Vec3 way = mobj->m_Position - from;
        const f32 distance = hypotf(way.get_x(), way.get_z()) - mobj->m_HitWidth * 0.5f;
        if (!mobj->m_StateReady || !mobj->isVisible() || mobj->isHidden() || distance >= best || way.get_y() > above ||
            way.get_y() < -2.0f || mobj->m_StateManager->m_Current == nullptr ||
            mobj->m_StateManager->m_Current->m_Id != fld::mobj::MOBJ_STATE_WAIT) {
            continue;
        }
        for (const u32* one = places; *one != 0; one++) {
            if ((mobj->m_ReactionFlags & *one) != 0 && (mobj->m_ReactionMask & *one) != 0 && !IsPairSwitch(mobj)) {
                best = distance;
                nearest = mobj;
                place = *one;
                break;
            }
        }
    }
    if (nearest == nullptr) {
        return false;
    }
    s_Aim = nearest->m_Position;
    SetStruck(nearest, place);
    nearest->directReaction(static_cast<s32>(place), false);
    const bool isHit = nearest->m_StateManager->m_Current->m_Id != fld::mobj::MOBJ_STATE_WAIT;
    fprintf(stderr, "[coop] player %d hits %s (%x)%s\n", player + 1, nearest->m_Name, place, isHit ? "" : ": it takes none now");
    return isHit;
}

QuarryFinder s_QuarryFinder = nullptr;

}  // namespace

void SetQuarryFinder(QuarryFinder finder) { s_QuarryFinder = finder; }
void SetStruck(Chr* thing, u32 place) { s_Thing = {thing, place, THING_FRAMES}; }

Chr* GetBody(int player) {
    if (player == 1 && brothers::GetFigure(nullptr)) {
        return brothers::GetFigureChr();
    }
    if (Chr* const figure = GetInterludeFigure(player)) {
        return figure;
    }
    return GetPartnerOf(player);
}

bool Hit(int player) {
    Chr* const body = GetBody(player);
    const bool isHit = body != nullptr && fld::npc::g_Manager != nullptr && !GetMario()->isDisableAccess() &&
                       (HitThing(player, body->m_Position, ANY_PLACE, REACH, REACH_UP) || StrikeFoe(player, body->m_Position, REACH));
    if (isHit) {
        PoseBlow(player);
    }
    return isHit;
}

bool Strike(int player, BlowKind kind, const math::Vec3& place) {
    if (fld::npc::g_Manager == nullptr || GetMario() == nullptr || GetMario()->isDisableAccess()) {
        return false;
    }
    switch (kind) {
    case BLOW_FRONT:
        return HitThing(player, place, FRONT_PLACE, FRONT_REACH, REACH_UP);
    case BLOW_HAMMER:
        return HitThing(player, place, HAMMER_PLACE, HAMMER_REACH, REACH_UP) || StrikeFoe(player, place, HAMMER_REACH);
    default:
        return HitThing(player, place, BELOW_PLACE, HEAD_REACH, HEAD_REACH);
    }
}

bool IsGrabbing() { return s_Grab.item != nullptr || s_GrabRest > 0; }

GrabButtons GetGrabButtons() {
    static int s_Reader = 0;  // who closes the boxes, also those that explain a first item after its own box
    UpdateBlowPoses();
    if (s_Thing.frames > 0 && --s_Thing.frames == 0) {
        s_Thing = StruckThing();
    }
    if (s_Strike.frames > 0 && --s_Strike.frames == 0) {
        s_Strike = Struck();
    }
    if (s_Opening.frames > 0 && IsFieldFree() && --s_Opening.frames == 0) {
        s_Opening = Opening();  // (no battle came of it)
    }
    s_GrabRest = s_Grab.item != nullptr ? GRAB_REST_FRAMES : s_GrabRest > 0 ? s_GrabRest - 1 : 0;
    const bool isUp = (sys::GetActiveSystemFlags() & sys::SYSTEM_FLAG_ITEMGET) != 0;
    s_Reader = isUp && s_Grab.item != nullptr ? s_Grab.player : IsFieldFree() ? 0 : s_Reader;
    // As long as the box is up its scene is about this character, also after the player has left: player 1 closes it then.
    if (s_Grab.item != nullptr && ++s_Grab.frames > 10 && !isUp) {
        s_Grab = Grab();
    }
    GrabButtons buttons;
    if (s_Reader > 0 && IsPlaying(s_Reader)) {
        const hid::BasePad& pad = GetPlayerPad(s_Reader);
        const u32 keys = hid::PAD_A | hid::PAD_B;
        buttons.hold = pad.m_Hold & keys;
        buttons.trigger = pad.m_Trigger & keys;
        buttons.release = pad.m_Release & keys;
    }
    return buttons;
}

}  // namespace coop
}  // namespace pce

using namespace pce::coop;

u32 pce_CoopTouchItem(wld::fld::item::Item* item) {
    if (GetPlayerCount() < 2 || item->m_Data == nullptr || !item->isVisible() || pce_IsBattleOn() || !IsFieldFree() ||
        IsKeyThing(item->m_Data->kind) || !item->m_GetFunc.empty() || item->m_NoGetCounter > 0) {  // (just tossed out of a full bag)
        return 0;
    }
    for (int player = 1; player < PLAYER_COUNT; player++) {
        Chr* const body = IsPlaying(player) ? GetBody(player) : nullptr;
        if (body != nullptr && body->isVisible() && Meets(body, item)) {
            if (s_Grab.item != item) {
                fprintf(stderr, "[coop] player %d picks up %s\n", player + 1, item->m_Data->id);
            }
            s_Grab = {item, player, 0};
            return hit::HIT_PLACE_FLAG_FRONT;
        }
    }
    return 0;
}

u32 pce_CoopTouchFoe(wld::fld::npc::Npc* npc) {
    if (s_Touched == npc && npc->m_StateMachine->m_Current != nullptr &&
        npc->m_StateMachine->m_Current->m_Id != fld::npc::NPC_STATE_REACTION) {
        s_Touched = nullptr;
    }
    if (GetPlayerCount() < 2 || !npc->m_IsEnemy || pce_IsBattleOn() || !IsFieldFree() || !IsFoe(npc)) {
        return 0;
    }
    if (s_Strike.foe == npc) {
        s_Opening = {s_Strike.player, s_Strike.player == 1 && pce::brothers::GetFigure(nullptr), OPENING_FRAMES};
        s_Strike = Struck();
        s_Touched = npc;
        s_TouchedAt = hit::HIT_PLACE_FLAG_HAMMER;
        return s_TouchedAt;
    }
    for (int player = 1; player < PLAYER_COUNT; player++) {
        Chr* const body = GetPrey(player);
        if (body != nullptr && body->isVisible() && Meets(body, npc)) {
            // Luigi comes down on it: a first strike, as Mario's jump is.
            const bool isStomp = player == 1 && (npc->m_ReactionFlags & hit::HIT_PLACE_FLAG_STAMP) != 0 &&
                                 body->m_Position.get_y() > npc->m_Position.get_y() && pce::brothers::Bounce();
            fprintf(stderr, "[coop] player %d %s %s\n", player + 1, isStomp ? "jumps on" : "touches", npc->m_Name);
            if (isStomp) {
                s_Opening = {player, true, OPENING_FRAMES};
            }
            s_Touched = npc;
            s_TouchedAt = isStomp ? hit::HIT_PLACE_FLAG_STAMP : hit::HIT_PLACE_FLAG_FRONT;
            return s_TouchedAt;
        }
    }
    return 0;
}

void pce_CoopFirstStriker(s32* kind) {
    using namespace wld::btl;
    const Opening opening = s_Opening;
    s_Opening = Opening();
    if (opening.player == 0 || *kind < FIRSTATTACK_MARIO_NORMAL_JUMP || *kind > FIRSTATTACK_MARIO_ULTRA_HAMMER) {
        return;
    }
    if (opening.isLuigi) {
        fprintf(stderr, "[coop] the first strike, %d, is Luigi's%s\n", *kind, pce::brothers::StrikesFirst() ? "" : ", who isn't there");
        return;
    }
    for (unit::BTLUNIT* unit : g_BattleWork->m_Units) {
        const bool isKoops = unit != nullptr && unit->m_Kind == "UNITKIND_PARTY_NOKOTAROU";
        if (unit != nullptr && (isKoops || unit->m_Kind == "UNITKIND_PARTY_BARREL") && GetPlayerOf(unit) == opening.player) {
            *kind = isKoops ? FIRSTATTACK_PARTY_KOURA_ATTACK : FIRSTATTACK_PARTY_BOMB_ATTACK;
            pce_CoopUnitMoves(unit);
            fprintf(stderr, "[coop] the first strike is player %d's own, by %s\n", opening.player + 1, unit->m_Kind.c_str());
            return;
        }
    }
}

bool pce_CoopHasTouched(const wld::fld::npc::Npc* npc) { return s_Touched == npc; }

bool pce_CoopTouchesAt(const wld::chr::Chr* npc, s32 place) {
    if (npc != nullptr && s_Thing.thing == npc) {
        return ((s_Thing.place >> (place & 0x1f)) & 1) != 0;
    }
    return s_Touched != nullptr && s_Touched == npc && ((s_TouchedAt >> (place & 0x1f)) & 1) != 0;
}

wld::chr::Chr* pce_CoopQuarry(const wld::fld::npc::Npc* npc, wld::fld::player::Player* mario) {
    if ((GetPlayerCount() < 2 && s_QuarryFinder == nullptr) || !npc->m_IsEnemy || !IsFieldFree()) {
        return mario;
    }
    Chr* quarry = mario;
    f32 best = (mario->m_Position - npc->m_Position).Length();
    for (int player = 1; player < PLAYER_COUNT && GetPlayerCount() > 1; player++) {
        Chr* const body = GetPrey(player);
        if (body != nullptr && body->isVisible() && (body->m_Position - npc->m_Position).Length() < best) {
            best = (body->m_Position - npc->m_Position).Length();
            quarry = body;
        }
    }
    Chr* const other = s_QuarryFinder != nullptr ? s_QuarryFinder(npc->m_Position, &best) : nullptr;
    return other != nullptr ? other : quarry;
}

wld::chr::Chr* pce_CoopStandIn(wld::fld::player::Player* mario) {
    as::Context* const context = (GetPlayerCount() > 1 || s_QuarryFinder != nullptr || s_Grab.item != nullptr) && mario != nullptr ? as::Context::current() : nullptr;
    if (context == nullptr || pce_IsBattleOn()) {
        return mario;
    }
    if (s_Grab.item != nullptr && context->m_Item.get() == s_Grab.item) {
        Chr* const body = GetBody(s_Grab.player);
        return body != nullptr ? body : mario;
    }
    const Npc* const npc = context->m_Npc.get();
    return npc != nullptr && npc->m_IsEnemy ? pce_CoopQuarry(npc, mario) : mario;
}
