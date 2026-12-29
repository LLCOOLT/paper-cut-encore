// What the players 2 to 4 do on the field besides walking: B talks for them, L and R change their partner (docs/PLAYERS.md).

#include <math.h>
#include <stdio.h>

#include "as/context.h"
#include "as/manager.h"
#include "as/string.h"
#include "brothers/brothers.h"
#include "coop.h"
#include "encore/coop_strike.h"
#include "encore/pilot_battle.h"
#include "framework/kit.h"
#include "game_ui/game_ui.h"
#include "hid/manager.h"
#include "lent.h"
#include "msg/manager.h"
#include "msg/message.h"
#include "paper_cut/online_rows.h"
#include "player_card.h"
#include "port/gameplus.h"
#include "pouch/pouch.h"
#include "wld/chr/chr.h"
#include "wld/chr/handle.h"
#include "wld/fld/cases/script_checks.h"
#include "wld/fld/cases/manager.h"
#include "wld/fld/constants.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/npc/state.h"
#include "wld/fld/party/manager.h"
#include "wld/fld/party/party.h"
#include "wld/fld/player/player.h"

extern "C" void portCoopNotice(const char* english);

namespace wld {
namespace fld {
namespace party {
extern __attribute__((visibility("hidden"))) as::ContextHandle g_HintContext;  // wld/fld/party/party_hint.cpp
}  // namespace party
}  // namespace fld
}  // namespace wld

