// Paper Cut's Paper Tower (port/postgame.h) in this game: 30 floors made of the game's own maps, each crossed from one way
// out to the other past flats that ask for Paper Mode, Tube Mode, the hammer, a Spring Jump and so on; every fifth floor is
// a battle of the Pit of 100 Trials. Which floor has what, its par and the records are Paper Cut's (port/paper_tower_plan.h),
// and so is what the page and the layer over the game show of a climb. Lengths are in this game's units, a tenth of the
// GameCube version's.
#include <math.h>
#include <stdio.h>

#include <algorithm>
#include <chrono>
#include <string>
#include <vector>

#include "as/context.h"
#include "encore/item_lists.h"
#include "as/register.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "hud/hud.h"
#include "math/vec3.h"
#include "lent_moves/lent_moves.h"
#include "mode_kit/kit.h"
#include "online/online.h"
#include "owed_prizes/owed_prizes.h"
#include "paper_cut/runs_start.h"
#include "port/date_seed.h"
#include "port/labs.h"
#include "port/paper_tower_plan.h"
#include "port/playbill.h"
#include "port/playmodes.h"
#include "port/results.h"
#include "port/rogue.h"
#include "port/settings.h"
#include "port/tr.h"
#include "port/ui_kit.h"
#include "paper_tower/together.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "runs/runs.h"
#include "title_menu/title_menu.h"
#include "wld/fld/manager.h"
#include "wld/fld/maplink/manager.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "ui/hud/hud.h"
#include "wld/fld/player/player.h"

