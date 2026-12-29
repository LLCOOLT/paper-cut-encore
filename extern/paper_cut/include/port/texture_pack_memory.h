#ifndef PORT_TEXTURE_PACK_MEMORY_H
#define PORT_TEXTURE_PACK_MEMORY_H

/* Texture pack memory (setting texture_pack_memory, Graphics tab; core/settings/features/texture_streaming.cpp): how much
 * of the graphics card a texture pack's pictures may take. */

#ifdef __cplusplus
extern "C" {
#endif

/* 1 Low, 2 Medium, 3 High, 4 Maximum: the player's choice, or Auto's for this device */
int portTexturePackLevel(void);
/* the largest side a picture loads at with that level, 0 no limit */
unsigned portTexturePackLargest(void);

/* the game's: 1 where the pictures are let go past a budget and compressed as they load (High, Maximum and
 * Uncompressed then differ); 0 where only their size is limited */
int portTexturePackHasBudget(void);

#ifdef __cplusplus
}
#endif

#endif
