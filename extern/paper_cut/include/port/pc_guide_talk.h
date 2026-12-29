#ifndef PORT_PC_GUIDE_TALK_H
#define PORT_PC_GUIDE_TALK_H

/* What the Paper Cut guide in Rogueport's plaza tells (the setting "pc_guide"; core/src/aurora/pc_guide_talk_aurora.c). His
 * lines are put into line one after the other, with <p> (the next page of a talk) between them, in the menu's language. */

#ifdef __cplusplus
extern "C" {
#endif

/* one more line, said on a page of its own */
void portGuideAdd(char* line, int size, const char* gameText);
/* "What's new?": the features ready since he last told them, which are looked at then */
void portGuideWhatsNew(char* line, int size);
/* "What's ready for me?": a few of the features ready and not used, others each time */
void portGuideWhatsReady(char* line, int size);

/* the modes run on this device (<user>/guide.txt), by the names portModeLeaveName gives them */
int portGuideTried(const char* name);
void portGuideTriedAdd(const char* name); /* (NULL or known already: nothing) */

#ifdef __cplusplus
}
#endif

#endif
