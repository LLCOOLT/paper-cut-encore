#ifndef PORT_OPEN_WORLD_TABLES_H
#define PORT_OPEN_WORLD_TABLES_H

/* The open world's tables (core/src/common/open_world_tables_pc.c), for port/src/common/open_world_pc.c. The numbers are
 * the GameCube game's own story values (GSW 0) and item ids. */

#ifdef __cplusplus
extern "C" {
#endif

enum {
    PORT_OPEN_STORY_STG1_17_FATHER_AND_SON_REUNITED = 56,
    PORT_OPEN_STORY_STG2_25_AFTER_THE_BOSS_BATTLE = 112,
    PORT_OPEN_STORY_STG3_32_BOSS_BATTLE = 164,
    PORT_OPEN_STORY_STG4_15_03_THE_RUBY_STAR = 213,
    PORT_OPEN_STORY_STG5_33_CORTEZ_AND_THE_TREASURE = 253,
    PORT_OPEN_STORY_STG6_53_THE_REAL_GARNET_STAR = 338,
    PORT_OPEN_STORY_STG7_20_LORD_CRUMP_DEFEATED = 373,
    PORT_OPEN_STORY_STG0_19_BLOOPER_BATTLE = 21,
    PORT_OPEN_STORY_STG1_END_TO_STAGE_2 = 70,
    PORT_OPEN_STORY_STG2_47_AFTER_GETTING_THE_TICKET = 125,
    PORT_OPEN_STORY_STG3_52_DARKLY = 176,
    PORT_OPEN_STORY_STG4_37_TO_THE_PORT = 228,
    PORT_OPEN_STORY_STG5_66_BELDAM_FINDS_OUT = 280,
    PORT_OPEN_STORY_STG6_END_ULTRA_HAMMER = 351,
    PORT_OPEN_STORY_STG7_26_THE_HIDEOUT_EXPLODES = 377,
    PORT_OPEN_STORY_STG1_21_A_MAIL_FROM_PEACH = 63,
    PORT_OPEN_STORY_STG2_27_A_MAIL_FROM_PEACH = 119,
    PORT_OPEN_STORY_STG3_34_RETURN_TO_ROGUEPORT = 172,
    PORT_OPEN_STORY_STG4_16_LEAVING_TWILIGHT_TOWN = 219,
    PORT_OPEN_STORY_STG5_59_01_A_MAIL_FROM_PEACH = 270,
    PORT_OPEN_STORY_STG6_57_A_MAIL_FROM_PEACH = 346,
    PORT_OPEN_STORY_STG4_31_FRANKLYS_HOUSE = 222,
    PORT_OPEN_STORY_STG5_62_AN_ILL_DON_PIANTA = 273,
    PORT_OPEN_STORY_STG6_72_THREE_MINUTES_LATER = 350,
};
enum {
    PORT_OPEN_TOKEN_KOOPS = 0x6F,
    PORT_OPEN_TOKEN_FLURRIE = 0x70,
    PORT_OPEN_TOKEN_BOBBERY = 0x53,
    PORT_OPEN_TOKEN_YOSHI = 0x54,
    PORT_OPEN_TOKEN_VIVIAN = 0x71,
};
enum { PORT_OPEN_MAPS = 22, PORT_OPEN_STRETCHES = 7 };

/* the maps of a chapter (by name prefix), and the rooms of the hub that lead into one */
typedef struct PortOpenMap {
    const char* prefix;
    int chapter;
} PortOpenMap;

#define kMaps portOpenMaps
#define kChapterStart portOpenChapterStarts
#define kStretchStart portOpenStretchStarts
#define kStretchRest portOpenStretchRests
extern const PortOpenMap kMaps[PORT_OPEN_MAPS];
extern const int kChapterStart[10];
extern const int kStretchStart[PORT_OPEN_STRETCHES];
extern const int kStretchRest[PORT_OPEN_STRETCHES];

/* A chapter's own story as the file has it (1 to 8, an open-world file only: core/src/common/open_world_file_pc.c); what
 * its way in waits for while it is not begun. */
int portOpenTrackValue(int chapter);

#ifdef __cplusplus
}
#endif

#endif
