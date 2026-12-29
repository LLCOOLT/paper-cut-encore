// "Original menus and icons": the items, badges, the bar's and the battle's small pictures as the GameCube disc has them. Which of the
// disc's stands for which of this game's is Paper Cut's table for the remake's icons (hd/remake_icons_table.inc), read the other
// way round.
#include <string.h>

#include <map>
#include <mutex>

#include "disc_files.h"
#include "disc_pictures.h"
#include "hd/remake_icons.h"
#include "port/remake_names.h"
#include "port/settings.h"

namespace linked {
namespace {

/** The name of a texture file in the table's paths: "ui/cmn/NAME.bfres.zst". */
std::string GetFileKey(const char* path) {
    const std::string whole = path != nullptr ? path : rtex::kIconFile;
    const size_t from = whole.rfind('/') + 1;
    return whole.substr(from, whole.find('.', from) - from);
}

const rtex::IconRow* FindRow(const std::string& file, const std::string& texture) {
    int count = 0;
    const rtex::IconRow* const rows = rtex::iconTable(count);
    // Only a few files have such pictures, and most textures are in others.
    static const std::map<std::string, std::vector<const rtex::IconRow*>>& s_Files = *[&] {
        auto* const files = new std::map<std::string, std::vector<const rtex::IconRow*>>;
        for (int i = 0; i < count; i++) {
            (*files)[GetFileKey(rows[i].file)].push_back(&rows[i]);
        }
        return files;
    }();
    for (const auto& known : s_Files) {
        if (rtNameEq(known.first.c_str(), file.c_str()) == 0) {
            continue;
        }
        for (const rtex::IconRow* const row : known.second) {
            // (a status bubble is one picture on the disc and two here, so this game's stay)
            if (row->under == nullptr && rtNameEq(row->remake, texture.c_str()) != 0) {
                return row;
            }
        }
    }
    return nullptr;
}

bool Make(const std::string& file, const std::string& texture, const std::function<bool(hd::Image*)>& own, hd::Image* made) {
    const rtex::IconRow* const row = FindRow(file, texture);
    hd::Image picture, frame;
    if (row == nullptr || !GetDiscPicture(row->key, &picture) || !own(&frame)) {
        return false;
    }
    *made = FitInto(frame, picture, row->stretch != 0);
    return true;
}

DiscPart s_Part([] { return IsOriginal("disc_icons"); }, Make);

const bool s_IsAdded = [] {
    portSettingsDeclare("disc_look", 0, 0, 1);
    portSettingsAddToggle("Graphics", "Original look",
                          "The GameCube game's look over this one, from your linked disc of it: its pictures and figures take the place of this "
                          "game's, part by part. Nothing changes but what you see.",
                          0, "disc_look", "gamecube original look 2004 old graphics nostalgic pictures icons characters disc");
    portSettingsSetShown("disc_look", [] { return HasDisc() ? 1 : 0; });
    portSettingsDeclare("disc_icons", 1, 0, 1);
    portSettingsAddToggle("Graphics", "Original icons", "Items, badges and the small pictures of the bar and of battles.", 0, "disc_icons",
                          "gamecube original items badges icons hud battle");
    portSettingsSetShown("disc_icons", [] { return HasDisc() ? 1 : 0; });
    portSettingsSetInsideOnly("Original icons", "Original look");
    return true;
}();

}  // namespace
}  // namespace linked
