// The players 2 to 4 on the field (docs/PLAYERS.md). A partner keeps everything of its own: walls, floors, steps, water and
// falls. Its player only takes the place of the one it follows.

#include <math.h>
#include <string.h>

#include <algorithm>
#include <iterator>

#include "brothers/brothers.h"
#include "coop.h"
#include "encore/coop.h"
#include "encore/pilot_battle.h"
#include "lent.h"
#include "split.h"
#include "gfx/cam/viewproj.h"
#include "gfx/camera.h"
#include "gfx/model_component.h"
#include "gfx/models/default_obj.h"
#include "hid/manager.h"
#include "pouch/pouch.h"
#include "scene/manager.h"
#include "scene/scene.h"
#include "wld/fld/data.h"
#include "wld/fld/manager.h"
#include "wld/fld/party/manager.h"
#include "wld/fld/party/party.h"
#include "wld/fld/party/state_common.h"
#include "wld/fld/player/manager.h"
#include "wld/fld/player/player.h"
#include "wld/fld/state.h"
#include "wld/gfx_obj.h"
#include "wld/manager.h"

namespace pce {
namespace coop {

namespace fld = ::wld::fld;
namespace data = fld::data;
namespace party = fld::party;
namespace player = fld::player;
using party::Party;

namespace {

const f32 STICK_REST = 0.2f;   // less than this is no direction
const f32 STICK_RUN = 0.7f;    // from here on the character runs
const f32 EDGE = 0.9f;         // of the picture's half: no farther out
const f32 REACH = 42.0f;       // from Mario, wherever the camera looks
const f32 FALL_DEPTH = 50.0f;  // below Mario: fallen
const f32 LUIGI_HEIGHT = 4.0f;
const f32 AHEAD = 8.0f;        // how far ahead the place is that the character heads for
const int OUTSIDE_FRAMES = 30;
const int SETTLE_FRAMES = 30;  // Mario is free for so long before companions come
const int EVENT_FRAMES = 90;   // and not for so long: a scene, which they are not part of
const size_t PARTY_MAX = 6;    // the game holds eight partners at most and needs two to change them

struct Walker {
    bool isWalking = false;
    int outsideFrames = 0;
    math::Vec3 direction{1.0f, 0.0f, 0.0f};
};

/** The character of player 3 or 4: a partner of Mario's who is not out, or one who is lent (lent.h). */
struct Companion {
    party::PartyHandle handle;
    s32 id = 0;  // pouch::PARTY_*
    bool isFollowing = false;
    bool isHidden = false;
    s32 wanted = 0;  // whom its player chose to have next
};

struct Field {
    Walker walkers[PLAYER_COUNT];
    Companion companions[PLAYER_COUNT];
    int freeFrames = 0, busyFrames = 0;
};

Field& Get() {
    static Field* field = new Field;
    return *field;
}

/** Who goes with Mario for a while in the story (Flavio, Frankly, a Punio's egg...), or null. */
Party* FindGuest() {
    for (Party* party : party::g_Manager->getActivePartyList()) {
        if (party != nullptr && party->m_PartyMemberType >= party::EXPARTY_EGG && party->m_PartyMemberType < party::EXPARTY_MAX) {
            return party;
        }
    }
    return nullptr;
}

/** The first player who would have a companion walks the story's guest instead, while there is one; not with partners of their own. */
bool HasGuest(int player) {
    return player == GetFirstCompanionPlayer() && player > 1 && !HasOwnPartners() && party::g_Manager != nullptr && FindGuest() != nullptr;
}

Party* GetCharacter(int player) {
    if (party::g_Manager == nullptr) {
        return nullptr;
    }
    if (HasPartnersPlace(player)) {
        return party::g_Manager->m_Following;
    }
    if (HasGuest(player)) {
        return FindGuest();
    }
    const Companion& companion = Get().companions[GetCompanionPlace(player)];  // (the first has none)
    return companion.isFollowing ? companion.handle.get() : nullptr;
}

/** Whether the partner is free to go where its player wants, as it would be to follow. */
bool CanWalk(Party* party) {
    player::Player* mario = GetMario();
    return IsFieldFree() && mario != nullptr && !mario->isYoshiRide() && party->isVisible() && party->canBeCalled() &&
           !party->m_NoFollowMove && !party->m_StopRequest.get() && !party->m_Action.get() && !party->m_DirectFollow &&
           party->m_FollowReset.get() && !party->isSlitMode() && !player::Player::isRunning(party->m_DamageEvent) &&
           mario->m_Position.get_y() - party->m_Position.get_y() < FALL_DEPTH;
}

/** The direction on the floor for a stick, as the camera sees it; its length is the stick's, at most 1. */
math::Vec3 GetDirection(const gfx::Camera* camera, f32 x, f32 y) {
    f32 length = sqrtf(x * x + y * y);
    if (length < STICK_REST) {
        return math::Vec3(0.0f, 0.0f, 0.0f);
    }
    const f32 scale = length > 1.0f ? 1.0f / length : 1.0f;
    f32 depthX = camera->m_View->m_At._v[0] - camera->m_View->m_Eye._v[0];
    f32 depthZ = camera->m_View->m_At._v[2] - camera->m_View->m_Eye._v[2];
    const f32 depth = sqrtf(depthX * depthX + depthZ * depthZ);
    if (depth < 0.001f) {
        depthX = 0.0f;
        depthZ = -1.0f;
    } else {
        depthX /= depth;
        depthZ /= depth;
    }
    return math::Vec3((-depthZ * x + depthX * y) * scale, 0.0f, (depthX * x + depthZ * y) * scale);
}

/** Whether a step by `way` leads out of the picture, or away from Mario beyond his reach. */
bool LeadsOut(gfx::Camera* camera, const math::Vec3& from, const math::Vec3& way) {
    const math::Vec3 mario = GetMario()->m_Position;
    const math::Vec3 to = from + way;
    if (split::LetsRoam()) {
        // Their own view goes with them: only a long way from Mario holds them.
        const f32 distance = hypotf(to.get_x() - mario.get_x(), to.get_z() - mario.get_z());
        return distance > split::REACH && distance > hypotf(from.get_x() - mario.get_x(), from.get_z() - mario.get_z());
    }
    math::Vec3 before(0.0f, 0.0f, 0.0f), after(0.0f, 0.0f, 0.0f);
    camera->calcScreenPos(&before, from);
    camera->calcScreenPos(&after, to);
    const auto isOut = [](f32 old, f32 now) { return fabsf(now) > EDGE && fabsf(now) > fabsf(old); };
    if (isOut(before.get_x(), after.get_x()) || isOut(before.get_y(), after.get_y())) {
        return true;
    }
    const f32 distance = hypotf(to.get_x() - mario.get_x(), to.get_z() - mario.get_z());
    return distance > REACH && distance > hypotf(from.get_x() - mario.get_x(), from.get_z() - mario.get_z());
}

/** `way` from `from`, or along the picture's edge instead, if one of the two directions stays inside. */
math::Vec3 KeepInside(gfx::Camera* camera, const math::Vec3& from, const math::Vec3& way) {
    if (way.Length() <= 0.0f || !LeadsOut(camera, from, way)) {
        return way;
    }
    const math::Vec3 alongX(way.get_x(), 0.0f, 0.0f), alongZ(0.0f, 0.0f, way.get_z());
    const bool canX = fabsf(way.get_x()) > STICK_REST && !LeadsOut(camera, from, alongX);
    const bool canZ = fabsf(way.get_z()) > STICK_REST && !LeadsOut(camera, from, alongZ);
    return canX ? alongX : canZ ? alongZ : math::Vec3(0.0f, 0.0f, 0.0f);
}

bool IsJoined(s32 id) { return pouch::g_PouchData->party[id].joined && !pouch::g_PouchData->party[id].away; }

s32 s_Chosen[PLAYER_COUNT] = {};  // the partner each player had last, whom they have again in the next room

/** Who is lent first while Mario has no partner to spare, in the order of the story (Bobbery comes after Vivian). */
const s32 LENT_ORDER[] = {1, 2, 5, 4, 6, 3, 7};

/** A partner who is with Mario, whom nobody plays. */
bool HasPartnerToSpare() {
    for (s32 id = 1; id < pouch::PARTY_COUNT; id++) {
        if (IsJoined(id) && id != pouch::g_PouchData->followingParty && !IsCompanion(id)) {
            return true;
        }
    }
    return false;
}

/** The first partner after `after` (0: from the start) whom Mario hasn't met and nobody else has, or 0. */
s32 ChooseLent(s32 after) {
    const int count = static_cast<int>(std::size(LENT_ORDER));
    const int start = static_cast<int>(std::find(LENT_ORDER, LENT_ORDER + count, after) - LENT_ORDER + 1) % (count + 1);
    for (int i = 0; i < count; i++) {
        const s32 id = LENT_ORDER[(start + i) % count];
        if (!pouch::g_PouchData->party[id].joined && !IsCompanion(id)) {
            return id;
        }
    }
    return 0;
}

/** Whether a companion may stay: lent ones only while Mario has no partner to spare. */
bool MayStay(s32 id) { return IsJoined(id) || (IsLent(id) && !HasPartnerToSpare()); }

/** The partner `player` had last; else the next one after Mario's own that nobody plays; else one who is lent, or 0. */
s32 ChoosePartner(int player) {
    const s32 following = pouch::g_PouchData->followingParty;
    const s32 chosen = s_Chosen[player];
    if (chosen > 0 && chosen < pouch::PARTY_COUNT && chosen != following && IsJoined(chosen) && !IsCompanion(chosen)) {
        return chosen;
    }
    for (s32 i = 1; i < pouch::PARTY_COUNT; i++) {
        const s32 id = (following + i - 1) % (pouch::PARTY_COUNT - 1) + 1;
        bool isTaken = id == following || !IsJoined(id);
        for (const Companion& companion : Get().companions) {
            isTaken = isTaken || (companion.handle.get() != nullptr && companion.id == id);
        }
        if (!isTaken) {
            return id;
        }
    }
    return IsLent(chosen) && !IsCompanion(chosen) ? chosen : ChooseLent(0);
}

void TakeOut(Companion* companion) {
    if (Party* party = companion->handle.get()) {
        if (companion->isFollowing) {
            party::g_Manager->removeParty(party);
        }
        party::g_Manager->remove(party);
    }
    *companion = Companion();
}

void BringIn(Companion* companion, s32 id) {
    const data::PartyData* data = data::FindPartyData(party::g_PartyNames[id]);
    if (data == nullptr) {
        return;
    }
    party::EntryParam param;
    param.name = party::g_PartyNames[id];
    param.data = data;
    param.first = false;
    param.follower = false;
    param.pos = math::Vec3(0.0f, 0.0f, 0.0f);
    companion->handle = party::g_Manager->create(param);
    companion->id = id;
    companion->handle.get()->hide();
}

/** A lent partner is in a light tint of the player's colour, so that nobody takes him for the one whom Mario meets later. */
void Tint(Party* party, int player) {
    const u32 color = GetPlayerColor(player);
    const math::Vec3 tint(static_cast<f32>(color >> 24 & 0xff) / 255.0f, static_cast<f32>(color >> 16 & 0xff) / 255.0f, static_cast<f32>(color >> 8 & 0xff) / 255.0f);
    wld::chr::ForEachModel(party, [&tint](gfx::models::DefaultObj* model) {
        gfx::OverWriteColorComponent* const over = model->getComponent<gfx::OverWriteColorComponent>();
        over->m_Enable = true;
        over->m_Albedo = tint;
        over->m_Alpha = 0.3f;
        over->m_Emission = 0.0f;
    });
}

}  // namespace

player::Player* GetMario() {
    if (player::g_Manager != nullptr) {
        for (wld::chr::Chr& chr : player::g_Manager->m_ChrList) {
            return static_cast<player::Player*>(&chr);
        }
    }
    return nullptr;
}

Party* GetPartnerOf(int player) { return GetCharacter(player); }

bool IsFieldFree() {
    const scene::Manager* scenes = scene::g_Manager;
    if (scenes == nullptr || scenes->m_CurrentEntry == nullptr || fld::g_Manager == nullptr ||
        strcmp(*reinterpret_cast<const char* const*>(scenes->m_CurrentEntry), "D_GamePlay") != 0) {
        return false;
    }
    const fld::StateManager* states = fld::g_Manager->m_StateManager;
    player::Player* mario = GetMario();
    return states != nullptr && states->m_Current != nullptr && states->m_Current->m_Id == fld::STATE_FIELD_MAIN &&
           !fld::g_Manager->isBattle() && mario != nullptr && mario->isFree();
}

bool IsWalking(int player) {
    return player > 0 && player < PLAYER_COUNT && IsPlaying(player) && Get().walkers[player].isWalking &&
           GetCharacter(player) != nullptr;
}

math::Vec3 GetStickWay(int player, const math::Vec3& from) {
    if (!IsPlaying(player) || GetMario() == nullptr || ::g_Wld == nullptr || ::g_Wld->m_GfxObj == nullptr) {
        return math::Vec3(0.0f, 0.0f, 0.0f);
    }
    gfx::Camera* camera = ::g_Wld->m_GfxObj->getCamera3d();
    const hid::BasePad& pad = GetPlayerPad(player);
    return KeepInside(camera, from, GetDirection(camera, pad.m_Sticks[0], pad.m_Sticks[1]));
}

bool GetPlace(int player, f32 place[3]) {
    if (player == 1 && brothers::GetFigure(place)) {
        return true;
    }
    const wld::chr::Chr* party = GetInterludeFigure(player);
    party = party != nullptr ? party : GetCharacter(player);
    if (party == nullptr) {
        return false;
    }
    place[0] = party->m_Position.get_x();
    place[1] = party->m_Position.get_y();
    place[2] = party->m_Position.get_z();
    return true;
}

bool GetHead(int player, f32 place[3]) {
    if (player == 1 && brothers::GetFigure(place)) {
        place[1] += LUIGI_HEIGHT;
        return true;
    }
    wld::chr::Chr* chr = player == 0 ? static_cast<wld::chr::Chr*>(GetMario()) : GetInterludeFigure(player);
    chr = chr != nullptr || player == 0 ? chr : GetCharacter(player);
    if (chr == nullptr || !chr->isVisible()) {
        return false;
    }
    place[0] = chr->m_Position.get_x();
    place[1] = chr->m_Position.get_y() + chr->m_HitHeight;
    place[2] = chr->m_Position.get_z();
    return true;
}

s32 GetGuest(int player) { return HasGuest(player) ? FindGuest()->m_PartyMemberType : 0; }

s32 GetCompanion(int player) {
    const Companion& companion = Get().companions[player];
    return companion.handle.get() != nullptr ? companion.id : 0;
}

bool IsLent(s32 id) { return id > 0 && id < pouch::PARTY_COUNT && !pouch::g_PouchData->party[id].joined; }

s32 GetNextLent(s32 id) { return IsLent(id) ? ChooseLent(id) : 0; }

bool IsCompanion(s32 id) {
    for (int player = 1; player < PLAYER_COUNT; player++) {
        if (GetCompanion(player) == id) {
            return true;
        }
    }
    return false;
}

void ChangeCompanion(int player, s32 id) {
    TakeOut(&Get().companions[player]);
    Get().companions[player].wanted = id;
    s_Chosen[player] = id != 0 ? id : s_Chosen[player];
}

bool ChangePlaces(int player) {
    Companion& companion = Get().companions[player];
    Party* const next = companion.handle.get();
    Party* const partner = party::g_Manager != nullptr ? party::g_Manager->m_Following : nullptr;
    if (next == nullptr || partner == nullptr || !companion.isFollowing) {
        return false;
    }
    const s32 id = pouch::g_PouchData->followingParty;
    party::g_Manager->removeParty(partner);
    party::g_Manager->removeParty(next);
    party::g_Manager->addParty(next, false);
    party::g_Manager->addParty(partner, true);
    pouch::g_PouchData->followingParty = companion.id;
    companion.handle = party::PartyHandle(partner);
    companion.id = id;
    s_Chosen[player] = id;  // should the room change before they change back
    return true;
}

void UpdateCompanions() {
    Field& field = Get();
    const bool isFree = IsFieldFree();
    field.freeFrames = isFree ? field.freeFrames + 1 : 0;
    field.busyFrames = isFree ? 0 : field.busyFrames + 1;
    if (party::g_Manager == nullptr) {
        return;
    }
    const bool isMarios = pouch::g_PouchData->side == pouch::SIDE_MARIO;  // Peach and Bowser have others (interludes.cpp)
    for (int player = 1; player < PLAYER_COUNT; player++) {
        Companion& companion = field.companions[player];
        Party* party = companion.handle.get();
        if (player < GetFirstCompanionPlayer()) {
            if (isFree && party != nullptr && !IsGrabbing()) {
                TakeOut(&companion);  // the option was turned off: this player has Mario's partner again
            }
            continue;
        }
        if (party == nullptr) {
            // Never there, or gone with the last map.
            const s32 wanted = companion.wanted;
            companion = Companion();
            companion.wanted = wanted;
            // While Mario's own is away there are none: the game would take the companion for him. Before the first comes it takes nobody.
            const s32 id = isMarios && IsPlaying(player) && !HasGuest(player) && field.freeFrames > SETTLE_FRAMES && (pouch::g_PouchData->followingParty != 0 || HasNobodyYet()) &&
                                   party::g_Manager->getActivePartyList().size() < PARTY_MAX &&
                                   (wanted == 0 || wanted != pouch::g_PouchData->followingParty)
                               ? (wanted != 0 ? wanted : ChoosePartner(player))
                               : 0;
            if (id != 0) {
                companion.wanted = 0;
                BringIn(&companion, id);
                s_Chosen[player] = id;  // also one that nobody chose: the same again in the next room
            }
            continue;
        }
        if (isFree && !IsGrabbing() && (!isMarios || (!IsPlaying(player) && GetKeptSeconds(player) == 0) || (pouch::g_PouchData->followingParty == 0 && !HasNobodyYet()) || companion.id == pouch::g_PouchData->followingParty || HasGuest(player) || !MayStay(companion.id))) {
            TakeOut(&companion);
            continue;
        }
        if (!companion.isFollowing) {
            if (isFree && party->isStateReady()) {
                party::g_Manager->addParty(party, true);
                party->resetFollow(true);
                party->show();
                companion.isFollowing = true;
            }
            continue;
        }
        if (IsLent(companion.id)) {
            Tint(party, player);
        }
        // A scene places Mario's own partner and knows nothing of this one.
        if (field.busyFrames > EVENT_FRAMES && !IsTalking() && !companion.isHidden && !pce_IsBattleOn() && party->isVisible()) {
            party->hide();
            companion.isHidden = true;
        } else if (isFree && companion.isHidden) {
            party->show();
            companion.isHidden = false;
        }
    }
}

}  // namespace coop
}  // namespace pce

