/* The remake's comfort and rule changes, their settings (core/include/port/qol.h). What each does is the game's own
 * (port/src/common/qol_pc.c for the GameCube's). */
#include "port/qol.h"
#include "port/settings.h"

#include <stddef.h>

static const struct {
    const char* key;
    int def, min, max;
} kSettings[] = {
    {"coin_cap", 0, 0, 1},           /* coins up to 9,999, Money Money up to 99 a battle */
    {"full_bag_use", 0, 0, 1},       /* a healing item eaten when the bag is full */
    {"levelup_heal_party", 0, 0, 1}, /* a level-up heals every partner */
    {"partner_hint", 0, 0, 1},       /* the partner says where to go next */
    {"talk_prompts", 0, 0, 1},       /* "!" over what can be talked to or checked */
    {"mail_no_stop", 0, 0, 1},       /* mail notices that don't stop Mario */
    {"shop_plus", 0, 0, 1},          /* shop improvements */
    {"list_lr_scroll", 0, 0, 1},     /* Left/Right page through item and badge lists */
    {"bowser_retry", 0, 0, 1},       /* retry in the Bowser intermission's pause */
    {"save_file_details", 0, 0, 1},  /* partner, date, colour, medal on the file screen */
    {"jukebox_unlock", 0, 0, 2},     /* the Jukebox: 0 heard on this file, 1 by chapter, 2 all */
    {"skip_interludes", 0, 0, 2},    /* the Peach and Bowser interludes skipped: 1 once seen, 2 always */
    {"pace_trims", 0, 0, 1},         /* Glitz Pit and chapter 6 pace trims */
    {"coin_hints", 0, 0, 1},         /* the Journal sells hints for coins */
};

void portQolDeclare(void) {
    static int declared;
    size_t i;
    if (declared) {
        return;
    }
    declared = 1;
    for (i = 0; i < sizeof(kSettings) / sizeof(kSettings[0]); i++) {
        portSettingsDeclare(kSettings[i].key, kSettings[i].def, kSettings[i].min, kSettings[i].max);
    }
}

int portQol(const char* key) {
    int* v;
    portQolDeclare();
    v = portSettingsFind(key);
    return v != NULL ? *v : 0;
}
