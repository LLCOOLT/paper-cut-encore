/* Super Paper Mario's Pixls and the partner in whose place each stands (core/include/port/spm.h): their names and models,
 * the settings that say which Pixl is worn on which partner, and their names in the linked disc's text. How one is drawn
 * in a partner's place is the game's own (the GameCube's: port/src/common/spm_pixl_party_pc.c, which tells the whole of
 * it; spm_pixls_pc.c has the one that follows Mario). */
#include "port/spm.h"

#include <stdio.h>
#include <string.h>

#include "port/labs.h"
#include "port/log_repeat.h"
#include "port/replay.h"
#include "port/settings.h"

/* the partner the Pixl stands in for: party ids (party.h) */
enum { HOST_GOOMBELLA = 1, HOST_KOOPS, HOST_BOBBERY, HOST_YOSHI, HOST_FLURRIE, HOST_VIVIAN, HOST_MOWZ };

/* Pixl i (1.., port/spm.h's order) -> its partner. One rule: a Pixl's field role is its battle partner's (it
 * wears one party slot). Why each (what it does in Super Paper Mario):
 * Tippi tells about foes: Goombella's Tattle. Thoreau grabs and throws: Koops' shell, which flies out, hits and
 * brings things back (was Flurrie). Boomer blows up: Bobbery. Slim turns sideways to hide:
 * Vivian's hide and Veil. Thudley ground-pounds: Bobbery's place, a heavy body whose thud shakes his bomb walls down
 * (was Koops: four Pixls on one partner, two on Goombella; the spread). Carrie carries Mario: Yoshi's
 * ride. Fleep flips what's hidden into view: Flurrie's gust, which blows away what hides things (was Vivian).
 * Cudge hammers: Vivian's place, his smash in Shade Fist's slot, a heavy whack (was Koops, the same spread). Dottie
 * shrinks to slip through: Ms. Mowz, small and sly. Barry
 * guards and bounces back: Koops' Shell Shield. Dashell runs fast: Yoshi. Piccolo's song soothes: Flurrie's Lip Lock
 * and Dodgy Fog. Tiptron (Tippi's robot double): Tippi's other look in Goombella's place.
 * Each partner's FIRST Pixl here is its default in the party (portSpmPixlOnHost). */
const PortPixlHost gPortPixlHosts[PORT_SPM_PIXLS] = {
    {"Tippi", "FRY_infom", "in_fairy_main", HOST_GOOMBELLA},
    {"Thoreau", "FRY_throw", "in_fairy_throw", HOST_KOOPS},
    {"Boomer", "FRY_bakudan", "in_fairy_bomb", HOST_BOBBERY},
    {"Slim", "FRY_slit", "in_fairy_slit", HOST_VIVIAN},
    {"Thudley", "FRY_hipat", "in_fairy_hip", HOST_BOBBERY},
    {"Carrie", "FRY_move", "in_fairy_move", HOST_YOSHI},
    {"Fleep", "FRY_mekri", "in_fairy_turn", HOST_FLURRIE},
    {"Cudge", "FRY_hummr", "in_fairy_hammer", HOST_VIVIAN},
    {"Dottie", "FRY_mini", "in_fairy_mini", HOST_MOWZ},
    {"Barry", "FRY_count", "in_fairy_counter", HOST_KOOPS},
    {"Dashell", "FRY_dash", "in_fairy_dush", HOST_YOSHI},
    {"Piccolo", "FRY_pkyrn", "in_fairy_sound", HOST_FLURRIE},
    {"Tiptron", "FRY_info2", NULL, HOST_GOOMBELLA},
};

/* Names follow the game's language: on the Japanese game, the Japanese names of a linked
 * Japanese SPM disc (Shift JIS, as the game's own text: its font has them); any other disc there, or any other game,
 * the disc's names in plain letters only, else ours (English). Read on the device only, never shipped. */
static int jpNames(void) {
    static int said = -1;
    static PortLogRepeat sRep;
#if defined(VERSION_G8MP01) || defined(VERSION_G8ME01)
    const int jp = 0;
#else
    const int jp = strcmp(portSpmRegion(), "Japan") == 0;
#endif
    if (said != jp) {
        said = jp;
        portLogRepeat(&sRep, jp ? "[spm] Pixl names: the Japanese disc's own, in Japanese"
                                : "[spm] Pixl names: the disc's in plain letters, else English");
    }
    return jp;
}

