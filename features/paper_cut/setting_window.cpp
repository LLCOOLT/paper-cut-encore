// Paper Cut's small Options window where a feature is met (port/pou.h): the feature's own rows of the settings and "All settings",
// in one of the game's lists. The things that show over the game (the battle's card, an achievement, the timer) say in each frame
// where they stand; a click or a tap on one, or its button, opens the window. Which rows belong to a feature is Paper Cut's own table.
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include "framework/kit.h"
#include "game_ui/game_ui.h"
#include "game_ui/sheets.h"
#include "hud/hud.h"
#include "hud/keys.h"
#include "pce/input.h"
#include "port/menu_tap.h"
#include "port/pou.h"
#include "port/pou_features.h"
#include "port/replay.h"
#include "port/tr.h"
#include "port/ui_kit.h"
#include "setting_rows.h"
#include "setting_window.h"
#include "settings_tab.h"
#include "text_tags.h"

namespace {

using namespace pce;

bool s_IsUp = false;
std::string s_Title;
struct Wanted {
    std::string tab, label;
};
std::vector<Wanted> s_Rows;
std::string s_Next;       // "tab/page" and the row's name: the Settings, once the window is gone
std::string s_NextLabel;

// ---- What stands on the screen and can be pressed

enum Kind { KIND_OFFER, KIND_POINTS, KIND_BOX };
const unsigned LIVE_FRAMES = 3;  // a tenth of a second, as in Paper Cut

struct Spot {
    std::string name;
    Kind kind = KIND_OFFER;
    unsigned frame = 0;
    int button = PORT_POU_NO_BUTTON;
    bool isPlaced = false, isForFingers = false, isPressed = false;
    float box[4] = {};  // left, top, right, bottom, in the places of the hud's layer
};
std::vector<Spot> s_Spots;
unsigned s_Frame = LIVE_FRAMES + 1;
std::string s_Asked;

bool IsLive(const Spot& spot) { return s_Frame - spot.frame < LIVE_FRAMES; }

Spot& GetSpot(const char* name, Kind kind) {
    for (Spot& spot : s_Spots) {
        if (spot.kind == kind && spot.name == name) {
            return spot;
        }
    }
    s_Spots.erase(std::remove_if(s_Spots.begin(), s_Spots.end(), [](const Spot& spot) { return !IsLive(spot); }), s_Spots.end());
    s_Spots.emplace_back();
    s_Spots.back().name = name;
    s_Spots.back().kind = kind;
    return s_Spots.back();
}

void Place(Spot* spot, float x, float y, float width, float height) {
    spot->frame = s_Frame;
    spot->isPlaced = width > 0.0f && height > 0.0f && portUiHitRect(x, y, width, height, spot->box) != 0;
    spot->isForFingers = spot->isPlaced && portUiTouchUnder(x, y, width, height) == 0;
}

Spot* FindSpot(float x, float y, bool isFinger) {
    for (Spot& spot : s_Spots) {
        if (IsLive(spot) && spot.isPlaced && (!isFinger || spot.isForFingers) && x >= spot.box[0] && x <= spot.box[2] &&
            y >= spot.box[1] && y <= spot.box[3]) {
            return &spot;
        }
    }
    return nullptr;
}

/** No menu is up, whose click it would be. */
bool AreSpotsFree() { return !s_IsUp && portMenuOpen() == 0 && !game_ui::IsListOpen() && !game_ui::IsSheetOpen(); }

/** The button is the game's Y, which does nothing in the field while Mario stands there as himself. */
bool HasButton(const Spot& spot) {
    return spot.button == PORT_POU_HELD || (spot.button == PORT_POU_IN_FIELD && features::IsFieldFree() && !features::IsPageOpen());
}

bool IsButtonOffered() {
    return !s_IsUp && std::any_of(s_Spots.begin(), s_Spots.end(),
                                  [](const Spot& spot) { return spot.kind == KIND_OFFER && IsLive(spot) && HasButton(spot); });
}

bool s_WasDown = true;
keys::Filter s_Button(IsButtonOffered, [](input::PlayerState& pad) {
    const bool isDown = (pad.buttons & input::Button_Y) != 0;
    if (isDown && !s_WasDown && s_Asked.empty()) {
        for (const Spot& spot : s_Spots) {
            if (spot.kind == KIND_OFFER && IsLive(spot) && HasButton(spot)) {
                s_Asked = spot.name;
                break;
            }
        }
    }
    s_WasDown = isDown;
    pad.buttons &= ~static_cast<decltype(pad.buttons)>(input::Button_Y);
});

// ---- The window

void OpenAll() {
    PortSettingsPlaceInfo place = {};
    const Wanted& first = s_Rows.front();
    portSettingsPlace(first.tab.c_str(), first.label.c_str(), &place);
    s_Next = place.tab != nullptr ? place.tab : first.tab;
    if (place.group != nullptr) {
        s_Next += std::string("/") + place.group;
    }
    s_NextLabel = first.label;
    game_ui::CloseList();
}

std::vector<game_ui::ListRow> GetRows() {
    std::vector<game_ui::ListRow> rows;
    for (const Wanted& wanted : s_Rows) {
        PortSettingsControl row;
        if (paper_cut::FindSettingRow(wanted.tab.c_str(), wanted.label.c_str(), &row)) {
            rows.push_back(paper_cut::MakeSettingRow(row));
        }
    }
    game_ui::ListRow all;
    all.name = paper_cut::ToGameText(portTrGame("All settings"));
    all.value = u"\u2192";
    all.help = paper_cut::ToGameText(portTrGame("Paper Cut's settings page, at this place."));
    all.choose = OpenAll;
    rows.push_back(all);
    return rows;
}

features::EachFrame s_Run([] {
    s_Frame++;
    if (!IsButtonOffered()) {
        s_WasDown = true;  // (what is held as the thing comes up is no press)
    }
    if (!s_Asked.empty()) {
        const std::string name = s_Asked;
        s_Asked.clear();
        portPouOpenFor(name.c_str());
    }
    if (!s_Next.empty() && !game_ui::IsListOpen() && (hud::IsInBattle() || game_ui::IsStartMenuUp() || features::IsFieldFree())) {
        const std::string next = s_Next;
        s_Next.clear();
        pce_OpenPaperCutSettings(next.c_str(), s_NextLabel.c_str());
    }
});

}  // namespace