namespace pce {
namespace {

using namespace modes;
using wld::fld::player::Player;

const char MODE[] = "paper_tower";

// The way is done a little before its end: at the end the game's own exit would lead Mario to the next map.
const f32 END = 0.9f, END_DISTANCE = 6.0f;
const f32 SHORTEST = 30.0f;  // a shorter way has no room for flats: its end isn't where it should be
const f32 REACH = 30.0f;     // to each side of the way
const f32 WIND_DEPTH = 7.0f, WIND_PUSH = 0.7f, WIND_PUSH_ACT = 0.06f;
const f32 TRAP_DEPTH = 1.8f;
const f32 SPOT_DEPTH = 4.0f, SPOT_RADIUS = 6.2f, SPOT_SPAN = 23.0f;
const f32 SPRING_REACH = 15.0f, SPRING_PUSH = 1.0f, SPRING_TOP = 11.0f;
const f32 HAMMER_REACH = 9.0f;
const f32 SWITCH_SIDE = 5.0f, SWITCH_REACH = 3.0f;
const f32 COIN_REACH = 3.0f;
const int CAUGHT_COOL = 6;
const int ARRIVAL_FRAMES = 1200;  // how long a room may keep Mario from walking
const int TITLE_CARD_FRAMES = 240;  // of the GameCube version, 60 a second

struct Climb {
    bool isOn = false, isOver = false, isCleared = false, isLeft = false;
    bool isV2 = false, isHelped = false;
    unsigned seed = 0;
    int floor = 0, fromAct = 1;
    std::chrono::steady_clock::time_point start, floorStart;
    unsigned long long floors[PORT_TOWER_FLOORS + 1] = {};
    unsigned long long ms = 0;
    bool hadCoins[PORT_TOWER_FLOORS + 1] = {};  // a floor's coins lie there once in a climb
    int frames = 0;  // of the game on this floor, 30 a second
    int falls = 0, stars = 0, shines = 0, coins = 0, coinsPicked = 0;
    unsigned given = 0;  // the bits of gPortTowerGiven that this climb has raised
    unsigned cues = 0;  // of the acts whose curtain call had its cue met
    long long lastDelta = 0;
    int lastDeltaFloor = 0;
    int bumpKind = 0, bumpAge = 9999;
    int itemsBefore = 0;  // as the battle began
    bool wantsSkip = false, wantsRetry = false;
    bool isBarred = true;  // Mario hasn't been free on this floor yet
};
Climb s_Climb;
unsigned s_AskedSeed = 0;  // 0: the setting's, or the day's
int s_AskedAct = 1;
int s_ResultCount = 0;

/** What stands on the floor that Mario crosses. */
struct Gate {
    bool isDone = false;  // a banner torn, the curtain up
    f32 ground = 0.0f;
};
struct Way {
    bool isLive = false;
    math::Vec3 from, to, last;
    f32 length = 0.0f, ux = 1.0f, uz = 0.0f;
    Gate gates[PORT_TOWER_GATES];
    int vault = -1;  // the flat that the leap goes over
    int cool = 0;
    std::vector<math::Vec3> coins;
};
Way s_Way;

unsigned long long GetMs(std::chrono::steady_clock::time_point since) {
    return static_cast<unsigned long long>(
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - since).count());
}
const PortTowerFloor& GetFloor() { return gPortTowerPlan[std::clamp(s_Climb.floor, 1, PORT_TOWER_FLOORS)]; }

math::Vec3 GetPoint(f32 at, f32 side) {
    const math::Vec3 &a = s_Way.from, &b = s_Way.to;
    return math::Vec3(a.get_x() + (b.get_x() - a.get_x()) * at - s_Way.uz * side, a.get_y() + (b.get_y() - a.get_y()) * at,
                      a.get_z() + (b.get_z() - a.get_z()) * at + s_Way.ux * side);
}

/** How far across the way the middle of the spotlight's pool is now. It goes faster in each act. */
f32 GetSpot(int gate) {
    const f32 period = (240.0f - 14.0f * static_cast<f32>(GetFloor().act)) * 0.5f;
    return SPOT_SPAN * sinf(6.2831853f * (static_cast<f32>(s_Climb.frames) + static_cast<f32>(gate) * 26.5f) / period);
}

/** Lays the floor's way out from where Mario stands to the map's other end. False: it can't be walked. */
bool BeginWay(const char* out) {
    s_Way = Way();
    wld::fld::maplink::Manager* links = wld::fld::g_Manager != nullptr ? wld::fld::g_Manager->m_MaplinkManager : nullptr;
    const Player* mario = features::GetPlayer();
    const s32 index = links != nullptr ? links->findIndex(out) : -1;
    f32 x, y, z;
    if (mario == nullptr || index < 0 || !links->getPos(index, x, y, z, true)) {
        return false;
    }
    s_Way.from = s_Way.last = mario->m_Position;
    s_Way.to = math::Vec3(x, y, z);
    const f32 dx = x - s_Way.from.get_x(), dz = z - s_Way.from.get_z();
    s_Way.length = hypotf(dx, dz);
    if (s_Way.length < SHORTEST) {
        return false;
    }
    s_Way.ux = dx / s_Way.length;
    s_Way.uz = dz / s_Way.length;
    const PortTowerFloor& floor = GetFloor();
    for (int i = 0; i < floor.gateCount; i++) {
        s_Way.gates[i].ground = GetPoint(floor.gates[i].at, 0.0f).get_y();
    }
    // The coins lie between the flats, one a little to the left and the next to the right.
    for (int i = 0; s_Climb.isV2 && !s_Climb.hadCoins[s_Climb.floor] && i < floor.coins; i++) {
        s_Way.coins.push_back(GetPoint((static_cast<f32>(i) + 0.75f) / (static_cast<f32>(floor.coins) + 0.75f) * 0.85f, i % 2 == 0 ? 2.0f : -2.0f));
    }
    s_Climb.hadCoins[s_Climb.floor] = true;
    s_Way.isLive = true;
    return true;
}

void Bump(int kind) {
    if (s_Climb.bumpKind != kind || s_Climb.bumpAge > 45) {
        portUiSfx(PORT_UI_SFX_CANT);
        s_Climb.bumpAge = 0;
    }
    s_Climb.bumpKind = kind;
}

bool IsInAir(const Player& mario) {
    return (mario.m_StatusFlags & (wld::chr::STATUS_JUMP | wld::chr::STATUS_FALL | wld::chr::STATUS_AIRBORNE)) != 0;
}

/** One frame of a floor. True: its end is reached. */
bool WalkWay() {
    Player* const mario = features::GetPlayer();
    if (mario == nullptr || !s_Way.isLive) {
        return false;
    }
    using namespace wld::fld::player;
    const PortTowerFloor& floor = GetFloor();
    math::Vec3 now = mario->m_Position;
    const auto put = [&](f32 x, f32 y, f32 z) {
        mario->setPos(x, y, z);
        now = math::Vec3(x, y, z);
    };
    s_Way.cool = std::max(0, s_Way.cool - 1);
    s_Climb.bumpAge++;
    for (size_t i = 0; i < s_Way.coins.size(); i++) {
        const math::Vec3& coin = s_Way.coins[i];
        if (hypotf(coin.get_x() - now.get_x(), coin.get_z() - now.get_z()) < COIN_REACH) {
            s_Way.coins.erase(s_Way.coins.begin() + static_cast<ptrdiff_t>(i));
            s_Climb.coinsPicked++;
            portUiSfx(PORT_UI_SFX_MOVE);
            break;
        }
    }
    for (int i = 0; i < floor.gateCount; i++) {
        Gate& gate = s_Way.gates[i];
        const int kind = floor.gates[i].kind;
        const math::Vec3 middle = GetPoint(floor.gates[i].at, 0.0f);
        const auto getAlong = [&](const math::Vec3& at) { return (at.get_x() - middle.get_x()) * s_Way.ux + (at.get_z() - middle.get_z()) * s_Way.uz; };
        const f32 before = getAlong(s_Way.last), after = getAlong(now);
        const f32 side = (now.get_z() - middle.get_z()) * s_Way.ux - (now.get_x() - middle.get_x()) * s_Way.uz;
        if (fabsf(after) < 8.0f && !IsInAir(*mario)) {
            gate.ground = now.get_y();
        }
        if (kind == PORT_TOWER_CURTAIN && !gate.isDone) {
            const math::Vec3 lever = GetPoint(floor.gates[i].at - 10.0f / s_Way.length, SWITCH_SIDE * static_cast<f32>(floor.switchSide));
            if (hypotf(lever.get_x() - now.get_x(), lever.get_z() - now.get_z()) < SWITCH_REACH) {
                gate.isDone = true;
                portUiSfx(PORT_UI_SFX_OK);
            }
        }
        if (fabsf(side) > REACH) {
            continue;
        }
        bool isStopped = false, isCaught = false;
        switch (kind) {
        case PORT_TOWER_WIND:
            if (fabsf(after) < WIND_DEPTH && !mario->isSlitMode()) {
                const f32 push = WIND_PUSH + WIND_PUSH_ACT * static_cast<f32>(std::max(floor.act, 1) - 1);
                put(now.get_x() - s_Way.ux * push * 2.0f, now.get_y(), now.get_z() - s_Way.uz * push * 2.0f);
            }
            break;
        case PORT_TOWER_PAPER:
            isStopped = !mario->isSlitMode();
            break;
        case PORT_TOWER_TUBE:
            isStopped = !mario->isRollMode();
            break;
        case PORT_TOWER_HAMMER:
            if (!gate.isDone && after < 0.0f && after > -HAMMER_REACH &&
                (mario->isState(STATE_HAMMER) || mario->isState(STATE_KAITEN_HAMMER_SWING))) {
                gate.isDone = true;
                portUiSfx(PORT_UI_SFX_OK);
            }
            isStopped = !gate.isDone;
            break;
        case PORT_TOWER_CURTAIN:
            isStopped = !gate.isDone;
            break;
        case PORT_TOWER_SPRING:
            if (s_Way.vault < 0 && mario->isState(STATE_JABARA_JUMP) && after < 2.0f && after > -SPRING_REACH) {
                s_Way.vault = i;
            }
            if (s_Way.vault == i) {
                const bool isFlying = IsInAir(*mario) || mario->isState(STATE_JABARA_JUMP) || mario->isState(STATE_JABARA_HIT_FALL);
                if (isFlying && after < 6.0f) {
                    put(now.get_x() + s_Way.ux * SPRING_PUSH, now.get_y(), now.get_z() + s_Way.uz * SPRING_PUSH);
                } else {
                    s_Way.vault = -1;
                }
            }
            isStopped = s_Way.vault != i && now.get_y() < gate.ground + SPRING_TOP;
            break;
        case PORT_TOWER_TRAP:
            isCaught = s_Way.cool == 0 && fabsf(after) < TRAP_DEPTH && !IsInAir(*mario) && !mario->isPlaneMode();
            break;
        case PORT_TOWER_SPOT:
            // (Vivian's veil hides him)
            isCaught = s_Way.cool == 0 && fabsf(after) < SPOT_DEPTH && !mario->isState(STATE_PARTY_ABILITY) &&
                       fabsf(side - GetSpot(i)) < SPOT_RADIUS;
            break;
        }
        if (isCaught) {
            // Back to just before it, where he was across the way.
            const f32 depth = kind == PORT_TOWER_TRAP ? TRAP_DEPTH : SPOT_DEPTH;
            const math::Vec3 mark = GetPoint(floor.gates[i].at - (depth + 4.5f) / s_Way.length, std::clamp(side, -9.0f, 9.0f));
            put(mark.get_x(), gate.ground, mark.get_z());
            s_Climb.falls++;
            s_Climb.bumpKind = kind;
            s_Climb.bumpAge = 0;
            s_Way.cool = CAUGHT_COOL;
            s_Way.vault = -1;
            portUiSfx(PORT_UI_SFX_CANT);
            break;
        }
        if (isStopped && (before < 0.0f) != (after < 0.0f)) {
            // (not up into the air again)
            put(s_Way.last.get_x(), now.get_y(), s_Way.last.get_z());
            Bump(kind);
            break;
        }
    }
    s_Way.last = now;
    const f32 part = ((now.get_x() - s_Way.from.get_x()) * s_Way.ux + (now.get_z() - s_Way.from.get_z()) * s_Way.uz) / s_Way.length;
    return part >= END || (1.0f - part) * s_Way.length < END_DISTANCE;
}

// ---------------------------------------------------------------------------------------------------------------------
// The climb
// ---------------------------------------------------------------------------------------------------------------------

/** The floor is left: its time, against the best on this seed. */
void EndFloor() {
    Climb& climb = s_Climb;
    if (climb.floor < 1) {
        return;
    }
    climb.floors[climb.floor] = GetMs(climb.floorStart);
    portTowerReadSeeds();
    const PortTowerSeedBest* best = climb.isV2 ? portTowerSeedBest(climb.seed, 0) : nullptr;
    const unsigned long long before = best != nullptr ? best->seg[climb.floor] : 0;
    climb.lastDelta = before > 0 ? static_cast<long long>(climb.floors[climb.floor]) - static_cast<long long>(before) : 0;
    climb.lastDeltaFloor = before > 0 ? climb.floor : -climb.floor;  // (negative: a first time)
}

void EndClimb(bool isCleared, bool isLeft) {
    Climb& climb = s_Climb;
    if (climb.isOver) {
        return;
    }
    EndFloor();
    climb.isOver = true;
    climb.isCleared = isCleared;
    climb.isLeft = isLeft;
    climb.ms = GetMs(climb.start);
    s_Way = Way();
    fprintf(stderr, "[mode] tower: over at floor %d%s%s\n", climb.floor, isCleared ? ", cleared" : "", climb.isHelped ? " (helped)" : "");
}

void HealAll() {
    pouch::PouchData* pouch = pouch::g_PouchData;
    pouch->hp = pouch->maxHp;
    pouch->fp = pouch->maxFp;
    for (pouch::PouchParty& partner : pouch->party) {
        partner.hp = partner.maxHp;
    }
}
int CountItems() {
    int count = 0;
    for (const std::string& item : pouch::g_PouchData->haveItems) {
        count += !item.empty() && item != "ITEM_NULL" ? 1 : 0;
    }
    return count;
}

void NextFloor();

void EnterFloor(int number) {
    Climb& climb = s_Climb;
    climb.floor = number;
    climb.floorStart = std::chrono::steady_clock::now();
    climb.frames = 0;
    climb.wantsSkip = climb.wantsRetry = false;
    climb.isBarred = true;
    const PortTowerFloor& floor = GetFloor();
    if (climb.isV2 && floor.scene == 1 && climb.fromAct == 1 && !climb.isHelped) {
        // A climb of this seed may begin at this act from now on.
        portTowerReadSeeds();
        PortTowerSeedBest* best = portTowerSeedBest(climb.seed, 1);
        if (floor.act > best->act) {
            best->act = floor.act;
            portTowerWriteSeeds();
        }
    }
    if (floor.heart != 0) {
        HealAll();
    }
    s_Way = Way();
}

/** The act's curtain call is won: its coins and its Star Piece, and the one for the bonus cue. */
void WinBattle() {
    Climb& climb = s_Climb;
    const PortTowerFloor& floor = GetFloor();
    climb.coins += 5 + climb.floor;
    if (!climb.isV2 || climb.fromAct != 1) {
        return;
    }
    const pouch::PouchData& pouch = *pouch::g_PouchData;
    const bool isCueMet = floor.cue == PORT_TOWER_CUE_NO_ITEMS ? CountItems() >= climb.itemsBefore : pouch.hp * 2 >= pouch.maxHp;
    climb.coins += 10 * floor.act;
    portTowerReadSeeds();
    for (unsigned bit : {1u << (floor.act - 1), isCueMet ? 1u << (floor.act + 7) : 0u}) {
        if (bit != 0 && portTowerSeedsKnown() && (gPortTowerGiven & bit) == 0) {
            gPortTowerGiven |= bit;
            climb.given |= bit;
            climb.stars++;
            portTowerWriteSeeds();
        }
    }
    climb.cues |= isCueMet ? 1u << (floor.act - 1) : 0;
    if (climb.isHelped) {
        return;
    }
    int gold = 0;
    for (int scene = 1; scene <= 4; scene++) {
        const int number = (floor.act - 1) * 5 + scene;
        gold += portTowerStampOf(number, climb.floors[number]) == 3;
    }
    if (floor.act == 1) {
        portModeGoal(PB_TOWER, "act1");
        portModeRank(PB_TOWER, 1);
    }
    if (gold == 4) {
        portModeGoal(PB_TOWER, "gold_act");
    }
}

/** Walks the floor from its beginning. */
void CrossFloor() {
    const PortTowerFloor& floor = GetFloor();
    const char* const room = gPortTowerRooms[floor.room].map;
    const char* const in = floor.reverse != 0 ? "e_bero" : "w_bero";
    const char* const out = floor.reverse != 0 ? "w_bero" : "e_bero";
    GoTo(room, in, [=](bool isThere) {
        if (!isThere) {
            // Not the player's fault: the climb goes on and still counts.
            fprintf(stderr, "[mode] tower: no way into %s\n", room);
            NextFloor();
            return;
        }
        Call("paper_tower::clear", [=] {
            if (!BeginWay(out)) {
                fprintf(stderr, "[mode] tower: no way through %s\n", room);
                NextFloor();
                return;
            }
            WaitFor(
                [=] {
                    if (s_Climb.isOver || s_Climb.wantsSkip || s_Climb.wantsRetry) {
                        return true;
                    }
                    // (he left by a way of the map's own: the floor begins again)
                    if (pouch::g_PouchData->mapName != room) {
                        s_Climb.wantsRetry = IsFree();
                        return s_Climb.wantsRetry;
                    }
                    s_Climb.frames++;
                    // (a scene of the room's own that never lets Mario walk: a file that hasn't come this way in the story)
                    s_Climb.isBarred = s_Climb.isBarred && !IsFree();
                    if (s_Climb.isBarred && s_Climb.frames > ARRIVAL_FRAMES) {
                        return true;
                    }
                    return IsFree() && WalkWay();
                },
                [room] {
                    s_Way = Way();
                    if (s_Climb.isOver) {
                        return;  // (without a further step the mode ends)
                    }
                    if (s_Climb.isBarred && !s_Climb.wantsRetry && !s_Climb.wantsSkip) {
                        fprintf(stderr, "[mode] tower: %s lets nobody walk\n", room);
                    }
                    if (s_Climb.wantsRetry) {
                        EnterFloor(s_Climb.floor);
                        CrossFloor();
                        return;
                    }
                    s_Climb.isHelped = s_Climb.isHelped || s_Climb.wantsSkip;
                    NextFloor();
                },
                true);
        });
    });
}

void NextFloor() {
    if (s_Climb.floor >= 1) {
        EndFloor();
    }
    EnterFloor(s_Climb.floor + 1);
    const PortTowerFloor& floor = GetFloor();
    if (floor.room >= 0) {
        CrossFloor();
        return;
    }
    s_Climb.itemsBefore = CountItems();
    // The Pit's sets of five, deeper with each act; `battle` counts them from 1.
    const int set = (floor.battle - 1) / 5, one = (floor.battle - 1) % 5;
    const std::string battle = runs::ChooseBattle("jon", "jon_" + std::to_string(set) + "1_", one);
    const auto win = [] {
        WinBattle();
        if (s_Climb.floor >= PORT_TOWER_FLOORS) {
            EndClimb(true, false);
        } else {
            NextFloor();
        }
    };
    if (battle.empty()) {
        fprintf(stderr, "[mode] tower: no battle for floor %d\n", s_Climb.floor);
        win();
        return;
    }
    Fight(battle, [win](bool isWon) {
        runs::TellWatched(GetLastBattle().result);
        if (isWon) {
            win();
        } else {
            EndClimb(false, false);
        }
    });
}

unsigned GetSeedNow() {
    const int* const seed = portSettingsFind("paper_tower_seed");
    return seed != nullptr && *seed != 0 ? static_cast<unsigned>(*seed) : portDateSeed();
}

void Begin() {
    s_Climb = Climb();
    Climb& climb = s_Climb;
    climb.isOn = true;
    climb.seed = s_AskedSeed != 0 ? s_AskedSeed : GetSeedNow();
    paper_tower::TellClimb(climb.seed);
    climb.isV2 = portLabOn("paper_tower2") != 0;
    s_AskedSeed = 0;
    if (climb.isV2) {
        portTowerPlan2(climb.seed, 1);  // (whoever has finished the story has the Ultra Boots)
        climb.fromAct = std::clamp(s_AskedAct, 1, PORT_TOWER_ACTS);
        climb.floor = (climb.fromAct - 1) * 5;
    } else {
        portTowerPlan(climb.seed);
    }
    s_AskedAct = 1;
    // The scenes of the story that the rooms would begin with. (A climb has a copy of the file: the player's stays as it is.)
    for (const char* flag : {"GSWF_MRI_08_START", "GSWF_MRI_08_WIN", "GSWF_MRI_11_START", "GSWF_MRI_11_WIN"}) {
        pouch::g_Switch->setGswf(flag, true);
    }
    // Past the last step, or a room that Mario hasn't come to yet shows its scene, and the climb waits for its fight.
    SetStory(FindStory("STG9_02"));
    climb.start = climb.floorStart = std::chrono::steady_clock::now();
    portRunStatsBegin();
    HealAll();
    EnterFloor(climb.floor + 1);
    CrossFloor();
}
Mode s_Mode(MODE, Begin);

/** What the climb brought, once the player's file is back. */
void KeepRecords() {
    const Climb& climb = s_Climb;
    if (climb.isHelped || climb.fromAct != 1) {
        return;
    }
    portTowerReadBest();
    gPortTowerBestFloor = std::max(gPortTowerBestFloor, climb.floor);
    if (climb.isCleared && (gPortTowerBestMs == 0 || climb.ms < gPortTowerBestMs)) {
        gPortTowerBestMs = climb.ms;
    }
    portTowerWriteBest();
    if (!climb.isV2) {
        return;
    }
    portTowerReadSeeds();
    PortTowerSeedBest* best = portTowerSeedBest(climb.seed, 1);
    if (climb.isCleared) {
        if (portTowerSeedsKnown() && (gPortTowerGiven & (1u << 16)) == 0) {
            gPortTowerGiven |= 1u << 16;  // the first whole climb, once
            s_Climb.given |= 1u << 16;
            s_Climb.shines++;
        }
        if (best->total == 0 || climb.ms < best->total) {
            best->total = climb.ms;
            best->falls = climb.falls;
        }
    }
    for (int i = 1; i <= climb.floor - (climb.isCleared ? 0 : 1); i++) {  // (the floor he left has no time)
        if (climb.floors[i] > 0 && (best->seg[i] == 0 || climb.floors[i] < best->seg[i])) {
            best->seg[i] = climb.floors[i];
        }
    }
    portTowerWriteSeeds();
    if (climb.floor > 1 || climb.isCleared) {
        portModePlayed(PB_TOWER);
    }
    if (climb.isCleared) {
        int gold = 0;
        for (int i = 1; i <= PORT_TOWER_FLOORS; i++) {
            gold += portTowerStampOf(i, climb.floors[i]) == 3;
        }
        for (int act = 0; act < PORT_TOWER_ACTS; act++) {
            gold += (climb.cues >> act) & 1;
        }
        portModeGoal(PB_TOWER, "climb");
        portUnlockGrant("look.tower_gilt");
        portModeRank(PB_TOWER, gold >= 30 ? 5 : gold >= 20 ? 4 : gold >= 10 ? 3 : 2);
    }
}

void PayPlayer() {
    pouch::PouchData* pouch = pouch::g_PouchData;
    AddCoins(s_Climb.coins + s_Climb.coinsPicked);
    pouch->starPiece = static_cast<s16>(std::min(pouch->starPiece + s_Climb.stars, 999));
    pouch->superCoin = static_cast<s16>(std::min(pouch->superCoin + s_Climb.shines, 999));
    owed_prizes::Pay("TOWER", 0, s_Climb.given);
}

/** The file was never saved with them: they can be won again. */
bool TakeBack(int, unsigned bits, bool) {
    portTowerReadSeeds();
    gPortTowerGiven &= ~bits;
    portTowerWriteSeeds();
    return true;
}
const owed_prizes::Kind s_Owed("TOWER", TakeBack);

/** "Climb again" of the results page: the same seed from the same act. */
int Retry(unsigned action) {
    const char* why = nullptr;
    if (action != PORT_RESULTS_RETRY) {
        return 0;
    }
    if (portTowerStartSeed(s_Climb.seed, &why) != 0) {
        s_AskedAct = s_Climb.fromAct;
    }
    return 1;
}

void ShowResults() {
    const Climb& climb = s_Climb;
    const int first = (climb.fromAct - 1) * 5 + 1, last = std::max(climb.floor, 1);
    char text[96];
    int gold = 0;
    snprintf(text, sizeof(text), "tower.s%u%s", climb.seed, climb.fromAct > 1 ? ".practice" : "");
    portResultsBegin(text, "The Paper Tower", climb.isCleared ? PORT_RESULTS_WON : climb.isLeft ? PORT_RESULTS_LEFT : PORT_RESULTS_LOST,
                     climb.isHelped || climb.fromAct > 1 ? PORT_RESULTS_NO_RECORDS : 0);
    if (climb.fromAct > 1) {
        portResultsSubtitleInts("From Act %d (practice)", climb.fromAct, 0);
    } else {
        portResultsSubtitleInts("Floor %d of 30", climb.isCleared ? PORT_TOWER_FLOORS : last, 0);
    }
    portResultsTime(climb.ms, PORT_RESULTS_AUTO);
    for (int i = first; i <= last; i++) {
        const bool isDone = i < last || climb.isCleared;
        const int stamp = isDone ? portTowerStampOf(i, climb.floors[i]) : 0;
        snprintf(text, sizeof(text), portTr("Floor %d"), i);
        portResultsSplit(text, climb.floors[i], isDone);
        if (stamp > 0) {
            portResultsSplitNote(portTr(stamp == 3 ? "Gold stamp" : stamp == 2 ? "Silver stamp" : "Bronze stamp"));
        } else if (gPortTowerPlan[i].room < 0) {
            portResultsSplitNote(portTr("Curtain call"));
        }
        gold += stamp == 3;
    }
    portResultsStatInt(portTr("Floors cleared"), climb.isCleared ? PORT_TOWER_FLOORS : last - first, PORT_RESULTS_HIGHER);
    portResultsStatInt(portTr("Falls"), climb.falls, PORT_RESULTS_PLAIN);
    portResultsStatInt(portTr("Gold stamps"), gold, PORT_RESULTS_HIGHER);
    portResultsBattleStats(nullptr);
    if (climb.coins + climb.coinsPicked > 0) {
        portResultsRewardMade(-1, portUiGameFormat("+%d coins", climb.coins + climb.coinsPicked));
    }
    if (climb.stars > 0) {
        portResultsRewardMade(-1, portUiGameFormat("+%d Star Pieces", climb.stars));
    }
    if (climb.shines > 0) {
        portResultsReward(-1, "A Shine Sprite");
    }
    snprintf(text, sizeof(text), "%u", climb.seed);
    portResultsCode(portTr("Seed"), text);
    if (!climb.isCleared && !climb.isLeft) {
        snprintf(text, sizeof(text), portTr("Floor %d"), last);
        portResultsFell(text, nullptr);
    }
    portResultsActions(PORT_RESULTS_RETRY | PORT_RESULTS_MODES | PORT_RESULTS_LEAVE, Retry);
    portResultsRetryLabel("Climb again");
    portResultsShow(PORT_RESULTS_IN_FIELD);
}

/** The rooms of the tower are empty: who lives there is neither seen nor touched. The room's own script may still speak of them. */
void EmptyRoom() {
    if (wld::fld::npc::g_Manager == nullptr) {
        return;
    }
    for (wld::chr::Chr& chr : wld::fld::npc::g_Manager->m_ChrList) {
        if (!chr.isVisible() || strncmp(chr.m_Name, "pce_", 4) == 0 || !static_cast<wld::fld::npc::Npc&>(chr).m_BattleSetId.empty()) {
            continue;  // (enemies are taken out by the floor's script)
        }
        chr.hide();
        if (chr.m_HitShape != nullptr) {
            chr.m_HitShape->m_Enabled = false;
        }
        chr.setCheckToHitMap(false);
    }
}

FrameFunction s_Watch([](bool) {
    // Any of the painted floors may ask for a form that the file never had.
    lent_moves::Lend(lent_moves::LENDER_TOWER,
                     s_Climb.isOn && features::IsModeOn() ? lent_moves::MOVE_ALL | lent_moves::MOVE_SPRING : 0);
    if (!s_Climb.isOn) {
        return;
    }
    if (features::IsModeOn()) {
        runs::WatchBattle();
        if (wld::fld::g_Manager != nullptr && !wld::fld::g_Manager->isBattle()) {
            EmptyRoom();
        }
        return;
    }
    s_Way = Way();
    if (IsInGame()) {
        EndClimb(false, true);  // (the mode was left some other way)
        KeepRecords();
        PayPlayer();
        s_ResultCount++;
        ShowResults();
        s_Climb.isOn = false;
    } else if (!s_Climb.isOver) {
        TakeBack(0, s_Climb.given, false);
        s_Climb = Climb();  // the title: nothing comes of it
    }
});

// ---------------------------------------------------------------------------------------------------------------------
// What is seen of a floor: painted flats across the way, on the layer over the picture
// ---------------------------------------------------------------------------------------------------------------------

/** A flat across the way, from `left` to `right` of its middle and from `bottom` to `top` over the ground. */
void PaintFlat(hud::Canvas& canvas, f32 at, f32 left, f32 right, f32 ground, f32 bottom, f32 top, hud::Color fill, hud::Color border) {
    const f32 sides[] = {left, right, right, left}, heights[] = {bottom, bottom, top, top};
    std::vector<hud::Point> corners;
    for (int i = 0; i < 4; i++) {
        const math::Vec3 foot = GetPoint(at, sides[i]);
        hud::Point point;
        if (!hud::Project(math::Vec3(foot.get_x(), ground + heights[i], foot.get_z()), &point)) {
            return;
        }
        corners.push_back(point);
    }
    canvas.polygon(corners, fill, border, 3.0f);
}

/** A patch on the ground, `depth` to each side of the line at `at`. */
void PaintPatch(hud::Canvas& canvas, f32 at, f32 left, f32 right, f32 ground, f32 depth, hud::Color fill, hud::Color border) {
    const f32 sides[] = {left, right, right, left}, ends[] = {-depth, -depth, depth, depth};
    std::vector<hud::Point> corners;
    for (int i = 0; i < 4; i++) {
        const math::Vec3 foot = GetPoint(at + ends[i] / s_Way.length, sides[i]);
        hud::Point point;
        if (!hud::Project(math::Vec3(foot.get_x(), ground + 0.2f, foot.get_z()), &point)) {
            return;
        }
        corners.push_back(point);
    }
    canvas.polygon(corners, fill, border, 3.0f);
}

hud::Painter s_Painter([](hud::Canvas& canvas) {
    // (these are drawn over the picture, so not while a menu or a page is on it)
    if (!s_Way.isLive || hud::IsInBattle() || !features::IsModeOn() || features::IsPageOpen() ||
        ui::hud::g_WinWork.openStep != ui::hud::WIN_OPEN_STEP_CLOSED) {
        return;
    }
    const PortTowerFloor& floor = GetFloor();
    const bool isGilt = portTowerGilt() != 0;
    const hud::Color edge = isGilt ? 0xffd040ff : 0x5a3a20ff;
    const f32 WIDE = 14.0f;
    for (int i = 0; i < floor.gateCount; i++) {
        const Gate& gate = s_Way.gates[i];
        const f32 at = floor.gates[i].at, ground = gate.ground;
        switch (floor.gates[i].kind) {
        case PORT_TOWER_PAPER:
            // Slats with gaps that only someone as thin as paper gets through.
            for (f32 x = -WIDE; x < WIDE; x += 2.8f) {
                PaintFlat(canvas, at, x, x + 2.0f, ground, 0.0f, 7.0f, 0xf4e4c0d0, edge);
            }
            break;
        case PORT_TOWER_TUBE:
            PaintFlat(canvas, at, -WIDE, WIDE, ground, 1.6f, 7.0f, 0x78b8e8d0, edge);
            break;
        case PORT_TOWER_WIND:
            for (int k = 0; k < 6; k++) {
                const f32 way = fmodf(static_cast<f32>(s_Climb.frames) * 0.6f + static_cast<f32>(k) * 3.7f, 2.0f * WIND_DEPTH) - WIND_DEPTH;
                const f32 side = -WIDE + static_cast<f32>(k) * 5.2f;
                PaintFlat(canvas, at - way / s_Way.length, side, side + 3.0f, ground, 1.0f + static_cast<f32>(k % 3) * 1.7f,
                          1.3f + static_cast<f32>(k % 3) * 1.7f, 0xffffffb0, 0);
            }
            break;
        case PORT_TOWER_HAMMER:
            if (!gate.isDone) {
                PaintFlat(canvas, at, -WIDE, WIDE, ground, 0.0f, 6.5f, 0xe07050d8, edge);
                PaintFlat(canvas, at, -3.0f, 3.0f, ground, 2.2f, 4.4f, 0xffe8a0e0, 0);
            }
            break;
        case PORT_TOWER_CURTAIN:
            PaintFlat(canvas, at, -WIDE, WIDE, ground, gate.isDone ? 8.0f : 0.0f, 10.0f, 0xb02038e0, edge);
            if (!gate.isDone) {
                PaintPatch(canvas, at - 10.0f / s_Way.length, SWITCH_SIDE * static_cast<f32>(floor.switchSide) - 1.5f,
                           SWITCH_SIDE * static_cast<f32>(floor.switchSide) + 1.5f, ground, 1.5f, 0x3070ffe0, 0xffffffff);
            }
            break;
        case PORT_TOWER_SPRING:
            PaintFlat(canvas, at, -WIDE, WIDE, ground, 0.0f, 9.5f, 0x68a860d8, edge);
            break;
        case PORT_TOWER_TRAP:
            PaintPatch(canvas, at, -REACH, REACH, ground, TRAP_DEPTH, 0x201018d0, edge);
            break;
        case PORT_TOWER_SPOT: {
            const f32 middle = GetSpot(i);
            PaintPatch(canvas, at, middle - SPOT_RADIUS, middle + SPOT_RADIUS, ground, SPOT_DEPTH, 0xffff90a0, 0xffffffc0);
            break;
        }
        }
    }
    for (const math::Vec3& coin : s_Way.coins) {
        hud::Point point;
        if (hud::Project(math::Vec3(coin.get_x(), coin.get_y() + 2.5f, coin.get_z()), &point)) {
            canvas.icon(point.x, point.y, 52.0f, "ICON_ID_ITEM_COIN");
        }
    }
});

// For the script: the enemies of the map, one after the other; an empty handle after the last.
wld::fld::npc::NpcHandle GetEnemy(s32 index) {
    as::Context::current()->done();
    if (wld::fld::npc::g_Manager != nullptr) {
        for (wld::chr::Chr& chr : wld::fld::npc::g_Manager->m_ChrList) {
            wld::fld::npc::Npc& npc = static_cast<wld::fld::npc::Npc&>(chr);
            if (!npc.m_BattleSetId.empty() && index-- == 0) {
                return wld::fld::npc::NpcHandle(&npc);
            }
        }
    }
    return wld::fld::npc::NpcHandle();
}
as::RegisterNamespace s_Namespace("tower");
as::RegisterGlobalFunction s_GetEnemy("tower", asFUNCTION(GetEnemy), "npc::Handle GetEnemy(int index)");

bool IsClimbing() { return s_Climb.isOn && !s_Climb.isOver; }

}  // namespace
}  // namespace pce

