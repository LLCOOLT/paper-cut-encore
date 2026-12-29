#pragma once
// Every controller there is, each by its number, for playing together (features/coop). Player 1's own way in is
// SetPlayerState (pce/input.h): the keyboard and one of these controllers. Any thread may call all of it.

#include <stdint.h>

#include <string>

#include "pce/input.h"

namespace pce {
namespace input {

/** The controllers Windows knows by a number, then the ones that tests play (PCE_INPUT2 to PCE_INPUT4). */
const int REAL_PAD_COUNT = 4;
const int TEST_PAD_COUNT = 3;
const int PAD_COUNT = REAL_PAD_COUNT + TEST_PAD_COUNT;

/** The host says what a controller holds. */
void SetPad(int pad, const PlayerState& state);
/** What it holds; not `connected` when there is none. */
PlayerState GetPad(int pad);

/**
 * Controllers that Windows gives no number (PlayStation, Switch, adapters, older ones): whoever knows them reads and shakes them for
 * the host, on the host's thread (features/paper_cut/controllers_pads.cpp, by SDL). The host gives each one of the numbers that are
 * free. Other systems know all controllers by number.
 */
const int EXTRA_PAD_COUNT = 4;
struct ExtraPads {
    bool (*read)(int extra, PlayerState* state, int32_t (*sticks)[4], int32_t (*triggers)[2]);
    void (*shake)(int extra, float low, float high);
};
void SetExtraPads(const ExtraPads& pads);
ExtraPads GetExtraPads();
/** The number an extra one has now, or -1. */
void SetExtraPlace(int extra, int pad);
int GetExtraPlace(int extra);
/** The PlayStation controller that the host itself reads, as Windows names its file; empty: none. It is no extra one then. */
void SetHostPadFile(const std::string& name);
std::string GetHostPadFile();

/** Whether more than one can play: the host then also looks for controllers that player 1 doesn't use and Windows has no number for. */
void SetOthersWanted(bool areWanted);
bool AreOthersWanted();
/** The controllers player 1 may not use, a bit for each number. */
void SetTakenPads(uint32_t pads);
uint32_t GetTakenPads();

/** The controller player 1 plays on; -1 while they have none, and PAD_COUNT when it is one that has no number here. */
void SetMainPad(int pad);
int GetMainPad();
/** What that one holds, each button at its own place and whatever kind it is: one without a number has only this. */
void SetMainPadState(const PlayerState& state);
PlayerState GetMainPadState();

/**
 * Players who trade places: the game reads player 1 from the controller `pad` instead, and what the host tells of player 1, the
 * keyboard and their controller, is another player's until then (GetHostState). GetMainPad and GetMainPadState tell of `pad` as long
 * as it lasts. -1: nobody has traded.
 */
void SetStandIn(int pad);
int GetStandIn();
/** The controller that the host reads for player 1, whoever plays on it, as GetMainPad numbers it. */
int GetHostPad();
PlayerState GetHostState();

/**
 * Whether a controller stops telling of its buttons while it shakes, by its maker's number and its own: the Switch 2's do, with the
 * way SDL sends them the shaking. They get none, unless the player wants it all the same.
 */
bool StallsWhenShaken(uint16_t vendor, uint16_t product);
void SetStallingShaken(bool isWanted);

}  // namespace input
}  // namespace pce
