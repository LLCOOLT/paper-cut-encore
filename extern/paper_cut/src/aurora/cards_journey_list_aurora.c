/* Tattle cards: who the card players across the journey are, how the player did against each (kept on this device,
 * <user>/cards_journey.txt), their signature cards and the decks they play (core/include/port/cards_journey.h). Where they
 * stand, their talk and the duel are each game's own. */
#include "port/cards_journey_list.h"

#include "port/achievements.h"
#include "port/cards_deck.h"
#include "port/cards_journey.h"
#include "port/file_pc.h"
#include "port/file_write.h"
#include "port/party.h"
#include "port/playbill.h"
#include "port/settings.h"

#include <stdio.h>
#include <string.h>

/* --- the roster ------------------------------------------------------------------------------------------- */

#define P(...) {__VA_ARGS__}
const PortCardPlayer gPortCardPlayers[PORT_CARD_PLAYERS] = {
    {"deckhand", AREA_RP, "gor_00", "\x90\x85\x95\x76\x82\x61" /* sailor B */, "Harbour deckhand", "On Rogueport's harbour, by the ships.", 23, 0, 1,
     P(PORT_CARD_KIND_GOOMBA, PORT_CARD_KIND_PARAGOOMBA, PORT_CARD_KIND_SPIKY_GOOMBA, PORT_CARD_KIND_KOOPA_TROOPA, PORT_CARD_KIND_PARATROOPA, PORT_CARD_KIND_BLOOPER),
     "Bilge Goomba", PORT_CARD_KIND_GOOMBA, 2, 0, 0, 0, "Cards? Sure, the tide won't turn for an hour.",
     "Sunk! Take my lucky card, matey.", "Ha! Back to swabbing the deck for you."},
    {"old_toad", AREA_RP, "gor_01", "\x83\x4C\x83\x6D\x82\xB6\x82\xA2" /* old Toad */, "Old plaza Toad", "In Rogueport's plaza, an old Toad.", 23, 0, 1,
     P(PORT_CARD_KIND_GOOMBA, PORT_CARD_KIND_KOOPA_TROOPA, PORT_CARD_KIND_PARATROOPA, PORT_CARD_KIND_FUZZY, PORT_CARD_KIND_BALD_CLEFT, PORT_CARD_KIND_BRISTLE),
     "Old-timer Koopa", PORT_CARD_KIND_KOOPA_TROOPA, 0, 0, 1, 0, "In my day we played cards by candlelight. Sit down!",
     "Well I never! You've earned my old card.", "Still got it! Come back when you're older."},
    {"sewer_bandit", AREA_RP, "tik_00", "\x83\x7B\x83\x8D\x83\x68\x81\x5B\x82\x52" /* bandit 3 */, "Underground bandit", "Down in Rogueport's underground town.",
     23, 0, 1, P(PORT_CARD_KIND_SPINIA, PORT_CARD_KIND_SPANIA, PORT_CARD_KIND_GOOMBA, PORT_CARD_KIND_SPIKY_GOOMBA, PORT_CARD_KIND_DULL_BONES, PORT_CARD_KIND_BANDIT),
     "Sewer Spania", PORT_CARD_KIND_SPANIA, 0, 1, 0, 0, "Down here we bet on cards. Want to lose some?",
     "Bah! Take the card and scram.", "Easy pickings!"},
    {"charlieton", AREA_RP, "gor_01", "\x83\x7B\x83\x62\x83\x5E\x83\x4E\x81\x5B\x83\x8B" /* Charlieton */, "Charlieton", "The pricey peddler in Rogueport's plaza.", 71, 0,
     2, P(PORT_CARD_KIND_BANDIT, PORT_CARD_KIND_BIG_BANDIT, PORT_CARD_KIND_SPINIA, PORT_CARD_KIND_SPANIA, PORT_CARD_KIND_PARATROOPA, PORT_CARD_KIND_LAKITU, PORT_CARD_KIND_POKEY),
     "Markup Bandit", PORT_CARD_KIND_BANDIT, 2, 0, 0, PORT_CARD_TRAIT_FADE, "A duel? My prices are high, my cards higher!",
     "Robbed! Fine, the card's yours. No charge.", "That'll cost you... your pride!"},
    {"henchman", AREA_RP, "gor_03", "\x83\x7D\x83\x74\x83\x42\x83\x41\x82\x50" /* henchman 1 */, "Pianta henchman", "Westside, outside the Pianta Parlor.", 127, 0, 2,
     P(PORT_CARD_KIND_BOB_OMB, PORT_CARD_KIND_BANDIT, PORT_CARD_KIND_BIG_BANDIT, PORT_CARD_KIND_HAMMER_BRO, PORT_CARD_KIND_KP_KOOPA, PORT_CARD_KIND_BULKY_BOB_OMB),
     "Parlor Bob-omb", PORT_CARD_KIND_BOB_OMB, 1, 0, 0, 0, "The Don lets us play on our break. You in?",
     "Don't tell the Don about this.", "Heh. The house always wins."},
    {"don_pianta", AREA_RP, "gor_03", "\x83\x7D\x83\x74\x83\x42\x83\x41\x83\x7B\x83\x58" /* Don Pianta */, "Don Pianta", "Westside: the Pianta boss himself.", 230, 0, 4,
     P(PORT_CARD_KIND_HAMMER_BRO, PORT_CARD_KIND_BOOMERANG_BRO, PORT_CARD_KIND_FIRE_BRO, PORT_CARD_KIND_RED_CHOMP, PORT_CARD_KIND_BOB_OMB, PORT_CARD_KIND_BULKY_BOB_OMB,
       PORT_CARD_KIND_SHADY_KOOPA, PORT_CARD_KIND_KOOPATROL),
     "Parlor Chomp", PORT_CARD_KIND_RED_CHOMP, 2, 0, 0, PORT_CARD_TRAIT_PIERCE,
     "You play cards with Don Pianta? Respect. Sit.", "Bravo! A card from the Don himself.",
     "Family rules: the Don wins."},
    {"petal_koopa", AREA_PB, "nok_00", "\x83\x6D\x83\x52\x83\x6D\x83\x52\x41" /* Koopa A */, "Petalburg Koopa", "In Petalburg's square.", 23, 0, 1,
     P(PORT_CARD_KIND_GOOMBA, PORT_CARD_KIND_PARAGOOMBA, PORT_CARD_KIND_SPIKY_GOOMBA, PORT_CARD_KIND_KOOPA_TROOPA, PORT_CARD_KIND_FUZZY, PORT_CARD_KIND_BALD_CLEFT,
       PORT_CARD_KIND_BRISTLE),
     "Petal Shell", PORT_CARD_KIND_KOOPA_TROOPA, 2, 0, 0, 0, "Nothing to do in Petalburg but cards. Play?",
     "Shell-shocked! Here, take my card.", "Petalburg's champ, that's me!"},
    {"koops_dad", AREA_PB, "nok_01", "\x83\x6D\x83\x52\x83\x5E\x83\x8D\x83\x45\x95\x83" /* Koops's father */, "Koops's father", "Petalburg: Koops's old man, at home.", 56, 0, 2,
     P(PORT_CARD_KIND_KOOPA_TROOPA, PORT_CARD_KIND_PARATROOPA, PORT_CARD_KIND_DULL_BONES, PORT_CARD_KIND_RED_BONES, PORT_CARD_KIND_BRISTLE, PORT_CARD_KIND_CLEFT,
       PORT_CARD_KIND_GOLD_FUZZY),
     "Hooktail Hunter", PORT_CARD_KIND_RED_BONES, 0, 1, 0, 0, "Koops taught me this game. Let's see what you've got!",
     "You're as brave as my boy. Take this.", "Ha! Not bad for an old Koopa."},
    {"puni", AREA_BW, "mri_01", "\x83\x76\x83\x6A\x91\xB0\x82\x50" /* Puni 1 */, "Puni villager", "In the Great Tree, among the Punies.", 126, 0, 2,
     P(PORT_CARD_KIND_PIDER, PORT_CARD_KIND_PALE_PIRANHA, PORT_CARD_KIND_DARK_PUFF, PORT_CARD_KIND_CLEFT, PORT_CARD_KIND_X_NAUT, PORT_CARD_KIND_YUX),
     "Tree Pider", PORT_CARD_KIND_PIDER, 2, 0, 0, 0, "Punies love Tattle cards! Play with me!", "Wow! You can keep my card!",
     "Puni power!"},
    {"jabbi", AREA_BW, "mri_08", "\x83\x67\x83\x51\x91\xB0\x82\x50" /* Jabbi 1 */, "Jabbi villager", "In the Great Tree, with the Jabbis.", 126, 0, 3,
     P(PORT_CARD_KIND_DARK_PUFF, PORT_CARD_KIND_PIDER, PORT_CARD_KIND_PALE_PIRANHA, PORT_CARD_KIND_X_NAUT, PORT_CARD_KIND_YUX, PORT_CARD_KIND_X_FIST),
     "Hive Puff", PORT_CARD_KIND_DARK_PUFF, 0, 1, 0, PORT_CARD_TRAIT_SHOCK, "Bzz... the hive plays cards. You play?",
     "Bzz! The hive's card is yours.", "Bzz-ha! The hive wins!"},
    {"puni_elder", AREA_BW, "mri_01", "\x83\x76\x83\x6A\x91\xB0\x92\xB7\x98\x56" /* Puni elder */, "Puni elder", "In the Great Tree: the oldest Puni.", 126, 0, 3,
     P(PORT_CARD_KIND_PIDER, PORT_CARD_KIND_X_NAUT, PORT_CARD_KIND_YUX, PORT_CARD_KIND_X_FIST, PORT_CARD_KIND_DARK_PUFF, PORT_CARD_KIND_PALE_PIRANHA, PORT_CARD_KIND_MAGNUS),
     "Elder's Yux", PORT_CARD_KIND_YUX, 4, 0, 0, 0, "I have watched a thousand duels. Show me yours.",
     "Wise as you are brave. Take this card.", "Patience, young one."},
    {"hot_dog", AREA_GV, "tou_01", "\x83\x7A\x83\x62\x83\x67\x83\x68\x83\x62\x83\x4F" /* hot dog */, "Hot dog vendor", "Glitzville, at the hot dog stand.", 131, 0, 2,
     P(PORT_CARD_KIND_GOOMBA_GLITZVILLE, PORT_CARD_KIND_KP_KOOPA, PORT_CARD_KIND_KP_PARATROOPA, PORT_CARD_KIND_POKEY, PORT_CARD_KIND_LAKITU, PORT_CARD_KIND_SPINY, PORT_CARD_KIND_BOB_OMB,
       PORT_CARD_KIND_BANDIT),
     "Hot Dog Lakitu", PORT_CARD_KIND_LAKITU, 0, 1, 0, PORT_CARD_TRAIT_FIERY, "Slow day. Cards while the dogs grill?",
     "Burnt! Here, a card on the house.", "Hot dog! I win!"},
    {"iron_cleft", AREA_GV, "tou_10", "\x83\x41\x83\x43\x83\x41\x83\x93" /* Iron Cleft */, "Iron Cleft", "The Glitz Pit's minor-league locker room.", 177, 0, 3,
     P(PORT_CARD_KIND_HYPER_BALD_CLEFT, PORT_CARD_KIND_SPINY, PORT_CARD_KIND_RED_SPIKY_BUZZY, PORT_CARD_KIND_IRON_CLEFT_GREEN, PORT_CARD_KIND_BOB_OMB,
       PORT_CARD_KIND_SHADY_KOOPA, PORT_CARD_KIND_BIG_BANDIT, PORT_CARD_KIND_FIRE_BRO),
     "Iron Brother", PORT_CARD_KIND_IRON_CLEFT_RED, 0, 0, 2, 0, "We hit hard. Our cards hit harder.",
     "Iron bends?! Take our card.", "Clang! Iron wins."},
    {"rawk_hawk", AREA_GV, "tou_02", "\x83\x60\x83\x83\x83\x93\x83\x73\x83\x87\x83\x93" /* champion */, "Rawk Hawk", "The Glitz Pit lobby: the champion.", 177, 0, 5,
     P(PORT_CARD_KIND_SHADY_KOOPA, PORT_CARD_KIND_SHADY_PARATROOPA, PORT_CARD_KIND_RED_CHOMP, PORT_CARD_KIND_DARK_KOOPATROL, PORT_CARD_KIND_HAMMER_BRO,
       PORT_CARD_KIND_BOOMERANG_BRO, PORT_CARD_KIND_FIRE_BRO, PORT_CARD_KIND_RED_MAGIKOOPA, PORT_CARD_KIND_DARK_CRAW),
     "Rawk Hawk's Talon", PORT_CARD_KIND_RAWK_HAWK, 0, 1, 0, 0, "The Rawk Hawk at cards? You're gonna get RAWKED!",
     "No way! ...Fine. Take it, champ.", "RAWK HAWK! Number one, in the ring and at cards!"},
    {"novelist", AREA_TT, "usu_01", "\x91\xBA\x90\x6C\x82\x65" /* villager F */, "Twilight novelist", "Twilight Town, the writer.", 229, 0, 3,
     P(PORT_CARD_KIND_HYPER_GOOMBA, PORT_CARD_KIND_HYPER_PARAGOOMBA, PORT_CARD_KIND_CRAZEE_DAYZEE, PORT_CARD_KIND_HYPER_CLEFT, PORT_CARD_KIND_BUZZY_BEETLE,
       PORT_CARD_KIND_SPIKE_TOP, PORT_CARD_KIND_SWOOPER, PORT_CARD_KIND_BOO),
     "Ghost Story Boo", PORT_CARD_KIND_BOO, 2, 0, 0, PORT_CARD_TRAIT_FADE, "Every good story has a duel. Shall we?",
     "A twist ending! The card is yours.", "Just as I wrote it."},
    {"twilight_mayor", AREA_TT, "usu_00", "\x91\xBA\x92\xB7" /* mayor */, "Mayor of Twilight", "Twilight Town's mayor.", 229, 0, 4,
     P(PORT_CARD_KIND_HYPER_SPIKY_GOOMBA, PORT_CARD_KIND_CRAZEE_DAYZEE, PORT_CARD_KIND_BOO, PORT_CARD_KIND_SPIKE_TOP, PORT_CARD_KIND_HYPER_CLEFT, PORT_CARD_KIND_SWOOPER,
       PORT_CARD_KIND_BUZZY_BEETLE),
     "Mayor's Dayzee", PORT_CARD_KIND_AMAZY_DAYZEE, 0, 0, 0, 0, "Even in the dark, we play. Join me?",
     "A bright day for Twilight! Take it.", "Gloomy, isn't it?"},
    {"whacka", AREA_KK, "muj_00", "\x83\x52\x83\x75\x83\x8D\x83\x93" /* Whacka */, "Whacka", "Keelhaul Key, the friendly Whacka.", 274, 0, 2,
     P(PORT_CARD_KIND_EMBER, PORT_CARD_KIND_LAVA_BUBBLE, PORT_CARD_KIND_PUTRID_PIRANHA, PORT_CARD_KIND_GREEN_FUZZY, PORT_CARD_KIND_FLOWER_FUZZY, PORT_CARD_KIND_PARABUZZY),
     "Bump Ember", PORT_CARD_KIND_EMBER, 2, 0, 0, 0, "Whacka whacka! Cards? Whacka like cards!", "Whacka lost! Whacka gives card!",
     "Whacka win! Whacka happy!"},
    {"castaway", AREA_KK, "muj_01", "\x83\x7B\x83\x8D\x90\x85\x95\x76\x41" /* shabby sailor A */, "Castaway sailor", "Keelhaul Key, at the crew's camp.", 274, 0, 3,
     P(PORT_CARD_KIND_EMBER, PORT_CARD_KIND_PUTRID_PIRANHA, PORT_CARD_KIND_BULKY_BOB_OMB, PORT_CARD_KIND_BULLET_BILL, PORT_CARD_KIND_BILL_BLASTER, PORT_CARD_KIND_PARABUZZY,
       PORT_CARD_KIND_LAVA_BUBBLE),
     "Castaway Bulky", PORT_CARD_KIND_BULKY_BOB_OMB, 0, 1, 0, 0, "Stranded with a deck. Let's pass the time.",
     "Fair winds! Take my card.", "Ahoy, I win!"},
    {"cortez", AREA_KK, "muj_00", "\x83\x52\x83\x8B\x83\x65\x83\x58" /* Cortez */, "Cortez", "Keelhaul Key: the pirate captain.", 274, 0, 4,
     P(PORT_CARD_KIND_EMBER, PORT_CARD_KIND_LAVA_BUBBLE, PORT_CARD_KIND_PARABUZZY, PORT_CARD_KIND_BULKY_BOB_OMB, PORT_CARD_KIND_BULLET_BILL, PORT_CARD_KIND_PUTRID_PIRANHA,
       PORT_CARD_KIND_X_NAUT_PHD),
     "Cortez's Saber", PORT_CARD_KIND_CORTEZ, 0, 0, 0, PORT_CARD_TRAIT_PIERCE, "Treasure, my friend, is a winning hand. Duel!",
     "Magnificent! A treasure for you.", "Ho ho! The sea is mine, and the cards too!"},
    {"commuter", AREA_EX, "rsh_04", "\x83\x54\x83\x89\x83\x8A\x81\x5B\x83\x7D\x83\x93" /* salaryman */, "Express businessman", "On the Excess Express, later in Poshley Heights.", 283, 0, 3,
     P(PORT_CARD_KIND_RUFF_PUFF, PORT_CARD_KIND_POISON_POKEY, PORT_CARD_KIND_SPIKY_PARABUZZY, PORT_CARD_KIND_DARK_BOO, PORT_CARD_KIND_GREEN_FUZZY),
     "Commuter Pokey", PORT_CARD_KIND_POISON_POKEY, 0, 0, 1, 0, "Long ride. I play cards to unwind.",
     "Unwound! Here's my card.", "Deal closed."},
    {"engineer", AREA_EX, "rsh_00", "\x89\x5E\x93\x5D\x8E\xE8" /* driver */, "Train engineer", "Excess Express, up front.", 283, 0, 4,
     P(PORT_CARD_KIND_RUFF_PUFF, PORT_CARD_KIND_POISON_POKEY, PORT_CARD_KIND_SPIKY_PARABUZZY, PORT_CARD_KIND_DARK_BOO, PORT_CARD_KIND_BULLET_BILL, PORT_CARD_KIND_BILL_BLASTER),
     "Express Parabuzzy", PORT_CARD_KIND_SPIKY_PARABUZZY, 2, 0, 0, 0, "The Express runs itself for a bit. A game?",
     "Off the rails! Take it.", "Right on schedule!"},
    {"goldbob", AREA_PH, "pik_00", "\x83\x69\x83\x8A\x83\x4C\x83\x93\x83\x70\x83\x70" /* Goldbob */, "Goldbob", "Poshley Heights: Goldbob.", 339, 0, 5,
     P(PORT_CARD_KIND_DARK_BOO, PORT_CARD_KIND_RUFF_PUFF, PORT_CARD_KIND_POISON_POKEY, PORT_CARD_KIND_FLOWER_FUZZY, PORT_CARD_KIND_SPIKY_PARABUZZY, PORT_CARD_KIND_BIG_BANDIT,
       PORT_CARD_KIND_BADGE_BANDIT),
     "Golden Fuzzy", PORT_CARD_KIND_GOLD_FUZZY, 0, 3, 0, 0, "I play for gold, son! Are you rich enough?",
     "My gold card?! Well, a deal's a deal.", "Money talks, my boy!"},
    {"mayor_bob", AREA_FO, "bom_02", "\x91\xBA\x92\xB7" /* mayor */, "Mayor Bob", "Fahr Outpost's mayor.", 354, 0, 4,
     P(PORT_CARD_KIND_ICE_PUFF, PORT_CARD_KIND_FROST_PIRANHA, PORT_CARD_KIND_BOB_OMB, PORT_CARD_KIND_BULKY_BOB_OMB, PORT_CARD_KIND_MOON_CLEFT, PORT_CARD_KIND_Z_YUX),
     "Outpost Puff", PORT_CARD_KIND_ICE_PUFF, 2, 0, 0, 0, "Cold out. Warm up with a duel?", "Brr... the card's yours.",
     "That's Fahr Outpost for you!"},
    {"nitoro", AREA_FO, "bom_01", "\x83\x6A\x83\x67\x83\x8D" /* Nitoro */, "Fahr Bob-omb", "Fahr Outpost, by the cannon.", 353, 0, 4,
     P(PORT_CARD_KIND_ICE_PUFF, PORT_CARD_KIND_FROST_PIRANHA, PORT_CARD_KIND_BOB_OMB, PORT_CARD_KIND_BULKY_BOB_OMB, PORT_CARD_KIND_BOB_ULK, PORT_CARD_KIND_MOON_CLEFT),
     "Frostbite Piranha", PORT_CARD_KIND_FROST_PIRANHA, 0, 1, 0, PORT_CARD_TRAIT_ICY, "Cards keep the fuse lit. Play?",
     "Fizzled! Take it.", "Kaboom! I win!"},
    {"xnaut", AREA_XF, "aji_01", NULL, "Off-duty X-Naut", "In the X-Naut Fortress: someone on a break.", 361, 373, 5,
     P(PORT_CARD_KIND_X_NAUT, PORT_CARD_KIND_ELITE_X_NAUT, PORT_CARD_KIND_X_YUX, PORT_CARD_KIND_Z_YUX, PORT_CARD_KIND_MOON_CLEFT, PORT_CARD_KIND_X_NAUT_PHD, PORT_CARD_KIND_X_PUNCH),
     "Off-duty X-Punch", PORT_CARD_KIND_X_PUNCH, 2, 0, 0, 0, "Shh! I'm on my break. One quick game?",
     "Don't tell Grodus! Take this!", "Ha! Back to work for both of us."},
    {"frankly", AREA_PG, "gor_02", "\x83\x4E\x83\x8A\x83\x6E\x83\x4A\x83\x5A" /* Frankly */, "Professor Frankly", "After the story: Frankly's house.", 402, 0, 5,
     P(PORT_CARD_KIND_SWOOPULA, PORT_CARD_KIND_PHANTOM_EMBER, PORT_CARD_KIND_BOMBSHELL_BILL, PORT_CARD_KIND_CHAIN_CHOMP, PORT_CARD_KIND_DARK_WIZZERD, PORT_CARD_KIND_DRY_BONES,
       PORT_CARD_KIND_DARK_BONES, PORT_CARD_KIND_HOOKTAIL),
     "Frankly's Gloomtail", PORT_CARD_KIND_GLOOMTAIL, 0, 0, 0, 0, "I've studied every Tattle there is. Now, a duel!",
     "Fascinating! Take this rare card.", "Elementary, my boy!"},
    {"merluvlee", AREA_PG, "tik_00", "\x82\xA4\x82\xE7\x82\xC8\x82\xA2\x8E\x74" /* Merluvlee */, "Merluvlee, grand master",
     "After the story: the fortune-teller reads cards.", 402, 0, 5,
     P(PORT_CARD_KIND_HOOKTAIL, PORT_CARD_KIND_GLOOMTAIL, PORT_CARD_KIND_MAGNUS2_0, PORT_CARD_KIND_PIRANHA_PLANT, PORT_CARD_KIND_ELITE_WIZZERD, PORT_CARD_KIND_POISON_PUFF,
       PORT_CARD_KIND_AMAZY_DAYZEE, PORT_CARD_KIND_CHAIN_CHOMP, PORT_CARD_KIND_DARK_KOOPATROL),
     "Fortune's Bonetail", PORT_CARD_KIND_BONETAIL, 0, 0, 0, PORT_CARD_TRAIT_CHARGE, "The cards foretold you would come. Play me.",
     "The cards... have chosen you. Grand master.", "It was written."},
};

