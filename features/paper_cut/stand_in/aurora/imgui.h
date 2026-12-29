#pragma once
// Pictures and letters for Dear ImGui; see aurora.h.
#include <imgui.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Straight RGBA. The picture stays until the launcher is closed. */
ImTextureID aurora_imgui_add_texture(uint32_t width, uint32_t height, const void* rgba8);
/** The font atlas was built again between frames: its picture is made again at the next one. */
void aurora_imgui_fonts_changed(void);

#ifdef __cplusplus
}
#endif
