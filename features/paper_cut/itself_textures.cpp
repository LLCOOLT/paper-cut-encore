// Paper Cut's "Texture pack memory" (port/texture_pack_memory.h) for the texture packs of this game: all pictures together have a
// limit (features/mods/textures.cpp), and they are packed for the graphics card (features/mods/packs.cpp).
#include "port/settings.h"
#include "port/texture_pack_memory.h"

namespace {

// (features/mods/textures.cpp looks into the folders)
[[maybe_unused]] const bool s_IsAdded = [] {
    portSettingsDeclare("texture_packs_watch", 1, 0, 1);
    portSettingsAddToggle("Mods", "Watch the textures folder",
                          "A file added, changed or removed in the textures folder reloads the packs as you play.", 0, "texture_packs_watch",
                          "texture packs watch live reload folder");
    return true;
}();

}  // namespace

extern "C" int portTexturePackHasBudget(void) { return 1; }