/* --- the record (<user>/cards_journey.txt: "<key> <met> <wins> <losses>" a line) ---------------------------- */

PortCardRecord gPortCardRecords[PORT_CARD_PLAYERS];
static int sRead;

static void recPath(char* out, size_t size) {
    snprintf(out, size, "%s/cards_journey.txt", portSettingsUserPath());
}

void portCardsRecordRead(void) {
    char p[1024], line[160], key[64];
    FILE* f;
    int i, met, w, l;
    if (sRead) {
        return;
    }
    sRead = 1;
    recPath(p, sizeof(p));
    if ((f = portKeptOpen(p, "r", &sRead)) == NULL) {
        return;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        if (sscanf(line, "%63s %d %d %d", key, &met, &w, &l) != 4) {
            continue;
        }
        for (i = 0; i < PORT_CARD_PLAYERS; i++) {
            if (strcmp(gPortCardPlayers[i].key, key) == 0) {
                gPortCardRecords[i].met = met != 0;
                gPortCardRecords[i].wins = w < 0 ? 0 : w;
                gPortCardRecords[i].losses = l < 0 ? 0 : l;
            }
        }
    }
    fclose(f);
}

void portCardsRecordWrite(void) {
    char p[1024];
    FILE* f;
    int i;
    recPath(p, sizeof(p));
    if ((f = portFileWriteOpen(p, "w")) == NULL) {
        return;
    }
    for (i = 0; i < PORT_CARD_PLAYERS; i++) {
        if (gPortCardRecords[i].met || gPortCardRecords[i].wins || gPortCardRecords[i].losses) {
            fprintf(f, "%s %d %d %d\n", gPortCardPlayers[i].key, gPortCardRecords[i].met, gPortCardRecords[i].wins, gPortCardRecords[i].losses);
        }
    }
    portFileWriteClose(f, p);
}

