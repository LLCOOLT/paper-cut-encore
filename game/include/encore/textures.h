#pragma once
// What features do with the pictures of a file (features/wardrobe). A `file` is an nn::gfx::ResTextureFile.

/** `file` has been read and none of its textures is made yet. */
void pce_ChangeTextures(void* file);
/** The textures of `from` have been copied into those of `to` that have the same names. */
void pce_CopyTextures(void* to, void* from);
/** The textures of `file` are gone, and soon its memory. */
void pce_ForgetTextures(void* file);
