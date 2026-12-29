/* The words of Patty and the ranks of the moves. Included by port/src/common/luigi_patty_pc.c. */
#define PATTY_MENU "A Spania stacked like a burger.\nHe was on Luigi's adventure\ntoo. The book just forgot him."

static const char* const kText[] = {
    "sl_name_patty", "Patty",
    "sl_pa_menu", PATTY_MENU,
    "sl_pa_hop", "Spin Hop",
    "sl_pa_hop_h", "Spins up and hops onto a foe.\nTime it right to hop again.",
    "sl_pa_hop_ac", "Press <icon PAD_A 0.6 1 2 6> just as Patty\nlands!",
    "sl_pa_spin", "Top Spin",
    "sl_pa_spin_h", "Revs up and whirls through\nevery foe on the ground.",
    "sl_pa_spin_ac", "Press <icon BUTTON_L 0.6 1 2 6> and <icon BUTTON_R 0.6 1 2 6> together\nwhen the gauge is high!",
    "sl_pa_toss", "Layer Toss",
    "sl_pa_toss_h", "Flings his rings at foes. The\nlast, the bun, lowers Defense.",
    "sl_pa_toss_ac", "Steer the sight onto the foe\nwith <icon STICK 0.6 0 12 -6>!",
    "sl_pa_order", "Tall Order",
    "sl_pa_order_h", "Stacks up tall and topples onto\nevery foe, even ones in the air.",
    "sl_pa_order_ac", "Press the buttons as they\nappear!",
    /* Goombella's tattle of him (his wait NPC in tik_07: luigi_join_aurora.c's) */
    "sl_pa_tattle", "That's Patty. He's a Spania...\nstacked up like a burger?\n<k>\n<p>\nHe says he went on Luigi's\nadventure too, but Luigi's book\nnever mentions him.\n<k>\n<p>\nHe rides like Yoshi does. Walk\nand press <icon PAD_X_ON 0.5 -20 35 -10>, and he'll spin\nyou right over a gap!\n<k>",
    NULL,
};

/* the rank each sWaza row comes at, as makeMenu offers them (Spin Hop, Top Spin; Layer Toss from Super; Tall Order
   from Ultra) */
static const signed char kMenuRanks[4] = {0, 0, 1, 2};
