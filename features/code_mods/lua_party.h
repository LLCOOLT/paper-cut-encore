#pragma once
// Party modes that Lua mods bring for the players of a room (lua_party.cpp).

struct lua_State;

namespace pce {
namespace code_mods {
namespace lua_party {

/** Gives a new Lua its table "party". It is called where an error is caught. */
void Open(lua_State* L);
/** After each frame, before the mods draw. Main thread. */
void Update();
/** The mode's own drawing and the results, among those of this frame. */
void Draw();

}  // namespace lua_party
}  // namespace code_mods
}  // namespace pce
