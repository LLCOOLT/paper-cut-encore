#pragma once
// What loading a file does when the computer has no memory left, or when a file is damaged (game/src/encore/loading.cpp).

#include <stddef.h>

/** Memory of the loader's own heap. Waits for others to give some back, and ends the program if none comes: never null. */
void* pce_AllocForLoading(size_t size);
/** Ends the program with a line that the crash notice shows at the next start; going on would wait for ever. */
[[noreturn]] void pce_LoadingFailed(const char* why, const char* what);
