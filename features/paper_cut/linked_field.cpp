// What the friends from the player's other games do on the field (Paper Cut's pm64_field_pc.c and pixl_*_pc.c).
//
// Each stands in the place of one of Mario's partners and has a move of his own for the partner's button. Held, the button does what
// the partner herself does, so that nothing in the game that needs her is out of reach.
//
// Sushie carries Mario over deep water, Lakilester over spikes and lava, Carrie over all of them; Parakarry carries him through the air
// for as long as the button is held; Dashell makes him run. Watt shows the hidden blocks. Dottie makes him small and Slim thin, so that
// foes don't see him. Cudge, Thudley and Fleep strike what is ahead of him, Piccolo sings foes to sleep, and Barry's ring strikes who
// comes near. The scripts are in linked_field.as.
#include "encore/linked_field.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include "as/context.h"
#include "as/manager.h"
#include "as/register.h"
#include "collision/hit/hit_place.h"
#include "encore/lent_moves.h"
#include "field_numbers.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "framework/scripts.h"
#include "game_ui/game_ui.h"
#include "global/c_collision_scene.h"
#include "hid/manager.h"
#include "linked_field.h"
#include "linked_flip.h"
#include "linked_gates.h"
#include "mode_kit/kit.h"
#include "linked_health.h"
#include "linked_members.h"
#include "linked_paper.h"
#include "math/angle.h"
#include "mode_kit/kit.h"
#include "own_places.h"
#include "port/achievements.h"
#include "port/members.h"
#include "port/pixl.h"
#include "port/play_as_text.h"
#include "port/pm64.h"
#include "port/tr.h"
#include "port/ui_kit.h"
#include "port/settings.h"
#include "port/spm_sound.h"
#include "port/toggles.h"
#include "pouch/pouch.h"
#include "script/game.h"
#include "snd/snd.h"
#include "tool_kit/tools.h"
#include "wld/cam/manager.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/parts.h"
#include "wld/fld/constants.h"
#include "wld/fld/item/manager.h"
#include "wld/fld/manager.h"
#include "wld/fld/mobj/manager.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/state.h"
#include "wld/fld/party/manager.h"
#include "wld/fld/player/state.h"

