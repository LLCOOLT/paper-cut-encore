#ifndef PORT_CARDS_JOURNEY_LIST_H
#define PORT_CARDS_JOURNEY_LIST_H

/* The card players across the journey: the list, and the record against each (core/src/aurora/cards_journey_list_aurora.c;
 * core/include/port/cards_journey.h). The map and NPC names are the GameCube game's. */

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_CARD_POOL 10

/* the enemy kinds the players have, by their numbers in core/include/port/party.h's PortCardStats */
enum {
    PORT_CARD_KIND_GOOMBA = 1,
    PORT_CARD_KIND_PARAGOOMBA = 2,
    PORT_CARD_KIND_SPIKY_GOOMBA = 3,
    PORT_CARD_KIND_SPINIA = 4,
    PORT_CARD_KIND_SPANIA = 5,
    PORT_CARD_KIND_BLOOPER = 8,
    PORT_CARD_KIND_KOOPATROL = 11,
    PORT_CARD_KIND_KOOPA_TROOPA = 14,
    PORT_CARD_KIND_PARATROOPA = 15,
    PORT_CARD_KIND_FUZZY = 16,
    PORT_CARD_KIND_DULL_BONES = 17,
    PORT_CARD_KIND_BALD_CLEFT = 18,
    PORT_CARD_KIND_BRISTLE = 19,
    PORT_CARD_KIND_GOLD_FUZZY = 20,
    PORT_CARD_KIND_RED_BONES = 22,
    PORT_CARD_KIND_HOOKTAIL = 23,
    PORT_CARD_KIND_DARK_PUFF = 24,
    PORT_CARD_KIND_PALE_PIRANHA = 25,
    PORT_CARD_KIND_CLEFT = 26,
    PORT_CARD_KIND_PIDER = 27,
    PORT_CARD_KIND_X_NAUT = 28,
    PORT_CARD_KIND_YUX = 29,
    PORT_CARD_KIND_MAGNUS = 34,
    PORT_CARD_KIND_X_FIST = 35,
    PORT_CARD_KIND_GOOMBA_GLITZVILLE = 36,
    PORT_CARD_KIND_KP_KOOPA = 37,
    PORT_CARD_KIND_KP_PARATROOPA = 38,
    PORT_CARD_KIND_POKEY = 39,
    PORT_CARD_KIND_LAKITU = 40,
    PORT_CARD_KIND_SPINY = 41,
    PORT_CARD_KIND_HYPER_BALD_CLEFT = 42,
    PORT_CARD_KIND_BOB_OMB = 43,
    PORT_CARD_KIND_BANDIT = 44,
    PORT_CARD_KIND_BIG_BANDIT = 45,
    PORT_CARD_KIND_RED_SPIKY_BUZZY = 46,
    PORT_CARD_KIND_SHADY_KOOPA = 47,
    PORT_CARD_KIND_SHADY_PARATROOPA = 48,
    PORT_CARD_KIND_RED_MAGIKOOPA = 49,
    PORT_CARD_KIND_DARK_CRAW = 55,
    PORT_CARD_KIND_HAMMER_BRO = 56,
    PORT_CARD_KIND_BOOMERANG_BRO = 57,
    PORT_CARD_KIND_FIRE_BRO = 58,
    PORT_CARD_KIND_RED_CHOMP = 59,
    PORT_CARD_KIND_DARK_KOOPATROL = 60,
    PORT_CARD_KIND_IRON_CLEFT_RED = 61,
    PORT_CARD_KIND_IRON_CLEFT_GREEN = 62,
    PORT_CARD_KIND_RAWK_HAWK = 64,
    PORT_CARD_KIND_HYPER_GOOMBA = 66,
    PORT_CARD_KIND_HYPER_PARAGOOMBA = 67,
    PORT_CARD_KIND_HYPER_SPIKY_GOOMBA = 68,
    PORT_CARD_KIND_CRAZEE_DAYZEE = 69,
    PORT_CARD_KIND_AMAZY_DAYZEE = 70,
    PORT_CARD_KIND_HYPER_CLEFT = 71,
    PORT_CARD_KIND_BUZZY_BEETLE = 72,
    PORT_CARD_KIND_SPIKE_TOP = 73,
    PORT_CARD_KIND_SWOOPER = 74,
    PORT_CARD_KIND_BOO = 75,
    PORT_CARD_KIND_EMBER = 84,
    PORT_CARD_KIND_LAVA_BUBBLE = 85,
    PORT_CARD_KIND_GREEN_FUZZY = 86,
    PORT_CARD_KIND_FLOWER_FUZZY = 87,
    PORT_CARD_KIND_PUTRID_PIRANHA = 88,
    PORT_CARD_KIND_PARABUZZY = 89,
    PORT_CARD_KIND_BILL_BLASTER = 90,
    PORT_CARD_KIND_BULLET_BILL = 91,
    PORT_CARD_KIND_BULKY_BOB_OMB = 92,
    PORT_CARD_KIND_CORTEZ = 93,
    PORT_CARD_KIND_RUFF_PUFF = 103,
    PORT_CARD_KIND_POISON_POKEY = 104,
    PORT_CARD_KIND_SPIKY_PARABUZZY = 105,
    PORT_CARD_KIND_DARK_BOO = 106,
    PORT_CARD_KIND_ICE_PUFF = 112,
    PORT_CARD_KIND_FROST_PIRANHA = 113,
    PORT_CARD_KIND_MOON_CLEFT = 114,
    PORT_CARD_KIND_Z_YUX = 115,
    PORT_CARD_KIND_X_YUX = 117,
    PORT_CARD_KIND_X_NAUT_PHD = 119,
    PORT_CARD_KIND_ELITE_X_NAUT = 120,
    PORT_CARD_KIND_MAGNUS2_0 = 121,
    PORT_CARD_KIND_X_PUNCH = 122,
    PORT_CARD_KIND_SWOOPULA = 123,
    PORT_CARD_KIND_PHANTOM_EMBER = 124,
    PORT_CARD_KIND_BOMBSHELL_BILL = 126,
    PORT_CARD_KIND_CHAIN_CHOMP = 127,
    PORT_CARD_KIND_DARK_WIZZERD = 128,
    PORT_CARD_KIND_DRY_BONES = 130,
    PORT_CARD_KIND_DARK_BONES = 131,
    PORT_CARD_KIND_GLOOMTAIL = 132,
    PORT_CARD_KIND_BADGE_BANDIT = 158,
    PORT_CARD_KIND_PIRANHA_PLANT = 162,
    PORT_CARD_KIND_POISON_PUFF = 166,
    PORT_CARD_KIND_BOB_ULK = 168,
    PORT_CARD_KIND_ELITE_WIZZERD = 169,
    PORT_CARD_KIND_BONETAIL = 171,
};

