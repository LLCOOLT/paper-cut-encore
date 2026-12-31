// A room that several players of the shared adventure (features/online/world.cpp) are in at once is one room: its enemies stand, run and look
// the same in all their games, what one beats is beaten for the others, a block, a switch or a chest that one works is
// worked in every game, an item that one picks up is gone, and the guests go along when the host leaves by a door.
//
// Every game has its rooms and runs them itself. For the time that others are in it, the enemies of a room belong to the
// game that was there first (the host when two came at once). That one runs them as always and says where they are; the
// others hold back what theirs were about to do and put them there. A player who touches one starts the battle in his own
// game, as ever; the owner's enemy then waits until it is known how that ended. (Paper Cut: statesync_room_pc.c.)
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "collision/hit/hit_place.h"
#include "encore/coop.h"
#include "framework/mode.h"
#include "online/online.h"
#include "coop/struck.h"
#include "online_scene.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "tool_kit/tools.h"
#include "wld/fld/item/data.h"
#include "wld/fld/item/item.h"
#include "wld/fld/item/manager.h"
#include "wld/fld/item/state.h"
#include "wld/fld/manager.h"
#include "wld/fld/mobj/manager.h"
#include "wld/fld/mobj/mobj.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/npc/state.h"
#include "wld/fld/player/player.h"

namespace pce {
namespace online {
namespace {

namespace fld = ::wld::fld;
namespace hit = ::collision::hit;
using fld::item::Item;
using fld::mobj::Mobj;
using fld::npc::Npc;
using wld::chr::Chr;


enum Step : u8 {
    STEP_HERE = 1,  // the map a player is in, and since when
    STEP_FOES,      // the owner's enemies
    STEP_FIGHT,     // a player has begun to fight one, or has let it go
    STEP_BEATEN,
    STEP_HIT,       // a block, a switch: what hit it
    STEP_LOOK,      // a map object as it is after the scene in which a player worked it
    STEP_TAKEN,     // an item
    STEP_LEFT,      // the host has gone to another map
    STEP_THINGS,    // the owner's map objects: where they are, and whether they are seen
    STEP_STRAYS,    // what his enemies have thrown or called
};

const double THINGS_SECONDS = 0.25, THINGS_ALL_SECONDS = 3.0, STRAYS_LOST_SECONDS = 1.0;
const f32 THING_OFF = 0.2f;  // farther than this from the owner's it is put there
const double HERE_SECONDS = 1.0, HERE_LOST_SECONDS = 4.0;
const double FOES_SECONDS = 0.1, FOES_ALL_SECONDS = 1.0;
const double FIGHT_SECONDS = 600.0;
const f32 FOLLOW_SECONDS = 1.0f;  // the host is through the door by then
const double AFTER_SECONDS = 4.0;   // between two tries to go to another player's map
const f32 NEAR_ITEM = 3.0f;
const f32 EASE = 0.35f, JUMP = 6.0f;  // of what is left to correct in one frame, and how far it is put there at once
const double SHOWN_LATE = 0.05;    // seconds behind the slowest word of late, so that there is mostly a newer one to go toward
const double CARRY_SECONDS = 0.2;  // an enemy goes on in a line for so long when its next word is late
const u32 SHARED_PLACES = hit::HIT_PLACE_FLAG_HAMMER | hit::HIT_PLACE_FLAG_KNOCKUP | hit::HIT_PLACE_FLAG_STAMP |
                          hit::HIT_PLACE_FLAG_HIPATTACK | hit::HIT_PLACE_FLAG_HAMMER_KAITEN | hit::HIT_PLACE_FLAG_KOURAHIT |
                          hit::HIT_PLACE_FLAG_BLASTHIT | hit::HIT_PLACE_FLAG_WINDHIT | hit::HIT_PLACE_FLAG_KOOPABREATH |
                          hit::HIT_PLACE_FLAG_HAMMER_SHAKE_RANGE | hit::HIT_PLACE_FLAG_HAMMER_IMPACT_RANGE;

struct Presence {
    std::string map;
    f32 seconds = 0.0f;
    f32 place[3] = {};
    u8 side = 0;  // whom he plays, pouch::SIDE_*
    s32 floor = -1;  // of the Pit, as his game has it; -1: he doesn't say (0.1.0)
    double at = -100.0;
};
Presence s_Others[MAX_PLAYERS];
std::string s_Map;       // this player's
double s_Since = 0.0;    // he came
double s_HereAt = 0.0, s_FoesAt = 0.0, s_AllAt = 0.0;

struct FoeWord {
    f32 at[3] = {}, dir = 0.0f;
    std::string anime;
    bool isVisible = true;