namespace {

using namespace pce;
using linked::GetSetting;
using math::Vec3;
using wld::fld::mobj::Mobj;
using wld::fld::npc::Npc;
using wld::fld::party::Party;
using wld::fld::player::Player;

// A unit of the GameCube version is a tenth of one here. Times in frames of 1/60 second.
const f32 SWIM_DROP = 8.0f;    // no water farther below the last floor than she can bring him back up from
const f32 CARRY_REACH = 20.0f;
const f32 RIDE_DROP = 4.0f;    // no spikes or lava farther below the last safe floor than he can jump back up
const f32 FLIGHT_TIMES = 3.0f;
const f32 SWIM_SEAT = 1.6f, CLOUD_SEAT = 2.2f, BOARD_SEAT = 0.7f;
/** What is added for the one who plays Mario's part: his feet on Lakilester's cloud, on Carrie, a Pixl over his head (Paper Cut's sizes). */
struct HeroSize {
    f32 cloud, board, head;
};
HeroSize GetHeroSize() {
    switch (portPlayAs()) {
        case PORT_PLAY_AS_LUIGI: return {0.0f, 0.0f, 0.7f};
        case PORT_PLAY_AS_PEACH: return {0.4f, 0.1f, 0.5f};
        case PORT_PLAY_AS_BOWSER: return {0.2f, 0.2f, 1.5f};
        default: return {0.0f, 0.0f, 0.0f};
    }
}
const f32 HEADROOM = 7.0f;     // that Parakarry needs to lift him
const f32 BOARD_REACH = 7.0f;  // from the water's edge onto Sushie's back
const f32 VEIL_FRAMES = 32.0f, VEIL_OPACITY = 0.5f;  // Bow and Mario fade so far
const f32 CARRIE_SPEED = 1.275f, DASH_SPEED = 1.7f, SMALL = 0.4f, THIN = 0.12f;
const int HOLD = 14;
const int STILL = 8;  // so long he has to stand until nothing can touch him
const f32 STRIKE_AHEAD = 3.4f, STRIKE_REACH = 3.0f, RING_REACH = 4.8f, SONG_REACH = 11.0f;
const f32 SMASH_AHEAD = 4.0f, SMASH_REACH = 3.8f;  // Cudge's hammer, for foes
const f32 THUD_REACH = 9.0f;  // Thudley's shock ring, for foes
const f32 FRAME_AHEAD = 6.0f, FRAME_UP = 4.0f, FRAME_REACH = 7.0f;  // what Fleep holds up
const f32 THROW_REACH = 14.0f, BLAST_REACH = 8.0f;
const int SLEEP_FRAMES = 150;  // (30 a second)

enum Kind { SMASH, THUD, FLIP, LULL, RING, BLAST, GRAB };

const as::ScriptHandle& GetScript() {
    static as::ScriptHandle& s_Script = *new as::ScriptHandle;  // (never deleted: the game may be gone first)
    if (s_Script.get() == nullptr) {
        s_Script = features::LoadScript("paper_cut/linked_field.as");
    }
    return s_Script;
}

const Party* GetParty() { return wld::fld::party::g_Manager != nullptr ? wld::fld::party::g_Manager->m_Following : nullptr; }

/** The friend who walks with Mario, 0: nobody of another game. */
int GetFriend(const Party* party) {
    const s32 place = party != nullptr ? party->m_PartyMemberType : 0;
    const int member = place > 0 && place < pouch::PARTY_COUNT ? linked::GetWorn(place) : 0;
    return member >= PORT_MEMBER_PM64_FIRST && member < PORT_MEMBER_LUIGI_FIRST ? member : 0;
}
int GetPm64(int member) { return member >= PORT_MEMBER_PM64_FIRST && member < PORT_MEMBER_PIXL_FIRST ? member - PORT_MEMBER_PM64_FIRST + 1 : 0; }
int GetPixl(int member) { return member >= PORT_MEMBER_PIXL_FIRST && member < PORT_MEMBER_LUIGI_FIRST ? member - PORT_MEMBER_PIXL_FIRST + 1 : 0; }

/** "Like their partner" leaves out all that reaches farther than what the partner does. */
bool HasExtras() { return GetSetting("pm64_field", 0, 0, 1) == 0; }

bool Run(Party* party, const char* declaration) {
    if (GetScript().get() == nullptr) {
        return false;
    }
    party->m_Command = as::g_Manager->createNamedContext("linked_field", GetScript(), declaration, 0, wld::fld::RUN_CTRL_PARTY, as::CONTEXT_MAIN_THREAD);
    if (party->m_Command.get() == nullptr) {
        return false;
    }
    as::g_Manager->executeContext(party->m_Command);
    return true;
}

/** With a name of its own: a second one of the same name takes the first one's place. */
void RunBeside(const char* declaration) {
    if (GetScript().get() == nullptr) {
        return;
    }
    const as::ContextHandle context = as::g_Manager->createNamedContext("linked_field_beside", GetScript(), declaration, 0, 0, as::CONTEXT_MAIN_THREAD);
    if (context.get() != nullptr) {
        as::g_Manager->executeContext(context);
    }
}

// ----- the state -----

struct State {
    int member = 0;       // whoever does it
    std::string map;
    bool isRiding = false;   // on Lakilester's cloud, on Carrie, with Dashell
    bool isHolding = false;  // Watt, in his raised hands
    bool isSmall = false, isThin = false;
    bool hasRoom = false;
    Vec3 room = Vec3(0.0f, 0.0f, 0.0f);  // the last place where he had room for his own size
    bool isSwimming = false;
    bool isOverHazard = false;  // on a cloud or a board, over what would hurt him
    bool isRinged = false;
    int carry = 0;        // Parakarry: 1 the button is held and he is about to, 2 he flies, 3 he has let go
    Vec3 from;
    bool isDashJump = false, wasFast = false, wasInAir = false;  // Dashell
    int still = 0;
    f32 safeY = 0.0f;     // the last floor that does nothing to him
    bool hasSafe = false;
};
State s_State;
bool s_IsHeld = false;
int s_SparkFrames = 0;
u32 s_Frames = 0;
// (the partner may get his order a moment after a short tap)
const int TAP_FRAMES = 20;
int s_SinceButton = TAP_FRAMES;

bool IsOver(Player* mario, u32 material, f32 reach) {
    // The surface of the water first, then what is under it.
    const Vec3 from = mario->m_Position + Vec3(0.0f, 1.5f, 0.0f);
    CollisionSegment segment(from, from - Vec3(0.0f, reach + 1.5f, 0.0f));
    CollisionResult result;
    const u64 mask = wld::fld::COL_FLAG_IGNORE_PLAYER_MASK & ~wld::fld::COL_FLAG_IGNORE_WATERSURFACE;
    return g_CollisionScene != nullptr && g_CollisionScene->checkSegment(&result, segment, nullptr, mask) &&
           static_cast<u8>(result.m_Hit.m_PartWord) == material;
}

/** Pirate's Grotto has its channels for the paper boat: swimming there would pass its ways by. */
bool IsBoatWater(const Player* mario) {
    return strncmp(pouch::g_PouchData->mapName.c_str(), "dou_", 4) == 0 || mario->m_Pera->m_Type == wld::chr::PERA_SHIP;
}

/** Carrie is no way past the X-Nauts' puzzle of floor panels, nor past the falling ceiling in Hooktail's castle. */
bool IsCarriesRoom() {
    const char* const map = pouch::g_PouchData->mapName.c_str();
    return strncmp(map, "dou_", 4) != 0 && strncmp(map, "aji_", 4) != 0 && strcmp(map, "gon_07") != 0;
}

/** Whether whoever Mario rides on takes him over this. From too high above he falls into it as ever: he couldn't get out again. */
bool IsRiddenOver(const Player* mario, u32 material) {
    if (!s_State.isRiding || mario == nullptr) {
        return false;
    }
    const bool isCarrie = GetPixl(s_State.member) == PIXL_CARRIE;
    const bool canCross = isCarrie ? IsCarriesRoom() && material != wld::fld::COL_MATERIAL_LAVA
                                   : GetPm64(s_State.member) == PM64_PARTNER_LAKILESTER && pouch::g_PouchData->mapName != "dou_10";
    return canCross && (s_State.isOverHazard || (s_State.hasSafe && s_State.safeY - mario->m_Position.get_y() <= RIDE_DROP));
}

bool CanSwim(int member) {
    return (GetPm64(member) == PM64_PARTNER_SUSHIE && HasExtras()) || (GetPixl(member) == PIXL_CARRIE && s_State.isRiding && IsCarriesRoom()) ||
           (GetPixl(member) == PIXL_DOTTIE && s_State.isSmall);
}

void SetScale(Player* mario, f32 x, f32 y) {
    mario->m_Scale = Vec3(x, y, y);
}

/** Tiny or thin where he wouldn't have room as he is: a low passage, or a slit. */
bool IsInside(const Player* mario) {
    if ((!s_State.isSmall && !s_State.isThin) || g_CollisionScene == nullptr) {
        return false;
    }
    const Vec3 at = mario->m_Position;
    CollisionResult result;
    if (g_CollisionScene->checkSegment(&result, CollisionSegment(at + Vec3(0.0f, 0.4f, 0.0f), at + Vec3(0.0f, 4.0f, 0.0f)), nullptr, wld::fld::COL_FLAG_IGNORE_PLAYER_MASK)) {
        return true;
    }
    for (int way = 0; way < 4; way++) {
        const Vec3 dir(way == 0 ? 1.0f : way == 1 ? -1.0f : 0.0f, 0.0f, way == 2 ? 1.0f : way == 3 ? -1.0f : 0.0f), middle = at + Vec3(0.0f, 2.0f, 0.0f);
        if (g_CollisionScene->checkSegment(&result, CollisionSegment(middle, middle + dir * 0.7f), nullptr, wld::fld::COL_FLAG_IGNORE_PLAYER_MASK)) {
            return true;
        }
    }
    return false;
}

/** Mario's hands are up, as when he carries Bobbery, or down again. */
void RaiseHands(bool isUp) {
    const s32 NONE = 0, CARRYING = 7;  // (as Player::onAnimeEvent has them)
    Player* const mario = features::GetPlayer();
    if (mario != nullptr && isUp != (strcmp(mario->m_Style->m_Name, "MarioBarrelLift") == 0)) {
        mario->onAnimeEvent(isUp ? CARRYING : NONE);
    }
}

int s_LoopMember = 0;  // whose sound goes on now
void Hum(const char* label);

// Where Mario keeps Dashell's speed as he runs off the edge, from Paper Cut (pixl_dashell_pc.c), in the GameCube version's
// measures. His gate lies where he lands. Everywhere else he falls as ever: that speed would open places too early.
const struct TakeOff {
    const char* map;
    f32 x0, z0, x1, z1, y0, y1;
} TAKE_OFFS[] = {{"tik_01", 385.0f, -100.0f, 420.0f, -40.0f, 67.0f, 83.0f}};
const f32 DASH_JUMP = 2.7f;     // times the speed of Mario's own jump
const f32 FAST_AT = 1.2f;       // from this times his own run on, he dashes
const f32 LANDING_REACH = 2.4f;

bool IsAtTakeOff(const Vec3& at) {
    for (const TakeOff& one : TAKE_OFFS) {
        if (pouch::g_PouchData->mapName != one.map) {
            continue;
        }
        const Vec3 low = modes::ToRoom(one.map, one.x0, one.y0, one.z0), high = modes::ToRoom(one.map, one.x1, one.y1, one.z1);
        if (at.get_x() >= low.get_x() && at.get_x() <= high.get_x() && at.get_y() >= low.get_y() && at.get_y() <= high.get_y() &&
            at.get_z() >= low.get_z() && at.get_z() <= high.get_z()) {
            return true;
        }
    }
    return false;
}

/** The dash jump: off the edge at full speed, and the gate where he lands. */
void UpdateDash(Player* mario) {
    const bool isDashing = s_State.isRiding && GetPixl(s_State.member) == PIXL_DASHELL;
    const bool isInAir = !mario->isOnGround();
    if (isInAir && !s_State.wasInAir && isDashing && s_State.wasFast && IsAtTakeOff(mario->m_Position)) {
        s_State.isDashJump = true;
        fprintf(stderr, "[friend] dash jump from %.1f %.1f %.1f\n", mario->m_Position.get_x(), mario->m_Position.get_y(), mario->m_Position.get_z());
    } else if (s_State.isDashJump && (!isInAir || !isDashing)) {
        s_State.isDashJump = false;
        const int opened = isDashing ? linked::OpenGates(PIXL_GATE_SPEED, mario->m_Position, LANDING_REACH) : 0;
        fprintf(stderr, "[friend] landed at %.1f %.1f %.1f: %d opened\n", mario->m_Position.get_x(), mario->m_Position.get_y(),
                mario->m_Position.get_z(), opened);
    }
    s_State.wasInAir = isInAir;
    if (!isInAir) {
        s_State.wasFast = isDashing && mario->m_MoveSpeed > mario->m_Style->m_RunSpeed * FAST_AT;
    }
}

void End(const char* why) {
    if (s_State.isHolding) {
        RaiseHands(false);
        fprintf(stderr, "[friend] Watt is put down (%s)\n", why);
    }
    if (s_State.isSmall || s_State.isThin) {
        if (Player* const mario = features::GetPlayer()) {
            if (s_State.hasRoom && s_State.map == pouch::g_PouchData->mapName.c_str() && IsInside(mario)) {
                mario->m_Position = s_State.room;  // (back to where he fits)
            }
            SetScale(mario, 1.0f, 1.0f);
        }
    }
    if (s_State.isRiding || s_State.isSmall || s_State.isThin) {
        fprintf(stderr, "[friend] member %d ends (%s)\n", s_State.member, why);
    }
    if (s_State.isRiding && s_LoopMember == s_State.member) {
        Hum("");
    }
    const f32 y = s_State.safeY;
    const bool hasSafe = s_State.hasSafe;
    s_State = State();
    s_State.safeY = y;
    s_State.hasSafe = hasSafe;
}

const char* s_ChangeSound = "";  // of Super Paper Mario's, for what Toggle has just done

/** The button was tapped: one who changes something of Mario's does it, or undoes it. */
bool Toggle(Party* party, int member) {
    Player* const mario = features::GetPlayer();
    const int partner = GetPm64(member), pixl = GetPixl(member);
    bool* what = nullptr;
    if (partner == PM64_PARTNER_LAKILESTER || pixl == PIXL_CARRIE || pixl == PIXL_DASHELL) {
        what = &s_State.isRiding;
    } else if (partner == PM64_PARTNER_WATT) {
        what = &s_State.isHolding;
    } else if (pixl == PIXL_DOTTIE) {
        what = &s_State.isSmall;
    } else if (pixl == PIXL_SLIM) {
        what = &s_State.isThin;
    }
    if (what == nullptr || mario == nullptr) {
        return false;
    }
    if (*what) {
        // Never set down over what would hurt him, nor in the air.
        if (s_State.isSwimming || !mario->isOnGround() || IsInside(mario) || IsOver(mario, wld::fld::COL_MATERIAL_LAVA, 1.0f) || IsOver(mario, wld::fld::COL_MATERIAL_THORN, 1.0f)) {
            return Run(party, "void linked_field::Refuse()");
        }
        End("the button");
        s_ChangeSound = pixl == PIXL_DOTTIE ? "SFX_F_MINI_KAKUDAI1" : pixl == PIXL_SLIM ? "SFX_F_SLIT_RETURN1" : "";
    } else {
        *what = true;
        s_State.member = member;
        s_State.map = pouch::g_PouchData->mapName.c_str();
        fprintf(stderr, "[friend] member %d begins\n", member);
        if (s_State.isHolding) {
            RaiseHands(true);
        }
        s_ChangeSound = pixl == PIXL_DOTTIE    ? "SFX_F_MINI_SYUKUSYO1"
                        : pixl == PIXL_SLIM    ? "SFX_F_SLIT_TURN1"
                        : pixl == PIXL_DASHELL ? "SFX_F_SPIN_DASH1"
                        : pixl == PIXL_CARRIE  ? "SFX_F_NORIMONO_JUMP1"
                                               : "";
        if (pixl == PIXL_CARRIE) {
            Hum("SFX_F_NORIMONO_MOVE1");
        }
    }
    return Run(party, "void linked_field::Change()");
}

// ----- the Pixls who go to what they find (linked_gates.cpp) -----

const f32 LIGHT_REACH = 8.0f, GRAB_REACH = 14.0f, BOMB_REACH = 11.0f;
int s_GateKind = 0;
Vec3 s_GatePlace;

/** Tippi points at what is hidden, Thoreau fetches, Boomer blows up a rock: only where there is something for them. */
bool FindForFriend(int member) {
    const Player* const mario = features::GetPlayer();
    const int pixl = GetPixl(member);
    const bool points = pixl == PIXL_TIPPI || pixl == PIXL_TIPTRON;
    s_GateKind = points ? PIXL_GATE_HINT : pixl == PIXL_THOREAU ? PIXL_GATE_GRAB : pixl == PIXL_BOOMER ? PIXL_GATE_BLAST : 0;
    const f32 reach = points ? LIGHT_REACH : pixl == PIXL_THOREAU ? GRAB_REACH : BOMB_REACH;
    return s_GateKind != 0 && mario != nullptr && linked::FindGate(s_GateKind, mario->m_Position, reach, &s_GatePlace);
}
f32 GetGateX() { as::Context::current()->done(); return s_GatePlace.get_x(); }
f32 GetGateY() { as::Context::current()->done(); return s_GatePlace.get_y(); }
f32 GetGateZ() { as::Context::current()->done(); return s_GatePlace.get_z(); }
void OpenGate() {
    as::Context::current()->done();
    linked::OpenGates(s_GateKind, s_GatePlace, 1.0f);
}

// ----- Sushie at the water's edge -----

Vec3 s_WaterPlace;

/** The nearest deep water round him that he can hop into from here and get out of again, ahead of him first. */
bool FindWater(const Player* mario) {
    if (!HasExtras() || IsBoatWater(mario) || !mario->isOnGround() || g_CollisionScene == nullptr) {
        return false;
    }
    const u64 mask = wld::fld::COL_FLAG_IGNORE_PLAYER_MASK;
    const Vec3 from = mario->m_Position;
    f32 nearest = 1000.0f;
    for (int way = 0; way < 16 && !(way == 1 && nearest < 1000.0f); way++) {
        Vec3 dir(mario->m_Direction.isLeft() ? -1.0f : 1.0f, 0.0f, 0.0f);
        math::RotateDir(dir, -wld::cam::GetCamera()->m_View->m_RotDeg._v[1] + 22.5f * static_cast<f32>(way));
        for (f32 far = 2.0f; far <= BOARD_REACH && far < nearest; far += 1.0f) {
            const Vec3 over = from + dir * far + Vec3(0.0f, 3.0f, 0.0f);
            CollisionResult below;
            if (!g_CollisionScene->checkSegment(&below, CollisionSegment(over, over - Vec3(0.0f, 3.0f + SWIM_DROP, 0.0f)), nullptr,
                                                mask & ~wld::fld::COL_FLAG_IGNORE_WATERSURFACE)) {
                continue;
            }
            const f32 y = below.m_Hit.m_Pos.get_y();
            if (static_cast<u8>(below.m_Hit.m_PartWord) != wld::fld::COL_MATERIAL_WATERDEEP) {
                if (y > from.get_y() + 1.5f) {
                    break;  // a ledge, no water's edge
                }
                continue;
            }
            const Vec3 chest = from + Vec3(0.0f, 2.0f, 0.0f);
            CollisionResult wall;
            if (!g_CollisionScene->checkSegment(&wall, CollisionSegment(chest, chest + dir * (far + 1.0f)), nullptr, mask)) {
                nearest = far;
                s_WaterPlace = from + dir * (far + 1.5f);
                s_WaterPlace.set_y(y);
            }
            break;
        }
    }
    return nearest < 1000.0f;
}
f32 GetWaterX() { as::Context::current()->done(); return s_WaterPlace.get_x(); }
f32 GetWaterY() { as::Context::current()->done(); return s_WaterPlace.get_y(); }
f32 GetWaterZ() { as::Context::current()->done(); return s_WaterPlace.get_z(); }

void Refuse(Party* party, const char* why) {
    static u32 s_Told = 0;
    Run(party, "void linked_field::Refuse()");
    if (why != nullptr && (s_Told == 0 || s_Frames - s_Told > 180)) {
        s_Told = s_Frames;
        game_ui::Notice(features::ToWide(portTr(why)));
    }
}

void ActSushie(Party* party) {
    const Player* const mario = features::GetPlayer();
    if (s_State.isSwimming) {
        Refuse(party, nullptr);
    } else if (FindWater(mario)) {
        fprintf(stderr, "[friend] Sushie: Mario hops onto her back at %.1f %.1f %.1f\n", s_WaterPlace.get_x(), s_WaterPlace.get_y(), s_WaterPlace.get_z());
        Run(party, "void linked_field::Board()");
    } else {
        Refuse(party, !HasExtras()         ? "Sushie swims only with Field abilities set to Full."
                      : IsBoatWater(mario) ? "Sushie can't swim here."
                                           : "Sushie swims in deep water: stand at its edge, with no fence in the way.");
    }
}

// ----- Bow -----

/**
 * Where Vivian pulls Mario into the floor, Bow makes him and herself see-through (Paper Mario 64's Outta Sight). All else about it is
 * the game's own: who can see him, where he fits through and how he comes out.
 */
void Veil(Player* mario, Party* party, bool isBow) {
    static f32 s_Veil = 0.0f;
    const bool isHidden = isBow && (mario->m_Flags->action & wld::fld::player::ACTION_VIVIAN_HIDE) != 0;
    if (!isHidden && s_Veil <= 0.0f) {
        return;
    }
    s_Veil = isHidden ? std::min(s_Veil + 1.0f, VEIL_FRAMES) : 0.0f;
    const f32 opacity = 1.0f - (1.0f - VEIL_OPACITY) * s_Veil / VEIL_FRAMES;
    for (wld::chr::Chr* const one : {static_cast<wld::chr::Chr*>(mario), static_cast<wld::chr::Chr*>(party)}) {
        if (one == nullptr || one->m_ModelLoads.m_Model.get() == nullptr) {
            continue;
        }
        if (isHidden) {
            one->show();
            const std::vector<std::string>& anims = one->m_ModelLoads.m_AnimeNames;
            if (!anims.empty() && anims[0].compare(0, strlen("影隠れ"), "影隠れ") == 0) {
                one->changeAnime("静止", 0, 0.0f, false, false);
            }
        }
        if (auto* const model = one->m_ModelLoads.m_Model->getCurrentObj()) {
            model->setTranslucentOpacity(opacity);
        }
    }
    if (isHidden) {
        for (Npc* const npc : wld::fld::npc::g_Manager->getNpcList()) {
            if (strcmp(npc->m_Name, "カゲ隠れの影") == 0) {
                npc->hide();
            }
        }
    }
}

// ----- a tap or a hold -----

/** She flips the room when the button is held; a tap is Goombella's own Tattle, or flips it back. */
bool IsTippi(int member) { return GetPixl(member) == PIXL_TIPPI || GetPixl(member) == PIXL_TIPTRON; }

struct Press {
    s32 place = 0;
    int member = 0, frames = 0;
};
Press s_Press;

void Act(Party* party, int member) {
    if (FindForFriend(member)) {
        Run(party, GetPixl(member) == PIXL_BOOMER ? "void linked_field::Blast()" : "void linked_field::Fetch()");
        return;
    }
    if (Toggle(party, member)) {
        return;
    }
    switch (GetPixl(member)) {
        case PIXL_BOOMER: Run(party, "void linked_field::SetDown()"); break;
        case PIXL_THOREAU: Run(party, "void linked_field::Grab()"); break;
        case PIXL_CUDGE: Run(party, "void linked_field::Smash()"); break;
        case PIXL_THUDLEY: Run(party, "void linked_field::Thud()"); break;
        case PIXL_FLEEP: Run(party, "void linked_field::Flip()"); break;
        case PIXL_PICCOLO: Run(party, "void linked_field::Song()"); break;
        case PIXL_BARRY: Run(party, "void linked_field::Ring()"); break;
        default: party->callParty(); break;
    }
}

void ReadPress() {
    if (s_Press.place == 0) {
        return;
    }
    Party* const party = const_cast<Party*>(GetParty());
    if (party == nullptr || party->m_PartyMemberType != s_Press.place || !Player::isRunning(party->m_Command)) {
        s_Press = Press();
        return;
    }
    const bool isHeld = (hid::g_Manager->m_PadHold & hid::PAD_X) != 0;
    if (isHeld && ++s_Press.frames < HOLD) {
        return;
    }
    const int member = s_Press.member;
    s_Press = Press();
    fprintf(stderr, "[friend] member %d %s\n", member, isHeld ? "held" : "tapped");
    as::g_Manager->stopContext(party->m_Command, true);
    if (IsTippi(member)) {
        if (linked::IsFlipped3D() || (isHeld && linked::CanFlip())) {
            linked::ToggleFlip3D();
        } else if (HasExtras()) {
            Run(party, GetPixl(member) == PIXL_TIPTRON ? "void linked_field::Scan()" : "void linked_field::Point()");
        } else {
            Act(party, member);
        }
        return;
    }
    if (GetPm64(member) == PM64_PARTNER_PARAKARRY) {
        const Vec3 head = features::GetPlayer()->m_Position + Vec3(0.0f, 2.0f, 0.0f);
        CollisionResult ceiling;
        if (g_CollisionScene != nullptr && g_CollisionScene->checkSegment(&ceiling, CollisionSegment(head, head + Vec3(0.0f, HEADROOM - 2.0f, 0.0f)), nullptr,
                                                                          wld::fld::COL_FLAG_IGNORE_PLAYER_MASK)) {
            Refuse(party, nullptr);
            return;
        }
        s_State.carry = isHeld ? 1 : 0;
        s_State.member = member;
        s_State.map = pouch::g_PouchData->mapName.c_str();
        party->callParty();  // (up on his back, as on Yoshi's; Carry takes it from there)
        return;
    }
    if (isHeld && !linked::IsLent(party->m_PartyMemberType) && GetPm64(member) != PM64_PARTNER_WATT) {
        party->callParty();
    } else if (GetPm64(member) == PM64_PARTNER_SUSHIE) {
        ActSushie(party);
    } else {
        Act(party, member);
    }
}

/** Parakarry has him: off the ground at once, and down again when the button is let go. */
void Carry(Player* mario) {
    if (s_State.carry == 0) {
        return;
    }
    const auto* const state = mario->m_StateManager->m_Current;
    const bool isFlying = state != nullptr && state->m_Id == wld::fld::player::STATE_YOSHI_FLYING;
    const bool isHeld = (hid::g_Manager->m_PadHold & hid::PAD_X) != 0;
    if (s_State.carry == 1) {
        if (!mario->isYoshiRide() || !mario->isOnGround()) {
            if (!isHeld && !mario->isYoshiRide()) {
                s_State.carry = 0;
            }
            return;
        }
        if (!isHeld) {
            s_State.carry = 3;
            return;
        }
        s_State.from = mario->m_Position;
        s_State.carry = 2;
        mario->m_StateManager->change(wld::fld::player::STATE_AIR_UP);
        fprintf(stderr, "[friend] Parakarry carries him\n");
    } else if (s_State.carry == 2) {
        if (mario->isOnGround() && !isFlying) {
            s_State.carry = 3;
        }
    } else if (!mario->isYoshiRide()) {
        mario->m_ForcePartyAbility = false;
        s_State.carry = 0;
        fprintf(stderr, "[friend] Parakarry set him down\n");
    } else {
        mario->m_ForcePartyAbility = mario->isOnGround();  // never a ride on the ground
    }
}

// ----- what is struck -----

const f32 STRUCK_FRAMES = 4.0f;
struct Struck {
    const wld::chr::Chr* chr;
    u32 flags;
    f32 frames;
};
std::vector<Struck>& s_Struck = *new std::vector<Struck>;

// The Pixl whose strike opened, or is about to open, a battle: what it does there (the "first strike" weapons of Paper Cut's pixl_*_pc.c).
struct Strike {
    int pixl;
    int power;
    int dizzy;  // turns
    bool isPiercing;
};
const Strike STRIKES[] = {
    {PIXL_CUDGE, 2, 0, false}, {PIXL_THUDLEY, 2, 0, false}, {PIXL_FLEEP, 0, 1, false},   {PIXL_BARRY, 1, 0, true},
    {PIXL_DOTTIE, 1, 0, false}, {PIXL_SLIM, 1, 0, false},   {PIXL_THOREAU, 1, 0, false}, {PIXL_BOOMER, 2, 0, false},
};
const f32 STRIKE_FRAMES = 60.0f;  // so long the battle has to begin
int s_StrikePixl = 0;
f32 s_StrikeFrames = 0.0f;

/** The time of this picture in frames of 1/60 second, however many are drawn. */
f32 GetPictureTime() {
    const Player* const mario = features::GetPlayer();
    return mario != nullptr ? mario->m_Owner->m_Clock->m_Frames : 1.0f;
}
f32 s_LastY = 0.0f;  // of Mario
const f32 TOUCH_REACH = 2.2f;

const Strike* FindStrike(int pixl) {
    for (const Strike& one : STRIKES) {
        if (one.pixl == pixl) {
            return &one;
        }
    }
    return nullptr;
}

/** The game takes it for the partner's own attack; what he does as the battle begins is his (StartPixlStrike). */
void StrikeFoe(const Npc* npc, int pixl) {
    s_Struck.push_back({npc, static_cast<u32>(collision::hit::HIT_PLACE_FLAG_KOURAHIT), 0});
    s_StrikePixl = pixl;
    s_StrikeFrames = 0.0f;
    fprintf(stderr, "[friend] Pixl %d strikes first\n", pixl);
}

/** In the battle: what his strike does to the foe in front. */
void HitFirst() {
    using namespace wld::btl;
    as::Context* const context = as::Context::current();
    context->done();
    const Strike* const strike = FindStrike(s_StrikePixl);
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
    if (strike == nullptr || foe == nullptr || base == nullptr) {
        return;
    }
    static data::WEAPON s_Hit;  // the battle keeps pointers to it
    s_Hit = *base;
    memset(&s_Hit.m_SleepRate, 0, offsetof(data::WEAPON, m_WakeupRate) - offsetof(data::WEAPON, m_SleepRate));
    s_Hit.m_Accuracy = 100;
    s_Hit.m_DamageFunction = strike->power > 0 ? "weaponGetPowerDefault" : nullptr;
    // Cudge grows with the rank of his place.
    const int rank = s_StrikePixl == PIXL_CUDGE ? linked::GetRank(linked::GetWorn(linked::GetPlace(PORT_MEMBER_PIXL_FIRST + PIXL_CUDGE - 1))) : 0;
    for (s64& power : s_Hit.m_RawPower) {
        power = strike->power + rank;
    }
    s_Hit.m_FPDamageFunction = nullptr;
    s_Hit.m_DamagePattern = 0;
    s_Hit.m_Element = 0;
    s_Hit.m_SpecialFlags = data::WEAPON_SPECIAL_FLAG_UNGUARDABLE | (strike->isPiercing ? data::WEAPON_SPECIAL_FLAG_PIERCE_DEFENCE : 0);
    s_Hit.m_CounterResistFlags = 0x7ff;
    s_Hit.m_GuruguruRate = strike->dizzy > 0 ? 100 : 0;
    s_Hit.m_GuruguruTurn = strike->dizzy;
    const s32 answer = BattleCheckDamage(me, foe, foe->getBodyParts(), &s_Hit, BTL_CODE_FLAG_LASTATTACK | BTL_CODE_FLAG_ATTACK_AC_SUCCESS);
    fprintf(stderr, "[friend] the first strike of Pixl %d on unit %d: %d\n", s_StrikePixl, foe->m_Id, answer);
}

struct Sleeper {
    wld::fld::npc::NpcHandle npc;
    Vec3 place;
    f32 sight;
};
std::vector<Sleeper>& s_Sleepers = *new std::vector<Sleeper>;
int s_SleepFrames = 0;

/** Whether `npc` is a foe that can be met now; `isStrike`: also one in the middle of its own attack, as with the hammer. */
bool IsFoe(Npc* npc, bool isStrike) {
    const auto* const state = npc->m_StateMachine->m_Current;
    return npc->m_IsEnemy && npc->isVisible() && !npc->isHidden() && npc->m_StateReady && npc->m_ReactionCooldown <= 0.0f && state != nullptr &&
           (state->m_Id == wld::fld::npc::NPC_STATE_NORMAL || state->m_Id == wld::fld::npc::NPC_STATE_FIND_PLAYER ||
            state->m_Id == wld::fld::npc::NPC_STATE_LOST_PLAYER || state->m_Id == wld::fld::npc::NPC_STATE_RETURN ||
            (isStrike && state->m_Id == wld::fld::npc::NPC_STATE_RANGE_ACTION));
}

void Land(int kind) {
    as::Context::current()->done();
    using namespace collision::hit;
    const Player* const mario = features::GetPlayer();
    if (mario == nullptr) {
        return;
    }
    const f32 ahead = kind == FLIP ? FRAME_AHEAD : kind == GRAB ? THROW_REACH * 0.5f : kind == SMASH ? SMASH_AHEAD : STRIKE_AHEAD;
    Vec3 at(mario->m_Direction.isLeft() ? -ahead : ahead, kind == FLIP ? FRAME_UP : 0.0f, 0.0f);
    math::RotateDir(at, -wld::cam::GetCamera()->m_View->m_RotDeg._v[1]);
    at = kind == BLAST ? GetParty()->m_Position : mario->m_Position + (kind == LULL || kind == RING ? Vec3(0.0f, 0.0f, 0.0f) : at);
    const f32 reach = kind == LULL ? SONG_REACH : kind == RING ? RING_REACH : kind == FLIP ? FRAME_REACH : kind == BLAST ? BLAST_REACH : kind == GRAB ? THROW_REACH * 0.5f : STRIKE_REACH;
    int foes = 0, things = 0;
    for (Npc* npc : wld::fld::npc::g_Manager->getNpcList()) {
        if (!IsFoe(npc, kind != LULL) || (npc->m_Position - at).Length() > (kind == SMASH ? SMASH_REACH : kind == THUD ? THUD_REACH : reach)) {
            continue;
        }
        if (kind == LULL) {
            if (std::none_of(s_Sleepers.begin(), s_Sleepers.end(), [npc](const Sleeper& one) { return one.npc.get() == npc; })) {
                npc->pauseMainAction();
                s_Sleepers.push_back({wld::fld::npc::NpcHandle(npc), npc->m_Position, npc->m_View.dist});
                npc->m_View.dist = 0.0f;
                foes++;
            }
        } else if (foes == 0) {
            StrikeFoe(npc, GetPixl(GetFriend(GetParty())));
            foes++;
        }
    }
    s_SleepFrames = 0;
    if (kind != LULL && kind != FLIP) {
        const u32 flags = kind == THUD ? HIT_PLACE_FLAG_HAMMER | HIT_PLACE_FLAG_HIPATTACK_SHAKE_RANGE | HIT_PLACE_FLAG_BLASTHIT
                          : kind == BLAST ? HIT_PLACE_FLAG_BLASTHIT : kind == GRAB ? HIT_PLACE_FLAG_KOURAHIT | HIT_PLACE_FLAG_NOKOTAROHIT : HIT_PLACE_FLAG_HAMMER;
        for (wld::chr::Chr& chr : wld::fld::mobj::g_Manager->m_ChrList) {
            if (chr.m_Visible && (chr.m_Position - at).Length() < reach) {
                s_Struck.push_back({&chr, flags, 0});
                things++;
            }
        }
    }
    const int KINDS[] = {PIXL_GATE_SMASH, PIXL_GATE_POUND, PIXL_GATE_FLIP, PIXL_GATE_SONG, PIXL_GATE_GUARD, PIXL_GATE_BLAST, PIXL_GATE_GRAB};
    if (kind == GRAB) {
        // An item comes along to Mario.
        for (wld::chr::Chr& chr : wld::fld::item::g_Manager->m_ChrList) {
            if (chr.isVisible() && (chr.m_Position - at).Length() < reach) {
                chr.m_Position = mario->m_Position + Vec3(0.0f, 0.5f, 0.0f);
                things++;
                break;
            }
        }
    }
    things += linked::OpenGates(KINDS[kind], at, reach);
    if (kind != RING || foes != 0) {
        fprintf(stderr, "[friend] strike %d at %.1f %.1f %.1f: %d foes, %d things\n", kind, at.get_x(), at.get_y(), at.get_z(), foes, things);
    }
}

/** `isOver`: they wake now, as the partner has gone. */
void Sleep(bool isOver = false) {
    if (s_Sleepers.empty()) {
        return;
    }
    isOver = isOver || features::GetPlayer() == nullptr || wld::fld::g_Manager->isBattle() || ++s_SleepFrames > SLEEP_FRAMES;
    for (Sleeper& one : s_Sleepers) {
        Npc* const npc = one.npc.get();
        if (npc == nullptr) {
            continue;
        }
        if (isOver) {
            npc->m_View.dist = one.sight;
            npc->resumeMainAction();
            continue;
        }
        npc->m_Position.set_x(one.place.get_x());
        npc->m_Position.set_z(one.place.get_z());
    }
    if (isOver) {
        s_Sleepers.clear();
    }
}

// ----- the frame -----

void SetHeld(bool isHeld) {
    s_IsHeld = isHeld;
    as::Context::current()->done();
}
void SetRing(bool isOn) {
    s_State.isRinged = isOn;
    as::Context::current()->done();
}
/** The room may change while a friend is still at it; there is no Mario then to give back his controls. */
bool IsThere() {
    as::Context::current()->done();
    return features::GetPlayer() != nullptr;
}
bool IsLeft() {
    as::Context::current()->done();
    const Player* const mario = features::GetPlayer();
    return mario != nullptr && mario->m_Direction.isLeft();
}
std::string s_LitMap;  // where her light is on
bool IsShining() {
    as::Context::current()->done();
    const bool isShining = features::IsInGame() && features::GetPlayer() != nullptr && !wld::fld::g_Manager->isBattle() && GetParty() != nullptr &&
                           GetPm64(GetFriend(GetParty())) == PM64_PARTNER_WATT && s_LitMap == pouch::g_PouchData->mapName.c_str();
    if (!isShining) {
        s_LitMap.clear();
    }
    return isShining;
}
f32 s_Glow = 10.0f;  // how strong her light is: more than the strongest lamp of the room
/** Her lamp is one of an effect: it doesn't go by how bright the room is meant to be. */
void PrepareLight() {
    as::Context::current()->done();
    const gfx::LightGroup* const lamps = g_Wld->m_GfxObj->getLightGroup();
    s_Glow = 10.0f;
    for (const std::shared_ptr<gfx::LightInfo>& lamp : lamps->m_Lights) {
        if (lamp == nullptr || lamp->m_Type != gfx::LightInfo::TYPE_POINT) {
            continue;
        }
        if (strcmp(lamp->m_Name, "pce_watt") == 0) {
            lamp->m_ScalesWithProbes = false;
            lamp->m_ApplyBackSurface = false;
            lamp->m_ModelControlled = false;
            lamp->m_Animated = false;
            lamp->m_CastShadow = false;
        } else {
            const f32* const at = reinterpret_cast<const f32*>(&lamp->m_Position);
            fprintf(stderr, "[friend] lamp %s: %.1f, %.1f to %.1f, at %.1f %.1f %.1f, probes %d\n", lamp->m_Name, lamp->m_Intensity, lamp->m_InnerRadius,
                    lamp->m_OuterRadius, at[0], at[1], at[2], lamp->m_ScalesWithProbes);
            s_Glow = std::max(s_Glow, lamp->m_Intensity);
        }
    }
}
f32 GetGlow() {
    as::Context::current()->done();
    return s_Glow;
}
// ----- Tippi's Pointer -----

int s_Hum = 0, s_Near = 0;

/** False: that game isn't linked, or its disc hasn't got the sound. */
bool PlayPixlSound(const as::string& label) {
    as::Context::current()->done();
    return portSpmSfxPlayable(label.c_str()) != 0 && portSpmSfxPlay(label.c_str(), 127, 64, 1.0f) > 0;
}

// A sound of theirs that goes on: the fuse, or the hum of Carrie's ride.
int s_Loop = 0;
void Hum(const char* label) {
    if (s_Loop > 0) {
        portSpmSfxStop(s_Loop);
    }
    s_Loop = label[0] != '\0' && portSpmSfxPlayable(label) != 0 ? portSpmSfxPlay(label, 127, 64, 1.0f) : 0;
    s_LoopMember = s_Loop > 0 ? GetFriend(GetParty()) : 0;
}
void HumPixl(const as::string& label) {
    as::Context::current()->done();
    Hum(label.c_str());
}
as::string GetChangeSound() {
    as::Context::current()->done();
    return s_ChangeSound;
}

void PointerSound(int kind) {
    as::Context::current()->done();
    if (kind == 0) {
        s_Hum = portSpmSfxPlay("SFX_F_SEARCH_START1", 127, 64, 1.0f);
        fprintf(stderr, "[friend] Tippi points\n");
    } else if (kind == 1) {
        portSpmSfxPlay("SFX_F_SEARCH_DESIDE1", 127, 64, 1.0f);
        fprintf(stderr, "[friend] Tippi shows or tells something\n");
    } else {
        portSpmSfxStop(s_Hum);
        s_Hum = 0;
        portSpmSfxPlay("SFX_F_SEARCH_END1", 127, 64, 1.0f);
        fprintf(stderr, "[friend] Tippi comes back\n");
    }
}
void PointerNear(bool isNear) {
    as::Context::current()->done();
    if (isNear && s_Near == 0) {
        s_Near = portSpmSfxPlay("SFX_F_SEARCH_NEAR1", 127, 64, 1.0f);
    } else if (!isNear && s_Near != 0) {
        portSpmSfxStop(s_Near);
        s_Near = 0;
    }
}
void PointerHint() {
    as::Context::current()->done();
    portUiPostNotice("tippi_pointer", PORT_UI_AT_BOTTOM, 0, portTrGame("{STICK}: move Tippi   {A}: Tattle   {B}: Back"));
}
void BeginMark() {
    as::Context::current()->done();
    RunBeside("void linked_field::Mark()");
}
/** Something of hers is hidden near that place; GetGateX and the others have it then. */
bool FindPointedWithin(f32 x, f32 y, f32 z, f32 reach) {
    as::Context::current()->done();
    s_GateKind = PIXL_GATE_HINT;
    return linked::FindGate(PIXL_GATE_HINT, Vec3(x, y, z), reach, &s_GatePlace);
}
bool FindPointed(f32 x, f32 y, f32 z) { return FindPointedWithin(x, y, z, 7.0f); }
bool IsFoeHere(wld::fld::npc::NpcHandle npc) {
    as::Context::current()->done();
    Npc* const one = static_cast<Npc*>(npc.get());
    return one != nullptr && IsFoe(one, false);
}
const f32 HALF_PICTURE = 0.4f;  // half as wide as it is deep, less a margin
bool IsOnPicture(const Vec3& at) {
    as::Context::current()->done();
    const f32* const seen = reinterpret_cast<const f32*>(&wld::cam::GetCamera()->m_View->m_Eye);
    const f32* const aim = reinterpret_cast<const f32*>(&wld::cam::GetCamera()->m_View->m_At);
    const Vec3 forward = Vec3(aim[0] - seen[0], 0.0f, aim[2] - seen[2]), way = Vec3(at.get_x() - seen[0], 0.0f, at.get_z() - seen[2]);
    const f32 deep = (forward.get_x() * way.get_x() + forward.get_z() * way.get_z()) / std::max(forward.Length(), 0.001f);
    const f32 aside = fabsf(forward.get_x() * way.get_z() - forward.get_z() * way.get_x()) / std::max(forward.Length(), 0.001f);
    return deep > 6.0f && aside < deep * HALF_PICTURE;
}

// ----- Piccolo's song -----

int s_SongFrames = 0, s_Song = 0;  // (the disc's song that plays, 0: none)

bool IsPiccoloHere() { return GetParty() != nullptr && GetPixl(GetFriend(GetParty())) == PIXL_PICCOLO; }
void UpdateSong() {
    if (s_SongFrames == 0) {
        return;
    }
    if (features::GetPlayer() == nullptr || wld::fld::g_Manager->isBattle() || !IsPiccoloHere()) {
        s_SongFrames = 1;
    }
    if (--s_SongFrames == 0) {
        if (s_Song != 0 && portSpmSfxPlaying(s_Song) != 0) {
            portSpmSfxStop(s_Song);  // (cut short: by a battle or a door)
        }
        s_Song = 0;
        snd::slot::SetVolume("BGM", 1.0f, 0.5f);
        fprintf(stderr, "[friend] Piccolo has played\n");
    }
}
void StartSong() {
    as::Context::current()->done();
    if (s_SongFrames != 0) {
        return;  // it stops by itself, as in Super Paper Mario
    }
    // As long as each one's own song is there.
    const int who = portPlayAs();
    s_SongFrames = who == PORT_PLAY_AS_BOWSER ? 400 : who == PORT_PLAY_AS_LUIGI ? 310 : 290;
    s_Song = portSpmSfxPlay(who == PORT_PLAY_AS_BOWSER  ? "SFX_F_PIKKYORON_KUPPA1"
                            : who == PORT_PLAY_AS_LUIGI ? "SFX_F_PIKKYORON_LUIGI1"
                            : who == PORT_PLAY_AS_PEACH ? "SFX_F_PIKKYORON_PEACH1"
                                                        : "SFX_F_PIKKYORON_MARIO1", 127, 64, 1.0f);
    snd::slot::SetVolume("BGM", 0.65f, 0.5f);
    fprintf(stderr, "[friend] Piccolo plays\n");
    RunBeside("void linked_field::SongOn()");
}
/** The disc has no song for him: this game's sound then. */
bool IsMute() {
    as::Context::current()->done();
    return s_Song == 0;
}
bool IsSinging() {
    as::Context::current()->done();
    return s_SongFrames > 1 && features::GetPlayer() != nullptr && !wld::fld::g_Manager->isBattle() && IsPiccoloHere();
}

void SaySpark() {
    as::Context::current()->done();
    fprintf(stderr, "[friend] Watt: a hidden block sparks\n");
}

void GiveBack() {
    const Party* const party = GetParty();
    if (!s_IsHeld || (party != nullptr && Player::isRunning(party->m_Command))) {
        return;
    }
    s_IsHeld = false;
    s_State.isRinged = false;
    if (features::GetPlayer() != nullptr) {
        RunBeside("void linked_field::Release()");
    }
}

// ----- the hidden blocks near Watt while he holds her up: seen, but see-through -----

std::vector<wld::fld::mobj::MobjHandle> s_Revealed;

void Reveal() {
    const Player* const mario = features::GetPlayer();
    if (wld::fld::mobj::g_Manager == nullptr || mario == nullptr || wld::fld::g_Manager->isBattle()) {
        s_Revealed.clear();
        return;
    }
    const f32 REACH = 15.0f;
    for (wld::chr::Chr& chr : wld::fld::mobj::g_Manager->m_ChrList) {
        const auto known = std::find_if(s_Revealed.begin(), s_Revealed.end(), [&chr](const auto& one) { return one.get() == &chr; });
        wld::base::Model* const model = chr.m_ModelLoads.m_Model.get();
        if (model == nullptr || model->getCurrentObj() == nullptr || (known == s_Revealed.end() && !s_State.isHolding) || strncmp(chr.getId(), "隠→", strlen("隠→")) != 0) {
            continue;
        }
        const bool isNear = s_State.isHolding && !model->m_Visible && (chr.m_Position - mario->m_Position).Length() < REACH;
        if (isNear) {
            if (known == s_Revealed.end()) {
                s_Revealed.push_back(wld::fld::mobj::MobjHandle(static_cast<Mobj*>(&chr)));
                fprintf(stderr, "[friend] Watt shows %s\n", chr.getId());
            }
            model->getCurrentObj()->setTranslucentOpacity(0.5f);
            model->m_Visible = true;  // (in this frame only: the game hides it again)
        } else if (known != s_Revealed.end()) {
            model->getCurrentObj()->setTranslucentOpacity(1.0f);
            s_Revealed.erase(known);
        }
    }
}
linked::AfterWorld s_Reveal(Reveal);

bool s_IsStopped = true;  // our scripts, since Mario left

// ----- The sea cave: where the Black Skull lay moored, and the hole in the rock that it sailed out by -----

/** One end of the way: he leaves by swimming here in this direction, and comes in here from the other end. */
struct CaveEnd {
    const char* map;
    Vec3 mouth;          // the middle of its open water
    f32 wide, deep;      // from there to the sides, and along the way
    f32 outX, outZ;      // which way is out
    Vec3 in;             // where he is set down, facing into the room
    f32 turn;
};
const CaveEnd CAVE[2] = {
    {"muj_10", Vec3(41.0f, 0.0f, 0.0f), 9.0f, 3.0f, 1.0f, 0.0f, Vec3(35.0f, 0.0f, 0.0f), 270.0f},
    // (between the ship and the shore, below the hole in the rock)
    {"muj_00", Vec3(-51.0f, 0.0f, -70.0f), 9.0f, 6.0f, 0.0f, -1.0f, Vec3(-50.0f, -4.0f, -57.0f), 180.0f},
};
const int FAIR_WINDS = 268;  // the story's step at which the ship has sailed, by the GameCube's count
std::string s_CaveTo;        // the room that he comes into by water

bool IsCaveOpen() {
    static const int* const s_Setting = portSettingsDeclare(paper_cut::OWN_PLACES[paper_cut::OWN_CAVE].key, 0, 0, 1);
    return *s_Setting != 0 && portConsoleAccurate() == 0 && field::HasReached(FAIR_WINDS);
}

void UpdateCave(const Player* mario) {
    static Vec3 s_Before = Vec3(0.0f, 0.0f, 0.0f);
    const Vec3 at = mario->m_Position, step = at - s_Before;
    s_Before = at;
    const char* const map = pouch::g_PouchData->mapName.c_str();
    if (!s_CaveTo.empty()) {
        if (s_CaveTo == map) {
            // He comes in on the water: it is as if he had stepped onto it from its edge.
            s_State.safeY = at.get_y();
            s_State.hasSafe = true;
            if (s_State.isSwimming || mario->isOnGround()) {
                s_CaveTo.clear();
            }
        }
        return;
    }
    if (!s_State.isSwimming || !IsCaveOpen()) {
        return;
    }
    for (int i = 0; i < 2; i++) {
        const CaveEnd& end = CAVE[i];
        const Vec3 away = at - end.mouth;
        const f32 along = away.get_x() * end.outX + away.get_z() * end.outZ, aside = away.get_x() * end.outZ + away.get_z() * end.outX;
        const f32 speed = step.get_x() * end.outX + step.get_z() * end.outZ;
        if (strcmp(map, end.map) != 0 || fabsf(along) > end.deep || fabsf(aside) > end.wide || speed < 0.03f) {
            continue;
        }
        const CaveEnd& other = CAVE[1 - i];
        const f32 place[4] = {other.in.get_x(), other.in.get_y(), other.in.get_z(), other.turn};
        if (tools::Warp(other.map, "", place)) {
            s_CaveTo = other.map;
            fprintf(stderr, "[friend] Sushie: through the sea cave to %s\n", other.map);
        }
        return;
    }
}

features::EachFrame s_Frame([] {
    s_Frames++;
    UpdateSong();
    s_SinceButton = (hid::g_Manager->m_PadHold & hid::PAD_X) != 0 ? 0 : std::min(s_SinceButton + 1, TAP_FRAMES);
    for (auto struck = s_Struck.begin(); struck != s_Struck.end();) {
        struck->frames += GetPictureTime();
        struck = struck->frames > STRUCK_FRAMES ? s_Struck.erase(struck) : struck + 1;
    }
    Player* const mario = features::GetPlayer();
    const Party* const party = GetParty();
    if (mario == nullptr || party == nullptr || !features::IsInGame()) {
        End("the room");
        Hum("");
        // What still runs of ours (she points, plays or lights up while he walks out) would go on in a room that isn't there.
        if (!s_IsStopped && GetScript().get() != nullptr) {
            as::g_Manager->stopScript(GetScript(), false);
        }
        s_IsStopped = true;
        s_LitMap.clear();
        s_State = State();
        s_Press = Press();
        Sleep(true);
        return;
    }
    if (wld::fld::g_Manager->isBattle()) {
        End("a battle");
        Hum("");
        Sleep();
        return;
    }
    s_IsStopped = false;
    const int member = GetFriend(party);
    if (s_LoopMember != 0 && (s_LoopMember != member || (!s_State.isRiding && !Player::isRunning(party->m_Command)))) {
        Hum("");  // (he has gone while it was on, or was cut short)
    }
    ReadPress();
    GiveBack();
    Veil(mario, const_cast<Party*>(party), GetPm64(member) == PM64_PARTNER_BOW);
    Sleep();
    if (s_State.member != 0 && (s_State.member != member || s_State.map != pouch::g_PouchData->mapName.c_str() ||
                                ((mario->m_Flags->event & wld::fld::player::EVENT_EVENT) != 0 && !s_State.isSwimming && s_State.carry == 0))) {
        End("the room, a story scene or the partner");
    }
    Carry(mario);

    UpdateCave(mario);
    // Where he can be brought back to.
    const bool isDeep = CanSwim(member) && !IsBoatWater(mario) && IsOver(mario, wld::fld::COL_MATERIAL_WATERDEEP, 3.0f);
    if (mario->isOnGround() && !isDeep && !IsOver(mario, wld::fld::COL_MATERIAL_LAVA, 1.0f) && !IsOver(mario, wld::fld::COL_MATERIAL_THORN, 1.0f)) {
        s_State.safeY = mario->m_Position.get_y();
        s_State.hasSafe = true;
    }
    const bool isOverLava = IsOver(mario, wld::fld::COL_MATERIAL_LAVA, 1.0f);
    const bool isOverHazard = mario->isOnGround() && ((isOverLava && IsRiddenOver(mario, wld::fld::COL_MATERIAL_LAVA)) ||
                                                      (IsOver(mario, wld::fld::COL_MATERIAL_THORN, 1.0f) && IsRiddenOver(mario, wld::fld::COL_MATERIAL_THORN)));
    if (isOverHazard != s_State.isOverHazard) {
        s_State.isOverHazard = isOverHazard;
        fprintf(stderr, "[friend] member %d: Mario %s\n", s_State.member, isOverHazard ? "rides over what would hurt him" : "is over safe ground again");
    }
    const bool isSwimming = isDeep && s_State.hasSafe && s_State.safeY - mario->m_Position.get_y() < SWIM_DROP;
    if (isSwimming != s_State.isSwimming) {
        s_State.isSwimming = isSwimming;
        if (isSwimming && GetPm64(member) == PM64_PARTNER_SUSHIE) {
            portAchievementCounterBit("pm64_field", PM64_PARTNER_SUSHIE);
        }
        fprintf(stderr, "[friend] member %d: Mario %s the water\n", member, isSwimming ? "rides over" : "has left");
    }

    if ((s_State.isSmall || s_State.isThin) && mario->isOnGround() && !IsInside(mario)) {
        s_State.room = mario->m_Position;
        s_State.hasRoom = true;
    }

    if (s_StrikePixl != 0 && (s_StrikeFrames += GetPictureTime()) > STRIKE_FRAMES) {
        s_StrikePixl = 0;
    }
    if (s_State.isRinged && s_StrikePixl == 0) {
        // Whoever comes into the ring of spikes strikes himself, whenever he comes.
        for (Npc* npc : wld::fld::npc::g_Manager->getNpcList()) {
            if (s_StrikePixl == 0 && IsFoe(npc, true) && (npc->m_Position - mario->m_Position).Length() < RING_REACH) {
                StrikeFoe(npc, PIXL_BARRY);
            }
        }
    }
    if (s_State.isSmall || s_State.isThin) {
        // Edge-on into a foe, or tiny onto its head: he strikes first.
        for (Npc* npc : wld::fld::npc::g_Manager->getNpcList()) {
            const Vec3 way = npc->m_Position - mario->m_Position;
            // (sideways a little past what the bodies touch at, or the plain touch would always come first)
            const f32 touch = s_State.isThin ? std::max(TOUCH_REACH, (mario->m_HitWidth + npc->m_HitWidth) * 0.5f + 1.0f) : TOUCH_REACH;
            const bool isTouched = way.get_x() * way.get_x() + way.get_z() * way.get_z() < touch * touch;
            if (s_StrikePixl == 0 && isTouched && IsFoe(npc, false) &&
                (s_State.isThin ? mario->m_MoveSpeed > 0.01f && fabsf(way.get_y()) < 3.0f
                                : !mario->isOnGround() && mario->m_Position.get_y() < s_LastY && way.get_y() < 0.0f && way.get_y() > -npc->m_HitHeight - 1.0f)) {
                StrikeFoe(npc, s_State.isThin ? PIXL_SLIM : PIXL_DOTTIE);
            }
        }
    }
    s_LastY = mario->m_Position.get_y();
    UpdateDash(mario);
    if (s_State.isSmall) {
        SetScale(mario, SMALL, SMALL);
    }
    if (s_State.isThin) {
        SetScale(mario, THIN, 1.0f);
        s_State.still = mario->m_MoveSpeed > 0.01f || !mario->isOnGround() ? 0 : s_State.still + 1;
    }
    if (GetPm64(member) == PM64_PARTNER_WATT && s_LitMap != pouch::g_PouchData->mapName.c_str()) {
        s_LitMap = pouch::g_PouchData->mapName.c_str();
        fprintf(stderr, "[friend] Watt lights up %s\n", s_LitMap.c_str());
        RunBeside("void linked_field::Shine()");
    }
    if (GetPm64(member) == PM64_PARTNER_WATT && ++s_SparkFrames >= 40) {
        s_SparkFrames = 0;
        RunBeside("void linked_field::Spark()");
    }
});

as::RegisterNamespace s_Namespace("linked_field");
as::RegisterGlobalFunction s_SetHeld("linked_field", asFUNCTION(SetHeld), "void SetHeld(bool is_held)");
as::RegisterGlobalFunction s_SetRing("linked_field", asFUNCTION(SetRing), "void SetRing(bool is_on)");
as::RegisterGlobalFunction s_IsThere("linked_field", asFUNCTION(IsThere), "bool IsThere()");
as::RegisterGlobalFunction s_IsLeft("linked_field", asFUNCTION(IsLeft), "bool IsLeft()");
as::RegisterGlobalFunction s_Land("linked_field", asFUNCTION(Land), "void Land(int kind)");
as::RegisterGlobalFunction s_GetGateX("linked_field", asFUNCTION(GetGateX), "float GetGateX()");
as::RegisterGlobalFunction s_GetGateY("linked_field", asFUNCTION(GetGateY), "float GetGateY()");
as::RegisterGlobalFunction s_GetGateZ("linked_field", asFUNCTION(GetGateZ), "float GetGateZ()");
as::RegisterGlobalFunction s_GetWaterX("linked_field", asFUNCTION(GetWaterX), "float GetWaterX()");
as::RegisterGlobalFunction s_GetWaterY("linked_field", asFUNCTION(GetWaterY), "float GetWaterY()");
as::RegisterGlobalFunction s_GetWaterZ("linked_field", asFUNCTION(GetWaterZ), "float GetWaterZ()");
as::RegisterGlobalFunction s_HitFirst("linked_field", asFUNCTION(HitFirst), "void HitFirst()");
as::RegisterGlobalFunction s_OpenGate("linked_field", asFUNCTION(OpenGate), "void OpenGate()");
as::RegisterGlobalFunction s_IsShining("linked_field", asFUNCTION(IsShining), "bool IsShining()");
as::RegisterGlobalFunction s_PrepareLight("linked_field", asFUNCTION(PrepareLight), "void PrepareLight()");
as::RegisterGlobalFunction s_GetGlow("linked_field", asFUNCTION(GetGlow), "float GetGlow()");
as::RegisterGlobalFunction s_PlayPixlSound("linked_field", asFUNCTION(PlayPixlSound), "bool PlayPixlSound(const string& label)");
as::RegisterGlobalFunction s_HumPixl("linked_field", asFUNCTION(HumPixl), "void HumPixl(const string& label)");
as::RegisterGlobalFunction s_GetChangeSound("linked_field", asFUNCTION(GetChangeSound), "string GetChangeSound()");
as::RegisterGlobalFunction s_PointerSound("linked_field", asFUNCTION(PointerSound), "void PointerSound(int kind)");
as::RegisterGlobalFunction s_PointerNear("linked_field", asFUNCTION(PointerNear), "void PointerNear(bool is_near)");
as::RegisterGlobalFunction s_PointerHint("linked_field", asFUNCTION(PointerHint), "void PointerHint()");
as::RegisterGlobalFunction s_BeginMark("linked_field", asFUNCTION(BeginMark), "void BeginMark()");
as::RegisterGlobalFunction s_FindPointedWithin("linked_field", asFUNCTION(FindPointedWithin), "bool FindPointedWithin(float x, float y, float z, float reach)");
as::RegisterGlobalFunction s_IsFoeHere("linked_field", asFUNCTION(IsFoeHere), "bool IsFoeHere(npc::Handle npc)");
as::RegisterGlobalFunction s_FindPointed("linked_field", asFUNCTION(FindPointed), "bool FindPointed(float x, float y, float z)");
as::RegisterGlobalFunction s_IsOnPicture("linked_field", asFUNCTION(IsOnPicture), "bool IsOnPicture(const math::Vec3& in at)");
as::RegisterGlobalFunction s_StartSong("linked_field", asFUNCTION(StartSong), "void StartSong()");
as::RegisterGlobalFunction s_IsMute("linked_field", asFUNCTION(IsMute), "bool IsMute()");
as::RegisterGlobalFunction s_IsSinging("linked_field", asFUNCTION(IsSinging), "bool IsSinging()");
as::RegisterGlobalFunction s_SaySpark("linked_field", asFUNCTION(SaySpark), "void SaySpark()");

bool IsOnCloud() { return s_State.isRiding && GetPixl(s_State.member) != PIXL_DASHELL; }

}  // namespace


