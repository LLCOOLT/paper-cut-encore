#ifndef PORT_MASTER_QUEST_SETS_H
#define PORT_MASTER_QUEST_SETS_H

/* What the sets' part of Master Quest (core/src/common/master_quest_sets_pc.c) shows the one that picks the set in play
 * (port/src/common/master_quest_pc.c). */

#ifdef __cplusplus
extern "C" {
#endif

/* the setting "master_quest_set" (0 the curated set, else a custom one's hash), once portMasterQuestDeclare ran */
extern int* gPortMasterQuestSet;
/* __atomic: counts the changes of the custom list's file */
extern int gPortMasterQuestVersion;
/* the custom list's file: fn(text, line, user) for each line of it until it returns 0 (text NULL: not a set this version
 * reads; line: as it stands there); the text is fn's to free */
void portMasterQuestEachInFile(int (*fn)(char* text, const char* line, void* user), void* user);

#ifdef __cplusplus
}
#endif

#endif
