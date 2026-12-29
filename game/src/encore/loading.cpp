// Loading without memory, and damaged files (encore/loading.h).
#include "encore/loading.h"

#include <stdio.h>
#include <stdlib.h>

#include "mem/manager.h"
#include "nn/os/os_Thread.h"

void* pce_AllocForLoading(size_t size) {
    // The files before this one are given back while it waits; ten seconds are longer than any of them takes.
    for (int tries = 0; tries < 200; tries++) {
        if (void* data = mem::g_Manager->Alloc(size, 0x10, 1)) {
            return data;
        }
        if (tries == 0) {
            fprintf(stderr, "[loading] no memory for %zu bytes; waiting\n", size);
        }
        nn::os::SleepThread(nn::TimeSpan::FromMilliSeconds(50));
    }
    pce_LoadingFailed("there is no memory left to load the game's files", "close some other programs");
}

void pce_LoadingFailed(const char* why, const char* what) {
    // (host/src/crash.cpp's form: the notice at the next start reads it)
    fprintf(stderr, "\nCrash: %s (%s)\n", why, what);
    fflush(stderr);
    abort();
}
