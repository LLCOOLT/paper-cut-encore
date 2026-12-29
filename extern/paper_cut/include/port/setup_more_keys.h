#pragma once
// A game's own settings that change play, beyond those Paper Cut shares: presets and setups put them back too.

/** The key number `i`, counted from 0; null after the last. The function itself is null where there are none. */
extern "C" const char* (*gPortSetupMoreKeys)(int i);
