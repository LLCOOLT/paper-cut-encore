// Remix tells what it changed: Paper Cut's card as Mario comes into an area, once for each visit. What Goombella adds about
// an enemy is in traits.cpp.
#include <string>

#include "adventure_core/core.h"
#include "port/remix2.h"
#include "port/remix_game.h"
#include "port/ui_kit.h"
#include "pouch/pouch.h"

namespace pce {
namespace {

const int CARD_FRAMES = 210;  // seven seconds
const int WAIT_FRAMES = 15;   // that Mario can walk before it opens

void Update() {
    static std::string s_Area;
    static char s_Card[512];
    static int s_Left = 0, s_Wait = 0;
    if (!adventure::IsOwnFile() || pouch::g_PouchData == nullptr) {
        s_Area.clear();
        s_Left = 0;
        return;
    }
    const std::string area = std::string(pouch::g_PouchData->mapName.c_str()).substr(0, 3);
    if (s_Left > 0) {
        s_Left = area == s_Area && !adventure::IsInBattle() ? s_Left - 1 : 0;
        if (s_Left > 0) {
            portUiPostNotice("remix2-card", PORT_UI_AT_TOP, PORT_UI_TITLED | PORT_UI_SOUND, s_Card);
            return;
        }
    }
    // (nothing remixed: no card yet, so a remix that is turned on here tells at once)
    if (area == s_Area || !adventure::IsFieldFree() || portRemix2Notes() == 0 || portRemix2On() == 0) {
        s_Wait = 0;
        return;
    }
    if (++s_Wait < WAIT_FRAMES) {
        return;
    }
    s_Wait = 0;
    s_Area = area;
    s_Left = portRemix2CardText(area.c_str(), s_Card, sizeof(s_Card), 0) != 0 ? CARD_FRAMES : 0;
}
adventure::FrameFunction s_Update(Update);

}  // namespace
}  // namespace pce
