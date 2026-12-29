#ifndef PORT_PM64_PARTNER_ROWS_H
#define PORT_PM64_PARTNER_ROWS_H

/* The eight Paper Mario 64 partners as tables (core/src/common/pm64_faces_pc.c): whose place each takes, his sprites and
 * the row of them for each thing he does, with the faces and heights made of them. Numbers only: the pictures come from
 * the player's own linked ROM. */

#include "port/pm64.h"

#ifdef __cplusplus
extern "C" {
#endif

/* his host (TTYD PartyId), the NPC sprite archive's field sprite (the battle one is 8 on), his move set's place in the
 * message and move tables (Bow is 4 there), and the ROM's name of him */
typedef struct Pm64PartnerWho {
    int host;
    int sprite;
    int order;
    const char* english;
} Pm64PartnerWho;
extern const Pm64PartnerWho gPm64PartnerWho[PM64_PARTNER_COUNT];

/* his rows by what he does: [partner][field, battle][A_*] */
enum { A_IDLE, A_WALK, A_RUN, A_JUMP, A_FALL, A_TALK, A_HURT, A_GLAD, A_MOVE, A_COUNT };
extern const signed char gPm64PartnerAnims[PM64_PARTNER_COUNT][2][A_COUNT];

/* and in battle, for every state */
enum {
    B_IDLE, B_WALK, B_RUN, B_JUMP, B_FALL, B_TALK, B_HURT, B_GLAD, B_MOVE, /* (A_* order) */
    B_LOW,      /* D_2: low HP, poison, an escape's end: PM64's partners have no HP, so standing */
    B_KO,       /* D_3 at 0 HP: knocked down */
    B_STILL,    /* D_4 / D_5: stopped, frozen: the still frame */
    B_SLEEP,    /* N_* */
    B_DIZZY,    /* X_* */
    B_GUARD,    /* G_*: bracing */
    B_APPEAL,   /* O_* */
    B_ITEM,     /* I_* */
    B_BURNHURT, /* a fire hit (the host's part blackened): the dark hurt row */
    B_BURNT,    /* after it: the dark standing row */
    B_VICTORY,  /* Y_* once the battle is won */
    B_COUNT
};
extern const signed char gPm64PartnerBattleRows[PM64_PARTNER_COUNT][B_COUNT];

#define PM64_FACE_MAX 64    /* a face's side */
#define PM64_FACE_OUTLINE 6 /* the sticker edge's margin, texels */

/* p's face (his idle frame as it starts) PM64_FACE_MAX square with TTYD's sticker edge, the head the size of Mario's
 * head beside it (straight RGBA, colour 0..255, alpha 0..1, top row first). hud: placed as the HUD's faces sit (low and
 * to the left, the HP heart over the top right), else centred. 0: none */
int portPm64FaceOf(int p, int hud, float* out4);
/* portPm64StickerFace wherever the game is (that one wants a game running) */
int portPm64StickerFaceOf(int p, int glad, int size, unsigned char* rgba);
/* how tall (pixels, feet to top, the opaque ones) animation anim of sprite s stands at its first frame; 0 if it can't
 * be read */
float portPm64SpriteHeight(const Pm64Sprite* s, int anim);

#ifdef __cplusplus
}
#endif

#endif
