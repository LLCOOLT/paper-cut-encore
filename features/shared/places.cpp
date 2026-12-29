#include "encore/open_world.h"
#include "port/open_world_host.h"
#include "places.h"

#include <string.h>

#include "hud/hud.h"
#include "pouch/pouch.h"

namespace pce {
namespace shared {
namespace {

// The areas by the first part of a map's name, which is the same in both versions of the game.
const struct {
    const char* map;
    const char* name;
} AREAS[] = {
    {"aaa", "Mario's house"},     {"gor", "Rogueport"},         {"tik", "Rogueport Underground"},
    {"hei", "Petal Meadows"},     {"nok", "Petalburg"},         {"gon", "Hooktail Castle"},
    {"win", "Boggly Woods"},      {"mri", "the Great Tree"},    {"tou", "Glitzville"},
    {"usu", "Twilight Town"},     {"gra", "Twilight Trail"},    {"jin", "Creepy Steeple"},
    {"muj", "Keelhaul Key"},      {"dou", "Pirate's Grotto"},   {"rsh", "the Excess Express"},
    {"hom", "Riverside Station"}, {"eki", "Riverside Station"}, {"pik", "Poshley Heights"},
    {"bom", "Fahr Outpost"},      {"moo", "the Moon"},          {"aji", "the X-Naut Fortress"},
    {"las", "the Palace of Shadow"}, {"jon", "the Pit of 100 Trials"}, {"kpa", "Playing as Bowser"},
    {"yuu", "the Pianta Parlor"},
};

}  // namespace

std::string GetAreaName(const std::string& map) {
    for (const auto& area : AREAS) {
        if (map.compare(0, 3, area.map) == 0) {
            return area.name;
        }
    }
    return "";
}

std::u16string GetGameAreaName(const std::string& map) {
    const std::string area = map.substr(0, 3);
    // The tracks have the station's name there, and Glitzville one of its own beside its Glitz Pit.
    return area == "hom" ? std::u16string() : hud::GetGameText(("menu_monosiri_" + (area == "tou" ? "uro" : area)).c_str());
}

/** The story events are called "STG3_07" and so on; the ninth part is what comes after the end. */
std::string GetChapterName() {
    if (pce_IsOpenWorld()) {
        const int chapter = pce_GetOpenChapter();
        return chapter > 0 ? "Chapter " + std::to_string(chapter) : portOpenHostStory() < 22 ? "Prologue" : "";
    }
    const char* event = pouch::g_PouchData->gswEvent;
    if (strncmp(event, "STG", 3) != 0 || event[3] < '0' || event[3] > '9') {
        return "";
    }
    return event[3] == '0' ? "Prologue" : event[3] == '9' ? "Post-game" : std::string("Chapter ") + event[3];
}

}  // namespace shared
}  // namespace pce
