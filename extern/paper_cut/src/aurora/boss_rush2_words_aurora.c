/* Boss Rush 2.0 (core/include/port/boss_rush2.h): its tiers' names and what each remixed boss's phases say. The remixes
 * themselves: port/src/aurora/boss_rush2_aurora.c kRemix, in the same order. */
#include "port/boss_rush2.h"

static const char* const kTierNames[PORT_BR2_TIERS] = {"Normal", "Hard", "Expert"};

static const char* const kTierNotes[PORT_BR2_TIERS] = {
    "The remixes as they are.",
    "The bosses have 30% more HP and hit 1 harder; the phases' buffs are stronger.",
    "The bosses have 70% more HP and hit 2 harder; more minions, and the crowd throws things from the second phase.",
};

const char* portBossRush2TierName(int tier) {
    return tier >= 1 && tier <= PORT_BR2_TIERS ? kTierNames[tier - 1] : "";
}

const char* portBossRush2TierNote(int tier) {
    return tier >= 1 && tier <= PORT_BR2_TIERS ? kTierNotes[tier - 1] : "";
}

/* the telegraphs of phases 2 and 3 (English) */
static const char* const kLines[][2] = {
    /* Lord Crump */
    {"Lord Crump is charging up: guard his next hit!",
     "Lord Crump is fast now: two moves a turn!"},
    /* Blooper */
    {"Blooper's ink makes you dizzy now, and it comes back up sooner!",
     "A Hammer Bro has come to help Blooper!"},
    /* Gold Fuzzy */
    {"Fuzzies are joining the Gold Fuzzy!",
     "The Gold Fuzzy is slippery now: it may dodge, and it heals!"},
    /* Hooktail */
    {"Hooktail breathes Gloomtail's poison now: her breath comes next!",
     "Bones answer Hooktail's roar, and the ceiling is coming down!"},
    /* the Shadow Sirens */
    {"The Shadow Sirens are angry: lightning and fire are coming!",
     "A Dark Puff drifts in, and Marilyn is charging up!"},
    /* Magnus von Grapple */
    {"Magnus von Grapple is electrified, and his fists come back faster!",
     "An X-Naut rushes in, and Magnus's hits lower your defense!"},
    /* Macho Grubba */
    {"Macho Grubba is stacking his charge, and the jets are live!",
     "Grubba stacks it even higher, and the crowd is throwing things!"},
    /* Doopliss */
    {"Doopliss is about to become Mario and copy his moves!",
     "Doopliss plays tricks: his hits can confuse you!"},
    /* Cortez */
    {"Embers join Cortez, and his bones are about to rain down!",
     "Cortez's blades poison now, and they come back faster!"},
    /* Lord Crump */
    {"Lord Crump is charging up, and a Putrid Piranha has sprouted!",
     "Lord Crump is fast now, and things are falling!"},
    /* Smorg */
    {"Smorg's tentacles regrow faster, and its miasma makes you dizzy!",
     "Smorg is regenerating, and its claw comes out next!"},
    /* Magnus von Grapple 2.0 */
    {"Magnus 2.0 can throw the audience again, and an Elite X-Naut joins!",
     "Magnus 2.0 is electrified, and his attacks pierce your defense!"},
    /* Gloomtail */
    {"Gloomtail is charging her Megabreath: it hits next turn!",
     "Dry Bones and a Chain Chomp join Gloomtail, and the ground shakes!"},
    /* Sir Grodus */
    {"A Dark Wizzerd joins Sir Grodus, and his spells can't fizzle!",
     "Sir Grodus is quick now: two spells a turn!"},
    /* Bowser and Kammy */
    {"Bowser is huge now, and his fire breath comes next!",
     "A Dry Bones joins Bowser and Kammy, and the crowd is throwing things!"},
    /* the Shadow Queen */
    {"The Shadow Queen is charging her dark wave: it hits everyone soon!",
     "The Shadow Queen is regenerating, and her magic confuses!"},
};
#define REMIXES ((int)(sizeof(kLines) / sizeof(kLines[0])))

const char* portBossRush2PhaseLine(int boss, int phase) {
    return boss >= 0 && boss < REMIXES && phase >= 2 && phase <= 3 ? kLines[boss][phase - 2] : "";
}