using namespace pce;

bool pce_AreItemsKeptIn() { return features::IsModeOn() && (IsClimbing() || portRogueActive() != 0); }

extern "C" {

// (over the title it begins on a file of its own, whose story is over)
int portTowerUnlocked(void) { return portChapterSelectUnlocked() || title_menu::IsModesPageUp() ? 1 : 0; }
int portTowerActive(void) { return IsClimbing() ? 1 : 0; }
int portTowerFloor(void) { return IsClimbing() ? std::max(s_Climb.floor, 1) : 0; }
int portTowerChallenge(void) { return IsClimbing() ? GetFloor().challenge : PORT_TOWER_WALK; }
unsigned portTowerSeed(void) { return s_Climb.seed; }
unsigned portTowerSeedNow(void) { return GetSeedNow(); }
unsigned long long portTowerElapsed(void) { return IsClimbing() ? GetMs(s_Climb.start) : 0; }
int portTowerHelped(void) { return s_Climb.isHelped ? 1 : 0; }

int portTowerResult(int* floor, unsigned long long* ms, int* cleared) {
    *floor = s_ResultCount > 0 ? std::max(s_Climb.floor, 1) : 0;
    *ms = s_ResultCount > 0 ? s_Climb.ms : 0;
    *cleared = s_ResultCount > 0 && s_Climb.isCleared ? 1 : 0;
    return s_ResultCount;
}

int portTowerBest(int* floor, unsigned long long* ms) {
    portTowerReadBest();
    *floor = gPortTowerBestFloor;
    *ms = gPortTowerBestMs;
    return gPortTowerBestFloor > 0 ? 1 : 0;
}

int portTowerStart(const char** why) {
    *why = IsClimbing() ? "Another mode is running: finish it first." : runs::GetStartRefusal(MODE, paper_tower::IsRoomClimb());
    if (*why == nullptr && portTowerUnlocked() == 0 && !(paper_tower::IsRoomClimb() && !online::GetRoom().isHost())) {
        *why = "The Paper Tower opens once this file has finished the game.";
    }
    if (*why != nullptr) {
        return 0;
    }
    s_AskedSeed = 0;
    s_AskedAct = 1;
    runs::AskStart(MODE);
    return 1;
}
int portTowerStartSeed(unsigned seed, const char** why) {
    const int isStarted = portTowerStart(why);
    s_AskedSeed = isStarted != 0 ? seed : 0;
    return isStarted;
}
int portTowerActReached(void) {
    portTowerReadSeeds();
    const PortTowerSeedBest* const best = portTowerSeedBest(GetSeedNow(), 0);
    return best != nullptr ? std::max(best->act, 1) : 1;
}
int portTowerStartAct(int act, const char** why) {
    if (act < 1 || act > portTowerActReached()) {
        *why = "Reach that act on this seed first.";
        return 0;
    }
    const int isStarted = portTowerStart(why);
    s_AskedAct = isStarted != 0 ? act : 1;
    return isStarted;
}

void portTowerStop(void) {
    if (IsClimbing()) {
        EndClimb(false, true);
        features::LeaveMode();
    }
}
int portTowerSkip(const char** why) {
    if (!IsClimbing() || !s_Way.isLive) {
        *why = "No climb is under way.";
        return 0;
    }
    s_Climb.wantsSkip = true;
    return 1;
}
int portTowerRetry(const char** why) {
    if (!IsClimbing() || !s_Way.isLive) {
        *why = "Only on a scene of a climb.";
        return 0;
    }
    s_Climb.wantsRetry = true;
    return 1;
}

int portTowerInfo(PortTowerInfo* out) {
    *out = PortTowerInfo();
    if (!IsClimbing()) {
        return 0;
    }
    const PortTowerFloor& floor = GetFloor();
    out->floor = std::max(s_Climb.floor, 1);
    out->v2 = s_Climb.isV2 ? 1 : 0;
    if (!s_Climb.isV2) {
        return 1;
    }
    out->act = floor.act;
    out->scene = floor.scene;
    out->battle = floor.room < 0 ? 1 : 0;
    out->teach = floor.teach;
    out->cue = floor.cue;
    out->kindCount = floor.gateCount;
    for (int i = 0; i < floor.gateCount; i++) {
        out->kinds[i] = floor.gates[i].kind;
    }
    out->falls = s_Climb.falls;
    out->stars = s_Climb.stars;
    out->coins = s_Climb.coinsPicked;
    out->floorFrames = s_Climb.frames * 2;
    out->parMs = portTowerPar(out->floor);
    out->lastDelta = s_Climb.lastDelta;
    out->lastDeltaFloor = s_Climb.lastDeltaFloor;
    out->fromAct = s_Climb.fromAct;
    out->bumpKind = s_Climb.bumpKind;
    out->bumpAge = s_Climb.bumpKind != 0 ? s_Climb.bumpAge * 2 : 9999;
    return 1;
}

int portTowerSplits(unsigned long long* ms, int* stamps, int max) {
    int count = 0;
    for (int i = 1; i <= s_Climb.floor && count < max; i++, count++) {
        ms[count] = i == s_Climb.floor && IsClimbing() ? GetMs(s_Climb.floorStart) : s_Climb.floors[i];
        stamps[count] = portTowerStampOf(i, s_Climb.floors[i]);
    }
    return count;
}

void portTowerRewards(int* coins, int* stars, int* shines, int* falls) {
    *coins = s_Climb.coins + s_Climb.coinsPicked;
    *stars = s_Climb.stars;
    *shines = s_Climb.shines;
    *falls = s_Climb.falls;
}

/** An achievement's notice waits while a floor's title card is up. */
int portTowerToastHold(void) { return IsClimbing() && s_Climb.isV2 && s_Climb.frames * 2 < TITLE_CARD_FRAMES ? 1 : 0; }

}  // extern "C"
