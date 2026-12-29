// Texture pack memory (port/texture_pack_memory.h): the row, what Auto picks for the device, and the largest size a
// picture loads at. Auto: Low on phones, tablets, Linux handhelds and machines short of memory, Medium on a Steam Deck,
// Maximum elsewhere. The game's side loads the pictures by it (Paper Cut: port/settings/features/texture_streaming.cpp).
#include "port/handheld.h"
#include "port/settings.h"
#include "port/texture_pack_memory.h"

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

namespace {

int* sLevel;

int autoLevel() {
#if defined(__ANDROID__) || (defined(__APPLE__) && TARGET_OS_IPHONE)
  return 1;
#else
  // Linux handhelds and machines short of memory (the smaller graphics buffers chosen): 1-2 GB shared between
  // the CPU and the GPU, so Low as on phones
  if (portHandheld() || portLowMemoryGfx()) {
    return 1;
  }
  return portSteamDeck() ? 2 : 4;
#endif
}

const bool sAdded = [] {
  sLevel = portSettingsDeclare("texture_pack_memory", 0, 0, 4);
  // Texture pack memory and Compress for the GPU (texture_packs.cpp's texture_packs_compress) one choice, in the
  // Texture packs panel (settings merge 10): Uncompressed is the compression off; the other values its Auto with
  // that level. Both keys stay as saved.
  static const char* const kMemory[] = {"Auto", "Low", "Medium", "High", "Maximum", "Uncompressed"};
  if (!portTexturePackHasBudget()) {
    // (High is no limit here, and so is a saved Maximum)
    portSettingsAddChoiceOf("Mods", "Texture pack memory",
                            "The largest size a texture pack's pictures load at: lower saves graphics memory with less "
                            "detailed pictures; Auto picks for your device. A picture that is loaded keeps its size until "
                            "the game loads it again.",
                            0, "texture_pack_memory_choice", [] { return *sLevel > 3 ? 3 : *sLevel; },
                            [](int v) { *sLevel = v; }, kMemory, 4, "texture pack memory vram hd size limit gpu");
    return true;
  }
  portSettingsDeclare("texture_packs_compress", 1, 0, 1);
  portSettingsAddChoiceOf("Mods", "Texture pack memory",
                          "How much graphics memory a texture pack may use: lower saves memory with less detailed "
                          "pictures; Auto picks for your device. Each pack picture is compressed as it loads (BC7 on "
                          "computers, ASTC on phones), except Uncompressed: as the files are, the most memory.",
                          0, "texture_pack_memory_choice",
                          [] {
                            const int* compress = portSettingsFind("texture_packs_compress");
                            if (compress != nullptr && *compress == 0) {
                              return 5;
                            }
                            return sLevel != nullptr && *sLevel >= 0 && *sLevel <= 4 ? *sLevel : 0;
                          },
                          [](int v) {
                            int* compress = portSettingsFind("texture_packs_compress");
                            if (compress != nullptr) {
                              *compress = v == 5 ? 0 : 1;
                            }
                            if (v < 5 && sLevel != nullptr) {
                              *sLevel = v;
                            }
                          },
                          kMemory, 6,
                          "texture pack memory vram streaming hd budget compress bc7 astc gpu uncompressed");
  return true;
}();

} // namespace

extern "C" int portTexturePackLevel(void) {
  const int level = sLevel == nullptr || *sLevel == 0 ? autoLevel() : *sLevel;
  return level < 1 ? 1 : level > 4 ? 4 : level;
}

extern "C" unsigned portTexturePackLargest(void) {
  const int level = portTexturePackLevel();
  return level == 1 ? 1024 : level == 2 ? 2048 : 0;
}
