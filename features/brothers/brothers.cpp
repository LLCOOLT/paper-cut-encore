// Brothers mode: Luigi with a turn, HP and FP of his own in battle, and behind Mario on the field.
//
// In battle he is a second unit of Mario's kind, so he has Mario's menu, moves, badges and action commands. The game looks
// for one Mario, by the kind of the units. So only one of the two is of that kind at a time: the one whose turn it is, or
// whom an attack comes down on; the other is a partner on his way out, whom the game leaves alone (features/coop's
// fighters.cpp does the same with partners). The rest of the time that is Mario himself.
//
// This version has no model of Luigi with the poses of a hero, only the one that stands and runs about in the towns. He is
// that one on the field, where player 2 walks him or he follows Mario; in battle he is Mario to the game and looks as Luigi
// by the same means as "Play as" (features/play_as/looks.cpp).

#include "brothers.h"

#include "hammer.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <deque>
#include <map>

#include "as/context.h"
#include "as/manager.h"
#include "as/register.h"
#include "coop/coop.h"
#include "coop/split.h"
#include "encore/brothers_name.h"
#include "encore/pilot_battle.h"
#include "framework/kit.h"
#include "hid/manager.h"
#include "paper_cut/linked_members.h"
#include "paper_cut/linked_spin.h"
#include "paper_cut/online_rows.h"
#include "paper_cut/online_versus.h"
#include "global/c_collision_scene.h"
#include "global/collision_result.h"
#include "collision/hit/check_c_tree.h"
#include "collision/manager.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "port/bindings.h"
#include "port/gameplus.h"
#include "snd/snd.h"
#include "versus/sides.h"
#include "sys/system.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/seq/steps.h"
#include "wld/btl/ui/btl_pad.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"
#include "wld/btl/unit/unit_fix_data.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/party/manager.h"
#include "wld/chr/style_mode.h"
#include "wld/fld/party/party.h"
#include "wld/fld/player/player.h"

