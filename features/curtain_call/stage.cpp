// The curtain call as Paper Cut has it (port/wrapped.h): a battle on the harbour's stage with its audience in which nobody has a
// turn. Mario bows, each of the cast walks on, bows and leaves, and in the end the partners bow with him. The battle ends
// interrupted: nothing is won or counted.
//
// A brings the next one on at once, B and Plus go to the end. A bow is the paper model's own tilt: few of the models have one.
#include "stage.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>

#include "framework/kit.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "game_ui/game_ui.h"
#include "hid/manager.h"
#include "mode_kit/kit.h"
#include "paper_cut/kit_window.h"
#include "port/tr.h"
#include "port/ui_kit.h"
#include "pouch/pouch.h"
#include "tool_kit/pad.h"
#include "wld/base/model.h"
#include "wld/btl/audience.h"
#include "wld/btl/battle.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/disp/constants.h"
#include "wld/btl/seq/constants.h"
#include "wld/btl/seq/steps.h"
#include "wld/btl/ui/ui.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/model.h"
#include "wld/btl/unit/parts.h"
#include "wld/btl/unit/unit_fix_data.h"
#include "wld/btl/work.h"
#include "wld/fld/npc/npc.h"
#include "wld/res/res.h"

namespace pce {
namespace curtain {
namespace {

using namespace wld::btl;
using math::Vec3;
namespace bui = wld::btl::ui;

const char STAGE[] = "gor_00_01_off_1";       // the harbour, as in the story's first battle
const char GROUP[] = "gor_curtain_call";       // the game loads the battles of the area that a name begins with
const f32 WING = 300.0f;                       // out of the picture
const f32 MARK_X = 25.0f, MARK_Z = 12.0f, MARIO_X = -60.0f;
const f32 WALK = 6.0f;
const int BOW_FRAMES = 40, STAND_FRAMES = 14;  // thirty a second
const f32 FULL_HOUSE = 200.0f;
const f32 TALLEST = 120.0f;                    // a boss comes down to this

const struct {
    const char* unit;
    f32 scale;
} BIG_ONES[] = {{"ENEMY_GESSO", 0.6f}, {"ENEMY_GONBABA", 0.45f}, {"ENEMY_BUNBABA", 0.45f}};  // (their numbers are those of the head)

enum State { STATE_OFF, STATE_GOING, STATE_BATTLE, STATE_ENDING };
State s_State = STATE_OFF;
bool s_IsShown = false, s_WasSeen = false;
std::vector<Performer> s_Cast;
data::BattleGroupData s_Group;
data::ENTRYUNIT s_Unit;

struct Actor {
    struct Part {
        unit::ModelHandle model;
        Vec3 offset;
        const data::BATTLEPOSE* poses = nullptr;
        bool isPlaced = false;
    };
    std::vector<Part> parts;
    f32 x = WING, z = MARK_Z, home = MARK_X, scale = 1.0f, tilt = 0.0f;
    int time = 0;            // since he is at his mark
    bool isThere = false, isLeaving = false, stays = false, isRight = false;
    int pose = POSETYPE_WALK;
    bool isNew = true;
};
std::vector<Actor> s_Actors;
size_t s_Next = 0;
int s_MarioFrames = 0, s_FinaleFrames = 0;
bool s_IsFinale = false;
u32 s_Pressed = 0, s_Held = 0;

tools::PadFilter s_Filter(tools::PAD_ORDER_REPLAY, [](tools::Pad* pad) {
    if (s_State == STATE_BATTLE) {
        s_Pressed |= pad->hold & ~s_Held;
        s_Held = pad->hold;
        *pad = tools::Pad();
    }
});

bool IsBattleThere() { return g_BattleWork != nullptr && g_BattleWork->m_Active; }

const data::UNITFIXDATA* FindUnit(const std::string& id) {
    const auto& units = data::g_UnitFixDataTable;
    const std::string param = id + "_BASIC_PARAM";
    for (s32 i = 0; i < units.m_Count; i++) {
        const data::UNITFIXDATA* const unit = units.m_SearchData[i].m_Data;
        if (unit != nullptr && unit->m_BasicParam != nullptr && param == unit->m_BasicParam) {
            return unit;
        }
    }
    return nullptr;
}

const char* FindPose(const data::BATTLEPOSE* poses, int type) {
    for (; poses != nullptr && poses->m_Type <= POSETYPE_DEFAULT; poses++) {
        if (poses->m_Type == type) {
            return poses->m_Pose;
        }
    }
    return nullptr;
}

bool Enter(const Performer& performer, f32 from, f32 home, f32 z) {
    const data::UNITFIXDATA* const fix = FindUnit(performer.unit);
    const data::UNITPARTSFIXDATA* const parts = fix != nullptr ? data::g_UnitPartsFixDataTable.Find(fix->m_Parts) : nullptr;
    if (parts == nullptr) {
        fprintf(stderr, "[curtain] nobody is called %s\n", performer.unit.c_str());
        return false;
    }
    Actor actor;
    actor.x = from;
    actor.home = home;
    actor.z = z;
    actor.isRight = home > from;
    if (const data::UNITDATA* const data = data::g_UnitDataTable.Find(fix->m_BasicParam)) {
        actor.scale = std::min(1.0f, TALLEST / static_cast<f32>(std::max({static_cast<int>(data->m_Height), static_cast<int>(data->m_Width), 1})));
    }
    for (const auto& big : BIG_ONES) {
        actor.scale = performer.unit == big.unit ? big.scale : actor.scale;
    }
    for (int i = 0; i < fix->m_PartsNum; i++) {
        // (what is there twice, as Grodus and those that circle him, is one here)
        if (parts[i].m_ModelName != nullptr &&
            std::any_of(parts, parts + i, [&](const auto& other) { return other.m_ModelName != nullptr && strcmp(other.m_ModelName, parts[i].m_ModelName) == 0; })) {
            continue;
        }
        if (parts[i].m_ModelName == nullptr || parts[i].m_PoseTable == nullptr || (parts[i].m_Attribute & unit::PARTSATTR_DispOff) != 0) {
            continue;
        }
        Actor::Part part;
        part.model = g_BattleWork->m_UnitModelManager->entry(nullptr, parts[i].m_ModelName);
        part.offset = parts[i].m_PosOffset;
        part.poses = data::g_PoseTable.Find(parts[i].m_PoseTable);
        actor.parts.push_back(part);
    }
    fprintf(stderr, "[curtain] %s, %d parts\n", performer.unit.c_str(), static_cast<int>(actor.parts.size()));
    s_Actors.push_back(actor);
    return true;
}

void Release(Actor& actor) {
    for (Actor::Part& part : actor.parts) {
        if (unit::Model* const model = part.model.get()) {
            model->remove();
        }
    }
    actor.parts.clear();
}
void ReleaseAll() {
    for (Actor& actor : s_Actors) {
        Release(actor);
    }
    s_Actors.clear();
}

void Cheer(bool isBig) {
    if (AudienceWork* const audience = g_BattleWork->m_Audience) {
        if (isBig) {
            audience->joyEnding(3);
        }
        audience->joy(80, 40, 0, 2);
    }
}

/** How far a bow is down after so many of its frames, 0 to 1. */
f32 GetBow(int frame) {
    if (frame < 0 || frame >= BOW_FRAMES) {
        return 0.0f;
    }
    const f32 t = static_cast<f32>(frame) / static_cast<f32>(BOW_FRAMES);
    return t < 0.3f ? sinf(t / 0.3f * 1.5707963f) : t < 0.65f ? 1.0f : cosf((t - 0.65f) / 0.35f * 1.5707963f);
}

void SetPose(Actor& actor, int pose) {
    actor.isNew = actor.isNew || actor.pose != pose;
    actor.pose = pose;
}

/** One frame of an actor. False: he has gone. */
bool Step(Actor& actor) {
    if (actor.isLeaving) {
        SetPose(actor, POSETYPE_WALK);
        actor.isRight = false;
        actor.tilt = 0.0f;
        actor.x -= WALK * 1.4f;
        actor.z = std::max(actor.z - 1.5f, -40.0f);  // (behind Mario)
        return actor.x > -WING;
    }
    if (!actor.isThere) {
        const f32 way = actor.home - actor.x;
        actor.x += std::clamp(way, -WALK, WALK);
        actor.isThere = fabsf(way) <= WALK;
        if (actor.isThere) {
            SetPose(actor, POSETYPE_NORMAL);
            actor.isRight = false;
        }
        return true;
    }
    if (actor.stays) {
        return true;
    }
    if (actor.time == STAND_FRAMES) {
        Cheer(false);
    }
    actor.tilt = GetBow(actor.time - STAND_FRAMES);
    if (++actor.time > 2 * STAND_FRAMES + BOW_FRAMES) {
        actor.isLeaving = true;
    }
    return true;
}

void Place(Actor& actor) {
    bool isPosed = actor.isNew;
    for (Actor::Part& part : actor.parts) {
        unit::Model* const model = part.model.get();
        if (model == nullptr || !model->m_StateReady) {
            isPosed = false;
            continue;
        }
        const char* pose = FindPose(part.poses, actor.pose);
        pose = pose != nullptr ? pose : FindPose(part.poses, POSETYPE_NORMAL);
        if (actor.isNew && pose != nullptr) {
            model->changeAnime(pose, 0, 0.0f, false, false);
        }
        const f32 side = actor.isRight ? 1.0f : -1.0f;
        model->show();
        model->m_Position = Vec3(actor.x + side * part.offset.get_x() * actor.scale, part.offset.get_y() * actor.scale, actor.z + part.offset.get_z()) * bui::g_DispScale;
        model->m_2ndRot = Vec3(32.0f * actor.tilt, 0.0f, 0.0f);
        model->m_Dir = (actor.isRight ? 90.0f : 270.0f) + (model->m_Direction.m_PeraType == wld::chr::PeraType_3D ? -90.0f : 0.0f);
        model->m_Scale = Vec3(actor.scale, actor.scale * (1.0f - 0.12f * actor.tilt), actor.scale);
        if (!part.isPlaced) {
            part.isPlaced = true;
            model->applyDir(true, false);
        }
    }
    actor.isNew = actor.isNew && !isPosed;
}

/** Mario stands beside the mark; the partner of the battle waits below, since each comes on as one of the cast. */
void PlaceHosts() {
    if (unit::BTLUNIT* const mario = g_BattleWork->getMario()) {
        mario->m_Position = mario->m_HomePosition = Vec3(MARIO_X, 0.0f, 0.0f);
    }
    if (unit::BTLUNIT* const partner = g_BattleWork->getParty()) {
        partner->m_Position = partner->m_HomePosition = Vec3(-190.0f, -1000.0f, -10.0f);
    }
}

/** Mario's own greeting, or how he stands. */
void SetMarioAnime(const char* anime) {
    unit::BTLUNIT* const mario = g_BattleWork->getMario();
    unit::Model* const model = mario != nullptr && mario->m_Parts != nullptr ? mario->m_Parts->m_Model.get() : nullptr;
    if (model == nullptr || !model->m_StateReady) {
        return;
    }
    const char* const pose = anime != nullptr ? anime : FindPose(mario->m_Parts->m_PoseTable, POSETYPE_NORMAL);
    if (pose != nullptr) {
        model->changeAnime(pose, 0, 0.0f, false, false);
    }
}

void ShowName(const std::string& name) {
    static game_ui::Plate* const s_Plate = new game_ui::Plate(game_ui::PLATE_NAME);  // (as long as the program runs)
    if (!name.empty()) {
        s_Plate->set(features::ToWide(name), 0.0f, 330.0f);
    }
}

void EndBattle() {
    ReleaseAll();
    modes::RunScript("mode_kit/figure.as", "mode_kit_figure::stop_music");
    s_IsShown = false;
    s_WasSeen = true;
    s_State = STATE_ENDING;
    g_BattleWork->m_BattleFlags |= BATTLEFLAG_INTERRUPT;
    g_BattleWork->m_SeqStage = BATTLE_STAGE_END;
    g_BattleWork->m_SeqEnd = BTLSEQ_END_START;
}

void BeginFinale() {
    s_IsFinale = true;
    s_FinaleFrames = 0;
    std::vector<const Performer*> partners;
    for (const Performer& performer : s_Cast) {
        if (performer.isPartner) {
            partners.push_back(&performer);
        }
    }
    // Half of them to each side of Mario, a little behind him.
    for (size_t i = 0; i < partners.size(); i++) {
        const f32 side = i % 2 == 0 ? 1.0f : -1.0f;
        if (Enter(*partners[i], side * WING, side * (45.0f + 42.0f * static_cast<f32>(i / 2)), i % 4 < 2 ? 4.0f : -14.0f)) {
            s_Actors.back().stays = true;
        }
    }
}

/** One frame of the show. */
void StepShow() {
    const bool isNext = (s_Pressed & hid::PAD_A) != 0, isSkipped = (s_Pressed & (hid::PAD_B | hid::PAD_START)) != 0;
    s_Pressed = 0;
    if (isSkipped) {
        EndBattle();
        return;
    }
    // Mario first.
    const int mario = s_MarioFrames++;
    if (mario == 20) {
        SetMarioAnime("よろしく");
        Cheer(true);
    } else if (mario == 85) {
        SetMarioAnime(nullptr);
    }
    if (mario < 100) {
        ShowName(portTrGame("Mario"));
        return;
    }
    if (!s_IsFinale) {
        if (isNext && !s_Actors.empty()) {
            s_Actors.back().isLeaving = true;
        }
        if (s_Actors.empty() || (s_Actors.back().isLeaving && s_Actors.back().x < -40.0f)) {
            while (s_Next < s_Cast.size() && !Enter(s_Cast[s_Next], WING, MARK_X, MARK_Z)) {
                s_Next++;
            }
            if (s_Next < s_Cast.size()) {
                s_Next++;
            } else if (s_Actors.empty()) {
                BeginFinale();
            }
        }
        if (!s_IsFinale && s_Next > 0 && !s_Actors.empty()) {
            ShowName(s_Cast[s_Next - 1].name);
        }
    } else if (std::all_of(s_Actors.begin(), s_Actors.end(), [](const Actor& actor) { return actor.isThere; })) {
        const int frame = s_FinaleFrames++;
        if (frame == 15) {
            SetMarioAnime("よろしく");
            Cheer(true);
        } else if (frame == 95) {
            SetMarioAnime(nullptr);
        }
        for (Actor& actor : s_Actors) {
            actor.tilt = GetBow(frame - 20);
        }
        if (frame > 150) {
            EndBattle();
            return;
        }
    }
    for (size_t i = 0; i < s_Actors.size();) {
        if (Step(s_Actors[i])) {
            Place(s_Actors[i++]);
        } else {
            Release(s_Actors[i]);
            s_Actors.erase(s_Actors.begin() + static_cast<ptrdiff_t>(i));
        }
    }
}

bool StepFrame() {
    if (s_State == STATE_OFF || s_State == STATE_GOING) {
        return false;
    }
    if (!features::IsModeOn() || !IsBattleThere()) {
        if (s_IsShown || !features::IsModeOn()) {  // (left from outside: the models went with the battle)
            s_Actors.clear();
            s_IsShown = false;
            s_State = STATE_OFF;
        }
        return false;
    }
    if (s_State != STATE_BATTLE) {
        return false;
    }
    if (g_BattleWork->m_SeqStage == BATTLE_STAGE_FIRST_ACT) {
        PlaceHosts();
    }
    if (g_BattleWork->m_SeqStage != BATTLE_STAGE_TURN) {
        return false;
    }
    if (!s_IsShown) {
        s_IsShown = true;
        s_Actors.clear();
        s_Next = 0;
        s_MarioFrames = 0;
        s_IsFinale = false;
        s_Pressed = 0;
        modes::RunScript("mode_kit/figure.as", "mode_kit_figure::show_music");
        fprintf(stderr, "[curtain] on stage, %d of the cast\n", static_cast<int>(s_Cast.size()));
    }
    PlaceHosts();
    if (g_BattleWork->m_StatusWindowSystem) {
        g_BattleWork->m_StatusWindowSystem = false;
        g_BattleWork->updateStatusWindow();
    }
    StepShow();
    return false;
}
paper_cut::KitWindow s_Window(StepFrame, [] {});

}  // namespace

void GoToStage(const std::vector<Performer>& cast) {
    s_Cast = cast;
    s_WasSeen = s_IsShown = false;
    s_State = STATE_GOING;
    pouch::g_PouchData->audienceCount = FULL_HOUSE;  // (the file has its own again after the mode)
}

bool LeaveStage() {
    s_Actors.clear();
    s_State = STATE_OFF;
    return s_WasSeen;
}

const data::BattleGroupData* FindGroup(const char* id) {
    if (s_State != STATE_GOING || strcmp(id, GROUP) != 0) {
        return nullptr;
    }
    wld::res::ResElf* const file = data::g_DisposRes.get() != nullptr ? data::g_DisposRes.getAs<wld::res::ResElf>() : nullptr;
    const auto* group = file != nullptr ? static_cast<const data::BattleGroupData*>(file->m_File->getSymbol("wld::btl::data::btlgrp_tbl")) : nullptr;
    while (group != nullptr && group->name != nullptr && strcmp(group->name, STAGE) != 0) {
        group++;
    }
    if (group == nullptr || group->name == nullptr) {
        fprintf(stderr, "[curtain] no battle is called %s\n", STAGE);
        return nullptr;
    }
    // A battle has to have an enemy: this one is far under the stage, and never has a turn.
    s_Unit = *reinterpret_cast<const data::ENTRYUNIT*>(group->units);
    s_Unit.m_Name = "クリボー";
    s_Unit.m_Alliance = unit::BTL_BELONG_MONSTER;
    s_Unit.m_AttackPhase = seq::UNITMOVEPHASE_MONSTER;
    s_Unit.m_Position = Vec3(90.0f, -1000.0f, 0.0f);
    s_Group = *group;
    s_Group.name = GROUP;
    s_Group.flags = 0;
    s_Group.setItem = "ITEM_NULL";
    s_Group.unitNum = 1;
    s_Group.units = reinterpret_cast<const data::BattleGroupData::Unit*>(&s_Unit);
    s_State = STATE_BATTLE;
    return &s_Group;
}

bool HoldsBattle() { return s_State == STATE_BATTLE; }

}  // namespace curtain
}  // namespace pce