const char* portSpmPixlDiscName(int i) {
    const int jp = jpNames();
    const char* v = i >= 1 && i <= PORT_SPM_PIXLS && gPortPixlHosts[i - 1].key != NULL
                        ? portSpmText(gPortPixlHosts[i - 1].key, jp ? 0 : portSpmTextLanguage())
                        : NULL;
    size_t k;
    for (k = 0; v != NULL && v[k] != '\0'; k++) {
        if (((unsigned char)v[k] >= 0x80 && !jp) || (unsigned char)v[k] < 0x20 || k >= 24) {
            return NULL; /* (beyond the menu's letters, or not a name: ours) */
        }
    }
    return v != NULL && v[0] != '\0' ? v : NULL;
}

int portSpmPixlHost(int i) {
    return i >= 1 && i <= PORT_SPM_PIXLS ? gPortPixlHosts[i - 1].host : 0;
}

/* (its name as the linked disc's own text has it, else ours) */
const char* portSpmPixlName(int i) {
    const char* disc = portSpmPixlDiscName(i);
    return disc != NULL ? disc : i >= 1 && i <= PORT_SPM_PIXLS ? gPortPixlHosts[i - 1].name : "";
}

int portSpmPixlCountOn(int host) {
    int i, n = 0;
    for (i = 0; i < PORT_SPM_PIXLS; i++) {
        n += gPortPixlHosts[i].host == host;
    }
    return n;
}

int portSpmPixlNthOn(int host, int k) {
    int i;
    for (i = 0; i < PORT_SPM_PIXLS && k > 0; i++) {
        if (gPortPixlHosts[i].host == host && --k == 0) {
            return i + 1;
        }
    }
    return 0;
}

void portSpmPixlDeclare(void) {
    static int declared;
    static char keys[7][24];
    int host;
    if (declared) {
        return;
    }
    declared = 1;
    portSettingsDeclare("spm_pixl", 0, 0, PORT_SPM_PIXLS);         /* (0 none, 1 Tippi ..: spm_pixls_pc.c) */
    portSettingsDeclare("spm_pixl_partner", 0, 0, PORT_SPM_PIXLS); /* (0 none, 1 Tippi ..) */
    /* the Pixl party: each partner's place (party.h ids 1..7), 0 the partner itself, k its k-th Pixl (its first by
       default). Koops' read up to 4: a file from before the spread had Thoreau 1, Thudley 2, Cudge 3, Barry 4 there,
       which portSpmPixlSpreadCarryOver moves; clamped to his 2 now, Cudge and Barry would read as Barry */
    for (host = 1; host <= 7; host++) {
        const int count = portSpmPixlCountOn(host);
        snprintf(keys[host - 1], sizeof(keys[host - 1]), "spm_pixl_on_%d", host);
        portSettingsDeclare(keys[host - 1], 1, 0, host == 2 && count < 4 ? 4 : count);
    }
}

int portSpmPixlPartyOn(void) {
    return portLabOn("spm_pixl_party") && portSpmLinked() && !portReplayActive();
}

/* which's place among its partner's Pixls (1..): spm_pixl_on_<host>'s value for it */
static int rankOn(int which) {
    int i, k = 0;
    for (i = 0; i < which; i++) {
        k += gPortPixlHosts[i].host == gPortPixlHosts[which - 1].host;
    }
    return k;
}

void portSpmPixlWear(int host, int which) {
    char key[24];
    int* v;
    const int k = which >= 1 && which <= PORT_SPM_PIXLS && gPortPixlHosts[which - 1].host == host ? rankOn(which) : 0;
    if (host < 1 || host > 7) {
        return;
    }
    portSpmPixlDeclare();
    snprintf(key, sizeof(key), "spm_pixl_on_%d", host);
    if ((v = portSettingsFind(key)) != NULL && *v != k) {
        *v = k; /* (written to settings.txt by the once-a-second save, as a preset's change is) */
        printf("[spm] Pixl party: %s %d (%s)\n", key, k, k > 0 ? portSpmPixlName(which) : "the partner itself");
        fflush(stdout);
    }
}