void pce_CoopWalk(wld::fld::party::Party* party) {
    using namespace pce::coop;
    int player = 0;
    for (int i = 1; i < PLAYER_COUNT && player == 0; i++) {
        player = IsPlaying(i) && GetCharacter(i) == party ? i : 0;
    }
    if (player == 0) {
        return;
    }
    Walker& walker = Get().walkers[player];
    if (!CanWalk(party) || ::g_Wld == nullptr || ::g_Wld->m_GfxObj == nullptr) {
        walker.isWalking = false;
        return;
    }
    const hid::BasePad& pad = GetPlayerPad(player);
    gfx::Camera* camera = ::g_Wld->m_GfxObj->getCamera3d();
    math::Vec3 way = GetDirection(camera, pad.m_Sticks[0], pad.m_Sticks[1]);
    const bool isPushed = way.Length() > 0.0f;
    const bool jumps = (pad.m_Trigger & hid::PAD_A) != 0;
    if (isPushed || jumps) {
        walker.isWalking = true;
    }
    if (((pad.m_Trigger | hid::g_Manager->m_PadTrigger) & hid::PAD_Y) != 0) {  // (player 1's Y calls all of them)
        walker.isWalking = false;  // back to Mario's side
    }
    // Left behind by the camera: it comes after Mario again.
    walker.outsideFrames = party->isOutOfScreen() && !isPushed && !pce::split::LetsRoam() ? walker.outsideFrames + 1 : 0;
    if (walker.outsideFrames > OUTSIDE_FRAMES) {
        walker.isWalking = false;
    }
    if (!walker.isWalking) {
        return;
    }
    way = KeepInside(camera, party->m_Position, way);

    const f32 length = way.Length();
    if (length > 0.0f) {
        walker.direction = way * (1.0f / length);
    }
    // The partner's states stand, walk and run by the distance to its target, and it heads for m_FollowDest.
    const f32 radius = party::state::FollowRadius(party);
    party->m_TargetDistance = length <= 0.0f ? 0.0f : length < STICK_RUN ? radius + 1.2f : radius * 1.5f + 1.5f;
    party->m_FollowDest = party->m_Position + walker.direction * (length > 0.0f ? AHEAD : 0.01f);
    party->m_FollowMinDistance = 0.0f;
    party->m_LostLevel = party::LOST_LEVEL_TRACE;
    party->m_LostCount = 0;
    party->m_StuckCount = 0;
    // It hops when its player says so, and not after Mario.
    party->m_FollowPointJump = false;
    party->m_JumpWait = 0;
    const bool isFloating = party->m_Data != nullptr && party->m_Data->floating;
    if (jumps && party->isGrounded() && !isFloating && !party->m_JumpDisabled) {
        party->m_FollowJump = true;
    }
}
