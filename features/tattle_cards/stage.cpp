// Tattle cards on the battle stage: the enemies of the cards walk on and fight there. The duel, its rules and its screen are Paper
// Cut's (extern/paper_cut, src/aurora/cards_stage_*.c, port/cards_stage.h); here is what they ask of this game: a battle whose
// units never get a turn, on the stage of the area where the strongest card lives, the enemies' models, and the pictures.
//
// Missing: the audience of the area and its things that fall; nothing of a stage moves in a duel in Paper Cut either.
#include "stage.h"

#include <dolphin/pad.h>
#include <math.h>
#include <string.h>

#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include "curtain_call/stage.h"
#include "encore/cards_stage.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "paper_cut/online_seats.h"
#include "gfx/anim/anim_set.h"
#include "gfx/models/default_obj.h"
#include "hud/hud.h"
#include "mode_kit/kit.h"
#include "paper_cut/characters_cards.h"
#include "paper_cut/kit_window.h"
#include "pce/touch.h"
#include "port/cards_journey.h"
#include "port/cards_stage.h"
#include "port/party.h"
#include "port/results.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "snd/manager.h"
#include "snd/snd.h"
#include "tool_kit/pad.h"
#include "ui/hud/monosiri.h"
#include "wld/base/model.h"
#include "wld/btl/audience.h"
#include "wld/btl/battle.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/disp/constants.h"
#include "wld/btl/effect.h"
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

extern "C" {
int portSettingsIsOpen(void);
void portCoopNotice(const char* english);
}

