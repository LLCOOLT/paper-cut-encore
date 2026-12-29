/* What pixl_host.c asks of this game (features/paper_cut/gc_moves.cpp). */
#ifndef GC_SCRIPTS_PIXL_HOST_H
#define GC_SCRIPTS_PIXL_HOST_H
#ifdef __cplusplus
extern "C" {
#endif

/* Once, before the first battle with one: the weapons and texts of all. (pixl_host.c) */
void pixlHostInit(void);

/* The partner of this place (1 Goombella ... 7 Ms. Mowz) fights now; the rank of the one of that place. */
int pixlHostIsOut(int host);
int pixlHostRank(int host);
void pixlHostSetText(const char* tag, const char* text);
/* The GameCube game's name of a sound. */
void pixlHostPlaySound(const char* name);
const char* pixlHostGetKindName(int unit);
void pixlHostGetTattle(int unit, const char** name, const char** words);
void pixlHostSetTattled(int unit);
void pixlHostShowModel(int id, const char* model, const char* anim, const float place[3], float scale);

#ifdef __cplusplus
}
#endif
#endif