extern "C" {

int portPouShowing(void) { return s_IsUp; }

void portPouOpen(const char* title, const PortPouRow* rows, int count) {
    if (s_IsUp || title == nullptr || rows == nullptr || count <= 0 || !features::IsInGame() || portReplayPlaying() != 0) {
        return;
    }
    s_Rows.clear();
    for (int i = 0; i < count; i++) {
        if (rows[i].tab != nullptr && rows[i].label != nullptr) {
            s_Rows.push_back({rows[i].tab, rows[i].label});
        }
    }
    if (s_Rows.empty()) {
        return;
    }
    s_IsUp = true;
    s_Title = title;
    game_ui::ListPage page;
    page.title = [] { return paper_cut::ToGameText(portTrGame(s_Title.c_str())); };
    page.rows = GetRows;
    page.closed = [] { s_IsUp = false; };
    game_ui::OpenList(page);
}

int portPouOpenFor(const char* feature) {
    for (const PortPouFeature& one : kPortPouFeatures) {
        if (feature != nullptr && strcmp(one.id, feature) == 0) {
            portPouOpen(one.title, one.rows, one.count);
            return 1;
        }
    }
    return 0;
}

// The list draws and works itself.
void portPouFrame(void) {}


int portPouOffer(const char* feature, float x, float y, float w, float h, int button) {
    if (feature == nullptr || s_IsUp || portReplayPlaying() != 0) {
        return 0;
    }
    Spot& spot = GetSpot(feature, KIND_OFFER);
    Place(&spot, x, y, w, h);
    spot.button = button;
    return HasButton(spot);
}

void portPouOfferPoints(const char* feature, float left, float top, float right, float bottom) {
    if (feature == nullptr || s_IsUp || portReplayPlaying() != 0 || right <= left || bottom <= top) {
        return;
    }
    Spot& spot = GetSpot(feature, KIND_POINTS);
    const float box[4] = {left, top, right, bottom};
    memcpy(spot.box, box, sizeof(box));
    spot.frame = s_Frame;
    spot.isPlaced = true;
    spot.isForFingers = portUiTouchOn() == 0;
}

int portPouBoxTap(const char* id, float x, float y, float w, float h) {
    if (id == nullptr || s_IsUp || portReplayPlaying() != 0) {
        return 0;
    }
    Spot& spot = GetSpot(id, KIND_BOX);
    Place(&spot, x, y, w, h);
    const bool wasPressed = spot.isPressed;
    spot.isPressed = false;
    return wasPressed;
}

int portPouPointerDown(float wx, float wy, int finger) {
    Spot* const spot = AreSpotsFree() ? FindSpot(wx, wy, finger != 0) : nullptr;
    if (spot == nullptr) {
        return 0;
    }
    if (spot->kind == KIND_BOX) {
        spot->isPressed = true;
    } else {
        s_Asked = spot->name;
    }
    return 1;
}

}  // extern "C"

bool pce::paper_cut::IsOptionSpot(float x, float y) {
    return AreSpotsFree() && FindSpot(x * hud::WIDTH, y * hud::HEIGHT, true) != nullptr;
}
