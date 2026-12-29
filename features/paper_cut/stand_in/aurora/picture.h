#pragma once
// What is behind Dear ImGui's shapes, for the tests' captures (launcher_shot.cpp); see aurora.h.

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*AuroraPictureCallback)(void* user, const unsigned char* rgba, unsigned int width, unsigned int height);
/** Calls back when the next frame ends. 0: one is waiting already. */
int aurora_capture_picture(AuroraPictureCallback callback, void* user);

#ifdef __cplusplus
}
#endif