namespace linked {

FieldPose GetFieldPose(Vec3* at) {
    const Player* const mario = features::GetPlayer();
    if (mario == nullptr) {
        return FIELD_OWN;
    }
    const int member = GetFriend(GetParty());
    *at = mario->m_Position;
    if (IsOnCloud() || (s_State.isSwimming && GetPm64(member) == PM64_PARTNER_SUSHIE)) {
        return FIELD_UNDER_MARIO;
    }
    if (s_State.isRinged) {
        return FIELD_ROUND_MARIO;
    }
    if (s_State.isHolding && s_State.member == member) {
        *at = *at + Vec3(0.0f, 3.6f + GetHeroSize().head, 0.0f);
        return FIELD_OVER_MARIO;
    }
    if ((s_State.isRiding || s_State.isSmall || (s_State.carry == 2 && !mario->isOnGround())) && s_State.member == member) {
        *at = *at + Vec3(0.0f, s_State.isSmall ? 1.8f + GetHeroSize().head * SMALL : 4.2f + GetHeroSize().head, 0.0f);
        return FIELD_OVER_MARIO;
    }
    return FIELD_OWN;
}

as::ContextHandle StartPixlStrike(wld::btl::unit::BTLUNIT* unit, s32 kind) {
    if (s_StrikePixl == 0 || kind != wld::btl::FIRSTATTACK_PARTY_KOURA_ATTACK || GetScript().get() == nullptr) {
        s_StrikePixl = 0;
        return as::ContextHandle();
    }
    return as::g_Manager->createNamedContext("linked_strike", GetScript(), "void linked_field::FirstStrike()", 0, 0, as::CONTEXT_MAIN_THREAD);
}

const char* GetFieldAnim() {
    if (s_State.isRinged) {
        return "A_1";
    }
    if (s_State.isRiding || s_State.isSmall || s_State.isThin) {
        return GetPixl(s_State.member) == PIXL_CARRIE ? "A_2" : "A_1";  // (Carrie flat, as a board)
    }
    return nullptr;
}

}  // namespace linked