namespace pce {
namespace brothers {
namespace {

using namespace wld::btl;
namespace npc = ::wld::fld::npc;

enum Mode { MODE_OFF, MODE_BESIDE, MODE_PARTNERS_PLACE };

const f32 SHUT = 1000.0f;
// Mario stands at x -100, z -5, his partner at x -140, z 5. Not seen yet: whether he hides one of them there.
const f32 PLACE[2] = {-118.0f, 38.0f};
const f32 PARTNERS_PLACE[2] = {-140.0f, 5.0f};
data::ENTRYUNIT s_Entry = {"マリオ", unit::BTL_BELONG_PLAYER, seq::UNITMOVEPHASE_PLAYER, math::Vec3(PLACE[0], 0.0f, PLACE[1])};

// His HP and FP between battles, among the game's story words: 0 stands for "as many as Mario can have".
const char HP_WORD[] = "PCE_LUIGI_HP_LOST";
const char FP_WORD[] = "PCE_LUIGI_FP_LOST";

struct Battle {
    BTLUNIT* mario = nullptr;
    BTLUNIT* luigi = nullptr;
    s32 marioId = -1, luigiId = -1;
    bool isPartner = false;        // he stands in the partner's place and pays with Mario's FP
    ACGuardWindow guard = {};      // the guard times of the one who isn't Mario to the game
};
Battle s_Battle;
bool s_IsComing = false;  // his unit and its model are being made

// Multiplayer > Brothers mode is one row over two settings: the mode, and whether Luigi takes the partner's place.
const paper_cut::Row s_BrothersMode("brothers_mode", 0), s_LuigiPartner("brothers_luigi_partner", 0);
const paper_cut::Row s_BrosAttacks("bros_attacks", 1);  // off, through the story, all at once

/** 0: off, 1: Luigi beside Mario, 2: in the partner's place. */
int GetMode() { return s_BrothersMode == 0 ? 0 : s_LuigiPartner != 0 ? 2 : 1; }

ACGuardWindow* GetMarioGuard() { return reinterpret_cast<ACGuardWindow*>(&g_BattleWork->m_AC->m_MarioGuardTime); }
ACGuardWindow* GetPartnerGuard() { return reinterpret_cast<ACGuardWindow*>(&g_BattleWork->m_AC->m_PartyGuardTime); }

void MakeMario(BTLUNIT* unit, bool isMario) {
    unit->m_KindId = isMario ? UNITKIND_MARIO : UNITKIND_PARTY;
    if (isMario) {
        unit->m_UnitFlags &= ~unit::UNITFLAG_NoPartyCharactor;
    } else {
        unit->m_UnitFlags |= unit::UNITFLAG_NoPartyCharactor;
    }
}

void (*s_OnActive)() = nullptr;

void SetActive(BTLUNIT* unit) {
    BTLUNIT* luigi = GetLuigi();
    if (luigi == nullptr || unit->m_KindId == UNITKIND_MARIO) {
        return;
    }
    BTLUNIT* other = unit == luigi ? s_Battle.mario : luigi;
    if (s_Battle.isPartner) {
        unit->m_Fp = other->m_Fp;  // one purse for both, and he who acts has it
    }
    MakeMario(other, false);
    MakeMario(unit, true);
}

/** In the partner's place he has a partner's strength: 10 HP, 5 more for each of the better boots and hammers, and the partners' badge. */
s32 GetPartnersHp() {
    const pouch::PouchData* const pouch = pouch::g_PouchData;
    const s32 badges = static_cast<s32>(std::count(std::begin(pouch->equipBadges), std::end(pouch->equipBadges), "ITEM_BADGE_HEART_FUERU_P"));
    return 10 + 5 * std::clamp<s32>(pouch->bootsLv - 1, 0, 2) + 5 * std::clamp<s32>(pouch->hammerLv - 1, 0, 2) + 5 * badges;
}

/** The FP and HP that he lost, for the next battle. */
void Keep(const char* word, s32 value, s32 highest) { pouch::g_Switch->setGsw(word, std::max(highest - value, 0)); }

}  // namespace

BTLUNIT* GetLuigi() {
    const bool isThere = g_BattleWork != nullptr && s_Battle.luigi != nullptr && g_BattleWork->m_Units[s_Battle.luigiId] == s_Battle.luigi &&
                         g_BattleWork->m_Units[s_Battle.marioId] == s_Battle.mario;
    return isThere ? s_Battle.luigi : nullptr;
}

bool IsOn() { return GetMode() != MODE_OFF; }

bool IsPartner() { return GetMode() == MODE_PARTNERS_PLACE; }

bool StrikesFirst() {
    BTLUNIT* const luigi = GetLuigi();
    if (luigi != nullptr) {
        SetActive(luigi);  // until the first turn begins
    }
    return luigi != nullptr;
}

void GetRest(s32* hp, s32* maxHp, s32* fp, s32* maxFp) {
    const pouch::PouchData* const pouch = pouch::g_PouchData;
    *maxHp = GetMode() == MODE_PARTNERS_PLACE ? GetPartnersHp() : pouch->maxHp;
    *maxFp = pouch->maxFp;
    *hp = std::max(*maxHp - pouch::g_Switch->getGsw(HP_WORD), 1);
    *fp = GetMode() == MODE_PARTNERS_PLACE ? pouch->fp : std::max(pouch->maxFp - pouch::g_Switch->getGsw(FP_WORD), 0);
}

bool IsComing() { return s_IsComing; }

bool IsLuigi(const BTLUNIT* unit) { return unit != nullptr && unit == GetLuigi(); }

BTLUNIT* GetBrother(const BTLUNIT* unit) {
    BTLUNIT* luigi = GetLuigi();
    return luigi == nullptr || unit == nullptr ? nullptr : unit == luigi ? s_Battle.mario : unit == s_Battle.mario ? luigi : nullptr;
}

bool IsLuigiActive() {
    const BTLUNIT* luigi = GetLuigi();
    return luigi != nullptr && luigi->m_KindId == UNITKIND_MARIO;
}

bool HasOwnFp() { return GetLuigi() != nullptr && !s_Battle.isPartner; }

s32 CountMoveBadge(const char* id, s32 granted) {
    if (!s_Battle.isPartner || !IsLuigiActive()) {
        return granted;
    }
    static const char* const MARIOS[] = {
        "ITEM_BADGE_GATSUN_JUMP",   "ITEM_BADGE_MINIMINI_FUMI",  "ITEM_BADGE_NEMURASE_FUMI",  "ITEM_BADGE_FUNYAFUNYA_JUMP", "ITEM_BADGE_TATSUMAKI_JUMP",
        "ITEM_BADGE_DOKAN_JUMP",    "ITEM_BADGE_GATSUN_NAGURI",  "ITEM_BADGE_HAMMER_NAGERU",  "ITEM_BADGE_CONFUSE_HAMMER",  "ITEM_BADGE_ICE_NAGURI",
        "ITEM_BADGE_FIRE_NAGURI",   "ITEM_BADGE_DOKAN_NAGURI",   "ITEM_BADGE_ULTRA_JISHIN_HAMMER",
    };
    const pouch::PouchData* const pouch = pouch::g_PouchData;
    const auto is = [&](const char* name) { return strcmp(id, name) == 0; };
    s32 count = 0;
    // A jump on every enemy and a hammer that shakes the ground from the start, more with the third boots and hammer.
    if (is("ITEM_BADGE_TUGITUGI_JUMP")) {
        count = 1;
    } else if (is("ITEM_BADGE_JISHIN_HAMMER")) {
        count = pouch->hammerLv >= 1 ? 1 : 0;
    } else if (is("ITEM_BADGE_RENZOKU_JUMP")) {
        count = pouch->bootsLv >= 3 ? 1 : 0;
    } else if (is("ITEM_BADGE_TSURANUKI_NAGURI")) {
        count = pouch->hammerLv >= 3 ? 1 : 0;
    } else if (std::none_of(std::begin(MARIOS), std::end(MARIOS), is)) {
        return granted;
    }
    return count - static_cast<s32>(std::count(std::begin(pouch->equipBadges), std::end(pouch->equipBadges), id));
}

void OnActive(void (*run)()) { s_OnActive = run; }

bool HasAttacks() { return GetLuigi() != nullptr && s_BrosAttacks != 0; }

void Begin(std::string* partyKind) {
    s_Battle = Battle();
    // A battle that can't be fled, may be lost or allows no other partner is a boss's or the story's: its script may want the partner,
    // who fights beside the brothers then.
    const u32 flags = g_BattleWork->m_FieldBattleInfo->m_SetData->m_Flags;
    s_Battle.isPartner = GetMode() == MODE_PARTNERS_PLACE && (flags & (BATTLESET_FLAG_NO_CHANGE_PARTY | BATTLESET_FLAG_AC_MASTER |
                                                                               BATTLESET_FLAG_NO_ESCAPE | BATTLESET_FLAG_LOSS_ALLOWED)) == 0;
    if (s_Battle.isPartner) {
        *partyKind = "UNITKIND_NULL";
    }
}

void Enter() {
    const u32 flags = g_BattleWork->m_FieldBattleInfo->m_SetData->m_Flags;
    // (in a versus fight each side has its own players)
    if (GetMode() == MODE_OFF || (flags & BATTLESET_FLAG_AC_MASTER) != 0 || pouch::g_PouchData->side != pouch::SIDE_MARIO ||
        paper_cut::IsVersusOn()) {
        return;
    }
    BTLUNIT* mario = g_BattleWork->getMario();
    s_IsComing = true;
    BTLUNIT* luigi = mario != nullptr ? unit::BattleUnitEntry(&s_Entry) : nullptr;
    s_IsComing = false;
    if (luigi == nullptr) {
        return;
    }
    const f32* place = s_Battle.isPartner ? PARTNERS_PLACE : PLACE;
    luigi->m_HomePosition.set_x(place[0]);
    luigi->m_HomePosition.set_z(place[1]);
    luigi->m_Position._v = luigi->m_HomePosition._v;
    luigi->equipItems(unit::EQUIP_CLEAR | (s_Battle.isPartner ? unit::EQUIP_PARTY : unit::EQUIP_MARIO), nullptr, false);
    luigi->setParamFromPouch();
    if (s_Battle.isPartner) {
        luigi->m_BaseMaxHp = luigi->m_MaxHp = static_cast<s16>(GetPartnersHp());
    }
    luigi->m_Hp = static_cast<s16>(std::max(luigi->m_MaxHp - pouch::g_Switch->getGsw(HP_WORD), 1));
    luigi->m_Fp = static_cast<s16>(std::max(luigi->m_MaxFp - pouch::g_Switch->getGsw(FP_WORD), 0));
    s_Battle.mario = mario;
    s_Battle.luigi = luigi;
    s_Battle.marioId = mario->m_Id;
    s_Battle.luigiId = luigi->m_Id;
    MakeMario(luigi, false);
    fprintf(stderr, "[brothers] Luigi is unit %d, HP %d/%d\n", luigi->m_Id, luigi->m_Hp, luigi->m_MaxHp);
}

void UnitMoves(const BTLUNIT* unit) {
    if (BTLUNIT* luigi = GetLuigi()) {
        SetActive(unit == luigi ? luigi : s_Battle.mario);
        if (unit == luigi && s_Battle.isPartner) {
            // The game has looked at the badges that are worn, and would take the first move without a list: he has more of his own.
            g_BattleWork->m_BattleFlags &= ~BATTLEFLAG_COMMAND_SHORTCUT_JUMP;
            if (pouch::g_PouchData->hammerLv >= 1) {
                g_BattleWork->m_BattleFlags &= ~BATTLEFLAG_COMMAND_SHORTCUT_HAMMER;
            }
        }
        if (s_OnActive != nullptr) {
            s_OnActive();
        }
    }
}

void Revise(BTLUNIT* unit) {
    // The game has taken him for a partner and found none of his name.
    if (GetBrother(unit) == nullptr) {
        return;
    }
    const pouch::PouchData* pouch = pouch::g_PouchData;
    const BTLUNIT* other = GetBrother(unit);
    unit->m_BaseMaxHp = pouch->maxHpBase;
    unit->m_MaxHp = other->m_MaxHp;
    unit->m_BaseMaxFp = pouch->maxFpBase;
    unit->m_MaxFp = other->m_MaxFp;
    if (s_Battle.isPartner) {
        BTLUNIT* const luigi = GetLuigi();
        luigi->m_BaseMaxHp = luigi->m_MaxHp = static_cast<s16>(GetPartnersHp());
        if (unit != luigi) {
            unit->m_MaxHp = pouch->maxHp;
        }
    }
}

bool Swap(const BTLUNIT* unit, BTLUNIT** before) {
    BTLUNIT* other = GetBrother(unit);
    if (other == nullptr || unit->m_KindId == UNITKIND_MARIO) {
        return false;
    }
    *before = other;
    SetActive(GetBrother(other));
    std::swap(*GetMarioGuard(), s_Battle.guard);
    return true;
}

void SwapBack(BTLUNIT* before) {
    if (GetBrother(before) != nullptr) {
        SetActive(before);
        std::swap(*GetMarioGuard(), s_Battle.guard);
    }
}

void Guard(ACWork* ac) {
    BTLUNIT* luigi = GetLuigi();
    if (luigi == nullptr) {
        return;
    }
    // The game's guards once more, for the one who isn't Mario to it, with the partner's kept shut.
    const ACGuardWindow kept = *GetPartnerGuard();
    *GetPartnerGuard() = ACGuardWindow();
    GetPartnerGuard()->m_GuardMashTime = SHUT;
    BTLUNIT* unit = IsLuigiActive() ? s_Battle.mario : luigi;
    // The game reads Mario's guards from its one controller: for this pass it has the presses of this brother's player.
    const int player = coop::GetPlayerOf(unit);
    const hid::BasePad& pad = player > 0 ? coop::GetPlayerPad(player) : hid::g_Manager->m_Pads.m_JoyPad;
    u32& trigger = g_BtlPads[0].m_Trigger[0];
    const u32 keptTrigger = trigger;
    trigger &= ~(BTLPAD_A | BTLPAD_B);
    trigger |= (pad.m_Trigger & hid::PAD_A) != 0 ? BTLPAD_A : 0;
    trigger |= (pad.m_Trigger & hid::PAD_B) != 0 ? BTLPAD_B : 0;
    BTLUNIT* before = nullptr;
    if (Swap(unit, &before)) {
        BattleActionCommandGuardMain(ac);
        SwapBack(before);
    }
    trigger = keptTrigger;
    *GetPartnerGuard() = kept;
}

void Finish(bool isLost) {
    if (const BTLUNIT* luigi = GetLuigi()) {
        Keep(HP_WORD, std::max<s32>(luigi->m_Hp, 1), luigi->m_MaxHp);
        if (!s_Battle.isPartner) {
            Keep(FP_WORD, luigi->m_Fp, luigi->m_MaxFp);
        }
        // Mario was down and Luigi won or ran away: he gets up again.
        if (!isLost && pouch::g_PouchData->hp < 1) {
            pouch::g_PouchData->hp = 1;
        }
    }
    s_Battle = Battle();
}

namespace {

// ---------------------------------------------------------------------------------------------------------------------
// The field: a figure that walks where Mario has walked
// ---------------------------------------------------------------------------------------------------------------------

const size_t STEPS_BEHIND = 14;   // of Mario's steps, one for each frame that he moves
const f32 STEP_LEAST = 0.02f;     // less is standing still
const f32 PART_LEAST = 0.0005f;   // of a moving platform: less is the rounding of its matrix
const f32 STEP_MOST = 8.0f;       // more is no step: a scene or a pipe has moved him
const int TRY_FRAMES = 60;        // a figure that hasn't come by then won't on this map
const char WAIT_POSE[] = "N_WaitA2", RUN_POSE[] = "N_RunA2", JUMP_POSE[] = "N_JumpA2";
// As player 2 walks him: the lengths of one frame, about as fast as Mario runs.
const f32 WALK_SPEED = 0.24f, HOP_SPEED = 0.42f, FALL_SPEED = 0.028f, STEP_UP = 1.2f, WALL_AWAY = 0.9f, BODY = 1.5f;
const f32 FALL_DEEPEST = 40.0f;   // no floor so far below: he doesn't step off
const f32 LEFT_BEHIND = 45.0f;    // from Mario: he comes after him again
const int IDLE_FRAMES = 150;      // player 2's hands off for so long: he follows Mario again
const int TUCK_FRAMES = 20;       // Mario hidden for longer than he blinks when he is hurt
const int AWAY_FRAMES = 10;       // Mario held where there is no floor: out of the room
const int CARRIED_FRAMES = 6;     // Mario carried up or down by a scene: a lift, which Luigi isn't on
const f32 BOUNCE_SPEED = 0.6f * HOP_SPEED, HEAD = 3.6f;
const f32 HAMMER_AHEAD = 2.6f;    // from him to where the hammer comes down

// Paper Mario 64's Spin Dash is his as well (features/spin_dash; Paper Cut's brothers_pc.c), by parts of the run and frames of 1/30 s.
struct Spin {
    int frames, fullSpeedFrames;
    f32 fullSpeed, slowing;
};
const Spin PLAIN_SPIN = {24, 16, 2.0f, 0.5f}, SPEEDY_SPIN = {29, 21, 2.7f, 0.9f};
const f32 SPIN_TURN = 40.0f, SPIN_LAST_SPEED = 0.1f;  // degrees in a frame
const int SPIN_WALL_FRAMES = 10, SPIN_REST_FRAMES = 6;

struct Step {
    f32 x, y, z, direction;
};

struct Figure {
    npc::NpcHandle handle;
    std::string map;       // where one was asked for
    int waitFrames = 0;
    bool isHidden = false;
    bool hasCome = false;  // since this was asked for
    int restFrames = 0;
    std::deque<Step> steps;
    bool isWalked = false;  // player 2 walks him; else he follows Mario
    math::Vec3 place{0.0f, 0.0f, 0.0f};
    f32 rise = 0.0f, direction = 90.0f;
    bool stands = true;
    bool hasHitHead = false;  // in this jump
    int swing = 0;            // the frame of his hammer's swing, 0: none
    bool isShownSwing = false;
    int spin = 0;             // the frame of his Spin Dash, 0: none
    int spinHeld = 0, spinRest = 0;  // frames at a wall, and before the next one
    math::Vec3 spinWay{0.0f, 0.0f, 0.0f};
    f32 spinAngle = 0.0f;
    bool wasSpinHeld = false;  // its button
    bool isBeside = false;    // Mario stands, and he has a place of his own next to him
    math::Vec3 besidePlace{0.0f, 0.0f, 0.0f};
    bool isStorys = false;    // the story's own Luigi, who goes with Mario
    math::Vec3 home{0.0f, 0.0f, 0.0f};  // where that one stood
    int idleFrames = 0;       // since player 2 last did something with him
    int hiddenFrames = 0, awayFrames = 0, carriedFrames = 0;  // of Mario
    f32 marioHeight = 0.0f;
};

Figure& GetFigure() {
    static Figure* figure = new Figure;
    return *figure;
}

void AskForFigure() {
    as::ContextHandle context = as::g_Manager->createNamedContext("brothers_figure", as::ScriptHandle(), "void brothers::MakeFigure()", 0, 0,
                                                                  as::CONTEXT_MAIN_THREAD);
    if (context.get() != nullptr) {
        as::g_Manager->executeContext(context);
    } else {
        fprintf(stderr, "[brothers] no script for the figure\n");
    }
}

void TakeFigure(npc::NpcHandle handle) {
    as::Context::current()->done();
    GetFigure().handle = handle;
    GetFigure().steps.clear();
    GetFigure().hasCome = true;
}

void SetPose(npc::Npc* figure, const char* pose) {
    figure->changeAnime(pose, 0, 4.0f, false, false);  // 1: it plays already
}

}  // namespace

bool FindFloor(const math::Vec3& place, f32 deep, f32* floor) {
    const math::Vec3 from(place.get_x(), place.get_y() + STEP_UP, place.get_z());
    CollisionResult result;
    if (!g_CollisionScene->checkSegment(&result, CollisionSegment(from, math::Vec3(from.get_x(), place.get_y() - deep, from.get_z())), nullptr, 0)) {
        return false;
    }
    *floor = result.m_Hit.m_Pos.get_y();
    return true;
}

math::Vec3 GetFloorMove(const math::Vec3& place) {
    const math::Vec3 none(0.0f, 0.0f, 0.0f);
    const math::Vec3 up(0.0f, STEP_UP, 0.0f);
    CollisionResult result;
    if (!g_CollisionScene->checkSegment(&result, CollisionSegment(place + up, place - up), nullptr, 0)) {
        return none;
    }
    const s16 index = static_cast<s16>(result.m_Hit.m_Mesh);
    const collision::hit::CheckCTree* const tree = g_CollisionScene->m_Scene->m_Tree.get();
    if (index < 0 || tree == nullptr) {
        return none;  // the ground of the map itself
    }
    // The game keeps a part's last move only while it moves its people, before this: so it is where the part was in the frame before.
    struct Part {
        u32 frame = 0;
        math::Mtx43 before, now;
    };
    static std::map<s16, Part> s_Parts;
    Part& part = s_Parts[index];
    if (const u32 frame = sys::g_Counter; part.frame != frame) {
        const CMeshWiiU* const mesh = tree->m_MeshData->m_Scene->GetMesh(index);
        math::Mtx43 now = mesh->m_Matrix;
        now.set_axis_w(mesh->m_Origin);
        part.before = part.frame + 1 == frame ? part.now : now;
        part.now = now;
        part.frame = frame;
    }
    math::Mtx43 toPart = part.before;
    toPart.Inverse();
    math::Vec3 onPart;
    onPart = toPart.Transform(place);
    math::Vec3 after;
    after = part.now.Transform(onPart);
    const math::Vec3 move = after - place;
    const f32 length = move.Length();
    return length > PART_LEAST && length < STEP_MOST ? move : none;
}

const f32 BESIDE = 4.4f, BESIDE_DEPTH = 0.8f, BESIDE_BEHIND = -3.0f;  // from Mario
const f32 CLEAR = 3.0f;                        // from the people there
const f32 ROUND = 3.0f;                        // he walks round Mario, not through him
const int BESIDE_FRAMES = 15;                  // so long Mario stands first

bool CanStep(const math::Vec3& place, const math::Vec3& step) {
    const f32 length = step.Length();
    const math::Vec3 ahead = step * ((length + WALL_AWAY) / length);
    const math::Vec3 body(place.get_x(), place.get_y() + BODY, place.get_z());
    CollisionResult wall;
    f32 floor;
    return !g_CollisionScene->checkSegment(&wall, CollisionSegment(body, body + ahead), nullptr, 0) &&
           FindFloor(place + step, FALL_DEEPEST, &floor);
}

namespace {

/** Whether nobody of the room stands at `place`. */
bool IsClear(const npc::Npc* figure, const math::Vec3& place) {
    for (wld::chr::Chr& chr : npc::g_Manager->m_ChrList) {
        const math::Vec3 way = chr.m_Position - place;
        if (&chr != figure && chr.isVisible() && fabsf(way.get_y()) < BODY * 2.0f && hypotf(way.get_x(), way.get_z()) < CLEAR) {
            return false;
        }
    }
    return true;
}

/**
 * While Mario stands, Luigi walks to a place of his own beside him, across from the partner and clear of the people there, and stays
 * there, in a scene too. False: Mario doesn't stand, or there is no room.
 */
bool StandBeside(npc::Npc* figure, const math::Vec3& mario) {
    Figure& state = GetFigure();
    if (state.restFrames < BESIDE_FRAMES) {
        return state.isBeside;
    }
    if (!state.isBeside) {
        wld::chr::Chr* const partner = wld::fld::party::g_Manager != nullptr ? wld::fld::party::g_Manager->m_Following : nullptr;
        const bool isPartnerRight = partner != nullptr && partner->isVisible() && partner->m_Position.get_x() > mario.get_x();
        f32 floor = 0.0f;
        const f32 side = isPartnerRight ? -BESIDE : BESIDE;
        for (const math::Vec3& step : {math::Vec3(side, 0.0f, BESIDE_DEPTH), math::Vec3(side, 0.0f, BESIDE_BEHIND), math::Vec3(-side, 0.0f, BESIDE_DEPTH),
                                       math::Vec3(-side, 0.0f, BESIDE_BEHIND), math::Vec3(2.0f * side, 0.0f, BESIDE_DEPTH)}) {
            if (CanStep(mario, step) && FindFloor(mario + step, STEP_UP, &floor) && IsClear(figure, mario + step)) {
                state.isBeside = true;
                state.besidePlace = mario + step;
                state.place = figure->m_Position;
                break;
            }
        }
        if (!state.isBeside) {
            return false;
        }
    }
    math::Vec3 way(state.besidePlace.get_x() - state.place.get_x(), 0.0f, state.besidePlace.get_z() - state.place.get_z());
    f32 left = way.Length();
    const bool isThere = left <= WALK_SPEED;
    const math::Vec3 apart(state.place.get_x() - mario.get_x(), 0.0f, state.place.get_z() - mario.get_z());
    if (!isThere && apart.Length() < ROUND && apart.get_x() * way.get_x() < 0.0f) {
        // Mario is in the way: past him on the side of the depth where he is already.
        way.set_z(way.get_z() + (apart.get_z() < 0.0f ? -left : left));
        left = way.Length();
    }
    state.place = state.place + (isThere ? way : way * (WALK_SPEED / left));
    f32 floor = state.place.get_y();
    if (FindFloor(state.place, STEP_UP, &floor)) {
        state.place.set_y(floor);
    }
    figure->setPos(state.place.get_x(), state.place.get_y(), state.place.get_z());
    if (!isThere && fabsf(way.get_x()) > 0.1f) {
        figure->m_Dir = way.get_x() > 0.0f ? 90.0f : 270.0f;
    }
    figure->applyDir(false, false);
    SetPose(figure, isThere ? WAIT_POSE : RUN_POSE);
    return true;
}

/** Mario goes on: from his own place Luigi runs to where Mario stood, and after him. */
void LeaveBeside(const Step& mario) {
    Figure& state = GetFigure();
    state.isBeside = false;
    state.steps.clear();
    const math::Vec3 way = math::Vec3(mario.x, mario.y, mario.z) - state.place;
    const int count = std::max(static_cast<int>(way.Length() / WALK_SPEED), 1);
    for (int i = 0; i < count; i++) {
        const math::Vec3 at = state.place + way * (static_cast<f32>(i) / static_cast<f32>(count));
        state.steps.push_back({at.get_x(), at.get_y(), at.get_z(), way.get_x() > 0.0f ? 90.0f : 270.0f});
    }
    // (from farther away he has more steps to go than he keeps behind Mario, and catches up: UpdateFigure)
}

/** On a platform that takes Mario along, what lies on it goes along too: Mario's steps, which Luigi takes after him, and Luigi's own place. */
void RideAlong(const math::Vec3& mario) {
    if (GetFloorMove(mario).Length() == 0.0f) {
        return;
    }
    Figure& state = GetFigure();
    for (Step& step : state.steps) {
        const math::Vec3 move = GetFloorMove(math::Vec3(step.x, step.y, step.z));
        step.x += move.get_x();
        step.y += move.get_y();
        step.z += move.get_z();
    }
    if (state.isBeside) {
        const math::Vec3 move = GetFloorMove(state.place);
        state.place = state.place + move;
        state.besidePlace = state.besidePlace + move;
    }
}

/** As npc::Delete: the manager takes him away when nothing draws or moves him. Taken away here, he left the next room change a model without memory. */
void PutAway(npc::Npc* figure) {
    figure->hide();
    figure->m_ModelLoads.m_Model.get()->m_Visible = false;
    figure->m_StatusFlags |= wld::chr::STATUS_REMOVABLE;
    figure->m_ExistState = wld::chr::EXIST_STATE_REMOVED;
}

/**
 * Between the chapters the story's Luigi stands about in Rogueport and tells of his adventure. There is only one Luigi: that one goes
 * with Mario then, and Mario hears the stories from him as always.
 */
void TakeStorys(npc::Npc* own) {
    Figure& state = GetFigure();
    if (npc::Npc* const figure = state.handle.get()) {
        PutAway(figure);
    }
    state = Figure();
    state.map = pouch::g_PouchData->mapName;
    state.handle = npc::NpcHandle(own);
    state.isStorys = true;
    state.home = own->m_Position;
    fprintf(stderr, "[brothers] the story's Luigi goes with Mario\n");
}

/** One frame of the hammer's swing. */
void UpdateSwing(npc::Npc* figure) {
    Figure& state = GetFigure();
    state.isShownSwing = ShowSwing(figure, state.swing);
    if (state.swing == SWING_HIT) {
        const f32 side = state.direction < 180.0f ? 1.0f : -1.0f;
        const bool isHit = coop::Strike(1, coop::BLOW_HAMMER, state.place + math::Vec3(side * HAMMER_AHEAD, 0.0f, 0.0f));
        const wld::fld::player::Player* const mario = coop::GetMario();
        if (mario != nullptr) {
            snd::se::PlayPos("brothers_luigi", (std::string(mario->m_HammerSELabel) + "_Stone").c_str(), state.place.get_x(), state.place.get_y(),
                             state.place.get_z(), snd::Fade(0.0f), 0.0f, isHit ? 1.0f : 0.7f);
        }
    }
    if (++state.swing > SWING_FRAMES) {
        EndSwing(figure);
        state.swing = 0;
        figure->changeAnime(WAIT_POSE, 0, 4.0f, true, false);
    }
}

void EndSpin(npc::Npc* figure) {
    Figure& state = GetFigure();
    if (state.spin != 0) {
        figure->m_2ndRot = math::Vec3(0.0f, 0.0f, 0.0f);
        state.spin = 0;
        state.spinRest = SPIN_REST_FRAMES;
    }
}

/** Begins, goes on with or ends his spin; `way` is where he goes in this frame, by parts of the run. */
void UpdateSpin(npc::Npc* figure, bool canStart, math::Vec3* way) {
    Figure& state = GetFigure();
    const bool isHeld = portBindingsHeldOn(PORT_BIND_SPIN_DASH, 1) != 0 || (coop::GetPlayerPad(1).m_Hold & hid::PAD_L) != 0;
    const bool isAsked = isHeld && !state.wasSpinHeld;
    state.wasSpinHeld = isHeld;
    state.spinRest = std::max(state.spinRest - 1, 0);
    if (state.spin == 0) {
        if (!isAsked || !canStart || state.spinRest != 0 || linked::GetSetting("pm64_spin", 0, 0, 1) == 0) {
            return;
        }
        state.spinWay = way->Length() > 0.0f ? *way * (1.0f / way->Length()) : math::Vec3(0.0f, 0.0f, 0.0f);
        state.spinAngle = 0.0f;
        state.spinHeld = 0;
        snd::se::PlayPos("brothers_luigi", "SE_MAR_KururinJump", state.place.get_x(), state.place.get_y(), state.place.get_z(), snd::Fade(0.0f), 0.0f, 1.0f);
        fprintf(stderr, "[brothers] Luigi spins\n");
    }
    const Spin& shape = linked::HasSpeedySpin() ? SPEEDY_SPIN : PLAIN_SPIN;
    state.spin++;
    const f32 before = state.spinAngle;
    state.spinAngle += SPIN_TURN;
    const bool isOver = state.spin > shape.frames || state.spinHeld >= SPIN_WALL_FRAMES;
    if (!state.stands || (isOver && floorf(state.spinAngle / 360.0f) > floorf(before / 360.0f))) {
        EndSpin(figure);
        return;
    }
    const f32 slower = static_cast<f32>(std::max(state.spin - shape.fullSpeedFrames, 0)) * shape.slowing;
    *way = state.spinWay * std::max(shape.fullSpeed - slower, SPIN_LAST_SPEED);
    figure->m_2ndRot = math::Vec3(0.0f, (state.direction < 180.0f ? -1.0f : 1.0f) * fmodf(state.spinAngle, 360.0f), 0.0f);
}

/**
 * Player 2 walks Luigi. The stick walks him; A jumps, or talks to whoever is in front of him and opens what is; B swings his hammer; Y
 * sends him back to Mario's side. False: nobody walks him.
 */
bool WalkFigure(npc::Npc* figure, const math::Vec3& mario) {
    Figure& state = GetFigure();
    const bool canWalk = coop::IsPlaying(1) && coop::IsFieldFree() && !state.isHidden && !portSettingsIsOpen();
    if (!coop::IsPlaying(1)) {
        state.isWalked = false;
        if (state.swing != 0) {
            EndSwing(figure);
            state.swing = 0;
        }
        EndSpin(figure);
        return false;
    }
    const u32 pressed = canWalk ? coop::GetPlayerPad(1).m_Trigger : 0;
    math::Vec3 way = canWalk ? coop::GetStickWay(1, state.isWalked ? state.place : figure->m_Position) : math::Vec3(0.0f, 0.0f, 0.0f);
    if (!state.isWalked && (way.Length() > 0.0f || (pressed & (hid::PAD_A | hid::PAD_B)) != 0)) {
        state.isWalked = true;
        state.place = figure->m_Position;
        state.rise = 0.0f;
        state.direction = figure->m_Dir;
    }
    const bool isIdle = canWalk && way.Length() == 0.0f && coop::GetPlayerPad(1).m_Hold == 0 && state.swing == 0 && state.stands;
    state.idleFrames = isIdle ? state.idleFrames + 1 : canWalk ? 0 : state.idleFrames;
    const math::Vec3 apart = state.place - mario;
    if (state.isWalked && state.idleFrames >= IDLE_FRAMES && !split::LetsRoam()) {
        // Left alone he goes after Mario by himself; from behind a wall he is put at his side.
        const math::Vec3 up(0.0f, BODY, 0.0f);
        CollisionResult wall;
        state.isWalked = false;
        state.steps.clear();
        if (!g_CollisionScene->checkSegment(&wall, CollisionSegment(state.place + up, mario + up), nullptr, 0)) {
            LeaveBeside({mario.get_x(), mario.get_y(), mario.get_z(), state.direction});
        }
    }
    if (state.isWalked && state.swing == 0 && ((pressed & hid::PAD_Y) != 0 || (canWalk && (hid::g_Manager->m_PadTrigger & hid::PAD_Y) != 0) || apart.Length() > LEFT_BEHIND)) {
        state.isWalked = false;
        state.steps.clear();
    }
    if (!state.isWalked) {
        EndSpin(figure);
        return false;
    }
    UpdateSpin(figure, canWalk && state.stands && state.swing == 0 && state.rise <= 0.0f, &way);
    bool isMoving = false;
    if (way.Length() > 0.0f && state.swing == 0) {
        const math::Vec3 step = way * (WALK_SPEED * (state.stands ? portWalkBoostFor(1) : 1.0f));
        const math::Vec3 along[] = {step, math::Vec3(step.get_x(), 0.0f, 0.0f), math::Vec3(0.0f, 0.0f, step.get_z())};
        for (const math::Vec3& part : along) {
            if (part.Length() > 0.01f && CanStep(state.place, part)) {
                state.place = state.place + part;
                isMoving = true;
                break;
            }
        }
        if (fabsf(way.get_x()) > 0.1f) {
            state.direction = way.get_x() > 0.0f ? 90.0f : 270.0f;
        }
    }
    state.spinHeld = state.spin != 0 && state.spinWay.Length() > 0.0f && !isMoving ? state.spinHeld + 1 : 0;
    if (state.stands) {
        state.place = state.place + GetFloorMove(state.place);
    }
    f32 floor = state.place.get_y();
    const bool hasFloor = FindFloor(state.place, FALL_DEEPEST, &floor);
    const bool stands = state.rise <= 0.0f && hasFloor && state.place.get_y() <= floor + 0.15f + std::max(-state.rise, 0.0f);
    state.stands = stands;
    if (stands) {
        state.hasHitHead = false;
        state.rise = 0.0f;
        if ((pressed & (hid::PAD_A | hid::PAD_B)) != 0) {
            EndSpin(figure);
        }
        if ((pressed & hid::PAD_B) != 0 && state.swing == 0) {
            state.swing = 1;
        } else if ((pressed & hid::PAD_A) != 0 && state.swing == 0) {
            figure->m_Position = state.place;
            figure->m_Dir = state.direction;
            if (!coop::Talk(1, true) && !coop::Strike(1, coop::BLOW_FRONT, state.place + math::Vec3(state.direction < 180.0f ? 1.5f : -1.5f, 0.0f, 0.0f))) {
                state.rise = HOP_SPEED;
                snd::se::PlayPos("brothers_luigi", "SE_LUG_Jump_Stone", state.place.get_x(), state.place.get_y(), state.place.get_z(), snd::Fade(0.0f),
                                 0.0f, 1.0f);
            }
        }
        state.place.set_y(floor + state.rise);
    } else if (canWalk && hasFloor) {
        // A block over his head is hit as Mario's head hits it, and stops him.
        if (state.rise > 0.0f && !state.hasHitHead && coop::Strike(1, coop::BLOW_BELOW, state.place + math::Vec3(0.0f, HEAD, 0.0f))) {
            state.hasHitHead = true;
            state.rise = 0.0f;
        }
        state.rise -= FALL_SPEED;
        state.place.set_y(std::max(state.place.get_y() + state.rise, floor));
    }
    figure->setPos(state.place.get_x(), state.place.get_y(), state.place.get_z());
    figure->m_Dir = state.direction;
    figure->applyDir(false, false);
    if (state.swing != 0) {
        UpdateSwing(figure);
    }
    if (state.swing == 0 || !state.isShownSwing) {
        SetPose(figure, !stands || state.spin != 0 ? JUMP_POSE : isMoving ? RUN_POSE : WAIT_POSE);
    }
    return true;
}

/** Whether Mario does what Luigi can't follow him into: a paper form, a pipe, a ride, a place out of the room, a lift. */
bool IsMarioAway(wld::fld::player::Player& mario) {
    Figure& state = GetFigure();
    const math::Vec3& place = mario.m_Position;
    const f32 rise = fabsf(place.get_y() - state.marioHeight);
    f32 floor;
    state.marioHeight = place.get_y();
    state.hiddenFrames = mario.isVisible() ? 0 : state.hiddenFrames + 1;
    state.awayFrames = features::IsFieldFree() || FindFloor(place, FALL_DEEPEST, &floor) ? 0 : state.awayFrames + 1;
    state.carriedFrames = !features::IsFieldFree() && rise > STEP_LEAST && mario.isGrounded() ? state.carriedFrames + 1 : 0;
    if (state.hiddenFrames >= TUCK_FRAMES || state.awayFrames >= AWAY_FRAMES || state.carriedFrames >= CARRIED_FRAMES || mario.isYoshiRide()) {
        return true;
    }
    for (const s32 type : {wld::chr::PERA_DUCT, wld::chr::PERA_BACKGROUND, wld::chr::PERA_SLIT, wld::chr::PERA_ROLL, wld::chr::PERA_SHIP, wld::chr::PERA_DOT}) {
        if (mario.isPeraType(type)) {
            return true;
        }
    }
    const wld::fld::party::Party* const partner = wld::fld::party::g_Manager != nullptr ? wld::fld::party::g_Manager->m_Following : nullptr;
    const bool isInShadow = partner != nullptr && partner->m_Action.get() && pouch::g_PouchData->followingParty == pouch::PARTY_VIVIAN;
    return isInShadow || mario.isPlaneMode() || mario.isModeChange();
}

// Luigi in the partner's place: the partner walks unseen, and comes out in his place while it is needed.
const int PICK_FRAMES = 240;    // just picked: out for so long
const int LINGER_FRAMES = 150;  // after its move, or a scene that moved it

struct Partner {
    wld::fld::party::Party* seen = nullptr;  // only to be compared
    int outFrames = 0;
    bool isHidden = false;  // by this file
    math::Vec3 place{0.0f, 0.0f, 0.0f};
};
Partner s_Partner;

bool IsPartnerOut() { return s_Partner.outFrames > 0; }

void UpdatePartner() {
    if (!features::IsInGame() || pce_IsBattleOn() || wld::fld::party::g_Manager == nullptr || coop::IsTrading()) {
        return;  // (somebody else's companion is the partner for a move of its own)
    }
    wld::fld::party::Party* const partner = wld::fld::party::g_Manager->m_Following;
    const bool isOn = GetMode() == MODE_PARTNERS_PLACE && partner != nullptr && coop::GetMario() != nullptr && GetFigure().handle.get() != nullptr &&
                      pouch::g_PouchData->side == pouch::SIDE_MARIO;
    if (partner != s_Partner.seen) {
        // Another partner, whose figure nobody has hidden. The first one of a room isn't a choice of the player's.
        static s32 s_Id = 0;
        const s32 id = pouch::g_PouchData->followingParty;
        s_Partner = Partner();
        s_Partner.seen = partner;
        s_Partner.outFrames = isOn && s_Id != 0 && id != s_Id ? PICK_FRAMES : 0;
        s_Id = id;
    }
    if (!isOn) {
        if (s_Partner.isHidden && partner != nullptr) {
            partner->show();
        }
        s_Partner.isHidden = false;
        s_Partner.outFrames = 0;
        return;
    }
    const math::Vec3 way = partner->m_Position - s_Partner.place;
    s_Partner.place = partner->m_Position;
    // A scene that moves it wants it seen; one that is only about Mario doesn't.
    const bool isMoved = !features::IsFieldFree() && !coop::IsTalking() && way.Length() > STEP_LEAST && way.Length() < STEP_MOST;
    // (the game lets only a partner who is seen begin)
    const bool isAsked = features::IsFieldFree() && (hid::g_Manager->m_PadTrigger & hid::PAD_X) != 0;
    if (partner->m_Action.get() || isMoved || isAsked || (s_Partner.outFrames > 0 && coop::IsPartnerTelling())) {
        if (s_Partner.outFrames == 0) {
            fprintf(stderr, "[brothers] the partner is needed: out in Luigi's place\n");
        }
        s_Partner.outFrames = std::max(s_Partner.outFrames, LINGER_FRAMES);
    } else if (s_Partner.outFrames > 0 && features::IsFieldFree() && --s_Partner.outFrames == 0) {
        fprintf(stderr, "[brothers] Luigi is the partner again\n");
    }
    if (s_Partner.outFrames > 0 && s_Partner.isHidden) {
        partner->show();
        s_Partner.isHidden = false;
    } else if (s_Partner.outFrames == 0 && partner->isVisible()) {
        partner->hide();
        s_Partner.isHidden = true;
    }
}

void UpdateFigure() {
    Figure& state = GetFigure();
    if (!features::IsInGame() || pce_IsBattleOn()) {
        return;
    }
    npc::Npc* figure = state.handle.get();
    const bool isOn = GetMode() != MODE_OFF && pouch::g_PouchData->side == pouch::SIDE_MARIO;
    wld::fld::player::Player* mario = coop::GetMario();
    if (!isOn || mario == nullptr) {
        if (figure != nullptr && features::IsFieldFree() && !coop::IsGrabbing()) {
            if (state.isStorys) {
                figure->show();
                figure->setPos(state.home.get_x(), state.home.get_y(), state.home.get_z());
                figure->changeAnime(WAIT_POSE, 0, 4.0f, false, false);
            } else {
                PutAway(figure);
            }
            state = Figure();
        }
        return;
    }
    npc::Npc* const own = npc::g_Manager->find("ルイージ");
    if (own != nullptr && own != figure && own->isVisible() && features::IsFieldFree() && std::string(pouch::g_PouchData->mapName.c_str()).compare(0, 4, "gor_") == 0) {
        TakeStorys(own);
        return;
    }
    if (figure == nullptr) {
        // (the same room again, after a file was loaded: he comes to Mario, not to where he was left before)
        if (state.map != pouch::g_PouchData->mapName || state.hasCome) {
            state = Figure();
            state.map = pouch::g_PouchData->mapName;
        }
        if (features::IsFieldFree() && ++state.waitFrames == TRY_FRAMES / 2) {
            AskForFigure();
        }
        return;
    }
    // Out of sight where a scene has a Luigi of its own, and while Mario does what he can't follow him into.
    const bool isDouble = own != nullptr && own != figure && own->isVisible();
    const bool isMarioAway = IsMarioAway(*mario);
    const bool shows = !isDouble && !isMarioAway && !IsPartnerOut();
    state.waitFrames = shows ? 0 : state.waitFrames + 1;
    if (state.isStorys && !features::IsFieldFree() && !isMarioAway) {
        if (state.isHidden) {
            figure->show();
            state.isHidden = false;
        }
        state.steps.clear();  // a scene or his own talk: the story places him
        state.isBeside = false;
        return;
    }
    const bool hides = state.waitFrames > 0;
    if (hides != state.isHidden) {
        state.isHidden = hides;
        if (hides) {
            figure->hide();
        } else {
            figure->show();
            state.steps.clear();
        }
    }
    const math::Vec3& place = mario->m_Position;
    if (WalkFigure(figure, place)) {
        state.isBeside = false;
        return;
    }
    RideAlong(place);
    const Step now = {place.get_x(), place.get_y(), place.get_z(), mario->m_Dir};
    if (state.steps.empty()) {
        state.steps.push_back(now);
        figure->setPos(now.x, now.y, now.z);
    }
    const Step& last = state.steps.back();
    const f32 way = sqrtf((now.x - last.x) * (now.x - last.x) + (now.y - last.y) * (now.y - last.y) + (now.z - last.z) * (now.z - last.z));
    if (way > STEP_MOST) {
        state.steps.clear();
        state.isBeside = false;  // he is with Mario at once, not where he stood beside him before
        return;
    }
    if (way > STEP_LEAST) {
        if (state.isBeside) {
            LeaveBeside(last);
        }
        state.steps.push_back(now);
        state.restFrames = 0;
    } else {
        state.restFrames++;
    }
    for (int i = 0; i < 2 && state.steps.size() > (i == 0 ? STEPS_BEHIND : 2 * STEPS_BEHIND); i++) {
        state.steps.pop_front();  // two in a frame when he has fallen behind
    }
    // Mario was up in the air (Koops had thrown him) and stands again: nobody stays up there after him.
    if (state.restFrames > 0 && state.steps.size() > 1 && state.steps.front().y > now.y + STEP_LEAST) {
        state.steps.pop_front();
    }
    if (StandBeside(figure, place)) {
        return;
    }
    // The game places its figures by themselves every frame, so his place is said anew in each.
    const Step& step = state.steps.front();
    figure->setPos(step.x, step.y, step.z);
    figure->m_Dir = step.direction;
    figure->applyDir(false, false);
    SetPose(figure, state.steps.size() > STEPS_BEHIND || (state.restFrames < 2 && state.steps.size() >= STEPS_BEHIND) ? RUN_POSE : WAIT_POSE);
}

s32 s_Hp = -1, s_Fp = -1;  // Mario's in the last frame, -1: none known
bool s_IsLoaded = false;   // a file has been loaded: Luigi is as good as new

/** What heals Mario on the field heals him as well: what no place of the game tells (Heal) is seen by Mario's numbers. */
void UpdateRest() {
    const pouch::PouchData* pouch = pouch::g_PouchData;
    if (s_IsLoaded && features::IsInGame()) {
        s_IsLoaded = false;
        pouch::g_Switch->setGsw(HP_WORD, 0);
        pouch::g_Switch->setGsw(FP_WORD, 0);
    }
    if (GetMode() == MODE_OFF || pouch == nullptr || !features::IsInGame() || pce_IsBattleOn()) {
        s_Hp = -1;
        return;
    }
    const struct {
        const char* word;
        s32 now, before, highest;
    } values[] = {{HP_WORD, pouch->hp, s_Hp, pouch->maxHp}, {FP_WORD, pouch->fp, s_Fp, pouch->maxFp}};
    for (const auto& value : values) {
        const s32 lost = pouch::g_Switch->getGsw(value.word);
        if (s_Hp >= 0 && value.now > value.before && lost > 0) {
            pouch::g_Switch->setGsw(value.word, value.now >= value.highest ? 0 : std::max(lost - (value.now - value.before), 0));
        }
    }
    s_Hp = pouch->hp;
    s_Fp = pouch->fp;
}

}  // namespace

bool Bounce() {
    Figure& state = GetFigure();
    if (!state.isWalked || state.stands || state.rise >= 0.0f) {
        return false;
    }
    state.rise = BOUNCE_SPEED;
    return true;
}

bool SendPartnerBack() {
    if (GetMode() != MODE_PARTNERS_PLACE || s_Partner.outFrames == 0 || s_Partner.seen == nullptr || s_Partner.seen->m_Action.get()) {
        return false;
    }
    s_Partner.outFrames = 0;
    return true;
}

void Heal(s32 hp, s32 fp) {
    if (GetMode() == MODE_OFF || pce_IsBattleOn()) {
        return;
    }
    const struct {
        const char* word;
        s32 amount;
    } values[] = {{HP_WORD, hp}, {FP_WORD, fp}};
    for (const auto& value : values) {
        const s32 lost = pouch::g_Switch->getGsw(value.word);
        if (lost > 0 && value.amount > 0) {
            pouch::g_Switch->setGsw(value.word, std::max(lost - value.amount, 0));
            fprintf(stderr, "[brothers] healed with Mario: %s %d, was %d\n", value.word, static_cast<int>(std::max(lost - value.amount, 0)),
                    static_cast<int>(lost));
        }
    }
    s_Hp = pouch::g_PouchData->hp;  // UpdateRest doesn't give it again
    s_Fp = pouch::g_PouchData->fp;
}

wld::chr::Chr* GetFigureChr() { return GetFigure().handle.get(); }

bool GetFigure(f32 place[3]) {
    const Figure& figure = GetFigure();
    npc::Npc* luigi = figure.handle.get();
    if (luigi == nullptr || figure.isHidden) {
        return false;
    }
    if (place != nullptr) {
        place[0] = luigi->m_Position.get_x();
        place[1] = luigi->m_Position.get_y();
        place[2] = luigi->m_Position.get_z();
    }
    return true;
}

namespace {

features::EachFrame s_Frame([] {
    if (g_BattleWork != nullptr && g_BattleWork->m_Active && g_BattleWork->m_SeqStage == BATTLE_STAGE_END && GetLuigi() != nullptr) {
        SetActive(s_Battle.mario);  // the end of the battle is Mario's
    }
    UpdateRest();
    UpdatePartner();
    UpdateFigure();
});

as::RegisterNamespace s_Namespace("brothers");
as::RegisterGlobalFunction s_TakeFigure("brothers", asFUNCTION(TakeFigure), "void TakeFigure(npc::Handle figure)");

}  // namespace
}  // namespace brothers
}  // namespace pce

const char* pce_BrothersName(const wld::btl::unit::BTLUNIT* unit, const char* label) {
    return pce::brothers::IsLuigi(unit) || pce::versus::IsLuigi(unit) ? "glossary_chara_luigi" : label;
}

void pce_BrothersHeal(s32 hp, s32 fp) { pce::brothers::Heal(hp, fp); }

bool pce_BrothersFillPartnersPlace() { return pce::brothers::GetLuigi() != nullptr && pce::brothers::s_Battle.isPartner; }

bool pce_BrothersNeedHeartBlock() {
    using namespace pce::brothers;
    if (!IsOn() || (pouch::g_Switch->getGsw(HP_WORD) <= 0 && (IsPartner() || pouch::g_Switch->getGsw(FP_WORD) <= 0))) {
        return false;
    }
    const as::Context* const context = as::Context::current();
    const asIScriptFunction* const caller = context->m_ScriptContext != nullptr ? context->m_ScriptContext->GetFunction(0) : nullptr;
    return caller != nullptr && strcmp(caller->GetName(), "CheckMaxPowerNoAp") == 0;
}

void pce_BrothersFileLoaded() { pce::brothers::s_IsLoaded = true; }
