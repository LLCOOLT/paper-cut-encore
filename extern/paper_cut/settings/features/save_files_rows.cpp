// The Saves tab's two switches of the save files, and which settings are a file's own. Keeping them with the saves, and the
// library's page, are the game's own (the GameCube game's: port/settings/features/save_files.cpp).
#include "port/save_files.h"
#include "port/settings.h"
#include "../per_file_keys.h"

namespace {

int* sPerFile;

const bool sAdded = [] {
  portSettingsDeclare("save_library", 1, 0, 1);
  sPerFile = portSettingsDeclare("settings_per_file", 1, 0, 1);
  portSettingsAddToggle("Saves", "Keep every save file",
                        "Each save the game writes is also kept in the library below, with a picture of where it "
                        "was made, so there is no limit of four files.",
                        0, "save_library", "unlimited save files library slots named thumbnail");
  portSettingsAddToggle("Saves", "Settings per save file",
                        "The difficulty, the helpers and the challenge rules are saved with each file and come "
                        "back when it is loaded. Display, sound and controls stay the same for every file.",
                        PORT_SETTING_CHANGES_PLAY, "settings_per_file",
                        "per file save difficulty challenge enhancements gameplay+");
  return true;
}();

} // namespace

extern "C" const char* portSaveFilesPerFileKeyAt(int i) {
  if (sPerFile == nullptr || *sPerFile == 0) {
    return nullptr; // (Settings per save file off: none follows the file)
  }
  return i >= 0 && i < static_cast<int>(allKeys().size()) ? allKeys()[static_cast<size_t>(i)] : nullptr;
}
