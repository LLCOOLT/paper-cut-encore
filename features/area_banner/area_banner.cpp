// Shows a clean Paper Cut parchment place-name banner whenever entering an area.
#include <cstring>
#include <string>

#include "encore/features.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "hud/hud.h"
#include "pouch/pouch.h"

namespace pce {
namespace area_banner {
namespace {

std::string s_LastMap;
std::u16string s_Name;
int s_Timer = 0;

std::u16string LookupPlaceName(const std::string& map) {
    struct Entry { const char* prefix; const char16_t* name; };
    static const Entry kNames[] = {
        {"gor_00", u"Rogueport Docks"}, {"gor_01", u"Rogueport Plaza"}, {"gor_02", u"Rogueport Eastside"},
        {"gor_03", u"Rogueport Westside"}, {"gor_04", u"Rogueport Back Alley"}, {"tik_", u"Rogueport Underground"},
        {"hei_", u"Petal Meadows"}, {"nok_", u"Petalburg"}, {"gon_", u"Hooktail Castle"},
        {"mri_", u"Boggly Woods / Great Tree"}, {"win_", u"Boggly Woods"}, {"tou_", u"Glitzville"},
        {"usu_", u"Twilight Town"}, {"gra_", u"Twilight Trail"}, {"jin_", u"Creepy Steeple"},
        {"muj_", u"Keelhaul Key"}, {"dou_", u"Pirate's Grotto"}, {"rsh_", u"Excess Express"},
        {"hom_", u"Riverside Station"}, {"pik_", u"Poshley Heights"}, {"bom_", u"Fahr Outpost"},
        {"moo_", u"The Moon"}, {"aji_", u"X-Naut Fortress"}, {"las_", u"Palace of Shadow"},
        {"jon_", u"Pit of 100 Trials"},
    };
    for (const Entry& e : kNames) {
        if (map.compare(0, strlen(e.prefix), e.prefix) == 0) {
            return e.name;
        }
    }
    return features::ToWide(map);
}

void Update() {
    if (s_Timer > 0) {
        s_Timer--;
    }
    if (pce_GetOption("area_banner.every_entry") == 0 || !hud::IsInGame() || pouch::g_PouchData == nullptr) {
        return;
    }
    const std::string map = pouch::g_PouchData->mapName;
    if (!map.empty() && map != s_LastMap) {
        s_LastMap = map;
        s_Name = LookupPlaceName(map);
        s_Timer = 150;
    }
}

features::EachFrame s_Frame(Update);

void Paint(hud::Canvas& canvas) {
    if (s_Timer <= 0 || s_Name.empty() || !hud::IsInGame() || pce_GetOption("area_banner.every_entry") == 0) {
        return;
    }
    hud::TextStyle s;
    s.size = 30.0f;
    s.color = hud::INK;
    s.align = hud::ALIGN_CENTER;
    const f32 w = std::max(340.0f, hud::Canvas::Measure(s_Name, s).x + 68.0f);
    const f32 x = (hud::WIDTH - w) * 0.5f;
    const f32 y = 96.0f;
    canvas.box(x, y, w, 58.0f, 16.0f, 0xfff6e3ec, 0x8f7a5eff, 3.0f);
    canvas.text(hud::WIDTH * 0.5f, y + 11.0f, s_Name, s);
}

hud::Painter s_Painter(Paint);

}  // namespace
}  // namespace area_banner
}  // namespace pce
