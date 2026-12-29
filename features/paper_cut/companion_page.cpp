// The page on the second screen (companion.h), Paper Cut's dashboard (docs/SECOND_SCREEN_MENU.md, "The dashboard") with this game's own
// things: its window, letters, faces, icons, gauge, hand, its world map and the Tattle Log's pictures. The same parts in the same
// places: on the field the area's map or the world's, the party's numbers, the tabs Party, Items and Badges, the story's next step and
// the Start menu's pages; in a battle the foes, whose turn comes and the Tattle Log's words.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include "companion.h"
#include "encore/open_world.h"
#include "explore_aids/ways.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "game_pictures.h"
#include "mode_kit/story.h"
#include "port/companion.h"
#include "port/companion_menu.h"
#include "port/tr.h"
#include "pouch/gsw_event.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "ui/hud/monosiri.h"
#include "ui/hud/win_model.h"
#include "wld/btl/battle.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/fld/data/ui_data.h"

namespace pce {
namespace companion {
namespace {

using namespace hud;

enum What { NOTHING, TAB, MAP, PARTNER, ITEM, TARGET, BADGE, JOURNAL, TATTLE, SETTINGS, MENU, ENEMY };
enum Tab { TAB_PARTY, TAB_ITEMS, TAB_BADGES, TAB_COUNT };

struct Hit {
    f32 x, y, width, height;
    What what;
    int value;
};
std::vector<Hit> s_Hits;  // of the page as it was drawn last

int s_Tab = TAB_PARTY, s_Cursor = 0;
bool s_IsWorld = false;     // the world's map in place of the area's
int s_Item = -1;            // chosen: whom it is for comes next
int s_Target = 0;
bool s_IsOnFoot = false;    // the hand is on the row along the page's foot
int s_Foot = 0;
int s_Columns = 1;          // of the tab, as drawn
int s_Enemy = 0, s_EnemyColumns = 1;
PortCompanionSnapshot s_Now;

// The page's parts: two columns of one width.
const f32 LEFT = 12.0f, RIGHT = 628.0f, COLUMN = 600.0f, WHOLE = 1216.0f;
const f32 TOP = 8.0f, TOP_HEIGHT = 70.0f, MAIN = 84.0f;
const f32 MAP_HEIGHT = 764.0f, VIEWS = 856.0f, VIEW_HEIGHT = 74.0f;
const f32 VALUES_HEIGHT = 352.0f, TABS = 444.0f, TAB_HEIGHT = 74.0f, CONTENT = 524.0f, CONTENT_HEIGHT = 406.0f;
const f32 FOOT = 942.0f, FOOT_HEIGHT = 128.0f;
const Color CHOSEN = 0xffd870ff, FAINT = 0x6a6060ff, UNSEEN = 0xb8b0a8ff;

std::u16string Tr(const char* english) { return features::ToWide(portTrGame(english)); }
std::u16string Wide(const char* text) { return features::ToWide(text); }

/** One line, its letters smaller where it doesn't fit. */
void Line(Canvas& canvas, f32 x, f32 y, f32 room, f32 size, const std::u16string& text, Align align = ALIGN_LEFT, Color color = INK) {
    TextStyle style;
    style.size = size;
    style.color = color;
    style.align = align;
    style.size *= std::min(room / std::max(Canvas::Measure(text, style).x, 1.0f), 1.0f);
    canvas.text(x, y + (size - style.size) * 0.5f, text, style);
}

void Touchable(f32 x, f32 y, f32 width, f32 height, What what, int value = 0) { s_Hits.push_back({x, y, width, height, what, value}); }

void Hand(Canvas& canvas, f32 x, f32 y) { canvas.picture(x - 66.0f, y - 30.0f, 66.0f, 60.0f, "cmn/Cursor_Finger1/Cursor_Finger1"); }

/** A key: a window of the game, coloured while it is the chosen one. */
void Key(Canvas& canvas, f32 x, f32 y, f32 width, f32 height, const std::u16string& text, bool isChosen, What what, int value = 0) {
    canvas.window(x, y, width, height, isChosen ? CHOSEN : WHITE);
    Line(canvas, x + width * 0.5f, y + height * 0.5f - 24.0f, width - 40.0f, 38.0f, text, ALIGN_CENTER);
    Touchable(x, y, width, height, what, value);
}

std::string GetFace(int partner) {
    // Mario, the partners by their numbers, then the Yoshi's other colours.
    const s32 color = partner == pouch::PARTY_YOSHI ? pouch::g_PouchData->party[partner].color : 0;
    char name[40];
    snprintf(name, sizeof(name), partner == 0 ? "cmn/Unit_Status/Icon_Hp.%d" : "cmn/Unit_Status/Icon_Hp.%02d", static_cast<int>(color > 0 && color < 7 ? 7 + color : partner));
    return name;
}
void Face(Canvas& canvas, f32 middleX, f32 middleY, f32 size, int partner, Color tint = WHITE) {
    canvas.picture(middleX - size * 0.5f, middleY - size * 0.5f, size, size, GetFace(partner), tint);
}

int GetPartnerOut() {
    for (int i = 0; i < s_Now.memberCount; i++) {
        if (s_Now.members[i].out > 0) {
            return s_Now.members[i].id;
        }
    }
    return 0;
}

// ---------------------------------------------------------------------------------------------------------------------
// The numbers
// ---------------------------------------------------------------------------------------------------------------------

f32 Share(int now, int most) { return most > 0 ? std::clamp(static_cast<f32>(now) / static_cast<f32>(most), 0.0f, 1.0f) : 0.0f; }

std::u16string Of(int now, int most) { return ToText(now) + u"/" + ToText(most); }

void DrawValues(Canvas& canvas) {
    canvas.window(RIGHT, MAIN, COLUMN, VALUES_HEIGHT);
    struct Row {
        std::string picture;
        int now, most;
    };
    std::vector<Row> rows;
    rows.push_back({GetFace(0), s_Now.members[0].hp, s_Now.members[0].maxHp});
    const int partner = GetPartnerOut();
    for (int i = 1; i < s_Now.memberCount; i++) {
        if (s_Now.members[i].id == partner) {
            rows.push_back({GetFace(partner), s_Now.members[i].hp, s_Now.members[i].maxHp});
        }
    }
    rows.push_back({"cmn/Unit_Status/Status_Base_Fp@0,0,110,110", s_Now.fp, s_Now.maxFp});
    if (s_Now.maxSp > 0) {
        rows.push_back({"cmn/Info_Status/Status_Sp.1", s_Now.sp, s_Now.maxSp});
    }
    const f32 pitch = (VALUES_HEIGHT - 36.0f) / static_cast<f32>(rows.size()), wide = 330.0f;
    for (size_t i = 0; i < rows.size(); i++) {
        const Row& row = rows[i];
        const f32 y = MAIN + 18.0f + pitch * (static_cast<f32>(i) + 0.5f), x = RIGHT + 26.0f;
        canvas.picture(x, y - 36.0f, 72.0f, 72.0f, row.picture);
        // (the Star Power is counted in hundredths of a star)
        const bool isPower = s_Now.maxSp > 0 && i + 1 == rows.size();
        char power[32];
        snprintf(power, sizeof(power), "%.2f/%d", static_cast<double>(row.now) / 100.0, row.most / 100);
        Line(canvas, x + wide, y - 38.0f, wide - 90.0f, 40.0f, isPower ? Wide(power) : Of(row.now, row.most), ALIGN_RIGHT);
        canvas.gauge(x + 88.0f, y + 10.0f, wide - 88.0f, 18.0f, Share(row.now, row.most));
    }
    const f32 x = RIGHT + 388.0f, room = COLUMN - 388.0f - 24.0f;
    const auto side = [&](f32 y, const char* icon, const std::u16string& text) {
        if (strchr(icon, '/') != nullptr) {
            canvas.picture(x + 2.0f, y - 22.0f, 44.0f, 44.0f, icon);
        } else {
            canvas.icon(x + 24.0f, y, 50.0f, icon);
        }
        Line(canvas, x + 58.0f, y - 24.0f, room - 58.0f, 38.0f, text);
    };
    char level[64];
    snprintf(level, sizeof(level), portTrGame("Level %d"), static_cast<int>(s_Now.level));
    Line(canvas, x, MAIN + 22.0f, room, 38.0f, features::ToWide(level));
    Line(canvas, x, MAIN + 78.0f, room, 38.0f, u"BP " + Of(s_Now.maxBp - s_Now.bp, s_Now.maxBp));
    side(MAIN + 162.0f, "menu/MainMenu_MAR/Common_StarPoint_S", ToText(s_Now.starPoints) + u"/100");
    side(MAIN + 226.0f, "ICON_ID_ITEM_COIN", ToText(s_Now.coins));
    side(MAIN + 290.0f, "ITEM_USE_STARPIECE", ToText(s_Now.starPieces));
}

// ---------------------------------------------------------------------------------------------------------------------
// The maps
// ---------------------------------------------------------------------------------------------------------------------

void DrawAreaMap(Canvas& canvas, f32 x, f32 y, f32 width, f32 height) {
    const PortAreaView& view = s_Now.areaMap;
    if (view.roomCount == 0) {
        Line(canvas, x + width * 0.5f, y + height * 0.5f - 20.0f, width, 36.0f, Tr("This place has no map."), ALIGN_CENTER);
        return;
    }
    int left = 9999, top = 9999, right = -9999, bottom = -9999;
    for (int i = 0; i < view.roomCount; i++) {
        left = std::min(left, view.rooms[i].x);
        right = std::max(right, view.rooms[i].x);
        top = std::min(top, view.rooms[i].y);
        bottom = std::max(bottom, view.rooms[i].y);
    }
    // (the ways out of the area go beyond the rooms at the edges)
    const f32 columns = static_cast<f32>(right - left + 1), rows = static_cast<f32>(bottom - top + 1);
    const f32 cell = std::min({width / (columns + 0.4f), height / (rows + 0.4f), 240.0f}), tile = cell * 0.66f;
    const f32 fromX = x + (width - cell * columns) * 0.5f, fromY = y + (height - cell * rows) * 0.5f;
    const auto middle = [&](const PortAreaViewRoom& room) {
        return Point{fromX + (static_cast<f32>(room.x - left) + 0.5f) * cell, fromY + (static_cast<f32>(room.y - top) + 0.5f) * cell};
    };
    for (int i = 0; i < view.linkCount; i++) {
        const PortAreaViewLink& link = view.links[i];
        if (link.a < 0 || link.a >= view.roomCount) {
            continue;
        }
        const Point from = middle(view.rooms[link.a]);
        const bool isIn = link.b >= 0 && link.b < view.roomCount;
        // 1 is north, on clockwise to 8, north-west; 0 is a door or a pipe: to the east.
        const f32 turn = static_cast<f32>(link.dir > 0 ? link.dir - 1 : 2) * 0.785398f;
        const Point to = isIn ? middle(view.rooms[link.b]) : Point{from.x + sinf(turn) * cell * 0.58f, from.y - cosf(turn) * cell * 0.58f};
        const Color color = link.taken != 0 ? INK : UNSEEN;
        canvas.line(from, to, link.taken != 0 ? 7.0f : 4.0f, color);
        if (!isIn) {
            const f32 size = std::clamp(cell * 0.09f, 8.0f, 18.0f);
            const f32 sx = sinf(turn) * size, sy = -cosf(turn) * size;
            canvas.polygon({{to.x + sx, to.y + sy}, {to.x - sy, to.y + sx}, {to.x + sy, to.y - sx}}, color);
        }
    }
    for (int i = 0; i < view.roomCount; i++) {
        const PortAreaViewRoom& room = view.rooms[i];
        const Point at = middle(room);
        const Color color = room.here != 0 ? CHOSEN : room.visited != 0 ? 0xfaf8f0ff : 0xd0c8bcff;
        canvas.box(at.x - tile * 0.5f, at.y - tile * 0.5f, tile, tile, std::min(tile * 0.2f, 9.0f), color, room.visited != 0 ? INK : UNSEEN, 3.0f);
        if (room.here == 0 && room.visited == 0 && tile >= 30.0f) {
            Line(canvas, at.x, at.y - tile * 0.28f, tile, tile * 0.5f, u"?", ALIGN_CENTER, FAINT);
        }
        if (room.here != 0) {
            Face(canvas, at.x, at.y, std::min(tile * 1.05f, 96.0f), 0);
        }
    }
}

/** The Journal's map of the world: what is coloured of it, the story's next place and Mario. */
void DrawWorldMap(Canvas& canvas, f32 x, f32 y, f32 width, f32 height) {
    static std::map<std::string, Point> s_Places;  // of the layout's parts, from the middle of the map, y up
    if (s_Places.empty() && !paper_cut::GetLayoutPlaces("menu/Map_World", &s_Places)) {
        return;
    }
    const f32 SHOWN = 0.7f;  // of the pictures' pixels in the layout's places
    const f32 mapWidth = 3840.0f * SHOWN, mapHeight = 2160.0f * SHOWN;
    const f32 scale = std::min(width / mapWidth, height / mapHeight);
    const Point middle = {x + width * 0.5f, y + height * 0.5f};
    const auto part = [&](const char* name, f32 w, f32 h) {
        const auto at = s_Places.find(name);
        if (at != s_Places.end()) {
            w *= SHOWN * scale;
            h *= SHOWN * scale;
            canvas.picture(middle.x + at->second.x * scale - w * 0.5f, middle.y - at->second.y * scale - h * 0.5f, w, h, std::string("menu/Map_World/") + name);
        }
    };
    part("WorldMap", 3840.0f, 2160.0f);
    part("WorldMap_gor", 910.0f, 1000.0f);
    // A chapter's part is coloured once its Crystal Star is on the map (winLogMapInit).
    static const struct {
        const char* event;
        const char* name;
        f32 width, height;
    } PARTS[] = {{"STG0_15", "WorldMap_gon", 1650.0f, 1310.0f}, {"STG1_30", "WorldMap_mri", 850.0f, 1090.0f}, {"STG2_40", "WorldMap_tou", 1370.0f, 790.0f},
                 {"STG3_50", "WorldMap_jin", 1870.0f, 1000.0f}, {"STG4_30", "WorldMap_dou", 2000.0f, 860.0f}, {"STG5_60", "WorldMap_pik2", 2320.0f, 1390.0f},
                 {"STG6_70", "WorldMap_aji", 1880.0f, 1370.0f}};
    const s32 now = pouch::GetGswEventNo(pouch::g_PouchData->gswEvent, 0);
    for (const auto& one : PARTS) {
        if (pce_IsOpenWorld() ? pce::modes::HasReached(one.event) : now >= pouch::GetGswEventNo(one.event, 0)) {
            part(one.name, one.width, one.height);
        }
    }
    s32 area = ::wld::fld::data::GetCurrentAreaIndex();
    const ::wld::fld::data::UIMapData* const place = ::wld::fld::data::GetUIMapPlace(area == ::wld::fld::data::AREA_NUM ? 0 : area);
    const auto at = place != nullptr && place->locator != nullptr ? s_Places.find(place->locator) : s_Places.end();
    if (at != s_Places.end()) {
        Face(canvas, middle.x + at->second.x * scale, middle.y - at->second.y * scale - 14.0f, 60.0f, 0);
    }
}

void DrawMap(Canvas& canvas) {
    canvas.window(LEFT, MAIN, COLUMN, MAP_HEIGHT);
    const std::u16string room = explore_aids::GetRoomName(s_Now.map);
    Line(canvas, LEFT + COLUMN * 0.5f, MAIN + 20.0f, COLUMN - 60.0f, 40.0f, room.empty() || s_IsWorld ? Wide(s_Now.area) : room, ALIGN_CENTER);
    const f32 x = LEFT + 26.0f, y = MAIN + 78.0f, width = COLUMN - 52.0f, height = MAP_HEIGHT - 78.0f - 88.0f;
    if (s_IsWorld) {
        DrawWorldMap(canvas, x, y, width, height);
    } else {
        DrawAreaMap(canvas, x, y, width, height);
    }
    // What is left to find in this room, for who may see it (the count is Paper Cut's: 0 of 0 where nobody may).
    std::u16string found;
    if (s_Now.piecesTotal > 0) {
        found += Wide(s_Now.pieceName) + u" " + Of(s_Now.pieces, s_Now.piecesTotal);
    }
    if (s_Now.spritesTotal > 0) {
        found += (found.empty() ? u"" : u"   ") + Wide(s_Now.spriteName) + u" " + Of(s_Now.sprites, s_Now.spritesTotal);
    }
    Line(canvas, LEFT + COLUMN * 0.5f, MAIN + MAP_HEIGHT - 76.0f, COLUMN - 60.0f, 34.0f, found, ALIGN_CENTER, FAINT);
    const f32 half = COLUMN * 0.5f - 6.0f;
    Key(canvas, LEFT, VIEWS, half, VIEW_HEIGHT, s_IsWorld ? Tr("{Z} This area") : Tr("This area"), !s_IsWorld, MAP, 0);
    Key(canvas, LEFT + half + 12.0f, VIEWS, half, VIEW_HEIGHT, s_IsWorld ? Tr("World") : Tr("{Z} World"), s_IsWorld, MAP, 1);
}

// ---------------------------------------------------------------------------------------------------------------------
// The tabs
// ---------------------------------------------------------------------------------------------------------------------

/** The squares of a tab, as large as their number lets them be. */
struct Grid {
    f32 cell = 0.0f, x = 0.0f;
    static constexpr f32 HEIGHT = 262.0f;

