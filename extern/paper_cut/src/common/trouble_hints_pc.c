/* The Troubles' places and their hints (core/include/port/troubles_more.h), for both games: where each Trouble's people are,
 * the words of a hint for each of its steps, and buying one. The step a Trouble is at, and Mario's coins, the game's side
 * says (core/include/port/trouble_hints.h; the GameCube's: port/src/common/troubles_more_pc.c). */
#include "port/qol.h"
#include "port/replay.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "port/trouble_hints.h"
#include "port/troubles_more.h"

#include <stdio.h>
#include <string.h>

/* Every Trouble that can be taken has a hint for each of its steps, as the game's own working flags tell them apart.
 * The words are Paper Cut's own, English here (portTr keys; port/assets/lang/<code>/trouble-hints-071.txt), step 1
 * first; #22's is put together in portTroubleHintText. Before the client has been met and once only the client is
 * left, a line for all of them, with the client's name and place. */
#define HINT_LINES 7
#define HINT_FIRST PORT_TROUBLE_HINT_FIRST
#define HINT_BACK PORT_TROUBLE_HINT_BACK

static const char* const kHints[31][HINT_LINES] = {
    [1] = {"The House Key lies up high, near the badge shop. The way up is through the inn."},
    [2] = {"Goomfrey stands near Professor Frankly's house. Give him the package."},
    [3] = {"See what the shop on Rogueport's plaza asks for a Fire Flower, a Sleepy Sheep and a Tasty Tonic, then "
           "tell Arfur."},
    [4] = {"He's hiding in the alleys on Rogueport's east side.", "He ran off to the harbor.",
           "He's behind the houses on the plaza now."},
    [5] = {"He stands on Rogueport's plaza. Keep hitting him with your hammer without a rest, or he forgets again."},
    [6] = {"Bring him anything that can be eaten."},
    [7] = {"Koopook hides in Hooktail Castle, high up by a green block that moves."},
    [8] = {"Visit Mayor Kroop in Petalburg and hear him out. That's all he wants."},
    [9] = {"The shop in Petalburg sells Courage Shells. He wants five in all."},
    [10] = {"She lives in the Great Tree. The shop on Rogueport's west side sells Life Shrooms."},
    [11] = {"Lahla works at the Pianta Parlor on Rogueport's west side. Go and talk to her."},
    [12] = {"He's in the Pit of 100 Trials. Its pipe is near the Thousand-Year Door, under Rogueport.",
            "Take him along to a way out of the Pit."},
    [13] = {"Pick up all the trunks in the Glitz Pit's storeroom, then tell Jolene.",
            "Goomfrey stands near Professor Frankly's house. The trunks are for him."},
    [14] = {"Toce T. lives in Petalburg's east half, in the house farthest to the right.",
            "In the first room of the sewers, slip sideways through the bars on the right. The pipe behind them leads "
            "to the back, to Merlee's house.",
            "The Pianta Parlor has Cake Mix among its prizes. Merlee needs one."},
    [15] = {"Hot Dogs are sold at Hoggle's stand in Glitzville. Bring two.",
            "He wants one more Hot Dog, from Hoggle's stand in Glitzville.",
            "Zess T. bakes a Mousse Cake from Cake Mix, a prize at the Pianta Parlor."},
    [16] = {"She waits on the roof of Zess T.'s house, beside the badge shop.",
            "It's in Hooktail's own room, behind something you can't see. Make some wind.",
            "Show her the badge, on the roof of Zess T.'s house."},
    [17] = {"It goes to the Puni Elder in the Great Tree.", "It goes to Petalburg's mayor, in the pink house.",
            "It goes back to Twilight Town's mayor."},
    [18] = {"There's a low gap in a wall on the ground floor of Creepy Steeple. Follow the wall."},
    [19] = {"The ring lies on the ground at the far right of Rogueport's east side."},
    [20] = {"Podley runs the bar on Rogueport's plaza. Ask him about Eve."},
    [21] = {"A Goomba waits in the storeroom of Pirate's Grotto: the upper door on the left, in the room with the sluice "
            "gate.",
            "You know a chatty Goomba girl already. Walk up with Goombella."},
    [22] = {NULL}, /* (what is still missing) */
    [23] = {"Ask Jolene for the magazine, in her office at the Glitz Pit.",
            "Bring the magazine to Toodles in Poshley Heights."},
    [24] = {"Four digits: count the chairs in Koops's house, Flurrie's house, Don Pianta's office and Toodles's "
            "house, in that order. The ones in Toodles's garden count too."},
    [25] = {"Ask the Bob-ombs in Fahr Outpost where General White went.",
            "Ask at Podley's place on the plaza in Rogueport.", "Ask at the juice bar in Glitzville.",
            "Ask Goldbob in Poshley Heights.", "General White sleeps in Fahr Outpost. Keep trying to wake him.",
            "General White is awake now, in Fahr Outpost. Give him the package."},
    [26] = {"He needs a Honey Candy. Zess T. makes it from Cake Mix, a prize at the Pianta Parlor, and Honey Syrup from "
            "the plaza's shop."},
    [27] = {"The L Emblem is far back and high up in Poshley Sanctum. Wear it when you see her."},
    [28] = {"Beat the three enemies in the part of the woods where he waits."},
    [29] = {"Zess T. bakes a Shroom Cake from Cake Mix and a mushroom.",
            "Keel Mangos grow on a tree by the pond on Keelhaul Key.", "The shop on Keelhaul Key sells Fright Masks.",
            "Give the present to Bub's mother in Poshley Heights."},
    [30] = {"The whole wall has to come down. It's in the Pit of 100 Trials, by the Thousand-Year Door."},
};