bool pce_LinkedActs(Party* party) {
    s_Press = Press();
    const int member = GetFriend(party), partner = GetPm64(member), pixl = GetPixl(member);
    const bool hasOwn = partner == PM64_PARTNER_PARAKARRY || partner == PM64_PARTNER_SUSHIE || partner == PM64_PARTNER_WATT || (HasExtras() && partner == PM64_PARTNER_LAKILESTER) ||
                        (pixl != 0 && (!IsTippi(member) || linked::CanFlip() || HasExtras())) ||
                        FindForFriend(member);
    // A script that has the partner use his ability means the partner's own; and on his back the button is for getting off.
    const bool isLent = linked::IsLent(party->m_PartyMemberType);  // what only the partner himself can open stays shut until he has joined
    const bool isAsked = (hid::g_Manager->m_PadHold & hid::PAD_X) != 0 || s_SinceButton < TAP_FRAMES;
    if (isAsked && partner > 0 && partner != PM64_PARTNER_SUSHIE) {
        portAchievementCounterBit("pm64_field", partner);
    }
    if (isLent && !hasOwn && isAsked && member != 0) {
        Refuse(party, nullptr);
        return true;
    }
    fprintf(stderr, "[friend] the button for member %d: own %d, asked %d, lent %d\n", member, hasOwn, isAsked, isLent);
    if (!hasOwn || !isAsked || features::GetPlayer() == nullptr || features::GetPlayer()->isYoshiRide() ||
        !Run(party, "void linked_field::Wait()")) {
        return false;
    }
    s_Press.place = party->m_PartyMemberType;
    s_Press.member = member;
    return true;
}

