// Which places this game calls something else than the GameCube game, for Paper Cut's own place names
// (port/place_names.h, port/place_names_core.h). Its tables are shared; the names here are the game's own texts.
#include <map>
#include <string>

#include "hud/hud.h"
#include "port/place_names.h"
#include "port/place_names_core.h"
#include "shared/shared.h"

extern "C" {

const char* portPlaceNameRenamed(int place) {
    // A text for each language is kept apart: the caller may still hold the one of before.
    static std::map<std::string, std::string> s_Names;
    if (place < 0 || place >= PORT_PLACE_NAMES) {
        return nullptr;
    }
    const std::string code = portPlaceNames[place].code;
    // This game has made two places of the town: its fighting arena, whose area this is, and the town around it. The
    // English name still means the town, as in Paper Cut.
    if (code == "tou") {
        return nullptr;
    }
    const std::string label = "menu_monosiri_" + code;
    const std::string name = pce::shared::ToUtf8(pce::hud::GetGameText(label.c_str()));
    if (name.empty() || name == label || name == portPlaceNames[place].english) {
        return nullptr;
    }
    return s_Names.insert({name, name}).first->second.c_str();
}

int portPlaceNameUnderground(void) { return 1; }

}  // extern "C"
