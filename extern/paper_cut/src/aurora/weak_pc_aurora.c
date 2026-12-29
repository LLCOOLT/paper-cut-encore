/* How weak this machine is (core/include/port/handheld.h: portLowMemoryGfx, portLowEndPc), found once at the start by
 * whoever sets up the graphics (Paper Cut's: core/src/aurora/handheld_aurora.c). */
#include <stdio.h>
#include <stdlib.h>

#include <SDL3/SDL.h>

#include "port/handheld.h"
#include "port/weak_pc.h"

#if defined(__linux__) && !defined(__ANDROID__)
#include <sys/sysinfo.h>
#endif
#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

/* the machine's memory in MiB (0: unknown): Linux's own count, SDL's everywhere else (Windows, macOS, and
 * phones and tablets: Android and iOS gave 0 before, so a 4 GB phone kept the full 5 x 119 MiB of mapped
 * staging buffers, #39) */
unsigned long portMachineMiB(void) {
#if defined(__linux__) && !defined(__ANDROID__)
    struct sysinfo info;
    if (sysinfo(&info) == 0) {
        return (unsigned long)((unsigned long long)info.totalram * info.mem_unit >> 20);
    }
    return 0;
#else
    const int mib = SDL_GetSystemRAM();
    return mib > 0 ? (unsigned long)mib : 0;
#endif
}

static int sLowMemoryGfx, sLowEndPc;

int portLowMemoryGfx(void) {
    return sLowMemoryGfx;
}

int portLowEndPc(void) {
    return sLowEndPc;
}

/* A weak computer (a community report: a 2-core Pentium with 4 GB and Intel UHD 610): under 6 GB of memory,
 * or 4 threads or fewer. $TTYD_LOW_END=0/1 says. Never a phone or tablet (their own defaults). */
static int lowEndPc(unsigned long mib) {
    const char* env = getenv("TTYD_LOW_END");
    if (env != NULL && env[0] != '\0') {
        return env[0] != '0';
    }
#if defined(__ANDROID__) || (defined(__APPLE__) && TARGET_OS_IPHONE)
    (void)mib;
    return 0;
#else
    {
        const int threads = SDL_GetNumLogicalCPUCores();
        return (mib != 0 && mib < 6144) || (threads > 0 && threads <= 4);
    }
#endif
}

int portWeakPcFind(int handheld) {
    const unsigned long mib = portMachineMiB();
    /* the smaller graphics buffers: on a handheld, and wherever memory is short ($TTYD_LOW_MEMORY=0/1 says) */
    const char* low = getenv("TTYD_LOW_MEMORY");
    /* (under 6 GB on a computer, phone or tablet too: a 4 GB one's GPU shares that memory with the system and
     * the game, and the normal staging buffers alone are about 600 MiB; a phone's system takes more of it, and
     * one that runs short closes the game or resets) */
    sLowMemoryGfx = low != NULL ? low[0] != '0' : handheld || (mib != 0 && mib < 6144);
    sLowEndPc = !handheld && lowEndPc(mib);
    return sLowMemoryGfx;
}
