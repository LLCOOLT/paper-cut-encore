/* The words of Torque and the ranks of the moves. Included by port/src/common/luigi_torque_pc.c. */
static const char* const kText[] = {
    "sl_name_torque", "Torque",
    "sl_tq_slide", "Shell Slide",
    "sl_tq_slide_h", "Slides through every foe on the\nground. Flips shelled foes over.",
    "sl_tq_wrench", "Wrench Work",
    "sl_tq_wrench_h", "Tunes Mario up with his wrench.\nPress the buttons shown for HP.",
    "sl_tq_spike", "Spike Guard",
    "sl_tq_spike_h", "Bristles over Mario: a foe that\nlands on him meets the spikes.",
    "sl_tq_spike_ac", "Press <icon PAD_A 0.6 1 2 6> when Torque's\nshell glints!",
    "sl_tq_drop", "Shell Drop",
    "sl_tq_drop_h", "Drops out of the rafters onto\none foe. Flyers and spikes too.",
    "sl_tq_drop_ac", "Press <icon PAD_A 0.6 1 2 6> just as\nTorque hits!",
    "sl_tq_tuneup_help", "<system>\n<col 0000ffff>Tune-up</col>: stand by a broken\nmachine and press <icon PAD_X_ON 0.5 -20 35 -10>. Torque gets\nunder it with his wrench.\n<k>\n<p>\nTap <icon PAD_A 0.6 -20 34 -10> to keep him working\nuntil the gauge fills. A machine\nyou've fixed stays fixed.\n<k>",
    NULL,
};

/* the rank each sWaza row comes at, as makeMenu offers them (Shell Slide, Wrench Work; Spike Guard from Super,
   Shell Drop from Ultra) */
static const signed char kMenuRanks[4] = {0, 0, 1, 2};
