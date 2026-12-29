// How the game takes the pictures of the linked games' texture packs (core/settings/features/linked_tex.cpp finds and
// reads them; each game's half answers here: port/settings/features/linked_tex_aurora.cpp for the GameCube game).
#ifndef PORT_LINKED_TEX_GAME_H
#define PORT_LINKED_TEX_GAME_H

#include <cstdint>
#include <string>
#include <vector>

// A texture by its texels: their hash, and its size.
struct PortLinkedTexKey {
  uint64_t textureHash = 0;
  uint32_t width = 0, height = 0;
};

// The picture bytes (RGBA8, w x h, rows from the top) for the RGBA8 texture key. It stays valid until portLinkedTexTake.
// A number to give it back by; 0 if the game can't use it.
uint64_t portLinkedTexPut(const PortLinkedTexKey& key, const std::vector<uint8_t>& bytes, uint32_t w, uint32_t h);
void portLinkedTexTake(uint64_t id);

// A picture under a Dolphin name (vpath's last part), read with read(user, path) when its texture is first drawn.
typedef bool (*PortLinkedTexReadFn)(void* user, const char* path, std::vector<uint8_t>& out);
uint64_t portLinkedTexPutFile(const std::string& vpath, PortLinkedTexReadFn read, void* user);
void portLinkedTexTakeFiles(const std::vector<uint64_t>& ids);

// The texture a Dolphin name stands for; false: it isn't one, or stands for any.
bool portLinkedTexDolphin(const std::string& name, PortLinkedTexKey& key);

#endif