    explicit Grid(int count) {
        const f32 across = COLUMN - 44.0f;
        for (int columns = 1; columns <= 7; columns++) {
            const int rows = std::max((count + columns - 1) / columns, 1);
            const f32 size = std::min({across / static_cast<f32>(columns), HEIGHT / static_cast<f32>(rows), 160.0f});
            if (size > cell + 1.0f) {
                cell = size;
                s_Columns = columns;
            }
        }
        s_Columns = std::clamp(s_Columns, 1, std::max(count, 1));
        x = RIGHT + 22.0f + (across - cell * static_cast<f32>(s_Columns)) * 0.5f;
    }
    Point at(int i) const {
        return {x + (static_cast<f32>(i % s_Columns) + 0.5f) * cell, CONTENT + 18.0f + (static_cast<f32>(i / s_Columns) + 0.5f) * cell};
    }
};

int GetCount() { return s_Tab == TAB_PARTY ? s_Now.memberCount - 1 : s_Tab == TAB_ITEMS ? s_Now.itemCount : s_Now.badgeCount; }

const char* GetItemOf(int slot) { return pouch::g_PouchData->haveItems[slot].c_str(); }

void DrawTab(Canvas& canvas) {
    canvas.window(RIGHT, CONTENT, COLUMN, CONTENT_HEIGHT);
    const int count = GetCount();
    if (count <= 0) {
        Line(canvas, RIGHT + COLUMN * 0.5f, CONTENT + 160.0f, COLUMN - 60.0f, 38.0f,
             Tr(s_Tab == TAB_PARTY ? "No partners yet." : s_Tab == TAB_ITEMS ? "No items." : "No badges worn."), ALIGN_CENTER);
        return;
    }
    s_Cursor = std::clamp(s_Cursor, 0, count - 1);
    const Grid grid(count);
    for (int i = 0; i < count; i++) {
        const Point at = grid.at(i);
        if (s_Tab == TAB_PARTY) {
            const PortCompanionMember& member = s_Now.members[i + 1];
            Face(canvas, at.x, at.y, grid.cell * (member.out > 0 ? 0.94f : 0.76f), member.id, member.out < 0 ? 0x80808090u : WHITE);
        } else if (s_Tab == TAB_ITEMS) {
            canvas.icon(at.x, at.y, grid.cell * 0.82f, GetItemOf(s_Now.items[i].id), s_Now.items[i].usable != 0 ? WHITE : 0xa0a0a090u);
        } else {
            canvas.icon(at.x, at.y, grid.cell * 0.82f, pouch::g_PouchData->equipBadges[s_Now.badges[i].id].c_str());
            if (s_Now.badges[i].count > 1) {
                Line(canvas, at.x + grid.cell * 0.42f, at.y + grid.cell * 0.05f, grid.cell * 0.5f, grid.cell * 0.36f, u"×" + ToText(s_Now.badges[i].count), ALIGN_RIGHT);
            }
        }
        Touchable(at.x - grid.cell * 0.5f, at.y - grid.cell * 0.5f, grid.cell, grid.cell, s_Tab == TAB_PARTY ? PARTNER : s_Tab == TAB_ITEMS ? ITEM : BADGE, i);
    }
    if (!s_IsOnFoot && s_Item < 0) {
        const Point at = grid.at(s_Cursor);
        Hand(canvas, at.x - grid.cell * 0.18f, at.y);
    }
    const f32 x = RIGHT + 30.0f, y = CONTENT + 18.0f + Grid::HEIGHT, room = COLUMN - 60.0f;
    std::u16string name, help;
    if (s_Tab == TAB_PARTY) {
        const PortCompanionMember& member = s_Now.members[s_Cursor + 1];
        name = Wide(member.name) + u"  " + Of(member.hp, member.maxHp);
        help = member.out > 0 ? Tr("With Mario now.") : member.out < 0 ? std::u16string() : Tr("{A} Switch partner");
    } else if (s_Tab == TAB_ITEMS) {
        name = Wide(s_Now.items[s_Cursor].name);
        help = s_Now.items[s_Cursor].usable != 0 ? Tr("{A} Use") : std::u16string();
    } else {
        name = Wide(s_Now.badges[s_Cursor].name) + u"  " + ToText(s_Now.badges[s_Cursor].bp) + u" BP";
        help = Tr("{A} Take off");
    }
    Line(canvas, x, y + 4.0f, room, 42.0f, name);
    if (s_Item < 0) {
        Line(canvas, x, y + 58.0f, room, 36.0f, help);
        return;
    }
    // Whom the item is for: Mario, or the partner with him.
    Line(canvas, x, y + 60.0f, 210.0f, 36.0f, Tr("Use on:"));
    const int partner = GetPartnerOut();
    s_Target = partner != 0 ? s_Target : 0;
    for (int i = 0; i < (partner != 0 ? 2 : 1); i++) {
        const f32 at = x + 280.0f + static_cast<f32>(i) * 140.0f;
        Face(canvas, at, y + 74.0f, 86.0f, i == 0 ? 0 : partner);
        Touchable(at - 56.0f, y + 26.0f, 112.0f, 92.0f, TARGET, i);
        if (i == s_Target) {
            Hand(canvas, at - 26.0f, y + 74.0f);
        }
    }
}

const What FOOT_KEYS[] = {JOURNAL, TATTLE, SETTINGS, MENU};
const int FOOT_COUNT = 4;

void DrawField(Canvas& canvas) {
    canvas.window(LEFT, TOP, WHOLE, TOP_HEIGHT);
    Line(canvas, LEFT + 32.0f, TOP + 13.0f, WHOLE - 64.0f, 38.0f, Wide(s_Now.hint));
    DrawMap(canvas);
    DrawValues(canvas);
    const char* const names[TAB_COUNT] = {"Party", "Items", "Badges"};
    const f32 wide = (COLUMN - 96.0f) / 3.0f;
    Line(canvas, RIGHT + 4.0f, TABS + 12.0f, 44.0f, 42.0f, u"{L}", ALIGN_LEFT, WHITE);
    Line(canvas, RIGHT + COLUMN - 44.0f, TABS + 12.0f, 44.0f, 42.0f, u"{R}", ALIGN_LEFT, WHITE);
    for (int i = 0; i < TAB_COUNT; i++) {
        Key(canvas, RIGHT + 48.0f + static_cast<f32>(i) * wide, TABS, wide - 6.0f, TAB_HEIGHT, Tr(names[i]), i == s_Tab, TAB, i);
    }
    DrawTab(canvas);
    const std::u16string foot[FOOT_COUNT] = {u"{Y} " + Tr("Journal"), Tr("Tattle log"), Tr("Settings"), Tr("{X} Menu")};
    const f32 width = (WHOLE - 36.0f) / 4.0f;
    for (int i = 0; i < FOOT_COUNT; i++) {
        const f32 x = LEFT + static_cast<f32>(i) * (width + 12.0f);
        const bool isChosen = s_IsOnFoot && i == s_Foot;
        Key(canvas, x, FOOT, width, FOOT_HEIGHT, foot[i], isChosen, FOOT_KEYS[i]);
        if (isChosen) {
            Hand(canvas, x + 48.0f, FOOT + FOOT_HEIGHT * 0.5f);
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// The battle
// ---------------------------------------------------------------------------------------------------------------------

/** The number of the Tattle Log's picture of a unit, -1: it has none. */
int GetLogPicture(int unitId) {
    ::wld::btl::unit::BTLUNIT* const unit = ::wld::btl::g_BattleWork != nullptr ? ::wld::btl::g_BattleWork->getUnit(unitId) : nullptr;
    const ::ui::hud::MonosiriData* const data = unit != nullptr ? ::ui::hud::GetMonosiriData(unit->m_Kind.c_str()) : nullptr;
    return data != nullptr ? data->picture : -1;
}

void DrawEnemy(Canvas& canvas, const PortCompanionEnemy& enemy, int i, f32 x, f32 y, f32 width, f32 height) {
    canvas.window(x, y, width, height, enemy.acting != 0 ? CHOSEN : WHITE);
    const bool isWide = width > 400.0f;
    const f32 pictureHeight = isWide ? std::min(height - 40.0f, 180.0f) : std::min(height - 150.0f, 170.0f), pictureWidth = pictureHeight * 1.5f;
    const f32 textX = isWide ? x + pictureWidth + 40.0f : x + 26.0f, room = x + width - 26.0f - textX;
    f32 textY = isWide ? y + height * 0.5f - 74.0f : y + height - 138.0f;
    const int number = GetLogPicture(enemy.unitId);
    if (pictureHeight >= 48.0f && number >= 0) {
        // As in the log: nothing of a foe that nobody has tattled.
        canvas.picture(isWide ? x + 24.0f : x + (width - pictureWidth) * 0.5f, isWide ? y + (height - pictureHeight) * 0.5f : y + 16.0f, pictureWidth, pictureHeight,
                       enemy.known != 0 ? "icon/monosiri/" + std::to_string(number) : "menu/List_Enemy_Thumb/EnemyThumbnail_Unkown");
    }
    Line(canvas, textX, textY, room, 40.0f, Wide(enemy.name));
    textY += 52.0f;
    if (enemy.hpShown != 0) {
        canvas.gauge(textX, textY + 14.0f, room - 124.0f, 20.0f, Share(enemy.hp, enemy.maxHp));
        Line(canvas, textX + room, textY, 114.0f, 36.0f, Of(enemy.hp, enemy.maxHp), ALIGN_RIGHT);
    } else {
        Line(canvas, textX, textY, room, 36.0f, u"HP ?");
    }
    if (enemy.acting != 0 && isWide) {
        Line(canvas, textX, textY + 48.0f, room, 32.0f, Tr("Acting now"), ALIGN_LEFT, RED);
    }
    Touchable(x, y, width, height, ENEMY, i);
    if (i == s_Enemy) {
        Hand(canvas, x + 60.0f, y + height * 0.5f);
    }
}

void DrawBattle(Canvas& canvas) {
    canvas.window(LEFT, TOP, WHOLE, TOP_HEIGHT);
    if (s_Now.turn >= 1 && s_Now.orderCount > 0) {
        std::u16string order = Tr("Turn") + u" " + ToText(s_Now.turn) + u":";
        for (int i = 0; i < s_Now.orderCount; i++) {
            order += (i == 0 ? u" " : u", ") + Wide(s_Now.order[i]);
        }
        Line(canvas, LEFT + 32.0f, TOP + 13.0f, WHOLE - 64.0f, 38.0f, order);
    }
    const int count = s_Now.enemyCount;
    s_Enemy = std::clamp(s_Enemy, 0, std::max(count - 1, 0));
    const f32 foot = PAGE_HEIGHT - 10.0f;
    if (count > 0) {
        s_EnemyColumns = count <= 3 ? 1 : 2;
        const int rows = (count + s_EnemyColumns - 1) / s_EnemyColumns;
        const f32 width = s_EnemyColumns == 1 ? COLUMN : (COLUMN - 12.0f) * 0.5f;
        const f32 height = std::min((foot - MAIN - 12.0f * static_cast<f32>(rows - 1)) / static_cast<f32>(rows), 360.0f);
        for (int i = 0; i < count; i++) {
            DrawEnemy(canvas, s_Now.enemies[i], i, LEFT + static_cast<f32>(i % s_EnemyColumns) * (width + 12.0f),
                      MAIN + static_cast<f32>(i / s_EnemyColumns) * (height + 12.0f), width, height);
        }
    }
    DrawValues(canvas);
    canvas.window(RIGHT, TABS, COLUMN, foot - TABS);
    if (count > 0) {
        const PortCompanionEnemy& enemy = s_Now.enemies[s_Enemy];
        Line(canvas, RIGHT + 34.0f, TABS + 26.0f, COLUMN - 68.0f, 44.0f, Wide(enemy.name));
        TextStyle style;
        style.size = 36.0f;
        style.color = INK;
        style.maxWidth = COLUMN - 68.0f;
        const std::u16string words = enemy.text[0] != '\0' ? Wide(enemy.text) : Tr("Not tattled yet.");
        while (style.size > 20.0f && Canvas::Measure(words, style).y > foot - TABS - 110.0f) {
            style.size -= 2.0f;
        }
        canvas.text(RIGHT + 34.0f, TABS + 86.0f, words, style);
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// What a touch or a button does
// ---------------------------------------------------------------------------------------------------------------------

void Act(What what, int value) {
    switch (what) {
    case TAB:
        s_Tab = value;
        s_Cursor = 0;
        s_Item = -1;
        break;
    case MAP: s_IsWorld = value != 0; break;
    case PARTNER:
        s_Cursor = value;
        if (value + 1 < s_Now.memberCount && s_Now.members[value + 1].out == 0) {
            Ask(WISH_PARTNER, s_Now.members[value + 1].id);
        }
        break;
    case ITEM:
        s_Cursor = value;
        s_Item = value < s_Now.itemCount && s_Now.items[value].usable != 0 ? s_Now.items[value].id : -1;
        s_Target = 0;
        break;
    case TARGET:
        if (s_Item >= 0) {
            Ask(WISH_ITEM, s_Item, value);
        }
        s_Item = -1;
        break;
    case BADGE: {
        if (s_Cursor != value) {
            s_Cursor = value;  // (the first touch chooses it, the second takes it off)
            break;
        }
        const int slot = value < s_Now.badgeCount ? s_Now.badges[value].id : -1;
        if (slot >= 0) {
            Ask(WISH_BADGE, slot);
        }
        break;
    }
    case JOURNAL: Ask(WISH_MENU, ::ui::hud::WIN_MENU_LOG); break;
    case TATTLE: Ask(WISH_MENU, ::ui::hud::WIN_MENU_LOG, 1); break;
    case SETTINGS: Ask(WISH_MENU, ::ui::hud::WIN_MENU_SETTING); break;
    case MENU: Ask(WISH_MENU, -1); break;
    case ENEMY: s_Enemy = value; break;
    default: break;
    }
}

void PressInTab(int button) {
    const int count = GetCount();
    if (s_Item >= 0) {
        if (button == PORT_COMPANION_BUTTON_LEFT || button == PORT_COMPANION_BUTTON_RIGHT) {
            s_Target = GetPartnerOut() != 0 ? 1 - s_Target : 0;
        } else if (button == PORT_COMPANION_BUTTON_A) {
            Act(TARGET, s_Target);
        }
        return;
    }
    switch (button) {
    case PORT_COMPANION_BUTTON_LEFT: s_Cursor -= s_Cursor > 0 ? 1 : 0; break;
    case PORT_COMPANION_BUTTON_RIGHT: s_Cursor += s_Cursor + 1 < count ? 1 : 0; break;
    case PORT_COMPANION_BUTTON_UP: s_Cursor -= s_Cursor >= s_Columns ? s_Columns : 0; break;
    case PORT_COMPANION_BUTTON_DOWN:
        s_IsOnFoot = s_Cursor + s_Columns >= count;
        s_Cursor += s_IsOnFoot ? 0 : s_Columns;
        break;
    case PORT_COMPANION_BUTTON_A:
        if (count > 0) {
            Act(s_Tab == TAB_PARTY ? PARTNER : s_Tab == TAB_ITEMS ? ITEM : BADGE, s_Cursor);
        }
        break;
    default: break;
    }
}

}  // namespace

void DrawPage(Canvas& canvas) {
    portCompanionCopy(&s_Now);
    s_Hits.clear();
    const bool isBlack = portCompanionBlackBackground() != 0;
    canvas.box(-20.0f, -20.0f, PAGE_WIDTH + 40.0f, PAGE_HEIGHT + 40.0f, 0.0f, isBlack ? 0x000000ff : 0x3a2468ff);
    if (s_Now.scene == 0 || pouch::g_PouchData == nullptr || pouch::g_Switch == nullptr) {
        return;
    }
    if (s_Now.scene == 2) {
        s_Item = -1;
        DrawBattle(canvas);
    } else {
        DrawField(canvas);
    }
}

void TouchPage(f32 x, f32 y) {
    for (auto hit = s_Hits.rbegin(); hit != s_Hits.rend(); ++hit) {
        if (x >= hit->x && x < hit->x + hit->width && y >= hit->y && y < hit->y + hit->height) {
            const Hit found = *hit;
            fprintf(stderr, "[companion] touch at %.0f, %.0f: %d (%d)\n", static_cast<double>(x), static_cast<double>(y), found.what, found.value);
            s_IsOnFoot = false;
            Act(found.what, found.value);
            return;
        }
    }
}

void PressPage(int button) {
    if (s_Now.scene == 2) {
        const int step = button == PORT_COMPANION_BUTTON_LEFT ? -1 : button == PORT_COMPANION_BUTTON_RIGHT ? 1
                       : button == PORT_COMPANION_BUTTON_UP ? -s_EnemyColumns : button == PORT_COMPANION_BUTTON_DOWN ? s_EnemyColumns : 0;
        if (s_Enemy + step >= 0 && s_Enemy + step < s_Now.enemyCount) {
            s_Enemy += step;
        }
        return;
    }
    switch (button) {
    case PORT_COMPANION_BUTTON_L: Act(TAB, (s_Tab + 2) % TAB_COUNT); return;
    case PORT_COMPANION_BUTTON_R: Act(TAB, (s_Tab + 1) % TAB_COUNT); return;
    case PORT_COMPANION_BUTTON_Z: s_IsWorld = !s_IsWorld; return;
    case PORT_COMPANION_BUTTON_X: Act(MENU, 0); return;
    case PORT_COMPANION_BUTTON_Y: Act(JOURNAL, 0); return;
    case PORT_COMPANION_BUTTON_B: s_Item = -1; return;
    default: break;
    }
    if (!s_IsOnFoot) {
        PressInTab(button);
        return;
    }
    switch (button) {
    case PORT_COMPANION_BUTTON_LEFT: s_Foot -= s_Foot > 0 ? 1 : 0; break;
    case PORT_COMPANION_BUTTON_RIGHT: s_Foot += s_Foot + 1 < FOOT_COUNT ? 1 : 0; break;
    case PORT_COMPANION_BUTTON_UP: s_IsOnFoot = false; break;
    case PORT_COMPANION_BUTTON_A: Act(FOOT_KEYS[s_Foot], 0); break;
    default: break;
    }
}

}  // namespace companion
}  // namespace pce