bool pce_IsCarriedOver(pce_Hazard hazard) {
    return hazard == PCE_HAZARD_WATER ? s_State.isSwimming
                                      : IsRiddenOver(features::GetPlayer(), hazard == PCE_HAZARD_LAVA ? wld::fld::COL_MATERIAL_LAVA : wld::fld::COL_MATERIAL_THORN);
}

u64 pce_CarriedMask(u64 mask) {
    // Tiny he goes where the tube goes, thin where Paper Mode does: each only once he has that curse, as the story needs them.
    if (s_State.isSmall && pce_HasMove("ITEM_KEY_ROLL")) {
        mask = (mask & ~(1ull << 9)) | 1ull << 51;
    } else if (s_State.isThin && pce_HasMove("ITEM_KEY_SLIT")) {
        mask = (mask & ~(1ull << 8)) | 1ull << 50;
    }
    if (!s_State.isSwimming && !IsOnCloud()) {
        return mask;
    }
    Player* const mario = features::GetPlayer();
    const bool isFloor = s_State.isSwimming || (IsRiddenOver(mario, wld::fld::COL_MATERIAL_LAVA) && IsOver(mario, wld::fld::COL_MATERIAL_LAVA, 3.0f));
    return isFloor ? mask & ~wld::fld::COL_FLAG_IGNORE_WATERSURFACE : mask;
}

