#pragma once
// The things of the map and level editors that are objects or people of this game (world_map_things.cpp): pipes, blocks,
// springs, switches, signs and characters. world_map_editor.cpp decides what is in a room; here it is put there and works.

#include <string>
#include <vector>

#include "math/vec3.h"
#include "port/map_edits.h"

namespace pce {
namespace paper_cut {
namespace map_things {

/** Whether things of this type are made here. */
bool IsOurs(int type);

/**
 * Puts the thing into the room that is loaded; `number` is its own there, `at` its place in this game's lengths. Nothing if it
 * was put there, else why not. The model of a character comes over the next frames.
 */
const char* Put(int number, const PortMapThing& thing, const math::Vec3& at);
void TakeAway(int number);
/** The room was left, and all of them with it. */
void Forget();

/** In each frame of the field. Returns the names of the hidden things that a switch pressed since then shows. */
std::vector<std::string> Update();

/** The characters that can be placed: this game's names for them, null past the last. */
const char* GetCharacter(int index);

/** The room's light (PORT_MT_LIGHT_*) that a thing asks for, until the room is left. */
void SetLight(int light);
/** The colour that everything in the room is multiplied with. False: none. */
bool GetTint(float tint[3]);

/** An item that has no list of the game's own for blocks gets one by this name (game/src/script/item.cpp). */
std::string GetListName(const std::string& item);

}  // namespace map_things
}  // namespace paper_cut
}  // namespace pce
