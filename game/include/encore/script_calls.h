#pragma once
// A look at each call that a script makes into the game, for a feature that follows a script or steers it
// (features/dungeon_master/look_ahead.cpp).

#include "angelscript.h"
#include "types.h"

enum pce_CallAnswer {
    PCE_CALL_RUN,        // as ever
    PCE_CALL_LEAVE_OUT,  // the function isn't called; its result is 0, false, null or an empty object
    PCE_CALL_WAIT,       // not yet: the script stands still, and asks again as it goes on
    PCE_CALL_STOP,       // the function isn't called, and the script is at its end
    PCE_CALL_ANSWER,     // the function isn't called; its result is what the rule gives (a pce_CallRules only, and no object)
};

/** `args` are the arguments as the script has laid them down, a number in one entry and a pointer in two. */
typedef pce_CallAnswer (*pce_CallWatcher)(asIScriptContext* context, asIScriptFunction* function, u32* args);

/** Null, which costs nothing, as long as nobody watches. Only for scripts of the main thread. */
extern pce_CallWatcher pce_WatchCalls;

/**
 * The second look, for the rules a player has chosen (features/paper_cut/original_calls.cpp). It comes before the watcher, may
 * change what the arguments say, and answers a call itself by *answer: a number, or the bits of a float. Any thread asks.
 */
typedef pce_CallAnswer (*pce_CallRules)(asIScriptContext* context, asIScriptFunction* function, u32* args, u64* answer);

/** Null as long as every rule is this game's own. */
extern pce_CallRules pce_RuleCalls;
