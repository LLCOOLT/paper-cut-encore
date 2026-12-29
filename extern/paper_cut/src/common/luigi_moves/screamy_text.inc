/* The words of Screamy and the ranks of the moves. Included by port/src/common/luigi_screamy_pc.c. */
static const char* const kText[] = {
    "sl_name_screamy", "Screamy",
    "sl_sc_swarm", "Swarm",
    "sl_sc_swarm_h", "Screamy darts at one foe, again\nand again: a hit for every light.",
    "sl_sc_swarm_ac", "Press <icon PAD_A 0.6 1 2 6> each time a light\ncomes on!",
    "sl_sc_scream", "Scream",
    "sl_sc_scream_h", "A scream so loud that foes may\nrun away, or freeze for a turn.",
    "sl_sc_scream_ac", "Hold <icon PAD_A 0.6 1 2 6> to fill the gauge, but\nlet go while the button is down!",
    "sl_sc_shade", "Shade",
    "sl_sc_shade_h", "Hides Mario in Screamy's shadow:\nfoes may miss him for a turn.",
    "sl_sc_shade_ac", "Press the buttons as they\nappear!",
    "sl_sc_sap", "Soul Sap",
    "sl_sc_sap_h", "Drains one foe through its\nDefense. Mario regains the HP.",
    "sl_sc_sap_ac", "Press <icon PAD_A 0.6 1 2 6> over and over to\nfill the gauge before time\nruns out!",
    NULL,
};

/* the rank each sWaza row comes at, as makeMenu offers them (Swarm, Shade; Scream from Super; Soul Sap from Ultra) */
static const signed char kMenuRanks[4] = {0, 0, 1, 2};