/* where each client is (NULL: the step's own line says it), one of portTroublePlace's names */
static const char* const kClientPlace[31] = {
    [1] = "Rogueport's east side", [2] = "Rogueport's plaza",     [4] = "Rogueport's plaza",
    [6] = "Rogueport's harbor",    [9] = "Rogueport's plaza",     [12] = "Rogueport Sewers",
    [13] = "Glitz Pit",            [15] = "Petalburg",            [17] = "Twilight Town",
    [18] = "Rogueport's plaza",    [19] = "Rogueport's west side", [20] = "Twilight Town",
    [22] = "The Excess Express",   [24] = "Glitzville",           [25] = "Poshley Heights",
    [27] = "Poshley Heights",      [28] = "Boggly Woods",         [29] = "Poshley Heights",
    [30] = "Fahr Outpost",
};

#define ZESS_T_BOOK "She needs her cookbook for two ingredients: that's her own Trouble."

static void hintAdd(char* out, int size, const char* english) {
    const int n = (int)strlen(out);
    if (n < size) {
        /* (Japanese and Chinese put no space between sentences: the wrap breaks there all the same) */
        snprintf(out + n, (size_t)(size - n), "%s%s", n > 0 ? " " : "", portTrGame(english));
    }
}

int portTroubleHintText(int id, int step, char* out, int size) {
    if (size <= 0) {
        return 0;
    }
    out[0] = '\0';
    if (id < 1 || id > 30 || step < 1 || step > HINT_BACK) {
        return 0;
    }
    if (step == HINT_FIRST || step == HINT_BACK) {
        char client[96], contents[512];
        if (kClientPlace[id] != NULL) {
            portNotesTroubleText(id, client, sizeof(client), contents, sizeof(contents));
            snprintf(out, (size_t)size,
                     portTrGame(step == HINT_FIRST ? "First talk to %s (%s)." : "That's done. Go back to %s (%s)."), client,
                     portTrGame(kClientPlace[id]));
        }
    } else if (id == 22) {
        const int got = portTroubleGame(PORT_TROUBLE_GAME_TRAIN_GOODS);
        if (!(got & 1)) {
            hintAdd(out, size, "Golden Leaf: the golden tree at Creepy Steeple, through the hole in the fence.");
        }
        if (!(got & 2)) {
            hintAdd(out, size, "Mystic Egg: ask Petuni in the Great Tree.");
        }
        if (!(got & 4)) {
            hintAdd(out, size, "Keel Mango: the tree by the pond on Keelhaul Key.");
        }
    } else if (kHints[id][step - 1] != NULL) {
        hintAdd(out, size,
                id == 19 && portTroubleGame(PORT_TROUBLE_GAME_RING_ON_CRATES)
                    ? "The ring is up on the big crates in the middle of Rogueport's east side."
                    : kHints[id][step - 1]);
        if (!portTroubleGame(PORT_TROUBLE_GAME_COOKBOOK_BACK) && (id == 26 || (id == 29 && step == 1))) {
            hintAdd(out, size, ZESS_T_BOOK);
            if (id == 29) {
                hintAdd(out, size, "Or give this Trouble up, take it again and choose another gift with Bub.");
            }
        }
    }
    return (int)strlen(out);
}

int portTroubleHintSale(int id) {
    int step;
    portTroubleGame(PORT_TROUBLE_GAME_TEST);
    step = portQol("coin_hints") && !portStateSyncOn() && !portReplayActive() ? portTroubleHintStep(id) : 0;
    return step != 0 && step != portTroubleHintKept(id, 0, 0);
}

