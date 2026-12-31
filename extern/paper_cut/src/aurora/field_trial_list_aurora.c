/* Partner field trials (core/include/port/field_trials.h): the trials, what each asks for and opens with, the medals and
 * the file. Their targets, the runs, the rewards and the coach: the game's side (core/include/port/field_trial_list.h;
 * Paper Cut's: port/src/aurora/field_trials_aurora.c). */
#include "port/field_trial_list.h"

#include "port/file_pc.h"
#include "port/file_write.h"
#include "port/gc_numbers.h"
#include "port/settings.h"

#include <stdio.h>
#include <string.h>

#define SECONDS(s) ((unsigned)(s) * 60u)

/* Only ever grows at its end (the file's reward flags go by the index; field_trials.txt by the key). */
const PortTrialInfo gPortTrials[PORT_TRIALS] = {
    {"koops_grotto", "Koops: Grotto switches",
     "In Pirate's Grotto, hit both blue switches across the water with Koops's shell.",
     GC_PARTNER_KOOPS, "dou_11", GC_STORY_STG5_42_PIRATES_VS_X_NAUTS, "Opens after chapter 5.", {SECONDS(25), SECONDS(40), SECONDS(60)}},
    {"flurrie_posters", "Flurrie: Station posters",
     "In Riverside Station, blow all fifteen posters off the walls with Flurrie's gust.",
     GC_PARTNER_FLURRIE, "eki_03", GC_STORY_STG6_48_SMORG_MIASMA, "Opens after chapter 6.", {SECONDS(60), SECONDS(90), SECONDS(130)}},
    {"bobbery_sewers", "Bobbery: Sewer blasts",
     "Under Rogueport, blast the two cracked walls in the coach's room and the pillar in the underground town.",
     GC_PARTNER_BOBBERY, "tik_01", GC_STORY_STG5_42_PIRATES_VS_X_NAUTS, "Opens after chapter 5.", {SECONDS(30), SECONDS(45), SECONDS(70)}},
    {"vivian_palace", "Vivian: Shadow switch",
     "In the Palace of Shadow's riddle room, hide in Vivian's shadow to find the hidden switch, then press it.",
     GC_PARTNER_VIVIAN, "las_18", GC_STORY_STG8_00_START, "Opens in chapter 8.", {SECONDS(15), SECONDS(25), SECONDS(40)}},
    {"mowz_meadows", "Ms. Mowz: Meadow finds",
     "In Petal Meadows, find the five things hidden in the bushes and trees with Ms. Mowz, and pick each one up.",
     GC_PARTNER_MSMOWZ, "hei_01", GC_STORY_STG1_17_FATHER_AND_SON_REUNITED, "Opens after chapter 1.", {SECONDS(60), SECONDS(90), SECONDS(130)}},
    {"goombella_meadows", "Goombella: Meadow Tattles",
     "In Petal Meadows, Tattle a Goomba, a Spiky Goomba, a Paragoomba, a Koopa Troopa and a Bald Cleft in battle.",
     GC_PARTNER_GOOMBELLA, "hei_01", GC_STORY_STG1_17_FATHER_AND_SON_REUNITED, "Opens after chapter 1.", {SECONDS(150), SECONDS(210), SECONDS(300)}},
    {"goombella_sewers", "Goombella: Sewer Tattles",
     "Under Rogueport, Tattle a Spinia by the Thousand-Year Door's stairs and a Spania deeper in the sewers.",
     GC_PARTNER_GOOMBELLA, "tik_04", GC_STORY_STG1_17_FATHER_AND_SON_REUNITED, "Opens after chapter 1.", {SECONDS(90), SECONDS(130), SECONDS(190)}},
    {"yoshi_meadows", "Yoshi: Meadow road",
     "Ride Yoshi down Petal Meadows' road: across each of the next four fields to the fortress.",
     GC_PARTNER_YOSHI, "hei_02", GC_STORY_STG3_33_PEACH_THE_SECRET_WEAPON, "Opens after chapter 3.", {SECONDS(50), SECONDS(70), SECONDS(100)}},
    {"yoshi_moon", "Yoshi: Moon lap",
     "Ride Yoshi round the moon: across each of its other five craters and back to the start.",
     GC_PARTNER_YOSHI, "moo_00", GC_STORY_STG7_20_LORD_CRUMP_DEFEATED, "Opens after chapter 7.", {SECONDS(60), SECONDS(85), SECONDS(120)}},
    {"bobbery_moon", "Bobbery: Moon rocks",
     "On the moon, blast all ten rocks round its craters with Bobbery.",
     GC_PARTNER_BOBBERY, "moo_00", GC_STORY_STG7_20_LORD_CRUMP_DEFEATED, "Opens after chapter 7.", {SECONDS(100), SECONDS(140), SECONDS(200)}},
    {"flurrie_sewers", "Flurrie: Sewer clouds",
     "Under Rogueport, blow the cloud off the wall by the Thousand-Year Door's stairs and the one off the window "
     "past the door.",
     GC_PARTNER_FLURRIE, "tik_04", GC_STORY_STG2_25_AFTER_THE_BOSS_BATTLE, "Opens after chapter 2.", {SECONDS(45), SECONDS(65), SECONDS(95)}},
    {"mowz_keelhaul", "Ms. Mowz: Jungle finds",
     "On Keelhaul Key, find the five things hidden in the jungle's bushes and trees with Ms. Mowz, and pick each "
     "one up.",
     GC_PARTNER_MSMOWZ, "muj_02", GC_STORY_STG5_42_PIRATES_VS_X_NAUTS, "Opens after chapter 5.", {SECONDS(60), SECONDS(90), SECONDS(130)}},
};
#define TRIALS PORT_TRIALS

