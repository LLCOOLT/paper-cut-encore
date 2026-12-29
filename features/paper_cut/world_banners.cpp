// The name of a place as one comes to it (port/place_names.h). This game shows a small sign whenever the place's name
// changes, and its big banner in the scenes of a first visit. Paper Cut's setting picks the sign, the banner in its place, or
// neither; and the places without a scene of their own get the banner the first time.
#include "encore/place_sign.h"

#include <string.h>

#include <string>

#include "framework/kit.h"
#include "framework/mode.h"
#include "port/labs.h"
#include "port/place_names.h"
#include "port/save_access.h"
#include "port/save_words.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "story_events/story_events.h"
#include "ui/hud/items.h"
#include "ui/manager.h"

extern "C" int portPlaceSignChoice(void);  // settings/features/place_names.cpp

namespace {

const int BANNER_MSEC = 3000;
const int RIGHT = 3;  // the side it slides in from, as the game's own

/** Places without a banner of their own; `flag` of the file says that the first visit was. */
struct FirstVisit {
    const char* place;  // as the place's label ends: "Info_Place_tik00"
    int flag;
    int until;  // the story's last number in which the first visit can fall; -1 for the Pit, which has none
};
const FirstVisit FIRST_VISITS[] = {{"stn", 0, 32}, {"hou", 1, 83}, {"sin", 2, 337}, {"kpa", 3, 61},
                                   {"tik", 4, 16}, {"gra", 5, 192}, {"rsh", 6, 284}, {"jon", 7, -1}};
const char LABEL[] = "Info_Place_";

std::string s_Map;
bool s_IsOwnShown = false;  // a scene of the game showed a banner in this room

ui::hud::Telop* GetBanner() { return ui::g_Manager != nullptr ? ui::g_Manager->m_Telop : nullptr; }

bool IsFirstVisit(const char* label) {
    if (!portAreaBannerMore() || pce::features::IsModeOn() || strncmp(label, LABEL, strlen(LABEL)) != 0) {
        return false;
    }
    for (const FirstVisit& visit : FIRST_VISITS) {
        const int flag = PORT_GSWF_PLACE_BANNERS_FIRST + visit.flag;
        if (strncmp(label + strlen(LABEL), visit.place, 3) != 0 || portSaveFlag(flag)) {
            continue;
        }
        portSaveFlagPut(flag, 1);
        return visit.until < 0 ? pouch::g_Switch->getGsw("GSW_MAP_JON_MAX_FLOOR") <= 1 : story_events::GetNow() <= visit.until;
    }
    return false;
}

pce::features::EachFrame s_Frame([] {
    const ui::hud::Telop* const banner = GetBanner();
    if (!pce::features::IsInGame() || banner == nullptr) {
        s_Map.clear();
        return;
    }
    const std::string map = pouch::g_PouchData->mapName;
    if (map != s_Map) {
        s_Map = map;
        s_IsOwnShown = false;
    }
    s_IsOwnShown |= banner->m_State != ui::hud::CAPTION_STATE_HIDDEN;
});

}  // namespace

bool pce_ShowsPlaceSign() {
    if (!portLabOn("place_names")) {
        return true;  // the whole feature is off: the game's own way
    }
    const int choice = portPlaceSignChoice();
    return choice != PORT_PLACE_ENTRY_OFF && choice != PORT_PLACE_ENTRY_BANNER;
}

bool pce_ShowPlaceBanner(const char* label) {
    const bool isFirst = IsFirstVisit(label);
    ui::hud::Telop* const banner = GetBanner();
    if ((!isFirst && portPlaceSignChoice() != PORT_PLACE_ENTRY_BANNER) || banner == nullptr || s_IsOwnShown) {
        return false;
    }
    banner->m_MsgLabel = label;
    banner->m_PosIndex = RIGHT;
    banner->m_Msec = BANNER_MSEC;
    banner->m_Holding = true;
    banner->m_State = ui::hud::CAPTION_STATE_OPEN;
    return true;
}