bool pce_IsCarried() { return s_State.isSwimming || IsOnCloud(); }

f32 pce_GetCarriedHeight() {
    const int member = s_State.member;
    return IsOnCloud() ? (GetPixl(member) != 0 ? BOARD_SEAT + GetHeroSize().board : CLOUD_SEAT + GetHeroSize().cloud) : s_State.isSwimming && !s_State.isSmall ? SWIM_SEAT : 0.0f;
}

f32 pce_GetFriendSpeed() {
    const int pixl = s_State.isRiding ? GetPixl(s_State.member) : 0;
    return pixl == PIXL_DASHELL ? DASH_SPEED : pixl == PIXL_CARRIE ? CARRIE_SPEED : 1.0f;
}

f32 pce_GetFriendJumpSpeed() { return s_State.isDashJump ? DASH_JUMP : 1.0f; }

bool pce_IsThin() { return s_State.isThin; }
bool pce_IsSmall() { return s_State.isSmall; }
int pce_GetRide() { return s_State.isRiding ? GetPixl(s_State.member) : 0; }
bool pce_IsUnseen() { return s_State.isSmall || s_State.isThin; }
bool pce_IsUntouched() { return s_State.isThin && s_State.still > STILL; }

namespace {
/** From the pillars of the Palace of Shadow's entrance hall a long flight ends on a floor that nothing leads back from. */
bool IsFlightShort() {
    const Player* const mario = features::GetPlayer();
    if (mario == nullptr || pouch::g_PouchData->mapName != "las_00") {
        return false;
    }
    const Vec3 a = modes::ToRoom("las_00", 150.0f, 200.0f, -265.0f), b = modes::ToRoom("las_00", 340.0f, 330.0f, -175.0f), at = mario->m_Position;
    const auto isIn = [](f32 value, f32 one, f32 other) { return value >= std::min(one, other) && value <= std::max(one, other); };
    return isIn(at.get_x(), a.get_x(), b.get_x()) && isIn(at.get_y(), a.get_y(), b.get_y()) && isIn(at.get_z(), a.get_z(), b.get_z());
}
}  // namespace

