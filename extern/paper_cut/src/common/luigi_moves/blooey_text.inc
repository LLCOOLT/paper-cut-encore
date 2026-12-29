/* The words of Blooey and the ranks of the moves. Included by port/src/common/luigi_blooey_pc.c. */
static const char* const kText[] = {
    "sl_name_blooey", "Blooey",
    "sl_bl_torpedo", "Torpedo",
    "sl_bl_torpedo_h", "Winds up and shoots head first\nat one foe, then bounces off.",
    "sl_bl_torpedo_ac", "Hold the Control Stick left to\nwind him up. Let go when the\nstar lights up!",
    "sl_bl_ink", "Ink Squirt",
    "sl_bl_ink_h", "Inks every foe on the ground:\nthey get dizzy and can miss.",
    "sl_bl_ink_ac", "Press <icon PAD_A 0.6 1 2 6> over and over to\nfill the gauge before time\nruns out!",
    "sl_bl_hold", "Tentacle Hold",
    "sl_bl_hold_h", "Wraps one foe up tight: it can't\nmove for a turn (two at Ultra).",
    "sl_bl_hold_ac", "Press <icon PAD_A 0.6 1 2 6> just as his\ntentacles close around\nthe foe!",
    "sl_bl_read", "Ink Read",
    "sl_bl_read_h", "Reads one foe out loud. Its HP\nshows from then on.",
    NULL,
};

/* the rank each sWaza row comes at, as makeMenu offers them (Torpedo, Ink Squirt, Ink Read; Tentacle Hold from Super) */
static const signed char kMenuRanks[4] = {0, 0, 0, 1};