int portCardsJourneyBeaten(void) {
    int i, n = 0;
    portCardsRecordRead();
    for (i = 0; i < PORT_CARD_PLAYERS; i++) {
        n += gPortCardRecords[i].wins > 0 || (strcmp(gPortCardPlayers[i].key, "whacka") == 0 && portCardsJourneyWhackaGone());
    }
    return n;
}

/* the grand master plays you: the Westside champion and PORT_CARD_MASTER_NEEDS card players beaten */
int portCardsJourneyMasterReady(void) {
    return portCardsWins(PORT_DUEL_CHAMPION) > 0 && portCardsJourneyBeaten() - (gPortCardRecords[PORT_CARD_MASTER].wins > 0) >= PORT_CARD_MASTER_NEEDS;
}

/* --- the signature cards ------------------------------------------------------------------------------------ */

int portCardsJourneyCards(void) {
    return PORT_CARD_PLAYERS;
}

int portCardsJourneyIndex(int card) {
    const int i = card - PORT_CARDS_JOURNEY;
    return i >= 0 && i < PORT_CARD_PLAYERS ? i : -1;
}

int portCardsHost(int card) {
    const int i = portCardsJourneyIndex(card);
    return i >= 0 ? gPortCardPlayers[i].host : card;
}

void portCardsJourneyBonus(int card, short* hp, short* atk, short* def) {
    const int i = portCardsJourneyIndex(card);
    *hp = i >= 0 ? gPortCardPlayers[i].hp : 0;
    *atk = i >= 0 ? gPortCardPlayers[i].atk : 0;
    *def = i >= 0 ? gPortCardPlayers[i].def : 0;
}