static const char* const kPartnerJoin[] = {
    NULL, "Needs Goombella in the party.", "Needs Koops in the party.", "Needs Bobbery in the party.",
    "Needs Yoshi in the party.",
    "Needs Flurrie in the party.", "Needs Vivian in the party.", "Needs Ms. Mowz in the party.",
};

/* --- the files --------------------------------------------------------------------------------------------- */

unsigned gPortTrialBests[TRIALS];
static int sRead;

static void filePath(char* out, size_t size) {
    snprintf(out, size, "%s/field_trials.txt", portSettingsUserPath());
}

/* (again: it couldn't be read before, and what was won meanwhile stands beside it: the better of each) */
void portTrialRecords(void) {
    char p[1024], line[256];
    FILE* f;
    int again;
    if (sRead) {
        return;
    }
    sRead = 1;
    filePath(p, sizeof(p));
    again = portKeptHeld(p);
    f = portKeptOpen(p, "r", &sRead);
    if (f == NULL) {
        return;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        char key[64];
        unsigned frames;
        int i;
        if (line[0] == '#' || sscanf(line, "%63s %u", key, &frames) != 2) {
            continue;
        }
        for (i = 0; i < TRIALS; i++) {
            if (strcmp(key, gPortTrials[i].key) == 0 && (gPortTrialBests[i] == 0 || (frames != 0 && frames < gPortTrialBests[i]))) {
                gPortTrialBests[i] = frames;
            }
        }
    }
    fclose(f);
    if (again) {
        portTrialWriteRecords();
    }
}

void portTrialWriteRecords(void) {
    char p[1024];
    FILE* f;
    int i;
    filePath(p, sizeof(p));
    f = portFileWriteOpen(p, "w");
    if (f == NULL) {
        return;
    }
    fprintf(f, "# Paper Cut's partner field trials: trial, best frames\n");
    for (i = 0; i < TRIALS; i++) {
        if (gPortTrialBests[i] != 0) {
            fprintf(f, "%s %u\n", gPortTrials[i].key, gPortTrialBests[i]);
        }
    }
    portFileWriteClose(f, p);
}

int portFieldTrialCount(void) {
    return TRIALS;
}

const char* portFieldTrialKey(int i) {
    return i >= 0 && i < TRIALS ? gPortTrials[i].key : "";
}

const char* portFieldTrialName(int i) {
    return i >= 0 && i < TRIALS ? gPortTrials[i].name : "";
}

const char* portFieldTrialBrief(int i) {
    return i >= 0 && i < TRIALS ? gPortTrials[i].brief : "";
}

const char* portFieldTrialClosed(int i) {
    if (i < 0 || i >= TRIALS) {
        return "No such trial.";
    }
    if (!portTrialFileInPlay()) {
        return "Load a file first.";
    }
    if (!portTrialStoryReached(gPortTrials[i].story)) {
        return gPortTrials[i].storyWhy;
    }
    if (portTrialSceneWaits(i)) {
        return "Not now: the story has a scene waiting in that room. Play it first.";
    }
    if (!portTrialPartnerHere(gPortTrials[i].partner)) {
        return kPartnerJoin[gPortTrials[i].partner];
    }
    return NULL;
}

unsigned portFieldTrialMedalFrames(int i, int medal) {
    if (i < 0 || i >= TRIALS || medal < PORT_TRIAL_MEDAL_BRONZE || medal > PORT_TRIAL_MEDAL_GOLD) {
        return 0;
    }
    return gPortTrials[i].times[PORT_TRIAL_MEDAL_GOLD - medal];
}

unsigned portFieldTrialBest(int i) {
    portTrialRecords();
    return i >= 0 && i < TRIALS ? gPortTrialBests[i] : 0;
}

int portFieldTrialMedalFor(int i, unsigned frames) {
    int medal;
    if (frames == 0) {
        return PORT_TRIAL_MEDAL_NONE;
    }
    for (medal = PORT_TRIAL_MEDAL_GOLD; medal >= PORT_TRIAL_MEDAL_BRONZE; medal--) {
        if (frames <= portFieldTrialMedalFrames(i, medal)) {
            return medal;
        }
    }
    return PORT_TRIAL_MEDAL_NONE;
}

const char* portFieldTrialMedalName(int medal) {
    switch (medal) {
    case PORT_TRIAL_MEDAL_BRONZE: return "Bronze medal";
    case PORT_TRIAL_MEDAL_SILVER: return "Silver medal";
    case PORT_TRIAL_MEDAL_GOLD: return "Gold medal";
    default: return "No medal";
    }
}
