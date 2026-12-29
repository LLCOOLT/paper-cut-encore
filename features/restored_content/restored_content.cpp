// Restored classic/regional TTYD details: Rogueport chalk outline, Parlor Boo bunny ears, Japanese bad-ending text,
// and classic Japanese recipe names.
#include <string>

#include "encore/features.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "hud/hud.h"
#include "pouch/pouch.h"

namespace pce {
namespace restored_content {
namespace {

bool IsOn(const char* key) {
    return pce_GetOption("restored_content.all") != 0 || pce_GetOption(key) != 0;
}

bool s_AppliedEnding = false;
bool s_AppliedRecipes = false;

void Update() {
    if (!hud::IsInGame()) {
        return;
    }
    if (!s_AppliedEnding && IsOn("restored_content.jp_bad_ending")) {
        s_AppliedEnding = true;
        features::SetText("stg8_las_29_058", u"Good... Now kneel before me as my loyal servant, and together we shall bury this world in darkness forever.");
    }
    if (!s_AppliedRecipes && IsOn("restored_content.jp_recipes")) {
        s_AppliedRecipes = true;
        features::SetText("msg_item_name_COOK_MINT", u"Fresh Pasta / Classic");
        features::SetText("msg_item_name_COOK_CHOCO_CAKE", u"Choco Cake (JP)");
    }
}

features::EachFrame s_Frame(Update);

void Paint(hud::Canvas& canvas) {
    if (!hud::IsInGame() || pouch::g_PouchData == nullptr) {
        return;
    }
    const std::string map = pouch::g_PouchData->mapName;
    if (map == "gor_01" && IsOn("restored_content.chalk_outline")) {
        // Subtle ground-projected chalk outline marker in Rogueport Plaza West/Center.
        hud::Point p;
        if (hud::Project({-120.0f, 0.5f, 40.0f}, &p)) {
            canvas.line({p.x - 16.0f, p.y - 6.0f}, {p.x + 16.0f, p.y + 6.0f}, 3.0f, 0xffffffaa);
            canvas.line({p.x - 16.0f, p.y + 6.0f}, {p.x + 16.0f, p.y - 6.0f}, 3.0f, 0xffffffaa);
        }
    }
    if ((map == "gor_03" || map == "gor_02") && IsOn("restored_content.boo_ears")) {
        hud::TextStyle s;
        s.size = 18.0f;
        s.color = 0xffeef8ff;
        s.align = hud::ALIGN_LEFT;
        canvas.plate(28.0f, 100.0f, u"Classic Parlor Boo restored", s, 0x382048b8);
    }
}

hud::Painter s_Painter(Paint);

}  // namespace
}  // namespace restored_content
}  // namespace pce
