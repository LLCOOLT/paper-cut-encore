/* The words of Hayzee and the ranks of the moves. Included by port/src/common/luigi_hayzee_pc.c. */
static const char* const kText[] = {
    "sl_name_hayzee", "Hayzee",
    "sl_hz_soft", "Soft Shoe",
    "sl_hz_soft_h", "A little footwork: hop over and\ntap one foe with a heel.",
    "sl_hz_soft_ac", "Press <icon PAD_A 0.6 1 2 6> just as he lands!",
    "sl_hz_lullaby", "Lullaby",
    "sl_hz_lullaby_h", "Sings every foe a slow, soft\nsong. Sleepy ones nod off.",
    "sl_hz_lullaby_ac", "Press <icon PAD_A 0.6 1 2 6> on each beat,\nas the signals light up!",
    "sl_hz_encore", "Encore",
    "sl_hz_encore_h", "The spotlight swings back to\nMario: he gets another move.",
    "sl_hz_encore_ac", "Press <icon PAD_A 0.6 1 2 6> when the gauge\nswells into the band!",
    "sl_hz_show", "Showstopper",
    "sl_hz_show_h", "The crowd sings along, hitting\nevery foe. More crowd, more hit.",
    "sl_hz_show_ac", "Mash <icon PAD_A 0.6 1 2 6> to get the crowd\nsinging!",
    "sl_hz_lielow_n", "Lie Low",
    "sl_hz_lielow_h", "Lights off the Grass: the next\nhit on him misses. Once an act.",
    "sl_hz_echo_prompt", "Sing it back:",
    NULL,
};

/* the rank each sWaza row comes at, as makeMenu offers them (Soft Shoe, Lullaby; Showstopper from Super, Encore from Ultra) */
static const signed char kMenuRanks[4] = {0, 0, 1, 2};
