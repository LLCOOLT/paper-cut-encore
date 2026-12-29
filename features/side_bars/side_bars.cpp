// Shows the party's HP and FP in the bar left of the picture, the place and the Trouble taken on in the one right of it, and at
// the foot of both what the file has collected. Only
// where the window is wide enough for the bars to hold it; the picture itself is never covered.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <iterator>
#include <map>
#include <string>
#include <vector>

#include "encore/linked.h"
#include "explore_aids/ways.h"
#include "finds/rooms.h"
#include "framework/kit.h"
#include "hud/hud.h"
#include "mode_kit/kit.h"
#include "paper_cut/comfort_setting.h"
#include "paper_cut/touch_game.h"
#include "paper_cut/touch_screen.h"
#include "pce/display.h"
#include "pce/finish.h"
#include "port/area_maps.h"
#include "port/gameplus.h"
#include "port/settings.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "ui/hud/hud.h"

using namespace pce::hud;

extern "C" int gPortTrackerIsDrawn;     // extern/paper_cut/settings/features/gameplus2.cpp
extern "C" int portSettingsIsOpen(void);

namespace {

const pce::paper_cut::Setting s_IsBlurred("side_bars");
const pce::paper_cut::Setting s_HasInfo("side_bar_info");
const pce::paper_cut::Setting s_Counters("side_bar_counters");
const pce::paper_cut::Setting s_TrackerScope("collectible_tracker_scope");

const bool s_IsAdded = [] {
    static const char* const s_Names[] = {"Off", "This room", "This area", "Whole game"};
    portSettingsDeclare("side_bar_counters", 3, 0, 3);
    portSettingsAddChoice("Display", "Side bar counters",
                          "Where the picture has bars beside it, they count the Star Pieces and Shine Sprites found. Whole game counts badges, "
                          "Tattles and recipes too.",
                          0, "side_bar_counters", s_Names, 4,
                          "side bars pillarbox 4:3 star piece shine sprite badge tattle recipe counter collectible hud");
    portSettingsDeclare("collectible_tracker_scope", 0, 0, 2);
    portSettingsAddChoice("Enhancements", "Tracker counts",
                          "What the Star Piece and Shine Sprite tracker counts. Whole game counts badges and Tattles too.", 0,
                          "collectible_tracker_scope", s_Names + 1, 3,
                          "star piece shine sprite badge tattle tracker count room area whole game total");
    gPortTrackerIsDrawn = 1;  // (below: with the status bar's pictures)
    return true;
}();

const f32 NARROWEST = 190.0f;  // of the 1080 places that the bars are high
const f32 MARGIN = 14.0f, PADDING = 16.0f, TOP = 60.0f;
const Color FAINT = 0x505050ff;
const Color GOLD = 0xffe050ff;

/** A row of the status bar, as high as `width` asks for: one of its two bases, a thing in the round place at its left end, the numbers. */
f32 GetRowHeight(f32 width) { return width * 0.27f; }
struct Row {
    bool isBlue;         // the base of the FP, else that of the HP
    std::string face;    // a picture of the status bar, "": the base has its own
    const char* icon;    // or one of the menus' icons
    s32 now, most;
    Color color = WHITE;
};
void DrawRow(Canvas& canvas, f32 x, f32 y, f32 width, const Row& row) {
    const f32 scale = width / 374.0f, middle = y + GetRowHeight(width) * 0.5f, face = 96.0f * scale;
    canvas.picture(x, middle - 65.0f * scale, width, 130.0f * scale, row.isBlue ? "cmn/Unit_Status/Status_Base_Fp" : "cmn/Unit_Status/Status_Base_Hp");
    if (!row.face.empty()) {
        canvas.picture(x + 57.0f * scale - face * 0.5f, middle - face * 0.5f, face, face, row.face);
    } else if (row.icon != nullptr) {
        canvas.icon(x + 57.0f * scale, middle, face, row.icon);
    }
    TextStyle big, small;
    big.size = 58.0f * scale;
    big.color = small.color = row.color;
    big.outline = small.outline = INK;
    big.align = ALIGN_RIGHT;
    small.size = 38.0f * scale;
    const std::u16string now = ToText(row.now), most = u"/" + ToText(row.most);
    const f32 at = x + 236.0f * scale;  // the slash, as on the bar itself
    canvas.text(at - 4.0f * scale, middle - Canvas::Measure(now, big).y * 0.5f, now, big);
    canvas.text(at, middle + 6.0f * scale - Canvas::Measure(most, small).y * 0.5f, most, small);
}

/** The status bar's picture of a partner; the Yoshi's has his colour. */
std::string GetFace(s32 partner) {
    // In its layout: Mario, the partners by their numbers, then the Yoshi's other colours.
    const s32 color = partner == pouch::PARTY_YOSHI ? pouch::g_PouchData->party[partner].color : 0;
    char name[40];
    snprintf(name, sizeof(name), partner == 0 ? "cmn/Unit_Status/Icon_Hp.%d" : "cmn/Unit_Status/Icon_Hp.%02d", static_cast<int>(color > 0 && color < 7 ? 7 + color : partner));
    return name;
}

/** The party, as rows of the status bar, down from the top. Returns where it ends. */
f32 DrawParty(Canvas& canvas, f32 x, f32 width) {
    // In a battle the units have the numbers; the pouch gets them at its end.
    ui::hud::StatusValues values;
    ui::hud::GetStatusValues(&values);
    const s32 partner = values.partyId;
    const f32 row = GetRowHeight(width);
    f32 y = TOP;
    DrawRow(canvas, x, y, width, {false, GetFace(0), nullptr, values.hp, values.maxHp});
    DrawRow(canvas, x, y += row, width, {true, "", nullptr, values.fp, values.maxFp});
    if (partner > 0 && partner < pouch::PARTY_COUNT) {
        DrawRow(canvas, x, y += row, width, {false, GetFace(partner), nullptr, values.partyHp, values.partyMaxHp});
        const char* const name = pouch::g_PouchData->getPartyName(partner);
        if (name != nullptr && pce_GetFriendLabel(name) != name) {
            // Somebody else in the partner's place, who has no picture there: the name says it.
            canvas.text(x + PADDING, y + row, GetGameText(name), {.size = 24.0f, .outline = INK, .maxWidth = width - 2.0f * PADDING});
            y += 34.0f;
        }
    }
    return y + row;
}

/** What the file has collected, in Mario's room, his area or the whole game. */
enum Scope { SCOPE_OFF, SCOPE_ROOM, SCOPE_AREA, SCOPE_GAME };
const char COOKBOOK[] = "ITEM_KEY_COOKING__BOOK";  // (the side bars alone count the recipes)
struct Counted {
    std::vector<Row> left, right;
};
const Counted& CountCollected(int scope) {
    static std::map<int, Counted> s_Scopes;
    static std::map<int, u32> s_Waits;  // (the logs are long to go through: now and then is enough)
    static std::map<int, std::string> s_Maps;
    Counted& counted = s_Scopes[scope];
    u32& wait = s_Waits[scope];
    const std::string map = pouch::g_PouchData->mapName.c_str();
    if (wait > 0 && s_Maps[scope] == map) {
        wait--;
        return counted;
    }
    wait = 30;
    s_Maps[scope] = map;
    counted = {};
    const auto add = [](std::vector<Row>* rows, bool isBlue, const char* icon, s32 found, s32 all) {
        if (all > 0) {
            rows->push_back({isBlue, "", icon, found, all, found >= all ? GOLD : WHITE});
        }
    };
    if (scope == SCOPE_GAME) {
        const pce::modes::Count recipes = pce::modes::CountRecipes();
        add(&counted.left, false, COOKBOOK, recipes.have, recipes.have > 0 ? recipes.all : 0);  // (none before the first)
    }
    pce::finds::Found pieces, sprites;
    if (pce::finds::Count(scope == SCOPE_ROOM ? map.substr(0, 6) : scope == SCOPE_AREA ? map.substr(0, 3) : "", &pieces, &sprites)) {
        add(&counted.left, false, "ITEM_USE_STARPIECE", pieces.found, pieces.all);
        add(&counted.left, false, "ICON_ID_EVENT_SUPER_COIN", sprites.found, sprites.all);
    }
    if (scope == SCOPE_GAME) {
        const pce::modes::Count badges = pce::modes::CountBadges(), tattles = pce::modes::CountTattles();
        add(&counted.right, false, "ITEM_BADGE_GATSUN_JUMP", badges.have, badges.all);
        counted.right.push_back({false, GetFace(1), nullptr, tattles.have, tattles.all, tattles.have >= tattles.all ? GOLD : WHITE});
    }
    return counted;
}

/** The counters at a bar's foot, the last one the lowest and as many as fit below `top`. Returns what is left above them. */
f32 DrawCounters(Canvas& canvas, const std::vector<Row>& rows, f32 x, f32 width, f32 top) {
    f32 y = HEIGHT - MARGIN;
    for (auto row = rows.rbegin(); row != rows.rend() && y - GetRowHeight(width) >= top; ++row) {
        y -= GetRowHeight(width);
        DrawRow(canvas, x, y, width, *row);
    }
    return y;
}

/**
 * The area's map around Mario's room, as Paper Cut's side bar has it: his room, those next to it on the map and those its
 * ways lead to. A bar is too narrow for a whole area. `y` is its top; returns where the next card can stand.
 */
f32 DrawAreaMap(Canvas& canvas, f32 x, f32 y, f32 width, f32 lowest, const std::u16string& place) {
    static PortAreaView s_View;
    if (portAreaMapBuild(nullptr, &s_View) == 0) {
        return y;
    }
    s32 here = -1;
    for (s32 i = 0; i < s_View.roomCount; i++) {
        here = s_View.rooms[i].here != 0 ? i : here;
    }
    if (here < 0) {
        return y;
    }
    bool isKept[PORT_AREA_VIEW_ROOMS] = {};
    for (s32 i = 0; i < s_View.roomCount; i++) {
        isKept[i] = abs(s_View.rooms[i].x - s_View.rooms[here].x) <= 1 && abs(s_View.rooms[i].y - s_View.rooms[here].y) <= 1;
    }
    for (s32 i = 0; i < s_View.linkCount; i++) {
        const PortAreaViewLink& link = s_View.links[i];
        if (link.b >= 0 && (link.a == here || link.b == here)) {
            isKept[link.a] = isKept[link.b] = true;
        }
    }
    s32 left = 1000, top = 1000, right = -1000, bottom = -1000;
    for (s32 i = 0; i < s_View.roomCount; i++) {
        if (isKept[i]) {
            left = std::min(left, static_cast<s32>(s_View.rooms[i].x));
            right = std::max(right, static_cast<s32>(s_View.rooms[i].x));
            top = std::min(top, static_cast<s32>(s_View.rooms[i].y));
            bottom = std::max(bottom, static_cast<s32>(s_View.rooms[i].y));
        }
    }
    TextStyle style;
    style.size = 28.0f;
    style.color = INK;
    style.maxWidth = width - 2.0f * PADDING;
    const f32 nameHeight = Canvas::Measure(place, style).y + 8.0f;
    const f32 columns = static_cast<f32>(right - left + 1), rows = static_cast<f32>(bottom - top + 1);
    const f32 cell = std::min({(width - 2.0f * PADDING) / columns, 420.0f / rows, 120.0f});
    const f32 height = 2.0f * PADDING + nameHeight + cell * rows;
    if (y + height > lowest) {
        return y;
    }
    canvas.window(x, y, width, height);
    canvas.text(x + PADDING, y + PADDING, place, style);
    const f32 mapX = x + (width - cell * columns) * 0.5f, mapY = y + PADDING + nameHeight, tile = cell * 0.7f;
    const auto toMiddle = [&](const PortAreaViewRoom& room) {
        return Point{mapX + (static_cast<f32>(room.x - left) + 0.5f) * cell, mapY + (static_cast<f32>(room.y - top) + 0.5f) * cell};
    };
    for (s32 i = 0; i < s_View.linkCount; i++) {
        const PortAreaViewLink& link = s_View.links[i];
        if (link.b >= 0 && isKept[link.a] && isKept[link.b]) {
            canvas.line(toMiddle(s_View.rooms[link.a]), toMiddle(s_View.rooms[link.b]), link.taken != 0 ? 5.0f : 2.0f,
                        link.taken != 0 ? INK : FAINT);
        }
    }
    for (s32 i = 0; i < s_View.roomCount; i++) {
        const PortAreaViewRoom& room = s_View.rooms[i];
        if (!isKept[i]) {
            continue;
        }
        const Point middle = toMiddle(room);
        // The rooms carry no numbers: this game gives them names, and that of Mario's room stands above.
        const Color color = room.here != 0 ? 0xffe890ff : room.visited != 0 ? 0xfaf8f0ff : 0xd8d8d0ff;
        canvas.box(middle.x - tile * 0.5f, middle.y - tile * 0.5f, tile, tile, tile * 0.2f, color, INK, 2.0f);
        // Only for who has the Star Piece tracker on: nothing is given away that the game doesn't tell.
        if (room.pieces > 0 && portGameplus("collectible_tracker") != 0) {
            canvas.icon(middle.x + tile * 0.5f - 4.0f, middle.y - tile * 0.5f + 4.0f, 30.0f, "ITEM_USE_STARPIECE");
        }
    }
    return y + height + MARGIN;
}

/** A card that fits its heading and its text, `y` its top. Returns where the next one can stand. */
f32 DrawCard(Canvas& canvas, f32 x, f32 y, f32 width, f32 bottom, const std::u16string& heading, const std::u16string& text) {
    TextStyle style;
    style.size = 28.0f;
    style.color = INK;
    style.maxWidth = width - 2.0f * PADDING;
    TextStyle small = style;
    small.size = 24.0f;
    small.color = FAINT;
    const f32 headingHeight = heading.empty() ? 0.0f : Canvas::Measure(heading, small).y + 6.0f;
    const f32 height = 2.0f * PADDING + headingHeight + Canvas::Measure(text, style).y;
    if (y + height > bottom) {
        return y;  // no room
    }
    canvas.window(x, y, width, height);
    if (!heading.empty()) {
        canvas.text(x + PADDING, y + PADDING, heading, small);
    }
    canvas.text(x + PADDING, y + PADDING + headingHeight, text, style);
    return y + height + MARGIN;
}

/** The place, its map, the Trouble taken and the purse, above `bottom`. */
void DrawPlace(Canvas& canvas, f32 x, f32 width, f32 bottom) {
    f32 y = TOP;
    const std::u16string place = explore_aids::GetRoomName(pouch::g_PouchData->mapName.c_str());
    const f32 below = DrawAreaMap(canvas, x, y, width, bottom, place);
    if (below == y && !place.empty()) {
        y = DrawCard(canvas, x, y, width, bottom, u"", place);
    } else {
        y = below;
    }
    const s32 trouble = pouch::g_Switch->getGsw("GSW_IRI_NUM");
    if (trouble > 0) {
        char client[32], contents[32];
        snprintf(client, sizeof(client), "irai_client_%02d", static_cast<int>(trouble));
        snprintf(contents, sizeof(contents), "irai_contents_%02d", static_cast<int>(trouble));
        y = DrawCard(canvas, x, y, width, bottom, GetText("SIDE_BARS_TROUBLE"), GetGameText(client) + u"\n" + GetGameText(contents));
    }
    const std::u16string bag = GetText("SIDE_BARS_COINS") + u": " + ToText(pouch::g_PouchData->coin) + u"\n" +
                               GetText("SIDE_BARS_STAR_PIECES") + u": " + ToText(pouch::g_PouchData->starPiece);
    DrawCard(canvas, x, y, width, bottom, u"", bag);
}

/**
 * The tracker in the corner that was picked: rows of the status bar under the bar's own, or over the picture's foot, there while the bar
 * is (Paper Cut's portCollectTrackerFrame).
 */
Painter s_Tracker([](Canvas& canvas) {
    const int corner = portGameplus("collectible_tracker");  // 1 to 4: top left, top right, bottom left, bottom right
    if (corner == 0 || portSettingsIsOpen() != 0 || !IsInGame() || IsInBattle() || pouch::g_PouchData == nullptr || pouch::g_Switch == nullptr) {
        return;
    }
    const f32 away = 1.0f - std::clamp(ui::hud::g_StatusWork.slidePos, 0.0f, 1.0f);  // (out with the bar)
    const Counted& counted = CountCollected(s_TrackerScope.Get() + SCOPE_ROOM);
    std::vector<Row> rows;
    std::copy_if(counted.left.begin(), counted.left.end(), std::back_inserter(rows), [](const Row& row) { return strcmp(row.icon, COOKBOOK) != 0; });
    rows.insert(rows.end(), counted.right.begin(), counted.right.end());
    if (away >= 1.0f || rows.empty()) {
        return;
    }
    const f32 width = 290.0f, height = GetRowHeight(width), room = height * static_cast<f32>(rows.size());
    const f32 x = corner == 1 || corner == 3 ? 30.0f : WIDTH - 30.0f - width;
    const f32 top = corner <= 2 ? 200.0f - away * (200.0f + room) : HEIGHT - 30.0f - room + away * (30.0f + room);
    for (size_t i = 0; i < rows.size(); i++) {
        DrawRow(canvas, x, top + height * static_cast<f32>(i), width, rows[i]);
    }
});

pce::features::EachFrame s_Frame([] {
    pce::gfx::SetBlurredBars(s_IsBlurred.IsOn());
    static std::string s_Shown;
    Canvas canvas;
    const f32 side = floorf(pce::gfx::GetSideWidth() * HEIGHT);
    // On a phone the cards keep clear of the notch and the round corners, which lie in the bars.
    f32 taken = 0.0f;
    pce::paper_cut::TouchScreen screen;
    if (pce::paper_cut::GetTouchScreen(&screen) && screen.layout.picH > 0.0f) {
        taken = ceilf(std::max(screen.safe[0], screen.safe[2]) / screen.layout.picH * HEIGHT);
    }
    if ((s_HasInfo.IsOn() || s_Counters.IsOn()) && side - taken >= NARROWEST && IsInGame() &&
        !pce::paper_cut::AreTouchControlsShown() &&  // (the bars are the controls' then)
        pouch::g_PouchData != nullptr && pouch::g_Switch != nullptr) {
        const f32 width = std::min(side - taken - 2.0f * MARGIN, 420.0f);
        const f32 leftX = side - MARGIN - width;
        const f32 party = s_HasInfo.IsOn() ? DrawParty(canvas, leftX, width) : TOP;
        f32 bottom = HEIGHT - MARGIN;
        if (s_Counters.IsOn()) {
            const Counted& counted = CountCollected(s_Counters.Get());
            DrawCounters(canvas, counted.left, leftX, width, party + MARGIN);
            bottom = DrawCounters(canvas, counted.right, side + MARGIN, width, s_HasInfo.IsOn() ? 400.0f : TOP) - MARGIN;
        }
        if (s_HasInfo.IsOn()) {
            DrawPlace(canvas, side + MARGIN, width, bottom);
        }
    }
    // The size of the bars counts too: the drawing is made for it.
    const std::string now = canvas.describe();
    const std::string key = now.empty() ? now : now + std::to_string(static_cast<int>(side));
    if (key == s_Shown) {
        return;
    }
    pce::gfx::Picture picture;
    if (!now.empty() && !canvas.draw(&picture, 2.0f * side, HEIGHT)) {
        return;
    }
    s_Shown = key;
    pce::gfx::SetSideDrawing(std::move(picture));
});

}  // namespace
