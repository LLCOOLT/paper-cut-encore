// The players 2 to 4 who have nobody to play in a battle sit in the audience as Toads of their own, before its first row, and are
// what they do: they move, cheer, wave, and throw what lands on the stage. A seat is one of the audience's own members, marked as one
// that isn't counted and that an event has: the size of the audience, its Star Power and its reactions stay as they were.

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>

#include "coop.h"
#include "encore/features.h"
#include "gfx/models/default_obj.h"
#include "hid/manager.h"
#include "nn/g3d/g3d_MaterialObj.h"
#include "nn/g3d/g3d_ModelObj.h"
#include "pouch/pouch.h"
#include "snd/snd.h"
#include "wld/base/model.h"
#include "wld/btl/audience.h"
#include "wld/btl/battle.h"
#include "wld/btl/item/item.h"
#include "wld/btl/item/manager.h"
#include "wld/btl/mobj/manager.h"
#include "wld/btl/mobj/mobj.h"
#include "wld/btl/ui/ui.h"
#include "wld/btl/unit/btlunit.h"

namespace pce {
namespace coop {
namespace {

using namespace wld::btl;
using unit::BTLUNIT;

const f32 HOMES[PLAYER_COUNT] = {0.0f, -120.0f, -40.0f, 40.0f};
const f32 SEAT_RANGE = 50.0f;  // how far the stick moves a seat to each side
const f32 SEAT_Z = 107.0f;     // the first row begins at 110
const f32 EMOTE_TIME = 60.0f, HOLD_TIME = 12.0f, LIE_TIME = 40.0f;  // in the game's time: sixtieths of a second
const s32 SEAT_FLAGS = audience::BATTLE_AUDIENCE_FLAG_YAKUTATAZU | audience::BATTLE_AUDIENCE_FLAG_EVTCTRL;

enum Phase { PHASE_NONE, PHASE_HELD, PHASE_FLYING, PHASE_FALLING, PHASE_LYING };

struct Flight {
    Phase phase = PHASE_NONE;
    bool isRock = false;
    s32 target = -1;
    f32 time = 0.0f;
    math::Vec3 place = math::Vec3(0.0f, 0.0f, 0.0f), speed = math::Vec3(0.0f, 0.0f, 0.0f);
    f32 fall = 0.0f;
    item::ItemHandle item;
    mobj::MobjHandle rock;
};

struct Seat {
    s32 no = -1;  // the member
    f32 x = 0.0f, drawnX = 0.0f;
    int emote = -1;
    f32 emoteTime = 0.0f;  // left
    f32 hop = 0.0f, hopSpeed = 0.0f, hopFall = 0.0f;
    Flight flight;
};
Seat s_Seats[PLAYER_COUNT];

AudienceMember* GetMember(const Seat& seat) {
    if (seat.no < 0) {
        return nullptr;
    }
    AudienceMember* const member = &g_BattleWork->m_Audience->m_Members[seat.no];
    const u32 wanted = SEAT_FLAGS | audience::BATTLE_AUDIENCE_FLAG_ENABLE;
    return (member->m_Flags & wanted) == wanted ? member : nullptr;
}

void Pose(AudienceMember* member, s32 pose) {
    wld::base::Model* const model = member->m_Model.get();
    if (model != nullptr && member->m_Anime != pose && member->m_Anims != nullptr && member->m_Anims[pose] != nullptr) {
        model->changeAnime(member->m_Anims[pose], 0, 0);
        member->m_Anime = pose;
    }
}

/** The Toad has some of the player's colour, as special foes have some of theirs. */
void Tint(int player) {
    AudienceMember* const member = GetMember(s_Seats[player]);
    wld::base::Model* const model = member != nullptr ? member->m_Model.get() : nullptr;
    if (model == nullptr) {
        return;
    }
    const u32 rgba = GetPlayerColor(player);
    const math::Vec3 tint((rgba >> 24) / 255.0f, (rgba >> 16 & 0xff) / 255.0f, (rgba >> 8 & 0xff) / 255.0f);
    if (gfx::models::DefaultObj* const shown = model->getCurrentObj()) {
        gfx::OverWriteColorComponent* const color = shown->getComponent<gfx::OverWriteColorComponent>();
        color->m_Enable = true;
        color->m_Albedo = tint;
        color->m_Alpha = 0.35f;
        color->m_Emission = 0.4f;  // the seats at the stage have no light: without this no colour shows
    }
}

/** A free seat from the back of the hall: newcomers fill it from the front. */
void Sit(int player) {
    Seat& seat = s_Seats[player];
    AudienceWork* const audience = g_BattleWork->m_Audience;
    for (s32 no = AUDIENCE_MAX - 1; no >= 0; no--) {
        if ((audience->m_Members[no].m_Flags & (audience::BATTLE_AUDIENCE_FLAG_ENABLE | audience::BATTLE_AUDIENCE_FLAG_NO_EMPTY_L_SIZED)) != 0) {
            continue;
        }
        if (!audience->entry(no, audience::AUDIENCE_KIND_KINOPIO, audience::AUDIENCE_STATUS_WAIT)) {
            return;
        }
        AudienceMember* const member = &audience->m_Members[no];
        member->m_Flags = (member->m_Flags | SEAT_FLAGS) & ~audience::BATTLE_AUDIENCE_FLAG_ITEMTHROW;
        member->m_Dir = 270.0f;
        seat.no = no;
        seat.drawnX = seat.x;
        fprintf(stderr, "[coop] player %d sits in the audience, seat %d\n", player + 1, no);
        return;
    }
}

void RemoveThrown(Flight* flight) {
    if (item::Item* const item = flight->item.get()) {
        item->remove();
    }
    if (mobj::Mobj* const rock = flight->rock.get()) {
        rock->remove();
    }
    *flight = Flight();
}

void Hop(Seat* seat, f32 speed, f32 fall) {
    seat->hopSpeed = speed;
    seat->hopFall = fall;
}

/** The pose and the place for what the player does. */
void Animate(int player, f32 step) {
    Seat& seat = s_Seats[player];
    AudienceMember* const member = GetMember(seat);
    if (member == nullptr) {
        return;
    }
    seat.drawnX += (seat.x - seat.drawnX) * std::min(0.3f * step, 1.0f);
    const math::Vec3 home(HOMES[player] + seat.drawnX, member->m_HomePosition.get_y(), SEAT_Z);
    member->m_Position = member->m_HomePosition = home;
    member->m_Dir = 270.0f;
    f32 x = 0.0f, y = 0.0f, lean = 0.0f;
    s32 pose = audience::AUDIENCE_POSE_WAIT_BACK;
    const Phase phase = seat.flight.phase;
    if (phase == PHASE_HELD || GetCrowdTarget(player) >= 0) {
        pose = audience::AUDIENCE_POSE_ITEMON_BACK;
    } else if (phase == PHASE_FLYING) {
        pose = audience::AUDIENCE_POSE_ITEMTHROW_BACK;
    } else if (seat.emoteTime > 0.0f) {
        const f32 before = EMOTE_TIME - seat.emoteTime;
        seat.emoteTime -= step;
        const f32 now = EMOTE_TIME - seat.emoteTime;
        const auto comes = [&](f32 time) { return before <= time && now > time; };
        const s32 frame = static_cast<s32>(before);
        switch (seat.emote) {
        case CROWD_CHEER:  // arms up, bobbing
            pose = audience::AUDIENCE_POSE_RAISE_BACK;
            y = 10.0f * static_cast<f32>(frame % 15 < 8 ? frame % 15 : 15 - frame % 15) / 8.0f;
            break;
        case CROWD_BOO:  // arms up, shaking
            pose = audience::AUDIENCE_POSE_RAISE_BACK;
            x = (frame / 4) % 2 != 0 ? 2.0f : -2.0f;
            break;
        case CROWD_CLAP:
            pose = (frame / 6) % 2 != 0 ? audience::AUDIENCE_POSE_RAISE_BACK : audience::AUDIENCE_POSE_WAIT_BACK;
            break;
        case CROWD_JUMP:  // two hops, spinning
            pose = audience::AUDIENCE_POSE_JUMP_BACK;
            if (comes(0.0f) || comes(30.0f)) {
                Hop(&seat, 4.4f, -0.3f);
            }
            lean = seat.hopFall != 0.0f ? 24.0f * now : 0.0f;
            break;
        case CROWD_WAVE:  // turned to the player, swaying
            pose = audience::AUDIENCE_POSE_WAIT_FRONT;
            member->m_Dir = (frame / 10) % 2 != 0 ? 90.0f : 270.0f;
            break;
        case CROWD_LAUGH:  // turned to the player, with little hops
            pose = audience::AUDIENCE_POSE_JUMP_FRONT;
            for (int i = 0; i < 4; i++) {
                if (comes(15.0f * static_cast<f32>(i))) {
                    Hop(&seat, 2.0f, -0.35f);
                }
            }
            break;
        default: break;
        }
    }
    if (seat.hopFall != 0.0f) {
        seat.hop += seat.hopSpeed * step;
        seat.hopSpeed += seat.hopFall * step;
        if (seat.hop <= 0.0f) {
            seat.hop = seat.hopFall = 0.0f;
        }
    }
    member->m_Gravity = 0.0f;
    member->m_SubOffsetPosition = math::Vec3(0.0f, 0.0f, 0.0f);
    member->m_OffsetPosition = math::Vec3(x, y + seat.hop, 0.0f);
    member->m_Rotate = math::Vec3(0.0f, lean, 0.0f);
    Pose(member, pose);
}

void Place(Flight* flight) {
    const f32 scale = wld::btl::ui::g_DispScale;
    const math::Vec3 place(flight->place.get_x() * scale, flight->place.get_y() * scale, flight->place.get_z() * scale);
    if (flight->isRock) {
        if (flight->rock.get() == nullptr) {
            flight->rock = static_cast<mobj::Manager*>(g_BattleWork->m_MobjManager)->entry("ITEM_TRASH_BRICK", "Mobj_StgGuestStone_btl");
        }
        if (mobj::Mobj* const rock = flight->rock.get()) {
            rock->m_Position = place;
            rock->show();
        }
    } else {
        if (flight->item.get() == nullptr) {
            const BTLUNIT* const unit = g_BattleWork->getUnit(flight->target);
            const char* const name = unit != nullptr && unit->m_Hp >= unit->m_MaxHp ? "ITEM_USE_HONEY_SYRUP" : "ITEM_USE_KINOKO";
            flight->item = static_cast<item::Manager*>(g_BattleWork->m_ItemManager)->entry(0.0f, name, name);
        }
        if (item::Item* const item = flight->item.get()) {
            item->m_Position = place;
            item->show();
        }
    }
}

void Turn(Flight* flight, const char* anim) {
    if (mobj::Mobj* const rock = flight->rock.get()) {
        rock->changeAnime(anim, 0, 0.0f, false, false);
    }
}

/** As the audience's own throws go (AudienceWork::mainMember), with what the feature's gift or rock does at the end. */
void Fly(int player, f32 step) {
    Seat& seat = s_Seats[player];
    Flight& flight = seat.flight;
    if (flight.phase == PHASE_NONE) {
        return;
    }
    AudienceMember* const member = GetMember(seat);
    BTLUNIT* const unit = g_BattleWork->getUnit(flight.target);
    flight.time -= step;
    switch (flight.phase) {
    case PHASE_HELD: {
        if (member == nullptr || unit == nullptr) {
            RemoveThrown(&flight);
            return;
        }
        const AudienceKindParam& kind = g_AudienceKindParams[member->m_Kind];
        flight.place = math::Vec3(member->m_Position.get_x() + kind.m_ItemOffsetX, member->m_Position.get_y() + kind.m_ItemOffsetY + seat.hop,
                                  member->m_Position.get_z() + 1.0f);
        if (flight.time <= 0.0f) {
            const math::Vec3 end = unit->getHitPos(unit->findBodyParts());
            const f32 time = fabsf(end.get_x() - flight.place.get_x()) / 15.0f + 30.0f;
            flight.speed = math::Vec3((end.get_x() - flight.place.get_x()) / time, 7.0f, (end.get_z() - flight.place.get_z()) / time);
            flight.fall = 2.0f * (end.get_y() - flight.place.get_y() - time * 7.0f) / (time * time);
            flight.time = time;
            flight.phase = PHASE_FLYING;
            snd::se::Play("", "SE_BTL_CMN_Audience_Throw", member->m_SoundHandle, snd::Fade(0.0f), 0.0f, 1.0f);
            g_BattleWork->m_Audience->playVoice(member, audience::AUDIENCE_SOUND_TYPE_Cheers, 0.0f);
            Turn(&flight, "投げられる");
        }
        break;
    }
    case PHASE_FLYING:
    case PHASE_FALLING:
        flight.place = flight.place + math::Vec3(flight.speed.get_x() * step, flight.speed.get_y() * step, flight.speed.get_z() * step);
        flight.speed.set_y(flight.speed.get_y() + flight.fall * step);
        if (flight.phase == PHASE_FALLING) {
            if (flight.place.get_y() <= 0.0f) {
                flight.place.set_y(0.0f);
                flight.phase = PHASE_LYING;
                flight.time = LIE_TIME;
                Turn(&flight, "消える");
            }
        } else if (flight.time <= 0.0f) {
            const bool hasLanded = LandThrow(player, flight.target, flight.isRock);
            if (!flight.isRock && hasLanded) {
                RemoveThrown(&flight);
                return;
            }
            Turn(&flight, "当たる");
            flight.speed = math::Vec3(flight.speed.get_x() * -0.2f, 1.5f, 0.0f);
            flight.phase = PHASE_FALLING;
        }
        break;
    default:
        if (flight.time <= 0.0f) {
            RemoveThrown(&flight);
            return;
        }
        break;
    }
    Place(&flight);
}

}  // namespace

void UpdateSeat(int player, bool isIn) {
    Seat& seat = s_Seats[player];
    AudienceWork* const audience = g_BattleWork->m_Audience;
    const f32 step = pouch::g_PouchData->fieldTimeStep;
    AudienceMember* member = GetMember(seat);
    if (member == nullptr) {
        seat.no = -1;  // the battle has taken the seat back
    }
    const bool isHall = audience->m_Max > 0 && (audience->m_BaseFlags & audience::BATTLE_AUDIENCEBASE_FLAG_NO_DRAW) == 0;
    if (!isIn || !isHall) {
        if (member != nullptr && seat.flight.phase == PHASE_NONE) {
            audience->removeMember(seat.no);
            seat.no = -1;
        }
        if (seat.no < 0) {
            RemoveThrown(&seat.flight);
            return;
        }
    } else if (member == nullptr) {
        Sit(player);
    }
    if (isIn && GetCrowdTarget(player) < 0) {
        const f32 stick = GetPlayerPad(player).m_Sticks[0];
        if (fabsf(stick) > 0.3f) {
            seat.x = std::min(std::max(seat.x + stick * 1.5f * step, -SEAT_RANGE), SEAT_RANGE);
        }
    }
    Tint(player);
    Animate(player, step);
    Fly(player, step);
}

void ForgetSeats() {
    for (Seat& seat : s_Seats) {
        // (the battle's end takes its members, items and objects away itself)
        seat = Seat();
    }
}

bool ActInSeat(int player, CrowdAct act) {
    Seat& seat = s_Seats[player];
    AudienceMember* const member = GetMember(seat);
    if (member == nullptr) {
        return false;
    }
    seat.emote = act;
    seat.emoteTime = EMOTE_TIME;
    const s32 voice = act == CROWD_BOO ? audience::AUDIENCE_SOUND_TYPE_Booing : act == CROWD_LAUGH ? audience::AUDIENCE_SOUND_TYPE_Surprise : audience::AUDIENCE_SOUND_TYPE_Cheers;
    g_BattleWork->m_Audience->playVoice(member, voice, 0.0f);
    return true;
}

bool ThrowFromSeat(int player, s32 target, bool isRock) {
    Seat& seat = s_Seats[player];
    if (GetMember(seat) == nullptr || seat.flight.phase != PHASE_NONE) {
        return false;
    }
    seat.emoteTime = 0.0f;
    seat.flight.phase = PHASE_HELD;
    seat.flight.isRock = isRock;
    seat.flight.target = target;
    seat.flight.time = HOLD_TIME;
    return true;
}

bool GetSeatHead(int player, f32 place[3]) {
    const AudienceMember* const member = g_BattleWork != nullptr && g_BattleWork->m_Audience != nullptr ? GetMember(s_Seats[player]) : nullptr;
    if (member == nullptr) {
        return false;
    }
    place[0] = member->m_Position.get_x();
    place[1] = member->m_Position.get_y() + s_Seats[player].hop + 35.0f;
    place[2] = member->m_Position.get_z();
    return true;
}

}  // namespace coop
}  // namespace pce
