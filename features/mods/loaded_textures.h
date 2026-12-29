#pragma once
// The textures that the game has loaded, for features that show others in their place for a while.

namespace nn {
namespace gfx {
class ResTexture;
}
}  // namespace nn

/** The loaded texture of this name, null when none is; valid until the game frees its file, so ask again in every frame. */
nn::gfx::ResTexture* pce_FindLoadedTexture(const char* name);
