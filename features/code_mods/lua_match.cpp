// Lua's search in texts (string.find, match, gmatch, gsub), as Paper Cut has it: it counts its steps, so that a pattern that
// would take minutes stops the mod and not the game.
#include "../../libs/lua/src/lua_port_match.c"
