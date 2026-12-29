/* The words of Jerry and the ranks of the moves. Included by port/src/common/luigi_jerry_pc.c. */
static const char* const kText[] = {
    "sl_name_jerry", "Jerry",
    "sl_je_menu", "Plumpbelly's champion. A Bob-omb\nof honor, fuse and very few\nregrets.",
    "sl_je_lit", "Lit Fuse",
    "sl_je_lit_h", "Walks his lit fuse up to a foe\nand goes off. Spikes or not.",
    "sl_je_lit_ac", "Hold <icon PAD_A 0.6 1 2 6> and let go when the\nfuse meter lights up!",
    "sl_je_bang", "Big Bang",
    "sl_je_bang_h", "Jerry swells up and bursts,\ncatching every foe in the blast.",
    "sl_je_bang_ac", "Press <icon PAD_A 0.6 1 2 6> as fast as you can to\nfill the blast gauge!",
    "sl_je_short", "Short Fuse",
    "sl_je_short_h", "Jerry winds himself up and\ncharges Mario's next attack.", /* (Mario: the hero played, portLuigiTextTag) */
    "sl_je_short_ac", "Rotate <icon STICK 0.6 0 12 -6> until the fuse\ncatches!",
    "sl_je_demo", "Demolition",
    "sl_je_demo_h", "Goes off through a foe's armor:\nits Defense drops for 2 turns.",
    "sl_je_demo_ac", "Press the buttons as they\nappear to pack the charge!",
    NULL,
};

/* the rank each sWaza row comes at, as makeMenu offers them (Lit Fuse, Short Fuse; Big Bang from Super,
   Demolition from Ultra) */
static const signed char kMenuRanks[4] = {0, 0, 1, 2};
