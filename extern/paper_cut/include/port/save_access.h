#ifndef PORT_SAVE_ACCESS_H
#define PORT_SAVE_ACCESS_H

/* The words and flags of the file in play, for the shared code that keeps something in them (port/save_words.h has the
 * numbers: GSW bytes 0 to 2047, GSWF flags 0 to 8191). Each game answers these for itself: Paper Cut with its GlobalWork
 * (port/src/common/ap_game_pc.c), Paper Cut Encore with switches of the port's own in the file. */

#ifdef __cplusplus
extern "C" {
#endif

/* there is a file's work to read and write (0: nothing below may be asked) */
int portSaveOpen(void);
/* a byte (0 to 255) of it; of the value put, the low byte is kept */
int portSaveByte(int gsw);
void portSaveBytePut(int gsw, int value);
/* a flag of it: 0 or 1 */
int portSaveFlag(int gswf);
void portSaveFlagPut(int gswf, int on);

#ifdef __cplusplus
}
#endif

#endif