namespace pce {
namespace cards {
namespace {

using namespace wld::btl;
using math::Vec3;
namespace bui = wld::btl::ui;

const int TICKS = 2;  // the duel counts sixty frames a second, this game has thirty
const int ROWS = PORT_DUEL_ROWS;

// ---------------------------------------------------------------------------------------------------------------------
// The stages
// ---------------------------------------------------------------------------------------------------------------------

/** A place of the Tattle Log, and the battle of this game whose stage it has. The numbers cross to other games: new ones go at the end. */
const struct Arena {
    const char* area;
    const char* battle;
} ARENAS[] = {
    {"gor", "gor_00_01_off_1"},  {"hei", "hei_01_01_off_1"},   {"stn", "hei_08_01_off_1"}, {"gon", "gon_02_02_off_1"},   {"win", "win_00_04_off_1"},
    {"mri", "mri_04_01"},        {"tou", "tou_rank_19"},       {"gra", "gra_03_04_off_1"}, {"jin", "jin_00_02_off_1"},   {"muj", "muj_05_01"},
    {"dou", "dou_01_01_off_01"}, {"eki", "eki_03_01_off_1"},   {"rsh", "rsh_06_01_off_1"}, {"sin", "pik_06_01_off_1"},   {"bom", "bom_03_01_off_1"},
    {"moo", "moo_01_01_off_1"},  {"aji", "aji_01_02_off_1"},   {"las", "las_01_01_off_1"}, {"shiga", "jon_01_01_off_1"}, {"tik", "tik_01_01_off_1"},
};
const int ARENA_COUNT = static_cast<int>(sizeof(ARENAS) / sizeof(ARENAS[0]));

const ::ui::hud::MonosiriData* GetLog(int card) {
    const int kind = portCardsHost(card);  // (a signature card and one of a linked game: the kind it stands for)
    const char* const name = kind > 0 && kind < PORT_PARTY_UNITS ? paper_cut::GetEnemyKind(kind) : nullptr;
    return name != nullptr ? ::ui::hud::GetMonosiriData((std::string("UNITKIND_ENEMY_") + name).c_str()) : nullptr;
}

/** The area the Tattle Log gives a card's kind; -1: no one area. */
int GetArea(int card) {
    const char PLACE[] = "menu_monosiri_";
    if (portCardsHost(card) >= PORT_PARTY_UNITS) {
        return -1;
    }
    const ::ui::hud::MonosiriData* const log = GetLog(card);
    if (log == nullptr || log->place == nullptr || strncmp(log->place, PLACE, sizeof(PLACE) - 1) != 0) {
        return -1;
    }
    const char* const area = log->place + sizeof(PLACE) - 1;
    for (int i = 0; i < ARENA_COUNT; i++) {
        if (strncmp(area, ARENAS[i].area, strlen(ARENAS[i].area)) == 0) {  // ("bom1")
            return i;
        }
    }
    return -1;
}

const char NAME[] = "_tattle_cards";  // after the area, whose battles are loaded by it
std::string s_GroupName;
data::BattleGroupData s_Group;
data::ENTRYUNIT s_Unit;

// ---------------------------------------------------------------------------------------------------------------------
// The enemies on the stage
// ---------------------------------------------------------------------------------------------------------------------

/** The enemy of a row. Its lengths are the battle's. */
struct Actor {
    struct Part {
        unit::ModelHandle model;
        Vec3 offset;
        const data::BATTLEPOSE* poses = nullptr;
        bool isPlaced = false;
    };
    int card = 0;  // 0: free
    int side = 0, row = 0;
    std::vector<Part> parts;
    const data::UNITDATA* data = nullptr;
    int pose = 0;       // POSETYPE_*
    bool isNew = false;  // the pose begins
    float x = 0.0f, z = 0.0f, scale = 1.0f, height = 30.0f, width = 30.0f, spin = 0.0f, sx = 1.0f, sy = 1.0f, lunge = 0.0f, alpha = 1.0f;
    int time = 0, land = 0, attacking = 0, hurt = 0;
    bool isFalling = false;
};
Actor s_Actors[10];
unsigned short s_FxSeen = 0;

modes::PartyPads s_Pads;
modes::PartyPointer s_Pointer;
bool s_IsShown = false;    // the duel is on the stage: it runs and has the controls
bool s_WasTaken = false;
int s_LetGoFrames = 0;     // what ended the duel isn't pressed in the game, too

void PlaySound(const char* name) {
    if (name != nullptr && name[0] != '\0' && snd::Manager::s_Instance != nullptr) {
        snd::se::Play("", name, snd::Fade(0.0f), 0.0f, 1.0f);
    }
}

void Free(Actor& actor) {
    for (Actor::Part& part : actor.parts) {
        if (unit::Model* const model = part.model.get()) {
            model->remove();
        }
    }
    actor = Actor();
}
void FreeAll() {
    for (Actor& actor : s_Actors) {
        if (actor.card != 0) {
            Free(actor);
        }
    }
}
/** The battle is gone, and the models with it. */
void ForgetAll() {
    for (Actor& actor : s_Actors) {
        actor = Actor();
    }
}

Actor* FindActor(int side, int row) {
    for (Actor& actor : s_Actors) {
        if (actor.card != 0 && actor.side == side && actor.row == row && !actor.isFalling) {
            return &actor;
        }
    }
    return nullptr;
}

/** The pose for `type`; null: this enemy has none of its own. */
const char* FindPose(const data::BATTLEPOSE* poses, int type) {
    for (; poses != nullptr && poses->m_Type <= POSETYPE_DEFAULT; poses++) {
        if (poses->m_Type == type) {
            return poses->m_Pose;
        }
    }
    return nullptr;
}

void SetPose(Actor& actor, int type) {
    actor.pose = type;
    actor.isNew = true;
}

/** The unit of an enemy of the Tattle Log ("KURIBOO"): the table has the units under their Japanese names. */
const data::UNITFIXDATA* FindUnit(const char* kind) {
    const auto& units = data::g_UnitFixDataTable;
    const std::string param = std::string("ENEMY_") + (kind != nullptr ? kind : "KURIBOO") + "_BASIC_PARAM";
    for (s32 i = 0; i < units.m_Count; i++) {
        const data::UNITFIXDATA* const unit = units.m_SearchData[i].m_Data;
        if (unit != nullptr && unit->m_BasicParam != nullptr && param == unit->m_BasicParam) {
            return unit;
        }
    }
    return nullptr;
}

void Enter(int side, int row, int card) {
    Actor* actor = std::find_if(std::begin(s_Actors), std::end(s_Actors), [](const Actor& a) { return a.card == 0; });
    const int host = portCardsHost(card);
    const char* const kind = paper_cut::GetEnemyKind(host > 0 && host < PORT_PARTY_UNITS ? host : 1);
    const data::UNITFIXDATA* const fix = FindUnit(kind);
    if (actor == std::end(s_Actors) || fix == nullptr) {
        return;
    }
    *actor = Actor();
    actor->card = card;
    actor->side = side;
    actor->row = row;
    actor->x = side == 0 ? -300.0f : 300.0f;  // from the wings
    actor->z = portDuelRowZ(row) - 16.0f;  // (behind its numbers, so that they leave its feet free)
    actor->data = data::g_UnitDataTable.Find(fix->m_BasicParam);
    if (actor->data != nullptr && actor->data->m_Height > 0) {
        // Every unit about 40 across or tall: a boss comes down to a row's size, a small one up to it by a third at most.
        const float height = static_cast<float>(actor->data->m_Height), width = static_cast<float>(std::max(actor->data->m_Width, 1));
        actor->scale = std::min(44.0f / std::max(height, width), 1.35f);
        actor->height = height * actor->scale;
        actor->width = width * actor->scale;
    }
    const data::UNITPARTSFIXDATA* const parts = data::g_UnitPartsFixDataTable.Find(fix->m_Parts);
    for (int i = 0; parts != nullptr && i < fix->m_PartsNum; i++) {
        const data::UNITPARTSFIXDATA& from = parts[i];
        if (from.m_ModelName == nullptr || from.m_PoseTable == nullptr || (from.m_Attribute & unit::PARTSATTR_DispOff) != 0) {
            continue;
        }
        Actor::Part part;
        part.model = g_BattleWork->m_UnitModelManager->entry(nullptr, from.m_ModelName);
        part.offset = from.m_PosOffset;
        part.poses = data::g_PoseTable.Find(from.m_PoseTable);
        actor->parts.push_back(part);
        fprintf(stderr, "[cards] %s: %s of %d parts, %s, %.0f by %.0f, scale %.2f, walks %s, attacks %s\n", side == 0 ? "left" : "right", kind, fix->m_PartsNum,
                from.m_ModelName, actor->width, actor->height, actor->scale, FindPose(part.poses, POSETYPE_WALK) != nullptr ? "yes" : "no",
                FindPose(part.poses, POSETYPE_ATTACK) != nullptr ? "yes" : "no");
    }
    SetPose(*actor, POSETYPE_WALK);
}

/** One step, sixty a second: Paper Cut's walk, lunge, squash and fall. */
void Step(Actor& actor) {
    const float PI = 3.14159265f, home = portDuelRowX(actor.side, actor.row);
    actor.time++;
    actor.sx = actor.sy = 1.0f;
    if (actor.isFalling) {
        // As a paper cut-out: it turns on its edge faster and faster, shrinks and is gone.
        const float k = static_cast<float>(actor.time) / 30.0f;
        actor.spin += 0.18f + 0.5f * k;
        actor.sx = actor.sy = 1.0f - 0.85f * k;
        actor.alpha = 1.0f - k * k;
        if (actor.time >= 30) {
            Free(actor);
        }
        return;
    }
    actor.alpha = actor.time < 12 ? static_cast<float>(actor.time) / 12.0f : 1.0f;
    if (fabsf(actor.x - home) > 1.0f) {
        actor.x += (home - actor.x) * 0.12f;
        if (fabsf(actor.x - home) <= 1.0f) {
            actor.x = home;
            actor.land = 12;
            SetPose(actor, POSETYPE_NORMAL);
        }
    }
    if (actor.land > 0) {
        const float s = sinf(PI * static_cast<float>(12 - actor.land) / 12.0f);
        actor.sx *= 1.0f + 0.12f * s;
        actor.sy *= 1.0f - 0.16f * s;
        actor.land--;
    }
    if (actor.attacking > 0) {
        const float p = static_cast<float>(30 - actor.attacking) / 30.0f;  // back a little, then across, then home
        actor.attacking--;
        if (p < 0.25f) {
            const float w = p / 0.25f;
            actor.lunge = -8.0f * w;
            actor.sx *= 1.0f - 0.08f * w;
            actor.sy *= 1.0f + 0.08f * w;
        } else {
            const float q = (p - 0.25f) / 0.75f, s = sinf(PI * q);
            actor.lunge = -8.0f * (1.0f - q) + 40.0f * s;
            actor.sx *= 1.0f + 0.10f * s;
            actor.sy *= 1.0f - 0.08f * s;
        }
        if (actor.attacking == 0) {
            actor.lunge = 0.0f;
            SetPose(actor, POSETYPE_NORMAL);
        }
    }
    if (actor.hurt > 0) {
        actor.sy *= 1.0f - 0.10f * sinf(PI * static_cast<float>(actor.hurt) / 24.0f);
        if (--actor.hurt == 0) {
            SetPose(actor, POSETYPE_NORMAL);
        }
    }
}

/** Puts the models where the actor is. */
void Place(Actor& actor) {
    const float facing = actor.side == 0 ? 1.0f : -1.0f, shake = actor.hurt > 0 ? 2.0f * sinf(static_cast<float>(actor.hurt) * 1.7f) : 0.0f;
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
        const float across = actor.scale * actor.sx, up = actor.scale * actor.sy;
        model->show();
        model->m_Position = Vec3(actor.x + facing * (actor.lunge + part.offset.get_x() * across) + shake, part.offset.get_y() * up, actor.z + part.offset.get_z()) *
                            bui::g_DispScale;
        const float turn = fmodf(actor.spin * 57.29578f, 360.0f);
        model->m_2ndRot = Vec3(0.0f, turn, 0.0f);
        model->m_Dir = (actor.side == 0 ? 90.0f : 270.0f) + (model->m_Direction.m_PeraType == wld::chr::PeraType_3D ? -90.0f : 0.0f);
        model->m_Scale = Vec3(across, up, turn >= 90.0f && turn <= 270.0f && model->m_Direction.m_PeraType != wld::chr::PeraType_3D ? -across : across);
        if (!part.isPlaced) {
            part.isPlaced = true;
            model->applyDir(true, false);
        }
    }
    actor.isNew = actor.isNew && !isPosed;
}

// ---------------------------------------------------------------------------------------------------------------------
// What happens in the duel
// ---------------------------------------------------------------------------------------------------------------------

void ShowEffect(const char* name, const Vec3& place, float size = 1.0f) {
    effect::EffectHandle handle = effect::Entry(g_BattleWork->m_EffectManager, "", name, place * bui::g_DispScale, size, Vec3(0.0f, 0.0f, 0.0f));
    if (effect::Effect* const shown = handle.get()) {
        shown->m_LifeTime = 240.0f;  // (some go on until they are told to stop)
    }
}

void ShowHit(float x, float height, float z, int side, int amount, int what) {
    const char* const spark = (what & PORT_CARD_TRAIT_FIERY) != 0   ? "Eff_CMN_BTL_Hit_Fire"
                              : (what & PORT_CARD_TRAIT_SHOCK) != 0 ? "Eff_CMN_BTL_Hit_Thunder"
                              : (what & PORT_CARD_TRAIT_ICY) != 0   ? "Eff_CMN_BTL_Hit_Ice"
                              : (what & PORT_CARD_TRAIT_BLAST) != 0 ? "Eff_CMN_BTL_Hit_Explosion"
                                                                    : "Eff_CMN_BTL_Hit_Hanyou";
    ShowEffect(spark, Vec3(x, height * 0.6f, z + 4.0f));
    if (amount > 0) {
        const Vec3 place = Vec3(x, height * 0.6f, z + 6.0f) * bui::g_DispScale;
        g_BattleWork->m_UIManager->getUI<bui::UIDamage>()->damageHP(place.get_x(), place.get_y(), place.get_z(), amount, side == 0);
    } else {
        portDuelPop(1, side, x, height + 14.0f, z, 0xFFFFFFFFu, 1.0f, "0");  // (all of it stopped by its defence)
    }
}

void Cheer(bool isBig) {
    if (AudienceWork* const audience = g_BattleWork != nullptr ? g_BattleWork->m_Audience : nullptr) {
        if (isBig) {
            audience->joyEnding(3);
        }
        audience->joy(70, 30, 0, 2);
    }
}

void Show(const PortDuelFx& fx) {
    const int side = fx.side, row = fx.row;
    Actor* const actor = FindActor(side, row);
    switch (fx.kind) {
    case PORT_DUEL_FX_PLAY:
        if (const int card = gPortDuel.side[side].rows[row].card; card > 0) {
            if (actor == nullptr) {
                Enter(side, row, card);
            }
            portDuelFly(side, row, card);
        }
        PlaySound("SE_BTL_SYS_Command_Decide2");
        break;
    case PORT_DUEL_FX_HIT:
    case PORT_DUEL_FX_TICK:
    case PORT_DUEL_FX_SPIKE:
        if (actor != nullptr) {
            actor->hurt = 24;
            SetPose(*actor, POSETYPE_DMG_DEFAULT);
            ShowHit(actor->x, actor->height, actor->z, side, fx.amount, fx.what);
            PlaySound(actor->data != nullptr ? actor->data->m_DamageSound : nullptr);
        }
        if (fx.kind == PORT_DUEL_FX_HIT && fx.amount >= 4) {
            Cheer(false);
        }
        break;
    case PORT_DUEL_FX_MISS:
    case PORT_DUEL_FX_STUNNED:
        PlaySound("SE_BTL_CMN_Miss");
        if (actor != nullptr) {
            const bool isMiss = fx.kind == PORT_DUEL_FX_MISS;
            portDuelPop(1, side, actor->x, actor->height + 14.0f, actor->z, isMiss ? 0xFFFFFFFFu : 0xA8D8FFFFu, 1.0f, isMiss ? portTrGame("Miss!") : "Zzz");
        }
        break;
    case PORT_DUEL_FX_FACE: {
        portDuelBoxHit(side);
        portDuelPop(0, side, 0.0f, 0.0f, 0.0f, 0xFF4848FFu, 1.3f, ("-" + std::to_string(fx.amount)).c_str());
        const unit::BTLUNIT* const mario = side == 0 ? g_BattleWork->getMario() : nullptr;
        if (mario != nullptr) {
            ShowHit(mario->m_Position.get_x(), static_cast<float>(mario->m_Height), mario->m_Position.get_z(), 0, fx.amount, 0);
            PlaySound(mario->m_UnitData != nullptr ? mario->m_UnitData->m_DamageSound : nullptr);
        } else {
            PlaySound("SE_BTL_CMN_Sp_Dekaku_Quake_Hit");
        }
        if (fx.amount >= 3) {
            Cheer(false);
        }
        break;
    }
    case PORT_DUEL_FX_FALL:
        if (actor != nullptr) {
            actor->isFalling = true;
            actor->time = 0;
            SetPose(*actor, POSETYPE_DMG_DEFAULT);
            ShowEffect("Eff_chNACY_FLD_Smoke", Vec3(actor->x, 12.0f, actor->z + 6.0f));
            PlaySound(actor->data != nullptr ? actor->data->m_DeadSound : nullptr);
        }
        Cheer(false);
        break;
    default:
        break;
    }
    if ((fx.kind == PORT_DUEL_FX_HIT || fx.kind == PORT_DUEL_FX_FACE || fx.kind == PORT_DUEL_FX_MISS) && gPortDuel.phase == PORT_DUEL_ATTACK &&
        fx.what != PORT_CARD_TRAIT_BLAST) {
        if (Actor* const other = FindActor(1 - side, row)) {  // the one who did it
            other->attacking = 30;
            SetPose(*other, POSETYPE_ATTACK);
        }
    }
}

/** The events of the duel that this screen hasn't shown. */
void ShowEvents() {
    if (static_cast<unsigned short>(gPortDuel.fxSeq - s_FxSeen) > PORT_DUEL_FX) {
        s_FxSeen = static_cast<unsigned short>(gPortDuel.fxSeq - PORT_DUEL_FX);
    }
    while (s_FxSeen != gPortDuel.fxSeq) {
        const unsigned short next = static_cast<unsigned short>(s_FxSeen + 1);
        const PortDuelFx fx = gPortDuel.fx[static_cast<unsigned>(next - 1) % PORT_DUEL_FX];
        if (fx.seq != next) {
            break;
        }
        s_FxSeen = next;
        Show(fx);
    }
}

/** The stage as the duel has it: also for one who sees it later. */
void KeepToDuel() {
    for (Actor& actor : s_Actors) {
        if (actor.card != 0 && !actor.isFalling && gPortDuel.side[actor.side].rows[actor.row].card != actor.card) {
            actor.isFalling = true;
            actor.time = 0;
        }
    }
    for (int side = 0; side < 2; side++) {
        for (int row = 0; row < ROWS; row++) {
            const int card = gPortDuel.side[side].rows[row].card;
            if (card > 0 && FindActor(side, row) == nullptr) {
                Enter(side, row, card);
            }
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// The battle
// ---------------------------------------------------------------------------------------------------------------------

bool IsBattleThere() { return g_BattleWork != nullptr && g_BattleWork->m_Active; }

void PlaceHosts() {
    const auto place = [](unit::BTLUNIT* unit, float x, float z) {
        if (unit != nullptr) {
            unit->m_Position = unit->m_HomePosition = Vec3(x, 0.0f, z);
        }
    };
    place(g_BattleWork->getMario(), -191.0f, -8.0f);
    place(g_BattleWork->getParty(), -210.0f, -44.0f);
}

/** The battle is to end: nobody has won it. */
void EndBattle() {
    FreeAll();
    s_IsShown = false;
    s_LetGoFrames = 1;
    gPortDuelShown = 0;
    gPortDuelStage = PORT_DUEL_STAGE_ENDING;
    g_BattleWork->m_BattleFlags |= BATTLEFLAG_INTERRUPT;
    g_BattleWork->m_SeqStage = BATTLE_STAGE_END;
    g_BattleWork->m_SeqEnd = BTLSEQ_END_START;
}

void Reset() {
    ForgetAll();
    s_IsShown = false;
    gPortDuelShown = 0;
    gPortDuelStage = PORT_DUEL_STAGE_OFF;
    gPortDuel.phase = PORT_DUEL_OFF;
}

/** The game's own controller is empty while the duel is on. */
tools::PadFilter s_Filter(tools::PAD_ORDER_REPLAY, [](tools::Pad* pad) {
    if (gPortDuelStage == PORT_DUEL_STAGE_BATTLE) {
        *pad = tools::Pad();
    } else if (s_LetGoFrames > 0) {
        s_LetGoFrames = pad->hold != 0 && s_LetGoFrames < 120 ? s_LetGoFrames + 1 : 0;
        *pad = tools::Pad();
    }
});

/** A guest in a room: the host's duel against this player, which comes to this screen as soon as Mario is free. */
void FollowHost() {
    static u8 s_State[4096];
    unsigned version = 0;
    if (portStateSyncPartyRole() == 2) {
        const int size = portStateSyncPartyStateGet(PORT_PARTY_CARDS, s_State, sizeof(s_State), &version);
        if (size > 0) {
            portCardsStageGuest(s_State, size, version);
        }
    }
}

bool Step() {
    FollowHost();
    portDuelLinkFrame();
    if (gPortDuelStage == PORT_DUEL_STAGE_OFF) {
        return false;
    }
    if (!features::IsModeOn()) {
        Reset();  // the mode was left from outside
        return false;
    }
    if (gPortDuelStage == PORT_DUEL_STAGE_ENDING) {
        if (!IsBattleThere()) {
            Reset();
        }
        return false;
    }
    if (gPortDuelStage != PORT_DUEL_STAGE_BATTLE || !IsBattleThere()) {
        if (gPortDuelStage == PORT_DUEL_STAGE_BATTLE && s_IsShown) {
            Reset();
        }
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
        s_WasTaken = false;
        ForgetAll();
        s_FxSeen = gPortDuel.fxSeq;
        PlaceHosts();
        portDuelShow();
        s_Pads.start();
        Cheer(true);
        fprintf(stderr, "[cards] on stage, arena %d %s\n", gPortDuel.arena, ARENAS[gPortDuel.arena].area);
    }
    if (g_BattleWork->m_StatusWindowSystem) {
        g_BattleWork->m_StatusWindowSystem = false;
        g_BattleWork->updateStatusWindow();  // (the duelists' own boxes are there)
    }
    const bool isTaken = portResultsUp() == 0 && portSettingsIsOpen() == 0;
    s_Pads.read(isTaken && s_WasTaken);
    s_WasTaken = isTaken;
    s_Pointer.kind = 0;
    if (isTaken) {
        s_Pointer.read();
        input::SetOverlayMenuOpen(true);  // the mouse and the fingers beside the controls are the duel's
    }
    for (int i = 0; i < TICKS; i++) {
        if (portDuelFrame() != 0) {
            EndBattle();
            input::SetOverlayMenuOpen(false);
            return false;
        }
        s_Pads.clear();
        s_Pointer.kind = s_Pointer.kind == 1 ? 0 : s_Pointer.kind;
        ShowEvents();
        KeepToDuel();
        for (Actor& actor : s_Actors) {
            if (actor.card != 0) {
                Step(actor);
            }
        }
    }
    for (Actor& actor : s_Actors) {
        if (actor.card != 0) {
            Place(actor);
        }
    }
    return portSettingsIsOpen() == 0;
}
paper_cut::KitWindow s_Window(Step, [] { portDuelDraw(TICKS); });

}  // namespace

modes::PartyPads& GetPads() { return s_Pads; }

bool GoToStage() {
    if (gPortDuelStage != PORT_DUEL_STAGE_OFF) {
        return false;
    }
    s_IsShown = false;
    gPortDuelStage = PORT_DUEL_STAGE_GOING;
    // The game loads the battles of the area that a battle's name begins with.
    const std::string battle = ARENAS[gPortDuel.arena].battle;
    s_GroupName = battle.substr(0, battle.find('_')) + NAME;
    modes::SetScriptValue("cards.battle", s_GroupName);
    return true;
}
bool IsOnStage() { return gPortDuelStage != PORT_DUEL_STAGE_OFF; }
void LeaveStage() {
    if (IsOnStage()) {
        Reset();
    }
}

}  // namespace cards
}  // namespace pce

using namespace pce;
using namespace pce::cards;

const wld::btl::data::BattleGroupData* pce_FindCardsGroup(const char* id) {
    if (gPortDuelStage != PORT_DUEL_STAGE_GOING || s_GroupName != id) {
        return curtain::FindGroup(id);  // (the curtain call goes to a stage in the same way)
    }
    wld::res::ResElf* const file = data::g_DisposRes.get() != nullptr ? data::g_DisposRes.getAs<wld::res::ResElf>() : nullptr;
    const auto* group = file != nullptr ? static_cast<const data::BattleGroupData*>(file->m_File->getSymbol("wld::btl::data::btlgrp_tbl")) : nullptr;
    while (group != nullptr && group->name != nullptr && strcmp(group->name, ARENAS[gPortDuel.arena].battle) != 0) {
        group++;
    }
    if (group == nullptr || group->name == nullptr) {
        fprintf(stderr, "[cards] no battle is called %s\n", ARENAS[gPortDuel.arena].battle);
        return nullptr;
    }
    // A battle has to have an enemy: this one is far under the stage, and never has a turn.
    s_Unit = *reinterpret_cast<const data::ENTRYUNIT*>(group->units);  // (its table of items has to be one)
    s_Unit.m_Name = "クリボー";
    s_Unit.m_Alliance = unit::BTL_BELONG_MONSTER;
    s_Unit.m_AttackPhase = seq::UNITMOVEPHASE_MONSTER;
    s_Unit.m_Position = Vec3(90.0f, -1000.0f, 0.0f);
    s_Group = *group;
    s_Group.name = s_GroupName.c_str();
    s_Group.flags = 0;
    s_Group.setItem = "ITEM_NULL";
    s_Group.unitNum = 1;
    s_Group.units = reinterpret_cast<const data::BattleGroupData::Unit*>(&s_Unit);
    gPortDuelStage = PORT_DUEL_STAGE_BATTLE;
    return &s_Group;
}

bool pce_CardsHoldBattle() { return gPortDuelStage == PORT_DUEL_STAGE_BATTLE || curtain::HoldsBattle(); }

extern "C" {

unsigned short portDuelGamePressed(int pad) {
    // (two on one controller, as long as there is no second one)
    return pad == 1 && !s_Pads.isConnected(1) ? s_Pads.getPressed(0) : s_Pads.getPressed(pad);
}

int portDuelGamePoint(float* x, float* y) {
    *x = s_Pointer.x;
    *y = s_Pointer.y;
    return s_Pointer.kind;
}

int portDuelGameActor(int side, int row, PortDuelActor* out) {
    const Actor* const actor = FindActor(side, row);
    if (actor == nullptr) {
        return 0;
    }
    *out = {actor->x, actor->z, actor->height, actor->width, actor->alpha};
    return 1;
}

void portDuelGameScreen(float x, float y, float z, float* outX, float* outY) {
    hud::Point place = {0.0f, 0.0f};
    if (!hud::ProjectBattle(Vec3(x, y, z), &place)) {
        place = {-hud::WIDTH, -hud::HEIGHT};
    }
    *outX = (place.x / hud::WIDTH * 2.0f - 1.0f) * 304.0f * 4.0f / 3.0f;
    *outY = 240.0f - place.y / hud::HEIGHT * 480.0f;
}

void portDuelGameClear(void) {
    FreeAll();
    s_FxSeen = 0;
}
void portDuelGameCheer(void) { Cheer(true); }

// A guest in a room of friends whose host's duel comes to this screen: the mode has to begin here, as for a duel of one's own.
void portDuelGameToStage(void) { features::RequestMode("tattle_cards"); }

// Every version of this game whose rooms have a card duel has the stages.
int portStateSyncPlayerCardArenas(int) { return 1; }

/** (Who plays the partner in the host's game has his own Mario back as soon as the duel's mode is asked for.) */
int portDuelGameInField(void) { return (features::IsFieldFree() || online::IsRiding()) && !features::IsModeOn() ? 1 : 0; }
int portDuelGameInBattle(void) { return IsBattleThere() ? 1 : 0; }

int portDuelGameArena(void) {
    const int forced = portDuelArenaForced(ARENA_COUNT);
    return forced >= 0 ? forced : portDuelArenaFor(gPortDuel.side[1].deck, gPortDuel.side[1].deckN, GetArea);
}
int portDuelGameArenas(void) { return ARENA_COUNT; }

void portDuelGameNotice(const char* english) { portCoopNotice(english); }
void portDuelGameCardSound(void) { PlaySound("SE_BTL_SYS_Command_Cursor"); }

void portDuelGameIcon(float x, float y, unsigned what, float scale) {
    static const struct {
        unsigned what;
        const char* picture;  // the battle's own mark of the status
    } ICONS[] = {
        {PORT_CARD_TRAIT_SPIKY, "06"},  {PORT_CARD_TRAIT_SHOCK, "21"},  {PORT_CARD_TRAIT_FLYING, "14"}, {PORT_CARD_TRAIT_FIERY, "13"}, {PORT_CARD_TRAIT_ICY, "10"},
        {PORT_CARD_TRAIT_SLEEPY, "08"}, {PORT_CARD_TRAIT_POISON, "16"}, {PORT_CARD_TRAIT_FADE, "02"},   {PORT_CARD_TRAIT_PIERCE, "03"}, {PORT_CARD_TRAIT_BLAST, "17"},
        {PORT_DUEL_ICON_DEFENSE, "12"}, {PORT_DUEL_ICON_FRESH, "05"},
    };
    const float size = 48.0f * scale;
    std::string name = "ICON_ID_BATTLE_CHARGE";
    for (const auto& icon : ICONS) {
        if (icon.what == what) {
            name = std::string("battle/Balloon_Condition/Icon_Condition.") + icon.picture;
        }
    }
    paper_cut::DrawKitPicture(name.c_str(), x - size * 0.5f, y + size * 0.5f, size, size, 255);
}

void portDuelGameHeart(float x, float y, float scale) {
    const float size = 32.0f * scale;
    paper_cut::DrawKitPicture("ICON_ID_COMMON_HP_ITEM", x - size * 0.5f, y + size * 0.5f, size, size, 255);
}

void portDuelGameStar(float x, float y, float scale, int lit, unsigned char alpha) {
    const float size = 32.0f * scale;
    paper_cut::DrawKitPicture("menu/MainMenu_MAR/Common_StarPoint_S", x - size * 0.5f, y + size * 0.5f, size, size, alpha, lit != 0 ? 255 : 90);
}

int portDuelGamePicture(int card, float x, float y, float w, float h, unsigned char alpha) {
    const ::ui::hud::MonosiriData* const log = GetLog(card);
    return log != nullptr && log->picture >= 0 && paper_cut::DrawKitPicture(("icon/monosiri/" + std::to_string(log->picture)).c_str(), x, y, w, h, alpha) ? 1 : 0;
}

void portDuelGameTattle(int card, char* out, int size) {
    const int kind = portCardsHost(card);
    const char* const name = kind > 0 && kind < PORT_PARTY_UNITS ? paper_cut::GetEnemyKind(kind) : nullptr;
    snprintf(out, static_cast<size_t>(size), "%s", name != nullptr ? modes::GetEnemyText(name).c_str() : "");
}
unsigned portDuelGameTattleKey(void) { return static_cast<unsigned>(portTrLanguage()) + 1u; }

}  // extern "C"