int portTroubleHintBuy(int id) {
    int step;
    if (!portTroubleGame(PORT_TROUBLE_GAME_IN_FIELD)) {
        return -2;
    }
    if (!portTroubleHintSale(id)) {
        return -1;
    }
    if (portTroubleGame(PORT_TROUBLE_GAME_COINS) < PORT_TROUBLE_HINT_PRICE) {
        return 0;
    }
    step = portTroubleHintStep(id);
    if (portTroubleHintKept(id, 1, step) != step) {
        return -2; /* (no file to keep it in: no coins for words that would be gone) */
    }
    portTroublePay(PORT_TROUBLE_HINT_PRICE);
    printf("[troubles] a hint for #%d bought: step %d, %d coins left\n", id, step, (int)portTroubleGame(PORT_TROUBLE_GAME_COINS));
    fflush(stdout);
    return 1;
}

/* --- the places --- */

/* each Trouble's rooms (the rooms its scripts run in, the client's first; the Pit's floors are no room of the
 * map's), and the client's place in English */
static const struct {
    const char* rooms[6];
    const char* place;
} kPlaces[31] = {
    {{NULL}, NULL},
    {{"gor_02", "gor_01"}, "Rogueport's east side"},                  /* #1 */
    {{"gor_02", "gor_01"}, "Rogueport's east side"},                  /* #2 */
    {{"gor_02"}, "Rogueport's east side"},                            /* #3 */
    {{"gor_01", "gor_00", "gor_02"}, "Rogueport's plaza"},            /* #4 */
    {{"gor_01"}, "Rogueport's plaza"},                                /* #5 */
    {{"gor_00"}, "Rogueport's harbor"},                               /* #6 */
    {{"gon_08"}, "Hooktail Castle"},                                  /* #7 */
    {{"nok_01"}, "Petalburg"},                                        /* #8 */
    {{"gor_01"}, "Rogueport's plaza"},                                /* #9 */
    {{"mri_01"}, "The Great Tree"},                                   /* #10 */
    {{"gor_03"}, "Rogueport's west side"},                            /* #11 */
    {{"tik_06"}, "Rogueport Sewers"},                                 /* #12 */
    {{"tou_05", "tou_06", "gor_02"}, "Glitz Pit"},                /* #13 */
    {{"nok_01", "tik_12"}, "Petalburg"},                              /* #14 */
    {{"nok_00"}, "Petalburg"},                                        /* #15 */
    {{"gor_01", "gon_11"}, "Rogueport's plaza"},                      /* #16 */
    {{"usu_00", "mri_01", "nok_01"}, "Twilight Town"},                /* #17 */
    {{"gor_01"}, "Rogueport's plaza"},                                /* #18 */
    {{"gor_03", "gor_02"}, "Rogueport's west side"},                  /* #19 */
    {{"usu_01", "gor_01"}, "Twilight Town"},                          /* #20 */
    {{"dou_04"}, "Pirate's Grotto"},                                  /* #21 */
    {{"rsh_03"}, "The Excess Express"},                               /* #22 */
    {{"pik_00", "tou_05"}, "Poshley Heights"},                        /* #23 */
    {{"tou_01"}, "Glitzville"},                                       /* #24 */
    {{"bom_02", "bom_01", "pik_00", "gor_01", "tou_01"}, "Fahr Outpost"}, /* #25 */
    {{"bom_02"}, "Fahr Outpost"},                                     /* #26 */
    {{"pik_01"}, "Poshley Heights"},                                  /* #27 */
    {{"win_00"}, "Boggly Woods"},                                     /* #28 */
    {{"pik_01", "pik_00"}, "Poshley Heights"},                        /* #29 */
    {{"bom_02"}, "Fahr Outpost"},                                     /* #30 */
};

int portTroubleRooms(int id, const char** maps, int max) {
    int n = 0;
    if (id < 1 || id > 30) {
        return 0;
    }
    while (n < max && n < 6 && kPlaces[id].rooms[n] != NULL) {
        maps[n] = kPlaces[id].rooms[n];
        n++;
    }
    return n;
}

const char* portTroublePlace(int id) {
    return id >= 1 && id <= 30 ? kPlaces[id].place : NULL;
}

const char* portTroubleNoteArea(int id, int i) {
    static char sArea[8];
    const char* map;
    int k, n = 0;
    if (id < 1 || id > 30) {
        return NULL;
    }
    /* each area once (a Trouble in three of Rogueport's rooms has one note there) */
    for (k = 0; k < 6 && (map = kPlaces[id].rooms[k]) != NULL; k++) {
        int seen = 0, j;
        for (j = 0; j < k; j++) {
            seen |= strncmp(kPlaces[id].rooms[j], map, 3) == 0;
        }
        if (seen) {
            continue;
        }
        if (n++ == i) {
            /* (the train runs from Rogueport to Riverside Station: its note at the station's place) */
            snprintf(sArea, sizeof(sArea), "%.3s", strncmp(map, "rsh", 3) == 0 ? "eki" : map);
            return sArea;
        }
    }
    return NULL;
}
