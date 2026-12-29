#pragma once
// What the controllers of the players do for them alone on the field: the card on their Start, emotes and pings (docs/PLAYERS.md).

#include <string>
#include <vector>

#include "hid/base_pad.h"
#include "types.h"

namespace hid {
class Manager;
}  // namespace hid

namespace pce {
namespace coop {

/** Reads the controller of `player` (1 to 3), and keeps from the game what their card, wheel and ping take. */
void ReadPad(int player, hid::BasePad* pad);
/** The same for player 1, whose controller the game has read already: the left stick held in is their wheel, with Plus their card. */
void TakeMarioPad(hid::Manager* input);
/** The buttons held on it, whoever takes them. */
u32 GetRawHold(int player);
/** `player` (1 to 3) has joined just now. */
void WelcomePlayer(int player);

// emotes.cpp: over the character's head for a second
enum Emote { EMOTE_SURPRISED, EMOTE_PUZZLED, EMOTE_THINKING, EMOTE_DIZZY, EMOTE_GRUMPY, EMOTE_HAPPY, EMOTE_COUNT };
/** False: it is too soon after the last, or the character isn't there. */
bool ShowEmote(int player, int emote);
std::u16string GetEmoteName(int emote);
/** Whether a bubble is over the character now. */
bool IsEmoting(int player);
/** The emote to which a stick points, from the top round to the right, or -1. */
int GetEmoteAt(f32 x, f32 y);

// actions.cpp: a partner chosen by name
/** The partner whom `player` plays, or 0. */
s32 GetPlayedPartner(int player);
bool IsPartnerFree(int player, s32 id);
/** False: it isn't the time, or somebody has him. */
bool PickPartner(int player, s32 id);

// page.cpp: the badges a player chose for the partner
struct OwnBadge {
    std::string id;
    std::u16string name;
    s32 cost, worn;
};
bool HasOwnBadges();
std::vector<OwnBadge> GetOwnBadges(int player);
/** One more of it, or all of them off when there is no other or it costs too much. */
void StepOwnBadge(int player, const std::string& id);
s32 GetFreeOwnBp(int player);
/** The set the partner wears: Mario's badges, one of the file's loadouts, or what was picked one by one. */
std::u16string GetBadgeSetName(int player);
void StepBadgeSet(int player, int side);

}  // namespace coop
}  // namespace pce