/** "Like their partner": he carries as Paper Mario 64's Parakarry does, but no longer than Yoshi. */
f32 pce_GetFlightTime(f32 own) { return s_State.carry != 0 && HasExtras() && !IsFlightShort() ? own * FLIGHT_TIMES : own; }
bool pce_HoldsFlight(bool isHeld) {
    if (s_State.carry == 0) {
        return isHeld;
    }
    const Player* const mario = features::GetPlayer();
    Vec3 way = mario->m_Position - s_State.from;
    way.set_y(0.0f);
    return (hid::g_Manager->m_PadHold & hid::PAD_X) != 0 && way.Length() < CARRY_REACH;
}

namespace {
u32 Touch(const wld::chr::Chr* chr, u32 flags) {
    for (const Struck& one : s_Struck) {
        if (one.chr == chr) {
            flags |= one.flags;
        }
    }
    return flags;
}
}  // namespace

u32 pce_LinkedTouchesThing(Mobj* thing, u32 flags) { return s_Struck.empty() ? flags : Touch(thing, flags); }

u32 pce_LinkedTouchesFoe(Npc* npc, u32 flags) {
    using namespace collision::hit;
    const u32 TOUCHED = HIT_PLACE_FLAG_HEAD | HIT_PLACE_FLAG_FRONT | HIT_PLACE_FLAG_BACK;
    // One who sleeps is struck first by whoever touches him.
    if ((flags & TOUCHED) != 0 && std::any_of(s_Sleepers.begin(), s_Sleepers.end(), [npc](const Sleeper& one) { return one.npc.get() == npc; })) {
        return (flags & ~TOUCHED) | HIT_PLACE_FLAG_STAMP;
    }
    if (s_Struck.empty()) {
        return flags;
    }
    // (his strike goes before the touch of Mario's own body in the same moment)
    return Touch(npc, pce_HasLinkedStruck(npc) ? flags & ~TOUCHED : flags);
}

bool pce_HasLinkedTouched(const wld::chr::Chr* chr) {
    return chr != nullptr && std::any_of(s_Struck.begin(), s_Struck.end(), [chr](const Struck& one) { return one.chr == chr; });
}

bool pce_HasLinkedStruck(const wld::chr::Chr* chr) {
    return chr != nullptr && std::any_of(s_Struck.begin(), s_Struck.end(), [chr](const Struck& one) {
        return one.chr == chr && one.flags == collision::hit::HIT_PLACE_FLAG_KOURAHIT;  // (what StrikeFoe says)
    });
}
