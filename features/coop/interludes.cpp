// The interludes, in which Peach or Bowser is played: Mario's partners aren't there, so the players 2 to 4 walk a Peach of light each,
// or one of Bowser's minions, of whom L and R pick another. They walk, hop and talk, and have no ability and no part in a battle.
// (Paper Cut's second_player_pc.c, interludeSlotLook)
#include <math.h>
#include <stdio.h>

#include <algorithm>
#include <deque>
#include <iterator>
#include <string>

#include "as/context.h"
#include "as/manager.h"
#include "as/register.h"
#include "brothers/brothers.h"
#include "coop.h"
#include "encore/pilot_battle.h"
#include "framework/kit.h"
#include "gfx/model_component.h"
#include "gfx/models/default_obj.h"
#include "hid/manager.h"
#include "hud/hud.h"
#include "pouch/pouch.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/player/player.h"

extern "C" void portCoopNotice(const char* english);

namespace pce {
namespace coop {
namespace {

namespace npc = ::wld::fld::npc;

enum Look { LOOK_PEACH, LOOK_GOOMBA, LOOK_KOOPA, LOOK_MAGIKOOPA, LOOK_BOBOMB, LOOK_COUNT };
const int MINION_COUNT = LOOK_COUNT - LOOK_GOOMBA;

const char WAIT_POSE[] = "N_WaitA1", RUN_POSE[] = "N_RunA1";
const f32 WALK_SPEED = 0.24f, HOP_SPEED = 0.36f, FALL_SPEED = 0.028f, STEP_UP = 1.2f, FALL_DEEPEST = 40.0f;
const f32 LEFT_BEHIND = 45.0f;      // from the one who is played: they come after him again
const size_t STEPS_BEHIND = 12;     // of his steps, for each of them
const f32 STEP_LEAST = 0.02f, STEP_MOST = 8.0f;
const f32 BESIDE = 4.0f;            // apart while he stands
const int SETTLE_FRAMES = 40;       // so long the field is free first
const int HIDE_FRAMES = 60;         // a scene that lasts longer is played without them
const int RETRY_FRAMES = 600;

struct Step {
    math::Vec3 place{0.0f, 0.0f, 0.0f};
    f32 direction = 90.0f;
};

struct Figure {
    npc::NpcHandle handle;
    int look = -1;
    int askedFrames = 0;  // since it was asked for; 0: not asked
    bool isWalked = false, isHidden = false, stands = true;
    math::Vec3 place{0.0f, 0.0f, 0.0f};
    f32 rise = 0.0f, direction = 90.0f;
};

struct Interlude {
    Figure figures[PLAYER_COUNT];
    int minions[PLAYER_COUNT] = {0, 0, 1, 2};
    std::deque<Step> steps;  // of the one who is played
    int freeFrames = 0, busyFrames = 0;
    int asked = 0, askedLook = 0;  // for the script that makes one
    bool isTold = false;
};

Interlude& Get() {
    static Interlude* interlude = new Interlude;
    return *interlude;
}

/** Which one `player` has now, or -1: Mario is played. */
int GetWantedLook(int player) {
    const u8 side = pouch::g_PouchData->side;
    return !IsPlaying(player) && GetKeptSeconds(player) == 0 ? -1 : side == pouch::SIDE_PEACH ? LOOK_PEACH : side == pouch::SIDE_KOOPA ? LOOK_GOOMBA + Get().minions[player] : -1;
}

int GetInterludePlayer() { return Get().asked; }
int GetInterludeLook() { return Get().askedLook; }

void TakeInterludeFigure(int player, npc::NpcHandle handle) {
    as::Context::current()->done();
    if (player > 0 && player < PLAYER_COUNT) {
        Get().figures[player].handle = handle;
    }
    Get().asked = 0;
    fprintf(stderr, "[coop] player %d's interlude character comes (%d)%s\n", player + 1, Get().askedLook, handle.get() == nullptr ? ": none" : "");
}

void Ask(int player, int look) {
    Interlude& interlude = Get();
    as::ContextHandle context = as::g_Manager->createNamedContext("coop_interlude", as::ScriptHandle(), "void coop::MakeInterludeFigure()", 0, 0, as::CONTEXT_MAIN_THREAD);
    if (context.get() == nullptr) {
        fprintf(stderr, "[coop] no script for the interlude characters\n");
        return;
    }
    interlude.asked = player;
    interlude.askedLook = look;
    interlude.figures[player].look = look;
    interlude.figures[player].askedFrames = 1;
    as::g_Manager->executeContext(context);
}

/** As npc::Delete: the manager takes it away when nothing draws or moves it. */
void PutAway(Figure* figure) {
    if (npc::Npc* const chr = figure->handle.get()) {
        chr->hide();
        chr->m_ModelLoads.m_Model.get()->m_Visible = false;
        chr->m_StatusFlags |= wld::chr::STATUS_REMOVABLE;
        chr->m_ExistState = wld::chr::EXIST_STATE_REMOVED;
    }
    *figure = Figure();
}

/** Every Peach is of light, and the second minion of a kind has a tint of its player's colour. In the last byte: how much of it. */
u32 FindTint(int player, int look) {
    bool isSecond = false;
    for (int other = 1; other < player; other++) {
        isSecond = isSecond || (Get().figures[other].look == look && Get().figures[other].handle.get() != nullptr);
    }
    return look == LOOK_PEACH ? 0x78ebff8cu : isSecond ? (GetPlayerColor(player) & 0xffffff00u) | 0x4c : 0;
}

void Tint(npc::Npc* chr, int player, int look) {
    const u32 color = FindTint(player, look);
    if (color == 0) {
        return;
    }
    const math::Vec3 tint(static_cast<f32>(color >> 24 & 0xff) / 255.0f, static_cast<f32>(color >> 16 & 0xff) / 255.0f, static_cast<f32>(color >> 8 & 0xff) / 255.0f);
    const f32 share = static_cast<f32>(color & 0xff) / 255.0f;
    wld::chr::ForEachModel(chr, [&](::gfx::models::DefaultObj* model) {
        ::gfx::OverWriteColorComponent* const over = model->getComponent<::gfx::OverWriteColorComponent>();
        over->m_Enable = true;
        over->m_Albedo = tint;
        over->m_Alpha = share;
        over->m_Emission = 0.0f;
    });
}

/** Behind the one who is played while he goes, and beside him while he stands. */
Step GetFollowPlace(int player, const math::Vec3& leader, bool rests) {
    const Interlude& interlude = Get();
    const size_t back = std::min(STEPS_BEHIND * static_cast<size_t>(player), interlude.steps.size());
    Step step = back > 0 ? interlude.steps[interlude.steps.size() - back] : Step{leader, 90.0f};
    if (rests) {
        const f32 side = player == 2 ? BESIDE : player == 1 ? -BESIDE : -2.0f * BESIDE;
        const math::Vec3 aside(side, 0.0f, 0.0f);
        f32 floor = 0.0f;
        if (brothers::CanStep(leader, aside) && brothers::FindFloor(leader + aside, STEP_UP, &floor)) {
            step.place = leader + aside;
            step.place.set_y(floor);
        }
    }
    return step;
}

void Move(int player, Figure& figure, npc::Npc* chr, const math::Vec3& leader, bool rests) {
    const bool canWalk = IsFieldFree() && !figure.isHidden;
    const hid::BasePad& pad = GetPlayerPad(player);
    const u32 pressed = canWalk ? pad.m_Trigger : 0;
    math::Vec3 way = canWalk ? GetStickWay(player, figure.place) : math::Vec3(0.0f, 0.0f, 0.0f);
    static const char* const FROM_THE_SIDE[] = {"kpa_02", "kpa_03", "kpa_04", "kpa_05"};  // Bowser's stages
    const std::string map = pouch::g_PouchData->mapName.c_str();
    if (std::find(std::begin(FROM_THE_SIDE), std::end(FROM_THE_SIDE), map) != std::end(FROM_THE_SIDE)) {
        way.set_z(0.0f);
    }
    if (way.Length() > 0.0f || (pressed & hid::PAD_A) != 0) {
        figure.isWalked = true;
    }
    const math::Vec3 apart = figure.place - leader;
    if ((pressed & hid::PAD_Y) != 0 || apart.Length() > LEFT_BEHIND || !IsFieldFree()) {
        figure.isWalked = figure.isWalked && IsTalking() && apart.Length() <= LEFT_BEHIND;
    }
    bool isMoving = false;
    f32 floor = 0.0f;
    if (!figure.isWalked) {
        const Step wanted = GetFollowPlace(player, leader, rests);
        const math::Vec3 left = wanted.place - figure.place;
        const f32 length = left.Length(), pace = std::max(WALK_SPEED * 1.4f, length * 0.12f);
        isMoving = length > pace;
        figure.place = length > STEP_MOST * 2.0f || !isMoving ? wanted.place : figure.place + left * (pace / length);
        if (isMoving && fabsf(left.get_x()) > 0.1f) {
            figure.direction = left.get_x() > 0.0f ? 90.0f : 270.0f;
        }
        figure.rise = 0.0f;
        figure.stands = true;
    } else {
        if (way.Length() > 0.0f) {
            const math::Vec3 step = way * WALK_SPEED;
            for (const math::Vec3& part : {step, math::Vec3(step.get_x(), 0.0f, 0.0f), math::Vec3(0.0f, 0.0f, step.get_z())}) {
                if (part.Length() > 0.01f && brothers::CanStep(figure.place, part)) {
                    figure.place = figure.place + part;
                    isMoving = true;
                    break;
                }
            }
            if (fabsf(way.get_x()) > 0.1f) {
                figure.direction = way.get_x() > 0.0f ? 90.0f : 270.0f;
            }
        }
        if (figure.stands) {
            figure.place = figure.place + brothers::GetFloorMove(figure.place);
        }
        const bool hasFloor = brothers::FindFloor(figure.place, FALL_DEEPEST, &floor);
        figure.stands = figure.rise <= 0.0f && hasFloor && figure.place.get_y() <= floor + 0.15f + std::max(-figure.rise, 0.0f);
        if (figure.stands) {
            figure.rise = 0.0f;
            if ((pressed & hid::PAD_A) != 0 && !Talk(player, true)) {
                figure.rise = HOP_SPEED;
            }
            figure.place.set_y(floor + figure.rise);
        } else if (hasFloor && canWalk) {
            figure.rise -= FALL_SPEED;
            figure.place.set_y(std::max(figure.place.get_y() + figure.rise, floor));
        }
    }
    chr->setPos(figure.place.get_x(), figure.place.get_y(), figure.place.get_z());
    chr->m_Dir = figure.direction;
    chr->applyDir(false, false);
    chr->changeAnime(isMoving && figure.stands ? RUN_POSE : WAIT_POSE, 0, 4.0f, false, false);
}

void Update() {
    Interlude& interlude = Get();
    if (!features::IsInGame() || pce_IsBattleOn() || npc::g_Manager == nullptr) {
        return;
    }
    const wld::fld::player::Player* const leader = GetMario();
    const bool isOn = pouch::g_PouchData->side != pouch::SIDE_MARIO && leader != nullptr;
    const bool isFree = isOn && IsFieldFree();
    interlude.freeFrames = isFree ? interlude.freeFrames + 1 : 0;
    interlude.busyFrames = isFree || IsTalking() ? 0 : interlude.busyFrames + 1;
    static int s_RestFrames = 0;
    if (isOn) {
        const math::Vec3& now = leader->m_Position;
        const f32 way = interlude.steps.empty() ? STEP_MOST * 2.0f : (now - interlude.steps.back().place).Length();
        if (way > STEP_MOST) {
            interlude.steps.clear();
        }
        s_RestFrames = way > STEP_LEAST ? 0 : s_RestFrames + 1;
        if (way > STEP_LEAST) {
            interlude.steps.push_back({now, leader->m_Dir});
        }
        while (interlude.steps.size() > STEPS_BEHIND * PLAYER_COUNT) {
            interlude.steps.pop_front();
        }
    } else {
        interlude.steps.clear();
    }
    for (int player = 1; player < PLAYER_COUNT; player++) {
        Figure& figure = interlude.figures[player];
        const int look = isOn ? GetWantedLook(player) : -1;
        npc::Npc* const chr = figure.handle.get();
        if (chr == nullptr) {
            if (figure.askedFrames > 0 && ++figure.askedFrames > RETRY_FRAMES) {
                figure = Figure();
                interlude.asked = interlude.asked == player ? 0 : interlude.asked;
            }
            if (figure.askedFrames == 0 || interlude.asked != player) {
                if (look >= 0 && interlude.asked == 0 && interlude.freeFrames > SETTLE_FRAMES) {
                    figure = Figure();
                    figure.place = leader->m_Position;
                    Ask(player, look);
                }
            }
            continue;
        }
        if (look != figure.look && (isFree || !isOn)) {
            PutAway(&figure);
            continue;
        }
        if (!isOn) {
            continue;
        }
        const bool hides = interlude.busyFrames > HIDE_FRAMES || !const_cast<wld::fld::player::Player*>(leader)->isVisible();
        if (hides != figure.isHidden) {
            figure.isHidden = hides;
            if (hides) {
                chr->hide();
            } else {
                chr->show();
            }
        }
        Tint(chr, player, figure.look);
        Move(player, figure, chr, leader->m_Position, s_RestFrames > 15);
        if (pouch::g_PouchData->side == pouch::SIDE_KOOPA && isFree) {
            const u32 trigger = GetPlayerPad(player).m_Trigger;
            const int step = (trigger & hid::PAD_R) != 0 ? 1 : (trigger & hid::PAD_L) != 0 ? MINION_COUNT - 1 : 0;
            interlude.minions[player] = (interlude.minions[player] + step) % MINION_COUNT;
            if (!interlude.isTold) {
                interlude.isTold = true;
                portCoopNotice("Bowser's minions: {L} or {R} picks another.");
            }
        }
    }
}

features::EachFrame s_Frame(Update);

as::RegisterNamespace s_Namespace("coop");
as::RegisterGlobalFunction s_Player("coop", asFUNCTION(GetInterludePlayer), "int GetInterludePlayer()");
as::RegisterGlobalFunction s_Look("coop", asFUNCTION(GetInterludeLook), "int GetInterludeLook()");
as::RegisterGlobalFunction s_Take("coop", asFUNCTION(TakeInterludeFigure), "void TakeInterludeFigure(int player, npc::Handle figure)");

}  // namespace

wld::chr::Chr* GetInterludeFigure(int player) {
    if (player <= 0 || player >= PLAYER_COUNT || pouch::g_PouchData == nullptr || pouch::g_PouchData->side == pouch::SIDE_MARIO) {
        return nullptr;
    }
    const Figure& figure = Get().figures[player];
    return figure.isHidden ? nullptr : figure.handle.get();
}

u32 GetInterludeTint(int player) { return GetInterludeFigure(player) != nullptr ? FindTint(player, Get().figures[player].look) : 0; }

const char* GetInterludeName(int player) {
    static const char* const NAMES[LOOK_COUNT] = {"Hologram Peach", "Goomba", "Koopa Troopa", "Magikoopa", "Bob-omb"};
    const int look = GetInterludeFigure(player) != nullptr ? Get().figures[player].look : -1;
    return look >= 0 ? NAMES[look] : nullptr;
}

}  // namespace coop
}  // namespace pce