    bool operator==(const FoeWord& other) const {
        return memcmp(at, other.at, sizeof(at)) == 0 && dir == other.dir && anime == other.anime && isVisible == other.isVisible;
    }
};
std::map<std::string, FoeWord> s_Said;   // the owner: as told last
std::set<std::string> s_Moving;          // and who is told once more when he stands, so that nobody carries him on

/** The others: where the owner has them, by his clock, the last few words. */
struct Heard {
    struct Sample {
        double at;
        FoeWord word;
    };
    std::vector<Sample> samples;
};
std::map<std::string, Heard> s_Heard;

/** How far the owner's clock is behind this one with the way of his words in it; the slowest of late counts. */
struct OwnerClock {
    bool isKnown = false;
    int owner = -1;
    double quickest = 0.0, slowest = 0.0;
};
OwnerClock s_Clock;

void HearClock(int owner, double said) {
    const double behind = GetTime() - said;
    if (!s_Clock.isKnown || s_Clock.owner != owner || fabs(behind - s_Clock.quickest) > 5.0) {
        s_Clock = {true, owner, behind, behind};
        s_Heard.clear();
        return;
    }
    // Both go slowly toward what the line does now: two clocks drift, and a line gets better again.
    s_Clock.quickest = behind < s_Clock.quickest ? behind : s_Clock.quickest + (behind - s_Clock.quickest) * 0.005;
    s_Clock.slowest = behind > s_Clock.slowest ? behind : s_Clock.slowest + (behind - s_Clock.slowest) * 0.02;
    s_Clock.slowest = std::min(s_Clock.slowest, s_Clock.quickest + 0.4);
}
std::map<std::string, double> s_Fights;  // in others' battles, and since when
std::map<std::string, s32> s_FoeStates;  // the own enemies' states, to see one go
std::set<std::string> s_Beaten;           // for those who come later
std::map<std::string, s32> s_MobjStates;
std::map<std::string, u32> s_MobjPlaces;
std::map<const Item*, bool> s_Items;     // whether it is taken
std::vector<std::string> s_Replayed;     // map objects that are worked because another player's were
std::string s_Fighting;                  // the enemy of this player's own battle
bool s_IsFoughtBeaten = false;           // another player has beaten it meanwhile
bool s_IsHolding = false;
std::string s_FollowTo, s_HostMap;       // the host's new map

struct ThingWord {
    f32 at[3] = {};
    bool isVisible = true;
    std::string anime;  // what it does: a machine that is played, a door that a scene opens