const char* portCardsJourneyCardName(int card) {
    const int i = portCardsJourneyIndex(card);
    return i >= 0 ? gPortCardPlayers[i].card : "";
}

int portCardsJourneyOwned(int card) {
    const int i = portCardsJourneyIndex(card);
    portCardsRecordRead();
    return i >= 0 && gPortCardRecords[i].wins > 0;
}

/* --- the duel ----------------------------------------------------------------------------------------------- */

int gPortCardsNow = -1; /* the player whose duel is asked for or on */
int gPortCardsAsking;   /* (our own portCardsDuel call: not a cancel) */

int portCardsJourneyCurrent(void) {
    return gPortCardsNow;
}

/* a duel against gPortCardsNow finished: the record, the Playbill's goals and the achievements; 1: their card is won now */
int portCardsJourneyCount(int won) {
    const int i = gPortCardsNow;
    int first;
    if (i < 0) {
        return 0;
    }
    portCardsRecordRead();
    first = won && gPortCardRecords[i].wins == 0;
    gPortCardRecords[i].met = 1;
    if (won) {
        gPortCardRecords[i].wins++;
    } else {
        gPortCardRecords[i].losses++;
    }
    portCardsRecordWrite();
    printf("[cards3] %s %s (%d-%d)%s%s\n", gPortCardPlayers[i].name, won ? "beaten" : "won", gPortCardRecords[i].wins, gPortCardRecords[i].losses,
           first ? ", first: " : "", first ? gPortCardPlayers[i].card : "");
    fflush(stdout);
    if (won) {
        const int beaten = portCardsJourneyBeaten();
        int k, owned = 0;
        portModeGoal(PB_CARDS, "road_first");
        if (beaten >= 10) {
            portModeGoal(PB_CARDS, "road_ten");
        }
        if (beaten >= PORT_CARD_PLAYERS) {
            portModeGoal(PB_CARDS, "road_all");
        }
        if (i == PORT_CARD_MASTER) {
            portModeGoal(PB_CARDS, "grand_master");
            portModeRank(PB_CARDS, 5);
            portAchievementCounterMax("card_grandmaster", 1);
        }
        if (beaten >= 15) {
            portModeRank(PB_CARDS, 4);
        }
        for (k = 0; k < PORT_CARD_PLAYERS; k++) {
            owned += gPortCardRecords[k].wins > 0;
        }
        if (owned >= PORT_CARD_PLAYERS) {
            portModeGoal(PB_CARDS, "signatures");
        }
        portAchievementCounterMax("card_players", beaten);
    }
    return first;
}

