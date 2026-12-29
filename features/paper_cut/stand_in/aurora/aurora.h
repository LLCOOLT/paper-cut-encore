#pragma once
// The part of Paper Cut's window layer that its launcher calls, answered by this game's own window
// (features/paper_cut/launcher_window.cpp). The rest of that layer is the GameCube graphics chip's and isn't here.
struct SDL_Window;

/** What draws; this game's host only has Vulkan (on a Mac and an iPhone through Metal). */
typedef enum { BACKEND_D3D12, BACKEND_D3D11, BACKEND_METAL, BACKEND_VULKAN, BACKEND_OPENGL, BACKEND_OPENGLES } AuroraBackend;

#ifdef __cplusplus
extern "C" {
#endif

/** The launcher's window; NULL while there is none. */
struct SDL_Window* aurora_get_window(void);
AuroraBackend aurora_get_backend(void);
/** How often the window's pictures were set up anew: a change of size, a screen that went away. */
unsigned aurora_get_surface_configure_count(void);
/** The frame that portAuroraBeginFrame opened is drawn and shown. */
void aurora_end_frame(void);

#ifdef __cplusplus
}
#endif
