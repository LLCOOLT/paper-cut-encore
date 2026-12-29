#include "rules.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <map>

namespace pce {
namespace rogue {
namespace {

/** Spreads the bits of a number, so that seeds beside each other draw differently. Never 0. */
uint32_t Mix(uint32_t number) {
    uint32_t value = number * 0x9e3779b9u + 0x7f4a7c15u;
    value ^= value >> 16;
    value *= 0x85ebca6bu;
    value ^= value >> 13;
    value *= 0xc2b2ae35u;
    value ^= value >> 16;
    return value != 0 ? value : 1;
}

bool IsBoss(int floor, int floors) { return floor == floors || floor % 10 == 0; }

/** The Pit's depth for a floor. */
int GetSet(int floor, int difficulty) {
    switch (difficulty) {
    case EASY:
        return std::min((floor - 1) / 4, 6);
    case HARD:
        return std::min((floor - 1) / 3 + 1, 9);
    default:
        return std::min((floor - 1) / 3, 8);
    }
}

/** What stands on the floor whichever way Mario comes; STOP_FIGHT where the tour can offer something else. */
int GetFixedStop(int floor, int floors, int difficulty, int encore) {
    if (IsBoss(floor, floors)) {
        return STOP_BOSS;
    }
    // An inn before each boss; on hard only before the last, and in the last encore not before that one.
    const bool isLast = floor + 1 == floors;
    if (floor >= 3 && IsBoss(floor + 1, floors) && (difficulty != HARD || isLast) && !(encore >= ENCORE_NO_LAST_INN && isLast)) {
        return STOP_INN;
    }
    return STOP_FIGHT;
}

/** A place in `count` things, of those that `isGood` allows; -1 if there is none. */
template <class Test>
int DrawOne(Random* random, int count, Test isGood) {
    int good = 0;
    for (int i = 0; i < count; i++) {
        good += isGood(i);
    }
    int chosen = random->next(good);
    for (int i = 0; i < count; i++) {
        if (isGood(i) && chosen-- == 0) {
            return i;
        }
    }
    return -1;
}

int DrawStop(Random* random, int floor, int difficulty, int encore) {
    const int FIGHTS = 46, EVENTS_WEIGHT = 20, SHOPS = 10;
    const int tough = floor < 3 ? 0 : (difficulty == EASY ? 8 : 14) + (encore >= ENCORE_MORE_TOUGH ? 10 : 0);
    const int inns = floor < 3 ? 0 : 10;
    int at = random->next(FIGHTS + tough + EVENTS_WEIGHT + SHOPS + inns);
    if ((at -= FIGHTS) < 0) {
        return STOP_FIGHT;
    }
    if ((at -= tough) < 0) {
        return STOP_TOUGH;
    }
    if ((at -= EVENTS_WEIGHT) < 0) {
        return STOP_EVENT;
    }
    return at < SHOPS ? STOP_SHOP : STOP_INN;
}

/** These don't come twice in a row. */
bool IsSpecial(int stop) { return stop == STOP_SHOP || stop == STOP_INN || stop == STOP_TOUGH; }

int CountStops(const Floor& floor) {
    return static_cast<int>(LANES - std::count(floor.stops, floor.stops + LANES, STOP_NONE));
}

}  // namespace

Random::Random(uint32_t seed) : m_State(Mix(seed)) {}

int Random::next(int count) {
    m_State ^= m_State << 13;
    m_State ^= m_State >> 17;
    m_State ^= m_State << 5;
    return count > 0 ? static_cast<int>(m_State % static_cast<uint32_t>(count)) : 0;
}

Random MakeRandom(uint32_t seed, int floor, uint32_t kind) { return Random(seed ^ static_cast<uint32_t>(floor) * 0x9e3779b1u ^ kind); }

// ---------------------------------------------------------------------------------------------------------------------
// The tour
// ---------------------------------------------------------------------------------------------------------------------

bool IsReachable(int from, int lane) { return abs(lane - from) <= 1; }

bool IsPm64Floor(uint32_t seed, int floor, int floors, int mode) {
    if (mode <= 0) {
        return false;
    }
    if (mode >= 2) {
        return true;
    }
    // By chance for each block of five floors, and one for sure: no run is without them.
    const uint32_t blocks = static_cast<uint32_t>(std::max((floors + 4) / 5, 1));
    const int block = (floor - 1) / 5, sure = static_cast<int>(Mix(seed ^ 0x65u) % blocks);
    return block == sure || (Mix(seed ^ static_cast<uint32_t>(block) * 0x2545f491u ^ 0x64u) & 1u) != 0;
}

std::vector<Floor> PlanTour(uint32_t seed, int floors, int difficulty, int encore, bool hasMoreEvents, const Choices& choices) {
    std::vector<Floor> tour(static_cast<size_t>(floors) + 1);
    std::vector<int> fixed(tour.size(), STOP_NONE);
    Random battles(seed);
    for (int f = 1; f <= floors; f++) {
        Floor& floor = tour[f];
        floor.set = GetSet(f, difficulty);
        fixed[f] = GetFixedStop(f, floors, difficulty, encore);
        if (fixed[f] == STOP_BOSS) {
            const int strength = std::min(f / 10 + (difficulty == HARD) + (encore >= ENCORE_BOSSES), 4);
            floor.boss = DrawOne(&battles, static_cast<int>(choices.bosses.size()), [&](int i) { return choices.bosses[i] == strength; });
        } else if (fixed[f] == STOP_FIGHT) {
            floor.battle = battles.next(10000);
            // In the middle of each act of a longer run, with draws of its own, so that nothing else depends on it.
            if (f % 10 == 5 && f < floors) {
                Random areas(seed * 2654435761u + 0x52330000u + static_cast<uint32_t>(f));
                floor.area = DrawOne(&areas, static_cast<int>(choices.areas.size()),
                                     [&](int i) { return floor.set >= choices.areas[i].from && floor.set <= choices.areas[i].to; });
                fixed[f] = floor.area >= 0 ? STOP_AREA : STOP_FIGHT;
            }
        }
    }

    Random stops(seed ^ 0x70c2u);
    const int events = hasMoreEvents ? EVENTS : EVENT_DOJO;
    int lastEvent = -1;
    for (int f = 1; f <= floors; f++) {
        Floor& floor = tour[f];
        if (f == 1 || fixed[f] != STOP_FIGHT) {
            floor.stops[1] = fixed[f];
            stops.next(2);
            continue;
        }
        const bool hasTreasure = floors > 5 ? f % 10 == 4 : f == 3;
        const int count = f == 2 ? 2 : hasTreasure ? 3 : 2 + stops.next(2);
        for (int lane = 0; lane < LANES; lane += count == 2 ? 2 : 1) {
            if (hasTreasure && lane == 1) {
                floor.stops[lane] = STOP_TREASURE;  // every way can reach the middle
                stops.next(2);
                continue;
            }
            int stop = STOP_FIGHT;
            for (int tries = 0; tries < 12; tries++) {
                stop = DrawStop(&stops, f, difficulty, encore);
                bool isTaken = false;
                for (int other = 0; other < LANES; other++) {
                    isTaken = isTaken || floor.stops[other] == stop || (IsSpecial(stop) && IsReachable(other, lane) && tour[f - 1].stops[other] == stop);
                }
                if (!isTaken) {
                    break;
                }
            }
            floor.stops[lane] = stop;
            if (stop == STOP_EVENT) {
                int event = stops.next(events);
                if (event == lastEvent) {
                    event = (event + 1) % events;
                }
                floor.events[lane] = lastEvent = event;
            }
        }
    }

    // Each act has a shop.
    for (int first = 1; first <= floors; first += 10) {
        bool hasShop = false;
        std::vector<int> free;
        for (int f = first; f < first + 10 && f <= floors; f++) {
            hasShop = hasShop || std::count(tour[f].stops, tour[f].stops + LANES, STOP_SHOP) > 0;
            if (f > 2 && CountStops(tour[f]) >= 2) {
                free.push_back(f);
            }
        }
        if (!hasShop && !free.empty()) {
            tour[free[stops.next(static_cast<int>(free.size()))]].stops[0] = STOP_SHOP;
        }
    }
    return tour;
}

// ---------------------------------------------------------------------------------------------------------------------
// Numbers
// ---------------------------------------------------------------------------------------------------------------------

namespace {
int GetPercent(int difficulty) { return difficulty == EASY ? 75 : difficulty == HARD ? 125 : 100; }
}  // namespace

int GetHpPercent(int difficulty, int encore) { return GetPercent(difficulty) + (encore >= ENCORE_MORE_HP ? 10 : 0); }
int GetAttackPercent(int difficulty, int encore) { return GetPercent(difficulty) + (encore >= ENCORE_MORE_ATTACK ? 10 : 0); }

int GetTier(int floor) { return floor < 8 ? 0 : floor < 18 ? 1 : 2; }

int DrawTier(Random* random, int highest) {
    // The weights are 1, 2 and 3.
    int at = random->next((highest + 1) * (highest + 2) / 2);
    int tier = 0;
    while (tier < highest && at >= tier + 1) {
        at -= ++tier;
    }
    return tier;
}

int GetCoins(uint32_t seed, int floor, int stop, int encore) {
    Random random = MakeRandom(seed, floor, 0xc0);
    int coins = stop == STOP_BOSS || stop == STOP_AREA ? 10 + floor + random.next(6) : 3 + floor / 2 + random.next(4);
    if (stop == STOP_TOUGH) {
        coins *= 2;
    }
    return encore >= ENCORE_FEWER_COINS ? coins - coins / 4 : coins;
}

int GetSkipCoins(int floor) { return 3 + floor / 3; }
int GetPrice(int price, int encore) { return encore >= ENCORE_DEAR_SHOPS ? price + price / 4 : price; }

}  // namespace rogue
}  // namespace pce
