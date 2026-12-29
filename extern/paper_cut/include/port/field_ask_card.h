#ifndef PORT_FIELD_ASK_CARD_H
#define PORT_FIELD_ASK_CARD_H
/* The card of a small question over the game (port/field_ask.h), shared by both games (core/src/common/
 * field_ask_card_aurora.c), and what it asks of the game that is played. */
#ifdef __cplusplus
extern "C" {
#endif

/* --- the game's side answers --- */
/* No other question's card, online notice or menu is up. */
int portFieldAskFree(void);
/* A click or a tap in this frame: 1 and where, in the kit's units. */
int portFieldAskPointed(float* gx, float* gy);
/* The card shows in this frame: draw posts it (the kit's functions). */
void portFieldAskShow(void (*draw)(void));

/* --- the game's side calls --- */
/* Each game frame, before the field sees them: player 1's buttons held, whether a stick is pushed (more than a quarter),
 * and which buttons are the two answers. Gives back the buttons that are the card's: the field must not get them. */
unsigned portFieldAskKeys(unsigned now, int moved, unsigned yes, unsigned no);
/* tests: the middle of its first or second key, once they count */
int portFieldAskKeyAt(int no, float* gx, float* gy);

#ifdef __cplusplus
}
#endif
#endif
