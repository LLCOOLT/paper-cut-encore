/* Paper Mario 64's partners about the world (core/include/port/pm64_npc_spots.h). */
#include "port/pm64_npc_spots.h"

#include <stddef.h>

#include "port/pm64.h"

static const Pm64NpcSpot kSpots[PM64_PARTNER_COUNT] = {
    {NULL, 0, 0, 0, 0, ""},
    /* (each spot captured from the room's camera, the pm64_npcs_* scenarios: in view, on the room's floor, off its
       walks, doors and pipes, 70 or more from its NPCs and 120 or more from a story boss's spot in the same room) */
    /* Goombario: Petalburg, after chapter 1, where GitHub #82's video has a blue-capped Goomba: the grass south of
       the inn's path (Kooper's spot before #82's move, captured then) */
    /* (moved, placement rows place_nok_00: at -450 0 220, the front corner, the camera cut him off) */
    {"nok_00", -250, 0, 150, PM64_SPOT_STORY_STG1_END_TO_STAGE_2, "Petalburg, the grass south of the inn's path"},
    /* Kooper: Keelhaul Key's camp, after chapter 5, where #82's video has a red-shelled Koopa (captured: the
       placement rows place_muj_01, kooper_shop_muj_01_rm) */
    /* (moved, place_muj_01: at -175 0 15 he stood among the sailors, his talk taken by the audit) */
    /* (moved, playtest 12-05: at 20 0 -110 he stood at the shop counter's front, in one line with the clerk (31 0 -199)
       as the camera looks; the stand check's walk over the camp: its Bob-omb paces z 0 from x -349 to 350, a Toad
       roams x -61..108 z 96..194, so the camp's way in from the west, before the barrels, clear of them all) */
    {"muj_01", -410, 0, -60, PM64_SPOT_STORY_STG5_END_THE_TRAIN_LEAVES, "Keelhaul Key, the camp's way in, by the barrels"},
    /* Bombette: Fahr Outpost, the Bob-ombs' town, after its story (chapter 7's end there) */
    /* (moved, place_bom_01: at 150 0 320 the front wall hid her from the way in) */
    {"bom_01", 330, 0, -150, PM64_SPOT_STORY_STG7_50_A_WAITING_PROF_FRANKLY, "Fahr Outpost, by the north-east fence"},
    /* Parakarry: Rogueport's east side (TTYD has no post office: the street where the town's letters go round),
       once his chapter is over (he joins with Yoshi); before the fence under Merlon's house, between the barrels
       and the pipe down (behind the barrels he was hidden from the camera) */
    {"gor_02", -340, 0, 270, PM64_SPOT_STORY_STG3_END_TO_STAGE_4, "Rogueport's east side, before the fence under Merlon's"},
    /* Watt: Twilight Town, the town that needs a light, after chapter 4 (she joins then): by the fence east of the
       inn (not in front of a house, nor behind the tree in the camera's way) */
    /* (moved, place_usu_00: at 400 0 -40 he met Mario at the town's way in, before the inn's door) */
    /* (moved, the stand check 12-05: at 420 0 -130 he stood behind that fence, out of Mario's walk) */
    {"usu_00", 300, 0, -70, PM64_SPOT_STORY_STG4_31_FRANKLYS_HOUSE, "Twilight Town, before the fence east of the inn"},
    /* Sushie: outside the Great Tree (mri_00), by its waterfalls, where #82's video has a Cheep Cheep; after
       chapter 2 (the Punies' scenes there done). West of the Punies' spots (x -34..50, z 121..214). NOT YET
       CAPTURED: try others with $TTYD_PM64_NPC_AT */
    /* (moved, place_mri_00: at -150 0 60 she stood in the middle of the walk to the tree) */
    {"mri_00", -420, 0, 160, PM64_SPOT_STORY_STG2_END_TO_GLITZVILLE, "outside the Great Tree, off the walk by the water"},
    /* Lakilester: Glitzville, the town floating in the clouds, after chapter 4 (no scene of chapter 3 or Bowser's
       flight there after it): on the star before the stage, off the walk to the arena's steps */
    /* (moved, place_tou_01: at -150 0 380 he floated in the middle of the star, in the walk from the blimp) */
    {"tou_01", -450, 0, 250, PM64_SPOT_STORY_STG4_16_LEAVING_TWILIGHT_TOWN, "Glitzville's plaza, the west side by the shops"},
    /* Bow: Creepy Steeple, a gloomy old house as her mansion, after chapter 4 (east, by the star pedestal, she
       stood hidden behind it; the west side is Tubba Blubba's, pm64_story_aurora.c's placement check's best spot
       there: the middle's south-east, floor 0, reached on foot, gw12_sp3) */
    {"jin_00", 100, 0, 100, PM64_SPOT_STORY_STG4_16_LEAVING_TWILIGHT_TOWN, "Creepy Steeple's hall, the middle's south-east"},
};

/* Bow while the hall's Boos still swarm (the Atomic Boo unbeaten: an optional fight, and the swarm takes the hall on
 * every visit until it's won): at the steeple's doorstep instead, Twilight Trail's end (gra_06) below its gate, on
 * the open ground east of the way in from the trail (sw_bero to the gate) and off the blocks (save -125 235,
 * heart -270 270). Before, she stood nowhere until that fight was won (a tester never found her, 11-26). */
static const Pm64NpcSpot kBowDoorstep = {"gra_06", 100, 0, 330, PM64_SPOT_STORY_STG4_16_LEAVING_TWILIGHT_TOWN,
                                     "Twilight Trail's end, before Creepy Steeple's gate (the hall's Boos swarm yet)"};

const Pm64NpcSpot* portPm64NpcSpot(int p, int swarm) {
    return p == PM64_PARTNER_BOW && swarm ? &kBowDoorstep : &kSpots[p];
}

static const char* const kHello[PM64_PARTNER_COUNT] = {
    "",
    "Hi, Mario! A quiet town, just like Goomba Village. Grandpa would love it here!<k>",
    "Hey, Mario! Just stocking up for our next adventure. Can't have too many shells!<k>",
    "Mario! A whole town of Bob-ombs! I feel right at home. Don't get me fired up!<k>",
    "Mail call! Oh, Mario! No post office here, so I help out with the letters.<k>",
    "Mario! This town is so gloomy... Good thing I'm here to light it up!<k>",
    "Oh, Mario, dear! The water by this great tree is so fresh. I could swim all day!<k>",
    "Yo, Mario. A town floating up in the clouds? Now this is my kind of place.<k>",
    "Mario! This old steeple is almost as gloomy as my mansion. I adore it.<k>",
};

const char* portPm64NpcHello(int p) {
    return kHello[p];
}