/* cards_aurora.c's portCardsDuel: another duel asked for (the Westside's, the menu's) is not this one */
void portCardsJourneyCancel(void) {
    if (!gPortCardsAsking && gPortCardsNow >= 0) {
        printf("[cards3] %s's duel set aside for another\n", gPortCardPlayers[gPortCardsNow].name);
        gPortCardsNow = -1;
    }
}

const char* portCardsJourneyName(void) {
    return gPortCardsNow >= 0 ? gPortCardPlayers[gPortCardsNow].name : "";
}

/* 8 cards on the tier's cost curve from the pool (a random one of each cost, dearer as it can), then the
   signature card in the dearest slot */
int portCardsJourneyDeal(int* out, unsigned long long seed) {
    static const int kCurves[5][PORT_CARDS_DECK] = {{1, 1, 1, 1, 2, 2, 2, 2},
                                                    {1, 1, 2, 2, 2, 3, 3, 3},
                                                    {1, 1, 2, 2, 3, 3, 4, 4},
                                                    {1, 2, 2, 3, 3, 4, 4, 5},
                                                    {1, 2, 3, 3, 4, 4, 5, 5}};
    const PortCardPlayer* p;
    unsigned long long r;
    int n = 0, k, i, top = 0;
    if (gPortCardsNow < 0) {
        return 0;
    }
    p = &gPortCardPlayers[gPortCardsNow];
    r = seed ^ 0x5EEDCA4Dull * (unsigned long long)(gPortCardsNow + 1);
    for (k = 0; k < PORT_CARDS_DECK; k++) {
        int want, best = -1;
        for (want = kCurves[p->tier - 1][k]; want >= 1 && best < 0; want--) {
            int seen = 0;
            for (i = 0; i < PORT_CARD_POOL && p->pool[i] > 0; i++) {
                int j, dup = 0;
                const int u = p->pool[i];
                if (portCardStars(u) != want) {
                    continue;
                }
                for (j = 0; j < n; j++) {
                    dup |= out[j] == u;
                }
                if (dup) {
                    continue;
                }
                seen++;
                r = r * 6364136223846793005ull + 1442695040888963407ull;
                if ((unsigned)(r >> 33) % (unsigned)seen == 0) {
                    best = u;
                }
            }
        }
        if (best > 0) {
            out[n++] = best;
        }
    }
    /* the pool may hold fewer kinds than the curve: the cheapest again is not allowed (no two of a name), so
       the deck is shorter, never empty while the pool has a card */
    if (portCardStars(PORT_CARDS_JOURNEY + gPortCardsNow) > 0) {
        for (k = 1; k < n; k++) {
            top = portCardStars(out[k]) >= portCardStars(out[top]) ? k : top;
        }
        if (n < PORT_CARDS_DECK) {
            out[n++] = PORT_CARDS_JOURNEY + gPortCardsNow;
        } else {
            out[top] = PORT_CARDS_JOURNEY + gPortCardsNow;
        }
    }
    printf("[cards3] %s's deck: %d cards\n", p->name, n);
    return n;
}