namespace pce {
namespace coop {
namespace {

namespace fld = ::wld::fld;
namespace cases = fld::cases;
using fld::npc::Npc;

const paper_cut::Row s_MovesForAll("coop_moves", 1);  // Multiplayer > Moves for all

const f32 TALK_REACH = 4.0f;     // from the partner to the other; its height is within the same
const f32 MARIO_REACH = 20.0f;   // the talk is Mario's all the same, so he has to be about
const int CHANGE_FRAMES = 45;    // between two changes of a partner

/** Whether Mario could open the ring of partners now: the game asks for that only together with its button. */
bool CanOpenRing() {
    fld::player::Player* const mario = GetMario();
    const u32 trigger = mario->m_Key.keys.trigger;
    mario->m_Key.keys.trigger = fld::player::KEY_QUICK_MENU;
    const bool isOpen = mario->isEnableQuickMenu();
    mario->m_Key.keys.trigger = trigger;
    return isOpen;
}

/** Whether `place` is on the side of the picture to which `body` looks, or next to it. */
bool IsAhead(const wld::chr::Chr* body, const math::Vec3& place) {
    const f32 side = place.get_x() - body->m_Position.get_x();
    return fabsf(side) < 1.0f || (side > 0.0f) == (body->m_Dir < 180.0f);
}

f32 GetDistance(const f32 from[3], const math::Vec3& to) {
    return hypotf(from[0] - to.get_x(), from[2] - to.get_z());
}

/** Whether `npc` stands about and has something to say, as the game asks before it offers Mario the talk. */
bool CanTalk(Npc* npc) {
    if (npc->m_IsEnemy || !npc->isVisible() || npc->m_Access == nullptr || npc->m_ActionWork.m_Actions[fld::npc::ACTION_TYPE_TALK].m_FuncName.empty() ||
        (npc->m_Access->disabledTypes & 1 << fld::ACCESS_TYPE_TALK) != 0 || npc->m_StateMachine->m_Current == nullptr) {
        return false;
    }
    const s32 state = npc->m_StateMachine->m_Current->m_Id;
    return state == fld::npc::NPC_STATE_NORMAL || state == fld::npc::NPC_STATE_TALKABLE;
}

}  // namespace

namespace {
int s_TalkPlayer = 0;  // who began the talk that is on
}  // namespace

int s_AbilityTalk = 0;  // frames in which an ability that `s_TalkPlayer` began may still open its box
int GetTalkPlayer() { return s_TalkPlayer; }

namespace {
bool IsHintOn() {
    const as::Context* const hint = fld::party::g_HintContext.get();
    return hint != nullptr && hint->m_State == as::Context::STATE_RUNNING;
}
}  // namespace

bool IsPartnerTelling() {
    if (IsHintOn()) {
        return true;
    }
    // Goombella's words about a place are neither a hint nor part of her ability's action, and Mario counts as free meanwhile.
    if (msg::g_Manager != nullptr) {
        for (const msg::Message& message : msg::g_Manager->m_Messages) {
            if (!message.isSmallTalk()) {
                return true;
            }
        }
    }
    return false;
}

// The person's own state begins an ordinary talk. The case that the room set up for the talk is met by force.
bool Talk(int player, bool isAhead) {
    f32 place[3];
    const wld::chr::Chr* const body = GetBody(player);
    fld::player::Player* mario = GetMario();
    if (cases::g_Manager == nullptr || fld::npc::g_Manager == nullptr || mario == nullptr || body == nullptr || mario->isDisableAccess() || !GetPlace(player, place) ||
        GetDistance(place, mario->m_Position) > MARIO_REACH) {
        return false;
    }
    cases::Obj* nearest = nullptr;
    f32 best = TALK_REACH;
    for (cases::Obj* obj : cases::g_Manager->m_Active) {
        if (obj == nullptr || (obj->m_Flags & cases::Obj::FLAG_ENABLED) == 0 || obj->m_Check != cases::Check_Access::instance()) {
            continue;
        }
        wld::chr::ChrHandle handle = wld::chr::GetFieldHandle(obj->m_Locate, wld::chr::ChrHandle());
        wld::chr::Chr* chr = handle.get();
        if (chr == nullptr || !chr->isVisible() || chr == body || fabsf(chr->m_Position.get_y() - place[1]) > TALK_REACH ||
            (isAhead && !IsAhead(body, chr->m_Position))) {
            continue;
        }
        const f32 distance = GetDistance(place, chr->m_Position);
        if (distance < best) {
            best = distance;
            nearest = obj;
        }
    }
    Npc* person = nullptr;
    for (wld::chr::Chr& chr : fld::npc::g_Manager->m_ChrList) {
        Npc* const npc = static_cast<Npc*>(&chr);
        const f32 distance = GetDistance(place, npc->m_Position);
        if (npc != body && distance < best && CanTalk(npc) && fabsf(npc->m_Position.get_y() - place[1]) <= TALK_REACH &&
            (!isAhead || IsAhead(body, npc->m_Position))) {
            best = distance;
            person = npc;
        }
    }
    if (person != nullptr && mario->isFreeMove()) {
        fprintf(stderr, "[coop] player %d talks to %s\n", player + 1, person->m_Name);
        if (!person->m_FixDirOnTalk) {
            person->m_Dir = person->m_Position.get_x() < place[0] ? 90.0f : 270.0f;
        }
        person->changeState(fld::npc::NPC_STATE_TALKING, false);
        s_TalkPlayer = player;
        return true;
    }
    if (nearest != nullptr) {
        fprintf(stderr, "[coop] player %d talks\n", player + 1);
        nearest->m_ForceHit = true;
        s_TalkPlayer = player;
    }
    return nearest != nullptr;
}

bool IsTalking() {
    fld::player::Player* const mario = GetMario();
    const wld::chr::Chr* const person = mario != nullptr && fld::npc::g_Manager != nullptr ? mario->m_TalkNpc.get() : nullptr;
    // (a list of what somebody can do or answer comes after his talk and belongs to it)
    return (person != nullptr && (person->m_StatusFlags & wld::chr::STATUS_TALKING) != 0) || features::IsPageOpen() || IsHintOn();
}

namespace {

/** The partner after (`step` 1) or before (-1) `id` among those who are with Mario and nobody else has. */
s32 GetNextPartner(s32 id, int step) {
    const s32 count = pouch::PARTY_COUNT - 1;
    for (s32 i = 1; i < count; i++) {
        const s32 next = (id - 1 + step * i + count * i) % count + 1;
        const pouch::PouchParty& party = pouch::g_PouchData->party[next];
        if (party.joined && !party.away && next != pouch::g_PouchData->followingParty && !IsCompanion(next)) {
            return next;
        }
    }
    return 0;
}

/** Changes Mario's partner by the script that the partners' wheel uses. */
void ChangePartner(s32 id) {
    as::ContextHandle context =
        as::g_Manager->createNamedContext("ui_party_change", as::ScriptHandle(), "void party::ui_party_change()", 0,
                                          fld::RUN_CTRL_MENU, as::CONTEXT_MAIN_THREAD);
    if (as::Context* ctx = context.get()) {
        ctx->m_LocalWork[0] = as::string(fld::party::g_PartyNames[id]);
        as::g_Manager->executeContext(context);
    }
}

/** Who has Mario's partner without a trade, 0: nobody. In Brothers mode player 2 is Luigi. */
int GetPartnersPlayer() { return HasOwnPartners() || HasNobodyYet() || brothers::IsPartner() ? 0 : brothers::IsOn() ? 2 : 1; }

/**
 * Moves for all: a companion's ability. The abilities are written for Mario's partner, who hangs on his menus, items and scenes, so for
 * as long as it takes the companion is the partner to the game and the partner is a companion; both stay where they are.
 */
struct Traded {
    int player = 0;  // 0: none
    s32 partner = 0, before = 0;
    int idle = 0;    // frames since the ability ended
};
Traded s_Traded;
const int IDLE_FRAMES = 20;
const int ABILITY_TALK = 90;
int s_AbilityPlayer = 0;  // whose X is held down in an ability

/** Lets the companion of `player` be Mario's partner. False: not now. */
bool BeginTrade(int player) {
    const s32 id = GetCompanion(player), following = pouch::g_PouchData->followingParty;
    if (IsLent(id)) {
        portCoopNotice("Not in the party yet.");
        return false;
    }
    if (id == 0 || following == 0 || !CanOpenRing() || !ChangePlaces(player)) {
        return false;
    }
    s_Traded = {player, id, following, 0};
    fprintf(stderr, "[coop] player %d's %d has the place of %d for a move\n", player + 1, static_cast<int>(id), static_cast<int>(following));
    return true;
}

/** Ends the trade when the ability is over. `isAsked`: its player wants it. */
void UpdateTraded(bool isAsked) {
    fld::player::Player* const mario = GetMario();
    if (s_Traded.player == 0 || s_AbilityPlayer != 0 || !IsFieldFree() || mario == nullptr) {
        return;
    }
    if (pouch::g_PouchData->followingParty != s_Traded.partner) {
        s_Traded = Traded();  // Mario has changed his partner himself
        return;
    }
    const fld::party::Party* const partner = fld::party::g_Manager->m_Following;
    const bool isBusy = mario->isYoshiRide() || partner == nullptr || partner->m_Action.get() || partner->m_StopRequest.get() || IsPartnerTelling();
    s_Traded.idle = isBusy ? 0 : s_Traded.idle + 1;
    if ((s_Traded.idle > IDLE_FRAMES || (isAsked && !isBusy)) && GetCompanion(s_Traded.player) == s_Traded.before && ChangePlaces(s_Traded.player)) {
        fprintf(stderr, "[coop] %d is Mario's partner again\n", static_cast<int>(s_Traded.before));
        s_Traded = Traded();
    }
}

}  // namespace

bool IsTrading() { return s_Traded.player != 0; }

bool HasPartnersPlace(int player) { return player != 0 && player == (s_Traded.player != 0 ? s_Traded.player : GetPartnersPlayer()); }

int GetCompanionPlace(int player) {
    if (s_Traded.player != 0 && player == GetPartnersPlayer()) {
        return s_Traded.player;
    }
    return player >= GetFirstCompanionPlayer() && player != s_Traded.player ? player : 0;
}

AbilityButton UpdateAbilityButton() {
    AbilityButton button;
    if (pce_IsBattleOn()) {
        s_AbilityPlayer = 0;
        return button;
    }
    int player = 0;
    if (s_AbilityPlayer == 0 && IsFieldFree()) {
        for (int other = 1; other < PLAYER_COUNT && player == 0; other++) {
            if (IsPlaying(other) && (GetPlayerPad(other).m_Trigger & hid::PAD_X) != 0) {
                if (HasPartnersPlace(other)) {
                    player = other;
                } else if (GetPartnerOf(other) != nullptr && (other == 1 || s_MovesForAll != 0)) {
                    // One at a time, and not while Mario can't change his partner.
                    if (s_Traded.player != 0 || !BeginTrade(other)) {
                        game_ui::Play(game_ui::SOUND_CANT);
                        return button;
                    }
                    player = other;
                }
            }
        }
    }
    if (player == 0 && s_AbilityPlayer == 0) {
        UpdateTraded(false);
    }
    if (player != 0) {
        s_Traded.idle = 0;
        s_AbilityPlayer = player;
        s_TalkPlayer = player;  // what the partner has to say then is read by who asked
        s_AbilityTalk = ABILITY_TALK;
        button.trigger = hid::PAD_X;
        button.hold = hid::PAD_X;
        return button;
    }
    // Some abilities go on while X is held, and Mario is not free in them.
    if (s_AbilityPlayer != 0) {
        const bool isHeld = IsPlaying(s_AbilityPlayer) && (GetPlayerPad(s_AbilityPlayer).m_Hold & hid::PAD_X) != 0;
        button.hold = isHeld ? hid::PAD_X : 0;
        button.trigger = GetPlayerPad(s_AbilityPlayer).m_Trigger & hid::PAD_X;
        button.release = isHeld ? 0 : hid::PAD_X;
        s_AbilityPlayer = isHeld ? s_AbilityPlayer : 0;
    }
    return button;
}

s32 GetPlayedPartner(int player) {
    if (player == 0) {
        return pouch::g_PouchData->followingParty;  // (who is with Mario)
    }
    if (player == 1 && brothers::IsOn()) {
        return 0;
    }
    return HasPartnersPlace(player) ? pouch::g_PouchData->followingParty : GetCompanion(GetCompanionPlace(player));
}

bool IsPartnerFree(int player, s32 id) {
    const pouch::PouchParty& party = pouch::g_PouchData->party[id];
    // (who has a lent one has him because there is no other)
    return (IsLent(id) ? IsLent(GetPlayedPartner(player)) : !party.away) && id != pouch::g_PouchData->followingParty && !IsCompanion(id);
}

namespace {
int s_ChangeFrames = 0;
}  // namespace

bool PickPartner(int player, s32 id) {
    const s32 own = GetPlayedPartner(player);
    if (own == 0 || own == id || !IsPartnerFree(player, id) || s_ChangeFrames > 0 || s_Traded.player != 0 ||
        !IsFieldFree()) {
        return false;
    }
    if (player > 0 && player >= GetFirstCompanionPlayer()) {
        ChangeCompanion(player, id);
    } else if (CanOpenRing()) {
        ChangePartner(id);
    } else {
        return false;
    }
    fprintf(stderr, "[coop] player %d picks partner %d\n", player + 1, static_cast<int>(id));
    s_ChangeFrames = CHANGE_FRAMES;
    return true;
}

void UpdateActions() {
    static int s_FreeFrames = 0;
    s_FreeFrames = IsFieldFree() ? s_FreeFrames + 1 : 0;
    s_AbilityTalk = s_AbilityTalk > 0 ? s_AbilityTalk - 1 : 0;
    s_TalkPlayer = (s_FreeFrames < 10 || s_AbilityTalk > 0 || IsPartnerTelling()) && !pce_IsBattleOn() ? s_TalkPlayer : 0;
    s_ChangeFrames = s_ChangeFrames > 0 ? s_ChangeFrames - 1 : 0;
    if (pce_IsBattleOn() || !IsFieldFree()) {
        return;
    }
    for (int player = 1; player < PLAYER_COUNT; player++) {
        if (!IsPlaying(player)) {
            continue;
        }
        const u32 pressed = GetPlayerPad(player).m_Trigger;
        if (player == 1 && brothers::IsOn()) {
            continue;  // Luigi's A, B and spring are his own (features/brothers)
        }
        if ((pressed & hid::PAD_B) != 0) {
            if (!Talk(player, false)) {
                Hit(player);
            }
        }
        const int step = (pressed & hid::PAD_R) != 0 ? 1 : (pressed & hid::PAD_L) != 0 ? -1 : 0;
        if (step == 0 || s_ChangeFrames > 0) {
            continue;
        }
        if (s_Traded.player != 0) {
            if (player == s_Traded.player) {
                UpdateTraded(true);
                s_ChangeFrames = CHANGE_FRAMES;
            }
        } else if (HasPartnersPlace(player)) {
            const s32 following = pouch::g_PouchData->followingParty;
            const s32 next = following != 0 && CanOpenRing() ? GetNextPartner(following, step) : 0;
            if (next != 0) {
                ChangePartner(next);
                s_ChangeFrames = CHANGE_FRAMES;
            }
        } else if (const s32 id = GetCompanion(player)) {
            if (const s32 next = IsLent(id) ? GetNextLent(id) : GetNextPartner(id, step)) {
                ChangeCompanion(player, next);
                s_ChangeFrames = CHANGE_FRAMES;
            }
        }
    }
}

}  // namespace coop
}  // namespace pce

f32 pce_CoopSprint(wld::fld::party::Party* party) {
    using namespace pce::coop;
    for (int player = 1; player < PLAYER_COUNT; player++) {
        if (IsPlaying(player) && GetPartnerOf(player) == party) {
            return IsWalking(player) && IsFieldFree() ? portWalkBoostFor(player) : 1.0f;
        }
    }
    return 1.0f;
}
