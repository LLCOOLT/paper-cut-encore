#ifndef PORT_CHAPTER_RECORDS_H
#define PORT_CHAPTER_RECORDS_H

/* The chapters' records (chapter_records.txt in the user folder: this computer's), for the game's half of Chapter
 * select, which writes them as a replay ends. The pages read them through port/playmodes.h. */
#include "port/playmodes.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct PortChapterRecord {
    unsigned best;                         /* frames, 0 none */
    unsigned splits[PORT_CHAPTER_SPLITS];  /* the best run's */
    int pieces, shines;                    /* the most found in one replay */
    int clears;
    int fewestBattles;                     /* -1 none */
} PortChapterRecord;
/* chapter 1..PORT_CHAPTERS, kit PORT_CHAPTER_KIT_*: to read or to change (then portChapterRecordsSave) */
PortChapterRecord* portChapterRecord(int chapter, int kit);
/* stamps added to the chapter's (portChapterStamps) */
void portChapterStampsAdd(int chapter, unsigned stamps);
void portChapterRecordsLoad(void); /* once; the others call it */
void portChapterRecordsSave(void);

#ifdef __cplusplus
}
#endif

#endif