    bool operator==(const ThingWord& other) const { return memcmp(at, other.at, sizeof(at)) == 0 && isVisible == other.isVisible && anime == other.anime; }
};
std::map<std::string, ThingWord> s_SaidThings, s_HeardThings;
double s_ThingsAt = 0.0, s_AllThingsAt = 0.0, s_StraysAt = 0.0;
bool s_HasSaidStrays = false;

/** A minion or a thrown thing that only the owner's game has: a figure stands in for it here, which nothing can touch. */
struct Stray {
    Walk walk;
    math::Vec3 shown{0.0f, 0.0f, 0.0f};
    double at = 0.0;
    bool isSeen = false;
};
std::map<std::string, Stray> s_Strays;

void ForgetStrays() {
    for (int i = 0; i < MAX_STRAYS && !s_Strays.empty(); i++) {
        HideWalker(MAX_WALKERS + MAX_ECHOES + i);
    }
    s_Strays.clear();
}

void Forget() {
    ForgetStrays();
    s_SaidThings.clear();
    s_HeardThings.clear();
    s_Said.clear();
    s_Moving.clear();
    s_Heard.clear();
    s_Fights.clear();
    s_FoeStates.clear();
    s_Beaten.clear();
    s_MobjStates.clear();
    s_MobjPlaces.clear();
    s_Items.clear();
    s_Replayed.clear();
    s_IsHolding = false;
}

/** Two in one map of the Pit are in one room only on the same floor. */
bool IsElsewhereInPit(const Presence& other) { return IsInPit(s_Map) && other.floor >= 0 && GetRoomFloor() >= 0 && other.floor != GetRoomFloor(); }

bool IsHereToo(int seat) {
    const Presence& other = s_Others[seat];
    return seat != GetRoom().getSeat() && GetRoom().getPlayer(seat).isHere && other.map == s_Map && !s_Map.empty() && !IsElsewhereInPit(other) &&
           GetTime() - other.at < HERE_LOST_SECONDS;
}

bool IsAnyoneHere() {
    for (int seat = 0; seat < MAX_PLAYERS; seat++) {
        if (IsHereToo(seat)) {
            return true;
        }
    }
    return false;
}

/**
 * Whose enemies the room has: who has been in it the longest, and of two who came together the first seat. While a scene
 * of the host's is seen by the others, its people are his.
 */
int GetOwner() {
    if (IsSceneShared()) {
        return 0;
    }
    int owner = GetRoom().getSeat();
    f32 longest = static_cast<f32>(GetTime() - s_Since);
    for (int seat = 0; seat < MAX_PLAYERS; seat++) {
        if (!IsHereToo(seat)) {
            continue;
        }
        const f32 seconds = s_Others[seat].seconds + static_cast<f32>(GetTime() - s_Others[seat].at);
        if (seconds > longest + 1.0f || (seconds > longest - 1.0f && seat < owner)) {
            owner = seat;
            longest = seconds;
        }
    }
    return owner;
}

void Say(Step step, const Writer& rest, bool isReliable = true) {
    Writer writer;
    writer.put(step).text(s_Map);
    writer.bytes.insert(writer.bytes.end(), rest.bytes.begin(), rest.bytes.end());
    GetRoom().send(MESSAGE_ROOM, writer.bytes, EVERYONE, isReliable);
}

s32 GetState(const Npc* npc) {
    return npc->m_StateMachine->m_Current != nullptr ? npc->m_StateMachine->m_Current->m_Id : -1;
}

bool IsGone(s32 state) { return state == fld::npc::NPC_STATE_ZOMBIE || state == fld::npc::NPC_STATE_DEAD; }

/** Those that are shared: the enemies the map itself has. What one of them throws or calls belongs to its game alone. */
bool IsSharedFoe(const Npc* npc) { return npc->m_IsEnemy && !npc->m_IsChild && npc->m_Dispos.npcId != nullptr && npc->m_StateReady; }

/** Those that the owner places for everybody: the enemies and everybody else whom the map has. */
bool IsShown(const Npc* npc) { return npc->m_StateReady && npc->m_Name[0] != '\0' && (!npc->m_IsEnemy || IsSharedFoe(npc)); }

template <class F>
void EachNpc(F run) {
    if (fld::npc::g_Manager == nullptr) {
        return;
    }
    for (Chr& chr : fld::npc::g_Manager->m_ChrList) {
        Npc* const npc = static_cast<Npc*>(&chr);
        if (IsShown(npc)) {
            run(npc);
        }
    }
}

template <class F>
void EachFoe(F run) {
    if (fld::npc::g_Manager == nullptr) {
        return;
    }
    for (Chr& chr : fld::npc::g_Manager->m_ChrList) {
        Npc* const npc = static_cast<Npc*>(&chr);
        if (IsSharedFoe(npc)) {
            run(npc);
        }
    }
}

Npc* FindFoe(const std::string& name) {
    Npc* const npc = fld::npc::g_Manager != nullptr ? fld::npc::g_Manager->find(name.c_str()) : nullptr;
    return npc != nullptr && IsSharedFoe(npc) ? npc : nullptr;
}

/** Holds back or lets go on what an enemy does by itself. A touch still runs its own script. */
void Hold(Npc* npc, bool isHeld) {
    for (const s32 type : {fld::npc::ACTION_TYPE_MAIN, fld::npc::ACTION_TYPE_FIND, fld::npc::ACTION_TYPE_LOST, fld::npc::ACTION_TYPE_RETURN}) {
        if (static_cast<u32>(type) >= npc->m_ActionScripts.m_Num) {
            continue;
        }
        as::Context* const context = npc->m_ActionScripts.m_Funcs[type].m_Context.get();
        if (context != nullptr && context->m_State == as::Context::STATE_RUNNING && (context->m_PauseCount != 0) != isHeld) {
            context->m_PauseCount = isHeld ? 1 : 0;
        }
    }
}

void LetGo() {
    if (s_IsHolding) {
        s_IsHolding = false;
        EachNpc([](Npc* npc) { Hold(npc, false); });
    }
}

FoeWord Read(Npc* npc) {
    FoeWord word;
    for (int i = 0; i < 3; i++) {
        word.at[i] = npc->m_Position._v[i];
    }
    word.dir = npc->m_Dir;
    word.anime = npc->m_ModelLoads.m_AnimeNames.empty() ? "" : npc->m_ModelLoads.m_AnimeNames[0];
    word.isVisible = npc->isVisible();
    return word;
}

/** The owner: his enemies, those that did something ten times a second and all of them now and then. */
void TellFoes() {
    const double now = GetTime();
    if (now < s_FoesAt) {
        return;
    }
    s_FoesAt = now + FOES_SECONDS;
    const bool isAll = now >= s_AllAt;
    s_AllAt = isAll ? now + FOES_ALL_SECONDS : s_AllAt;
    Writer list;
    u8 count = 0;
    EachNpc([&](Npc* npc) {
        const FoeWord word = Read(npc);
        FoeWord& said = s_Said[npc->m_Name];
        if (count < 60 && !IsGone(GetState(npc)) && (isAll || !(said == word) || s_Moving.count(npc->m_Name) != 0)) {
            if (said == word) {
                s_Moving.erase(npc->m_Name);
            } else {
                s_Moving.insert(npc->m_Name);
            }
            said = word;
            count++;
            list.text(npc->m_Name).put(word.at[0]).put(word.at[1]).put(word.at[2]).put(word.dir).text(word.anime).put<u8>(word.isVisible);
        }
    });
    if (count > 0) {
        Writer writer;
        writer.put<double>(now).put(count);
        writer.bytes.insert(writer.bytes.end(), list.bytes.begin(), list.bytes.end());
        Say(STEP_FOES, writer, false);
    }
}

/** Where the owner has an enemy at the moment that is drawn: between two of his words, or a little further in the same line. */
FoeWord GetWordNow(const Heard& heard) {
    const std::vector<Heard::Sample>& samples = heard.samples;
    const double shown = GetTime() - s_Clock.slowest - FOES_SECONDS - SHOWN_LATE;
    size_t next = 0;
    while (next < samples.size() && samples[next].at <= shown) {
        next++;
    }
    if (next == 0) {
        return samples.front().word;
    }
    const bool isLate = next == samples.size();
    if (isLate && next < 2) {
        return samples.back().word;
    }
    const Heard::Sample& to = isLate ? samples[next - 1] : samples[next];
    Heard::Sample from = isLate ? samples[next - 2] : samples[next - 1];
    // An enemy that stands isn't told: it has gone the way only since the word before the newer one was due.
    from.at = std::max(from.at, to.at - 1.5 * FOES_SECONDS);
    const double length = std::max(to.at - from.at, 0.001);
    const double part = std::clamp((shown - from.at) / length, 0.0, 1.0 + CARRY_SECONDS / length);
    FoeWord word = part < 1.0 ? from.word : to.word;
    f32 way = 0.0f;
    for (int i = 0; i < 3; i++) {
        way += fabsf(to.word.at[i] - from.word.at[i]);
    }
    if (way > JUMP) {
        return word;  // put there, not walked
    }
    // Only along the ground beyond the last word: a jump would go on up.
    for (int i = 0; i < 3; i++) {
        const f32 share = static_cast<f32>(i == 1 ? std::min(part, 1.0) : shown - to.at > CARRY_SECONDS ? 1.0 : part);
        word.at[i] = from.word.at[i] + (to.word.at[i] - from.word.at[i]) * share;
    }
    return word;
}

/** Everybody else: the owner's enemies in the places of the own ones. */
void ShowFoes() {
    s_IsHolding = true;
    EachNpc([](Npc* npc) {
        const auto heard = s_Heard.find(npc->m_Name);
        const s32 state = GetState(npc);
        const bool isIdle = state == fld::npc::NPC_STATE_NORMAL || state == fld::npc::NPC_STATE_FIND_PLAYER ||
                            state == fld::npc::NPC_STATE_LOST_PLAYER || state == fld::npc::NPC_STATE_RETURN;
        if (heard == s_Heard.end() || heard->second.samples.empty() || !isIdle || s_Fighting == npc->m_Name) {
            return;
        }
        Hold(npc, true);
        const FoeWord word = GetWordNow(heard->second);
        const f32 x = word.at[0] - npc->m_Position.get_x(), y = word.at[1] - npc->m_Position.get_y(),
                  z = word.at[2] - npc->m_Position.get_z();
        const f32 off = fabsf(x) + fabsf(y) + fabsf(z);
        const f32 part = off > JUMP || off < 0.5f ? 1.0f : EASE;
        npc->setPos(npc->m_Position.get_x() + x * part, npc->m_Position.get_y() + y * part, npc->m_Position.get_z() + z * part);
        npc->m_FallSpeed = 0.0f;
        npc->m_Dir = word.dir;
        npc->applyDir(false, false);
        if (!word.anime.empty() && !npc->m_ModelLoads.m_AnimeNames.empty() && npc->m_ModelLoads.m_AnimeNames[0] != word.anime.c_str() &&
            npc->m_ModelLoads.hasAnime(word.anime.c_str(), npc->m_ModelLoads.m_ModelStyle, true)) {
            npc->changeAnime(word.anime.c_str(), 0, 4.0f, false, false);
        }
        if (npc->isVisible() != word.isVisible) {
            if (word.isVisible) {
                npc->show();
            } else {
                npc->hide();
            }
        }
    });
}

/** An enemy that another player has beaten. */
void GoAway(const std::string& name) {
    if (name.size() < 64 && s_Beaten.size() < 200) {
        s_Beaten.insert(name);
    }
    Npc* const npc = FindFoe(name);
    if (npc != nullptr && !IsGone(GetState(npc))) {
        fprintf(stderr, "[online] room: %s was beaten by another player\n", name.c_str());
        Hold(npc, false);
        npc->hide();
        s_FoeStates[name] = fld::npc::NPC_STATE_ZOMBIE;
        npc->changeState(fld::npc::NPC_STATE_ZOMBIE, false);
    }
}

/** What this player did to an enemy: he fights it, it is beaten, or he has let it go. */
void WatchFoes() {
    const bool isInBattle = tools::IsInBattle() || fld::g_Manager->m_NpcManager->m_BattleEntries.size() > 0;
    if (isInBattle && s_Fighting.empty() && fld::g_Manager->m_NpcManager->m_BattleEntries.size() > 0) {
        const Npc* const npc = fld::g_Manager->m_NpcManager->m_BattleEntries[0].get();
        if (npc != nullptr && IsSharedFoe(npc)) {
            s_Fighting = npc->m_Name;
            Say(STEP_FIGHT, Writer().text(s_Fighting).put<u8>(1));
        }
    } else if (!isInBattle && !s_Fighting.empty() && tools::IsFieldFree()) {
        Say(STEP_FIGHT, Writer().text(s_Fighting).put<u8>(0));
        if (s_IsFoughtBeaten) {
            GoAway(s_Fighting);  // he has let go one that is beaten elsewhere
        }
        s_IsFoughtBeaten = false;
        s_Fighting.clear();
    }
    EachFoe([](Npc* npc) {
        const s32 state = GetState(npc);
        const auto before = s_FoeStates.find(npc->m_Name);
        if (IsGone(state) && before != s_FoeStates.end() && !IsGone(before->second) && npc->m_Dispos.isDefeated()) {
            fprintf(stderr, "[online] room: %s is beaten here\n", npc->m_Name);
            s_Beaten.insert(npc->m_Name);
            Say(STEP_BEATEN, Writer().text(npc->m_Name));
        }
        s_FoeStates[npc->m_Name] = state;
    });
    // The owner's enemy stands still while another player fights it.
    for (auto it = s_Fights.begin(); it != s_Fights.end();) {
        Npc* const npc = FindFoe(it->first);
        const bool isOver = npc == nullptr || GetTime() - it->second > FIGHT_SECONDS;
        if (npc != nullptr) {
            Hold(npc, !isOver);
        }
        it = isOver ? s_Fights.erase(it) : std::next(it);
    }
}

template <class F>
void EachMobj(F run) {
    if (fld::g_Manager == nullptr || fld::g_Manager->m_MobjManager == nullptr) {
        return;
    }
    for (Chr& chr : fld::g_Manager->m_MobjManager->m_ChrList) {
        Mobj* const mobj = static_cast<Mobj*>(&chr);
        if (mobj->m_StateReady && mobj->m_StateManager->m_Current != nullptr) {
            run(mobj);
        }
    }
}

Mobj* FindMobj(const std::string& name) {
    Mobj* found = nullptr;
    EachMobj([&](Mobj* mobj) { found = name == mobj->m_Name ? mobj : found; });
    return found;
}

/** What was worked in this game: a hit is one in every game; a scene is this player's, and the others see how it ends. */
void WatchMobjs() {
    EachMobj([](Mobj* mobj) {
        const s32 state = mobj->m_StateManager->m_Current->m_Id;
        const auto before = s_MobjStates.find(mobj->m_Name);
        const bool isNew = before == s_MobjStates.end();
        const s32 last = isNew ? state : before->second;
        s_MobjStates[mobj->m_Name] = state;
        if (state == last) {
            return;
        }
        if (state == fld::mobj::MOBJ_STATE_REACTION) {
            const auto replayed = std::find(s_Replayed.begin(), s_Replayed.end(), mobj->m_Name);
            if (replayed != s_Replayed.end()) {
                s_Replayed.erase(replayed);
                s_MobjPlaces[mobj->m_Name] = 0;
                return;
            }
            const u32 place = static_cast<u32>(mobj->m_ReactionHitPlace);
            s_MobjPlaces[mobj->m_Name] = place;
            if ((place & SHARED_PLACES) != 0) {
                fprintf(stderr, "[online] room: %s is hit here (%x)\n", mobj->m_Name, place);
                Say(STEP_HIT, Writer().text(mobj->m_Name).put<u32>(place & SHARED_PLACES));
            }
        } else if (last == fld::mobj::MOBJ_STATE_REACTION && s_MobjPlaces[mobj->m_Name] != 0 &&
                   (s_MobjPlaces[mobj->m_Name] & SHARED_PLACES) == 0) {
            const std::string anime = mobj->m_ModelLoads.m_AnimeNames.empty() ? "" : mobj->m_ModelLoads.m_AnimeNames[0].c_str();
            Say(STEP_LOOK, Writer().text(mobj->m_Name).text(anime).put<u8>(mobj->isVisible()).put<u32>(mobj->m_ReactionFlags));
        }
    });
}

/** The owner: his map objects that have moved, or are hidden or shown, and all of them now and then. */
void TellThings() {
    const double now = GetTime();
    if (now < s_ThingsAt) {
        return;
    }
    s_ThingsAt = now + THINGS_SECONDS;
    const bool isAll = now >= s_AllThingsAt;
    s_AllThingsAt = isAll ? now + THINGS_ALL_SECONDS : s_AllThingsAt;
    Writer list;
    u8 count = 0;
    EachMobj([&](Mobj* mobj) {
        ThingWord word;
        for (int i = 0; i < 3; i++) {
            word.at[i] = mobj->m_Position._v[i];
        }
        word.isVisible = mobj->isVisible();
        word.anime = mobj->m_ModelLoads.m_AnimeNames.empty() ? "" : mobj->m_ModelLoads.m_AnimeNames[0].c_str();
        const auto said = s_SaidThings.find(mobj->m_Name);
        const bool isNew = said == s_SaidThings.end();
        if (count < 100 && mobj->m_Name[0] != '\0' && (isAll || isNew || !(said->second == word))) {
            s_SaidThings[mobj->m_Name] = word;
            count++;
            list.text(mobj->m_Name).put(word.at[0]).put(word.at[1]).put(word.at[2]).put<u8>(word.isVisible).text(word.anime);
        }
    });
    if (count > 0) {
        Writer writer;
        writer.put(count);
        writer.bytes.insert(writer.bytes.end(), list.bytes.begin(), list.bytes.end());
        Say(STEP_THINGS, writer, false);
    }
}

/** The walls of a house: open where this game's own player is inside, or where he looks on (online/houses.cpp). */
bool IsHouse(const Mobj& mobj) { return !mobj.m_HouseId.empty() && "Mobj_" + mobj.m_HouseId == &mobj.m_Name[0]; }

/** Everybody else: each word is used once, as the things' own scripts go on here (Paper Cut does the same). */
void ShowThings() {
    for (const auto& one : s_HeardThings) {
        Mobj* const mobj = FindMobj(one.first);
        // (one that is being worked is in the hands of its own script)
        if (mobj == nullptr || IsHouse(*mobj) || mobj->m_StateManager->m_Current->m_Id != fld::mobj::MOBJ_STATE_WAIT) {
            continue;
        }
        const ThingWord& word = one.second;
        const math::Vec3 place(word.at[0], word.at[1], word.at[2]);
        if ((mobj->m_Position - place).Length() > THING_OFF) {
            mobj->setPos(word.at[0], word.at[1], word.at[2]);
        }
        if (!word.anime.empty() && !mobj->m_ModelLoads.m_AnimeNames.empty() && mobj->m_ModelLoads.m_AnimeNames[0] != word.anime.c_str() &&
            mobj->m_ModelLoads.hasAnime(word.anime.c_str(), mobj->m_ModelLoads.m_ModelStyle, true)) {
            mobj->changeAnime(word.anime.c_str(), 0, 0.0f, false, false);
        }
        if (mobj->isVisible() != word.isVisible) {
            fprintf(stderr, "[online] room: %s is %s as in the owner's room\n", one.first.c_str(), word.isVisible ? "shown" : "hidden");
            if (word.isVisible) {
                mobj->show();
            } else {
                mobj->hide();
            }
        }
    }
    s_HeardThings.clear();
}

/** The owner: what his enemies have made since the map began. The others' enemies are held and make nothing. */
void TellStrays() {
    const double now = GetTime();
    if (now < s_StraysAt || fld::npc::g_Manager == nullptr) {
        return;
    }
    s_StraysAt = now + FOES_SECONDS;
    Writer list;
    u8 count = 0;
    for (Chr& chr : fld::npc::g_Manager->m_ChrList) {
        Npc* const npc = static_cast<Npc*>(&chr);
        Walk walk;
        if (count < MAX_STRAYS && npc->m_StateReady && npc->m_IsEnemy && !IsSharedFoe(npc) && !IsGone(GetState(npc)) && npc->m_Name[0] != '\0' &&
            ReadNpcWalk(npc, &walk)) {
            count++;
            list.text(npc->m_Name).text(walk.model).text(walk.motion).text(walk.anime).put(walk.style).put<u8>(walk.isFlipped).put(walk.turn);
            for (const math::Vec3& vector : {walk.place, walk.scale}) {
                list.put(vector.get_x()).put(vector.get_y()).put(vector.get_z());
            }
        }
    }
    if (count > 0 || s_HasSaidStrays) {
        s_HasSaidStrays = count > 0;
        Writer writer;
        writer.put(count);
        writer.bytes.insert(writer.bytes.end(), list.bytes.begin(), list.bytes.end());
        Say(STEP_STRAYS, writer, false);
    }
}

void TakeStrays(Reader* reader) {
    std::map<std::string, Stray> now;
    const u8 count = reader->get<u8>();
    for (int i = 0; i < count && i < MAX_STRAYS && reader->isGood; i++) {
        const std::string name = reader->text();
        Stray stray;
        stray.walk.isNpc = true;
        stray.walk.model = reader->text();
        stray.walk.motion = reader->text();
        stray.walk.anime = reader->text();
        stray.walk.style = reader->get<u8>();
        stray.walk.isFlipped = reader->get<u8>() != 0;
        stray.walk.turn = reader->get<f32>();
        f32 values[6];
        for (f32& value : values) {
            value = reader->get<f32>();
            reader->isGood = reader->isGood && isfinite(value) && fabsf(value) < 100000.0f;
        }
        reader->isGood = reader->isGood && isfinite(stray.walk.turn) && stray.walk.style < 6;
        stray.walk.place = math::Vec3(values[0], values[1], values[2]);
        stray.walk.scale = math::Vec3(values[3], values[4], values[5]);
        stray.at = GetTime();
        const auto before = s_Strays.find(name);
        stray.isSeen = before != s_Strays.end() && before->second.isSeen;
        stray.shown = stray.isSeen ? before->second.shown : stray.walk.place;
        now[name] = stray;
    }
    if (reader->isGood) {
        if (now.empty()) {
            ForgetStrays();
        }
        s_Strays = std::move(now);
    }
}

void ShowStrays() {
    int slot = 0;
    for (auto& one : s_Strays) {
        Stray& stray = one.second;
        if (GetTime() - stray.at > STRAYS_LOST_SECONDS) {
            ForgetStrays();
            return;
        }
        const math::Vec3 left = stray.walk.place - stray.shown;
        stray.shown = left.Length() > JUMP ? stray.walk.place : stray.shown + left * EASE;
        Walk walk = stray.walk;
        walk.place = stray.shown;
        stray.isSeen = true;
        ShowWalker(MAX_WALKERS + MAX_ECHOES + slot++, walk);
    }
    for (; slot < MAX_STRAYS; slot++) {
        HideWalker(MAX_WALKERS + MAX_ECHOES + slot);
    }
}

template <class F>
void EachItem(F run) {
    if (fld::item::g_Manager == nullptr) {
        return;
    }
    for (Chr& chr : fld::item::g_Manager->m_ChrList) {
        Item* const item = static_cast<Item*>(&chr);
        if (item->m_StateReady && item->m_Data != nullptr) {
            run(item);
        }
    }
}

void WatchItems() {
    std::map<const Item*, bool> now;
    EachItem([&](Item* item) {
        const auto before = s_Items.find(item);
        if (item->m_GetItem && before != s_Items.end() && !before->second) {
            Say(STEP_TAKEN, Writer().text(item->m_Data->id).put(item->m_Position.get_x()).put(item->m_Position.get_y())
                                .put(item->m_Position.get_z()).text(item->m_Name));
        }
        now[item] = item->m_GetItem;
    });
    s_Items = std::move(now);
}

/** Another player has it: the same one here goes, and is not told back. */
void TakeAway(const std::string& id, const math::Vec3& place, const std::string& name) {
    Item* nearest = nullptr;
    f32 best = NEAR_ITEM;
    EachItem([&](Item* item) {
        const f32 distance = name == item->m_Name ? 0.0f : (item->m_Position - place).Length();
        if (!item->m_GetItem && id == item->m_Data->id && distance <= best) {
            best = distance;
            nearest = item;
        }
    });
    if (nearest != nullptr) {
        fprintf(stderr, "[online] room: %s was taken by another player\n", id.c_str());
        nearest->m_StatusFlags |= wld::chr::STATUS_NO_TOUCH;
        nearest->hide();
        s_Items.erase(nearest);
        nearest->changeState(fld::item::ITEM_STATE_ZOMBIE);
    }
}

void Take(const Room::Message& message) {
    Reader reader(message.bytes);
    const u8 step = reader.get<u8>();
    const std::string map = reader.text();
    if (!reader.isGood) {
        return;
    }
    if (step == STEP_HERE) {
        Presence& other = s_Others[message.from];
        other.seconds = reader.get<f32>();
        other.seconds = isfinite(other.seconds) ? other.seconds : 0.0f;
        for (f32& value : other.place) {
            value = reader.get<f32>();
            value = isfinite(value) ? value : 0.0f;
        }
        other.side = std::min<u8>(reader.get<u8>(), pouch::SIDE_KOOPA);
        const s32 floor = reader.left() != 0 ? reader.get<s16>() : -1;
        other.floor = floor < 100 ? floor : -1;
        other.map = map;
        other.at = GetTime();
        if (map == s_Map && other.seconds < 4.0f && IsWorldShared() && !IsElsewhereInPit(other)) {
            // Who has just come has them all again. Said more than once, as his map may not be up yet.
            for (const std::string& name : s_Beaten) {
                Say(STEP_BEATEN, Writer().text(name));
            }
        }
        return;
    }
    if (step == STEP_LEFT) {
        if (message.from == 0 && !GetRoom().isHost()) {
            s_FollowTo = reader.text();
            s_HostMap = map;
        }
        return;
    }
    if (map != s_Map || IsElsewhereInPit(s_Others[message.from]) || !tools::IsInGame() || tools::IsLoadingMap() || !IsWorldShared()) {
        return;  // (a room that is entered later is built from the story's flags, which came by themselves)
    }
    if (step == STEP_FOES) {
        const double at = reader.get<double>();
        if (!std::isfinite(at)) {
            return;
        }
        HearClock(message.from, at);
        const u8 count = reader.get<u8>();
        for (int i = 0; i < count && reader.isGood; i++) {
            const std::string name = reader.text();
            FoeWord word;
            for (f32& value : word.at) {
                value = reader.get<f32>();
                reader.isGood = reader.isGood && isfinite(value) && fabsf(value) < 100000.0f;
            }
            word.dir = reader.get<f32>();
            word.anime = reader.text();
            word.isVisible = reader.get<u8>() != 0;
            // (names that this map doesn't have are of no use, and would only gather)
            if (reader.isGood && isfinite(word.dir) && s_Heard.size() < 500) {
                std::vector<Heard::Sample>& samples = s_Heard[name].samples;
                if (!samples.empty() && samples.back().at >= at) {
                    continue;  // (older than what is known: these aren't kept in order on the way)
                }
                if (samples.size() >= 6) {
                    samples.erase(samples.begin());
                }
                samples.push_back({at, word});
            }
        }
    } else if (step == STEP_THINGS && message.from == GetOwner()) {
        const u8 count = reader.get<u8>();
        for (int i = 0; i < count && reader.isGood; i++) {
            const std::string name = reader.text();
            ThingWord word;
            for (f32& value : word.at) {
                value = reader.get<f32>();
                reader.isGood = reader.isGood && isfinite(value) && fabsf(value) < 100000.0f;
            }
            word.isVisible = reader.get<u8>() != 0;
            word.anime = reader.text();
            if (reader.isGood) {
                s_HeardThings[name] = word;
            }
        }
    } else if (step == STEP_STRAYS && message.from == GetOwner()) {
        TakeStrays(&reader);
    } else if (step == STEP_FIGHT) {
        const std::string name = reader.text();
        if (reader.get<u8>() != 0) {
            if (FindFoe(name) == nullptr) {
                return;
            }
            s_Fights[name] = GetTime();
        } else if (s_Fights.erase(name) != 0) {
            if (Npc* const npc = FindFoe(name)) {
                Hold(npc, false);
            }
        }
    } else if (step == STEP_BEATEN) {
        const std::string name = reader.text();
        s_Fights.erase(name);
        if (s_Fighting == name) {
            s_IsFoughtBeaten = true;
        } else {
            GoAway(name);
        }
    } else if (step == STEP_HIT) {
        const std::string name = reader.text();
        const u32 place = reader.get<u32>() & SHARED_PLACES;
        Mobj* const mobj = FindMobj(name);
        if (mobj != nullptr && mobj->m_StateManager->m_Current->m_Id == fld::mobj::MOBJ_STATE_WAIT) {
            // As in Paper Cut a switch pressed there is pressed here, its event and all. A chest, a save block or a heart block only shows
            // it: what it gives and says is of him who struck it, and comes with the shared adventure.
            const char* const id = mobj->getId();
            if (id != nullptr && strstr(id, "スイッチ") != nullptr) {
                coop::SetStruck(mobj, place);
            }
            mobj->directReaction(static_cast<s32>(place), false);
            if (mobj->m_StateManager->m_Current->m_Id == fld::mobj::MOBJ_STATE_REACTION) {
                fprintf(stderr, "[online] room: %s was hit by another player\n", name.c_str());
                s_Replayed.push_back(name);
            }
        }
    } else if (step == STEP_LOOK) {
        const std::string name = reader.text(), anime = reader.text();
        const bool isVisible = reader.get<u8>() != 0;
        const u32 reactions = reader.get<u32>();
        Mobj* const mobj = FindMobj(name);
        if (mobj != nullptr && reader.isGood && !IsHouse(*mobj) && mobj->m_StateManager->m_Current->m_Id == fld::mobj::MOBJ_STATE_WAIT) {
            fprintf(stderr, "[online] room: %s was worked by another player\n", name.c_str());
            if (!anime.empty() && mobj->m_ModelLoads.hasAnime(anime.c_str(), mobj->m_ModelLoads.m_ModelStyle, true)) {
                mobj->changeAnime(anime.c_str(), 0, 0.0f, false, false);
            }
            if (!isVisible) {
                mobj->hide();
            }
            mobj->m_ReactionFlags &= reactions;
        }
    } else if (step == STEP_TAKEN) {
        const std::string id = reader.text();
        const f32 x = reader.get<f32>(), y = reader.get<f32>(), z = reader.get<f32>();
        const std::string name = reader.text();
        if (reader.isGood && isfinite(x) && isfinite(y) && isfinite(z)) {
            TakeAway(id, math::Vec3(x, y, z), name);
        }
    }
}

/**
 * Down the Pit everybody is on the host's floor: a floor's room is mostly the map of the one before, so that no change of the map says
 * that the host has gone on.
 */
void FollowInPit() {
    static double s_At = 0.0;
    const Presence& host = s_Others[0];
    if (!IsInPit(s_Map) || !IsInPit(host.map) || host.floor < 0 || GetRoomFloor() < 0 || host.floor == GetRoomFloor() || host.seconds < FOLLOW_SECONDS ||
        GetTime() - host.at > HERE_LOST_SECONDS || GetTime() - s_At < AFTER_SECONDS || !FollowsHost() || !tools::IsFieldFree()) {
        return;
    }
    s_At = GetTime();
    const f32 at[4] = {host.place[0], host.place[1], host.place[2], 90.0f};
    fprintf(stderr, "[online] room: after the host from floor %d to %d\n", static_cast<int>(GetRoomFloor()) + 1, static_cast<int>(host.floor) + 1);
    pouch::g_Switch->setGsw(PIT_FLOOR, host.floor);
    if (tools::Warp(host.map, "", at)) {
        s_FollowTo.clear();
    }
}

/** A guest who was in the map that the host has left goes after him, as soon as the host stands in the new one. */
void Follow() {
    if (s_FollowTo.empty() || GetRoom().isHost()) {
        return;
    }
    if (!FollowsHost()) {
        s_FollowTo.clear();
        return;
    }
    if (s_Map == s_FollowTo || (s_HostMap != s_Map && !s_Map.empty())) {
        s_FollowTo.clear();  // there by himself, or he had gone his own way
        return;
    }
    const Presence& host = s_Others[0];
    if (host.map != s_FollowTo || host.seconds < FOLLOW_SECONDS || !tools::IsFieldFree()) {
        return;
    }
    const f32 at[4] = {host.place[0], host.place[1], host.place[2], 90.0f};
    fprintf(stderr, "[online] room: after the host to %s\n", s_FollowTo.c_str());
    // Into Peach's or Bowser's part, or out of it: the story of this game has not come to that by itself.
    pouch::g_PouchData->requestSide = host.side;
    if (tools::Warp(s_FollowTo, "", at)) {
        s_FollowTo.clear();
    }
}

tools::Task s_Task([] {
    static const bool s_IsListening = [] {
        Listen(MESSAGE_ROOM, Take);
        return true;
    }();
    (void)s_IsListening;
    if (!IsTogether() || !IsWorldShared() || !tools::IsInGame() || IsFileLent()) {
        LetGo();
        Forget();
        s_Map.clear();
        s_FollowTo.clear();
        return;
    }
    static bool s_IsLoading = false;
    if (tools::IsLoadingMap() || fld::g_Manager == nullptr) {
        // The map's things are gone or not there yet.
        Forget();
        s_IsLoading = true;
        return;
    }
    const double now = GetTime();
    const std::string map = GetMapName();
    if (s_IsLoading && map == s_Map && IsInPit(map)) {
        s_Since = now;  // (another floor in the same map: he has only just come)
        s_HereAt = 0.0;
    }
    s_IsLoading = false;
    if (const s32 hosts = GetHostsFloor(); hosts >= 0 && IsInPit(s_Others[0].map) && pouch::g_Switch->getGsw(PIT_FLOOR) != hosts) {
        // Before his next room is made from it: his own way down goes where the host is, and counts for nobody.
        pouch::g_Switch->setGsw(PIT_FLOOR, hosts);
    }
    if (map != s_Map) {
        if (GetRoom().isHost() && !s_Map.empty() && !map.empty()) {
            Say(STEP_LEFT, Writer().text(map));
        }
        Forget();
        s_Map = map;
        s_Since = now;
        s_HereAt = 0.0;
        s_Fighting.clear();
    }
    if (now >= s_HereAt) {
        s_HereAt = now + HERE_SECONDS;
        const math::Vec3 place = tools::GetMario() != nullptr ? tools::GetMario()->m_Position : math::Vec3(0.0f, 0.0f, 0.0f);
        Say(STEP_HERE, Writer().put<f32>(static_cast<f32>(now - s_Since)).put(place.get_x()).put(place.get_y()).put(place.get_z()).put<u8>(pouch::g_PouchData->side)
                           .put<s16>(static_cast<s16>(GetRoomFloor() >= 0 ? GetRoomFloor() : pouch::g_Switch->getGsw(PIT_FLOOR))), false);
    }
    Follow();
    if (!GetRoom().isHost()) {
        FollowInPit();
    }
    if (map.empty() || !IsAnyoneHere()) {
        LetGo();
        ForgetStrays();
        s_SaidThings.clear();
        s_Heard.clear();
        s_Said.clear();
        s_Moving.clear();
        return;
    }
    WatchFoes();
    WatchMobjs();
    WatchItems();
    if (tools::IsInBattle()) {
        ForgetStrays();  // (they would stand on the stage)
        return;
    }
    if (IsInOwnScene() && GetOwner() != GetRoom().getSeat()) {
        LetGo();  // the people of a scene or a talk of his own do what it says
        ForgetStrays();
    } else if (GetOwner() == GetRoom().getSeat()) {
        LetGo();
        s_Heard.clear();
        ForgetStrays();
        TellFoes();
        TellThings();
        TellStrays();
    } else {
        ShowFoes();
        ShowThings();
        ShowStrays();
    }
});

}  // namespace

s32 GetHostsFloor() { return !GetRoom().isHost() && GetRoom().isInRoom() ? s_Others[0].floor : -1; }

void GoAfter(int seat) {
    static double s_At = 0.0;
    if (seat < 0 || seat >= MAX_PLAYERS || GetTime() - s_At < AFTER_SECONDS || !tools::IsFieldFree()) {
        return;
    }
    const Presence& other = s_Others[seat];
    if (other.map.empty() || other.map == GetMapName() || other.seconds < FOLLOW_SECONDS || GetTime() - other.at > HERE_LOST_SECONDS) {
        return;
    }
    s_At = GetTime();
    const f32 at[4] = {other.place[0], other.place[1], other.place[2], 90.0f};
    fprintf(stderr, "[online] room: after player %d to %s\n", seat + 1, other.map.c_str());
    pouch::g_PouchData->requestSide = other.side;
    tools::Warp(other.map, "", at);
}

}  // namespace online
}  // namespace pce
