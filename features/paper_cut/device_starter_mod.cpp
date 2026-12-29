// The examples in the folder that "New mod" makes (settings/creations.h), with this game's own names: a text, a picture and
// what the others are called.
#include <filesystem>
#include <fstream>
#include <string>

#include "../mods/mods.h"
#include "../mods/patches.h"
#include "pce/gfx.h"
#include "../../extern/paper_cut/settings/creations.h"
#include "wld/fld/item/data.h"

namespace {

namespace stdfs = std::filesystem;

const char README[] = R"(My first mod
============

Paper Cut Encore made this folder with Mods > New mod. It is a working mod: it is on, and each part does
something you can see. A picture that you change shows at once, everything else after Reload (the Mods page).

mod.json
  The mod's name, version, author and description, and its own settings ("options"): the switch
  "Show the hello line" stands under the mod's name on the Mods page.
  Give it an "id" of your own before you share it (your name, a dot, the mod's name).

texts/my_text.txt
  A text: the Mushroom is called "My Mushroom". Each line is LABEL = text. Settings > General > Language can write
  all of the game's texts with their labels.

lua/main.lua
  A Lua script: a hello line at the bottom of the picture, on while the option above is on. Lua mods can
  read the game and change it: docs/LUA_MODDING.md. Settings > Games and mods > Mods opens the console.

textures/Info_Status/Common_Coin_S.png
  A picture: the small coin in the bar at the top of the screen, drawn green. The folder is named after the game's
  texture file, the picture after the texture in it. "Dump textures" on the Mods page writes the game's own under
  those names: copy one here and paint over it.

sounds/
  A WAV named as one of the game's sounds plays in its place. See docs/MODDING.md.

names/
  What the game calls its things, for the files of a mod: the rows of the tables that patches/*.txt can change, the
  rooms, and the sounds that you have heard since the program started. To find a sound's name, listen to it in the
  game and make a new mod. The names are for you to look up: leave the folder out when you share the mod.

docs/MODDING.md has all the parts of a mod.

Sharing it
  Zip the folder and send it. Nothing is downloaded for you: the player you send it to adds it with
  Mods > Add a mod, or drops it on the window.
)";

bool Write(const stdfs::path& path, const std::string& text) {
    std::error_code error;
    stdfs::create_directories(path.parent_path(), error);
    std::ofstream file(path, std::ios::binary);
    file << text;
    return file.good();
}

/** A green coin, a little larger than the game's: the bar shows it as large as its own. */
pce::gfx::Picture DrawCoin() {
    const int SIZE = 100;
    pce::gfx::Picture picture;
    picture.width = picture.height = SIZE;
    picture.pixels.resize(SIZE * SIZE * 4);
    for (int y = 0; y < SIZE; y++) {
        for (int x = 0; x < SIZE; x++) {
            // a disc that is higher than wide, with a dark edge and a bar in its middle
            const float across = (x + 0.5f - SIZE / 2) / 38.0f, down = (y + 0.5f - SIZE / 2) / 46.0f;
            const float place = across * across + down * down;
            const bool isBar = across > -0.2f && across < 0.2f && down > -0.5f && down < 0.5f;
            uint8_t* pixel = &picture.pixels[static_cast<size_t>(y * SIZE + x) * 4];
            const bool isDark = place > 0.72f || isBar;
            pixel[0] = isDark ? 20 : 90;
            pixel[1] = isDark ? 100 : 210;
            pixel[2] = isDark ? 45 : 110;
            pixel[3] = place <= 1.0f ? 255 : 0;
        }
    }
    return picture;
}

bool WriteNames(const stdfs::path& folder) {
    const auto writeAll = [&folder](const std::string& name, const auto& names) {
        std::string text;
        for (const std::string& one : names) {
            text += one + "\n";
        }
        return names.empty() || Write(folder / (name + ".txt"), text);
    };
    bool isGood = writeAll("sounds", pce::mods::GetHeardSounds()) && writeAll("rooms", pce::mods::GetRoomNames());
    for (const auto& [table, names] : pce::mods::GetRowNames()) {
        isGood = writeAll(table, names) && isGood;
    }
    return isGood;
}

bool WriteExamples(const std::string& folder) {
    const stdfs::path dir = stdfs::u8path(folder);
    const wld::fld::item::ItemData* const mushroom = wld::fld::item::GetData("ITEM_USE_KINOKO");
    std::error_code error;
    stdfs::create_directories(dir / "textures" / "Info_Status", error);
    return (mushroom == nullptr || Write(dir / "texts" / "my_text.txt", std::string("# This one renames the Mushroom: look into your bag.\n") +
                                                                            mushroom->labelName + " = My Mushroom\n")) &&
           Write(dir / "README.txt", README) && WriteNames(dir / "names") &&
           Write(dir / "sounds" / "README.txt",
                 "Put a WAV here named as one of the game's sounds (SE_SYS_Menu_Cursor.wav: the hand in the menus) to play it in its place.\n") &&
           pce::gfx::WritePng((dir / "textures" / "Info_Status" / "Common_Coin_S.png").u8string(), DrawCoin());
}

[[maybe_unused]] const bool s_IsSet = [] {
    creations::gStarterExamples = WriteExamples;
    return true;
}();

}  // namespace
