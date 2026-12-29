/* What kind of device this is: a Linux ARM64 handheld (core/include/port/handheld.h), a Raspberry Pi, a Steam Deck
 * (core/include/port/settings.h). Cut out of handheld_aurora.c and settings_aurora.c, which need the rest of Paper Cut. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "port/handheld.h"
#include "port/settings.h"

int portRaspberryPi(void); /* (handheld_aurora.c's preset) */

/* The chips of the handhelds PortMaster runs on (their device tree's
 * "compatible" strings): Anbernic's RG35XX/RG40XX/RG CubeXX/RG34XX (H700),
 * the RG353 family and Powkiddy's (RK3566), the R36S and its kin (RK3326),
 * the Retroid and Odroid Go Ultra kind (RK3588, S922X), H616/H618 boards. */
static const char* const kChips[] = {
    "allwinner,sun50i-h700", "allwinner,sun50i-h616", "allwinner,sun50i-h618", "rockchip,rk3326",
    "rockchip,rk3566",       "rockchip,rk3568",       "rockchip,rk3588",       "rockchip,rk3588s",
    "amlogic,s922x",         "amlogic,g12b",
};

/* The Raspberry Pi's chips: the Pi 5, Pi 500 and Compute Module 5 (BCM2712), the Pi 4, Pi 400 and CM4
 * (BCM2711). Not handhelds: a desktop or a TV box, with Mesa's conformant Vulkan (v3dv) */
static const char* const kPiChips[] = {"brcm,bcm2712", "brcm,bcm2711"};

/* 1 + the index in names of the first of the board's device tree "compatible" strings that is one of them;
 * 0 for none (or no device tree: not an ARM64 Linux) */
static size_t boardIs(const char* const* names, size_t count) {
#if defined(__linux__) && defined(__aarch64__) && !defined(__ANDROID__)
    /* NUL-separated strings */
    char buf[1024];
    size_t n, i, j;
    FILE* f = fopen("/proc/device-tree/compatible", "rb");
    if (f == NULL) {
        return 0;
    }
    n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = '\0';
    for (i = 0; i < n; i += strlen(buf + i) + 1) {
        for (j = 0; j < count; j++) {
            if (strcmp(buf + i, names[j]) == 0) {
                return j + 1;
            }
        }
    }
#else
    (void)names;
    (void)count;
#endif
    return 0;
}

static int detect(void) {
    const char* env = getenv("TTYD_HANDHELD");
    if (env != NULL && env[0] != '\0') {
        return env[0] != '0';
    }
    return boardIs(kChips, sizeof(kChips) / sizeof(kChips[0])) != 0;
}

int portHandheld(void) {
    static int sFound = -1;
    if (sFound < 0) {
        sFound = detect();
    }
    return sFound;
}

/* 5 on a Raspberry Pi 5 (or 500, CM5), 4 on a Pi 4 (400, CM4), else 0; $TTYD_RASPBERRY_PI=4/5/0 says */
int portRaspberryPi(void) {
    static int sFound = -1;
    if (sFound < 0) {
        const char* env = getenv("TTYD_RASPBERRY_PI");
        if (env != NULL && env[0] != '\0') {
            sFound = env[0] == '4' ? 4 : env[0] == '0' ? 0 : 5;
        } else {
            const size_t which = boardIs(kPiChips, sizeof(kPiChips) / sizeof(kPiChips[0]));
            sFound = which == 1 ? 5 : which == 2 ? 4 : 0;
        }
    }
    return sFound;
}

int portSteamDeck(void) {
    const char* test = getenv("TTYD_STEAM_DECK");
    if (test != NULL) {
        return atoi(test) != 0;
    }
#if defined(__linux__) && !defined(__ANDROID__)
    {
        /* Steam sets SteamDeck=1 for what it starts on one; started otherwise
         * (desktop mode), the board says: Valve's Jupiter (LCD) or Galileo (OLED) */
        const char* steam = getenv("SteamDeck");
        char* vendor;
        char* product;
        int deck;
        if (steam != NULL && atoi(steam) != 0) {
            return 1;
        }
        vendor = SDL_LoadFile("/sys/devices/virtual/dmi/id/board_vendor", NULL);
        product = SDL_LoadFile("/sys/devices/virtual/dmi/id/product_name", NULL);
        deck = vendor != NULL && product != NULL && strncmp(vendor, "Valve", 5) == 0 &&
               (strncmp(product, "Jupiter", 7) == 0 || strncmp(product, "Galileo", 7) == 0);
        SDL_free(vendor);
        SDL_free(product);
        return deck;
    }
#else
    return 0;
#endif
}
