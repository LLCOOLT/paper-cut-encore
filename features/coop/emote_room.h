#pragma once
// Emotes of players who sit at other computers (paper_cut/online_emotes.cpp).

#include "types.h"

namespace pce {
namespace coop {

const int REMOTE_BODIES = 16;  // four players at each of the four places of a room

/** Told of every emote that a player of this computer shows. */
extern void (*g_ToldEmote)(int player, int emote);
/** Where the head of a body at another computer is in this map; false: it isn't here. */
extern bool (*g_GetRemoteHead)(int body, f32 head[3]);
bool ShowRemoteEmote(int body, int emote);

}  // namespace coop
}  // namespace pce