typedef struct PortCardPlayer {
    const char* key;   /* the record's (never renamed) */
    const char* area;  /* English */
    const char* map;   /* the room (a prefix: rsh_04 is rsh_04_a, _b...) */
    const char* npc;   /* the NPC's name in the room's setup (Shift-JIS, as the game has it), NULL: spawned */
    const char* name;  /* English */
    const char* hint;  /* where to find them (English) */
    int story, storyMax; /* offered from this story point (to storyMax, 0: on) */
    int tier;            /* 1-5 */
    short pool[PORT_CARD_POOL];
    const char* card;  /* the signature card's name (English) */
    short host, hp, atk, def;
    unsigned traits;   /* its own ability (PORT_CARD_TRAIT_*), 0: the host's */
    const char* challenge;
    const char* beaten; /* the player won: what they say */
    const char* won;    /* they won */
} PortCardPlayer;

#define AREA_RP "Rogueport"
#define AREA_PB "Petalburg"
#define AREA_BW "Boggly Woods"
#define AREA_GV "Glitzville"
#define AREA_TT "Twilight Town"
#define AREA_KK "Keelhaul Key"
#define AREA_EX "Excess Express"
#define AREA_PH "Poshley Heights"
#define AREA_FO "Fahr Outpost"
#define AREA_XF "X-Naut Fortress"
#define AREA_PG "After the story"


#define PORT_CARD_PLAYERS 27
#define PORT_CARD_MASTER (PORT_CARD_PLAYERS - 1)
#define PORT_CARD_XNAUT 24
#define PORT_CARD_MASTER_NEEDS 12 /* card players beaten (and the Westside champion) before the grand master plays */
extern const PortCardPlayer gPortCardPlayers[PORT_CARD_PLAYERS];

typedef struct PortCardRecord {
    int met, wins, losses;
} PortCardRecord;
extern PortCardRecord gPortCardRecords[PORT_CARD_PLAYERS]; /* read first with portCardsRecordRead */
void portCardsRecordRead(void);
void portCardsRecordWrite(void);

/* how many of them are beaten; the grand master plays you (the Westside champion and enough card players beaten) */
int portCardsJourneyBeaten(void);
int portCardsJourneyMasterReady(void);
/* The game's own: Keelhaul Key's Whacka is gone from the file in play for good (he counts as beaten then) */
int portCardsJourneyWhackaGone(void);

/* a duel against gPortCardsNow finished: the record, goals and achievements counted; 1: their card is won now */
int portCardsJourneyCount(int won);

extern int gPortCardsNow;    /* the player whose duel is asked for or on, -1 none */
extern int gPortCardsAsking; /* the journey asks for a duel itself: not a cancel */

#ifdef __cplusplus
}
#endif

#endif
