// The map of all rooms: the Journal's world map with every place open, from which the Practice page's warp goes to one of them. The warp itself, the reasons against it and
// the list of the rooms are Paper Cut's (features/paper_cut/world_practice.cpp).
#include "warps.h"

#include <math.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "explore_aids/ways.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "fs/elf_file.h"
#include "fs/manager.h"
#include "fs/memory.h"
#include "game_ui/sheets.h"
#include "gfx/lct/locator.h"
#include "msg/text_writer.h"
#include "paper_cut/text_tags.h"
#include "port/practice_more.h"
#include "port/speech.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "shared/places.h"
#include "shared/shared.h"
#include "snd/fade.h"
#include "snd/manager.h"
#include "snd/snd.h"
#include "tool_kit/tools.h"
#include "tool_kit/world.h"
#include "wld/fld/data/ui_data.h"
#include "wld/fld/maplink/manager.h"

namespace pce {
namespace warps {
namespace {

using features::GetText;
using features::ToWide;
using game_ui::ListPage;
using game_ui::ListRow;
using pouch::g_PouchData;

// ---------------------------------------------------------------------------------------------------------------------
// Rooms
// ---------------------------------------------------------------------------------------------------------------------

/** What is before the first '_' of a map's name. */
std::string GetArea(const std::string& map) { return map.substr(0, map.find('_')); }

std::u16string GetAreaText(const std::string& area) {
    const std::u16string own = shared::GetGameAreaName(area);
    if (!own.empty()) {
        return own;
    }
    const std::u16string* name = features::FindText(("WARPS_AREA_" + features::ToCapitals(area)).c_str());
    return name != nullptr ? *name : ToWide(area);
}

/** A room under its area's name: a place of its own by its name, another by its number. */
std::u16string GetRoomText(const std::string& map) {
    const std::u16string name = explore_aids::GetRoomNameInList(map);
    const std::u16string area = GetAreaText(GetArea(map));
    return name.empty() || name.compare(0, area.size(), area) == 0 ? ToWide(map.substr(std::min<size_t>(GetArea(map).size() + 1, map.size()))) : name;
}
std::u16string GetFullRoomText(const std::string& map) {
    const std::u16string room = GetRoomText(map);
    const std::u16string name = explore_aids::GetRoomNameInList(map);
    return room == name ? name : GetAreaText(GetArea(map)) + u" " + room;
}

std::vector<std::string> GetRooms(const std::string& area) {
    std::vector<std::string> rooms;
    for (const std::string& map : tools::GetMaps()) {
        if (GetArea(map) == area) {
            rooms.push_back(map);
        }
    }
    return rooms;
}
std::u16string GetRoomNumber(const std::string& area) { return ToWide(std::to_string(GetRooms(area).size())); }
std::u16string GetRoomCount(const std::string& area) { return GetText("WARPS_ROOM_COUNT", {GetRoomNumber(area)}); }
bool IsHere(const std::string& map) { return g_PouchData != nullptr && map == g_PouchData->mapName.c_str(); }

void GoTo(const std::string& map, const std::string& entrance) {
    game_ui::CloseAllLists();
    game_ui::CloseSheet();
    if (!portRoomWarpRequest(map.c_str(), entrance.empty() ? nullptr : entrance.c_str())) {
        tools::Notify(GetText("WARPS_FAILED"));
    }
}

/** A last question: the room that is left can't be gone back to where it was. */
void AskToGo(const std::string& map, const std::string& entrance) {
    ListPage page;
    page.title = [map] { return GetText("WARPS_ASK", {GetFullRoomText(map)}); };
    page.rows = [map, entrance] {
        return std::vector<ListRow>{{GetText("WARPS_YES"), u"", GetText("WARPS_GO_HELP"), [map, entrance] { GoTo(map, entrance); }},
                                    {GetText("WARPS_NO"), u"", u"", [] { game_ui::CloseList(); }}};
    };
    game_ui::OpenList(page);
}

/** A way in by its direction, as Paper Cut has it ("w_bero2": "West 2"); any other by its number in the room. */
std::u16string GetWayText(const std::string& entrance, size_t number) {
    const struct {
        const char *start, *name;
    } kinds[] = {{"w_bero", portTr("West")}, {"e_bero", portTr("East")}, {"n_bero", portTr("North")}, {"s_bero", portTr("South")}, {"dokan", portTr("Pipe")}};
    for (const auto& kind : kinds) {
        if (entrance.rfind(kind.start, 0) == 0) {
            const size_t rest = entrance.find_first_of("0123456789");
            return ToWide(std::string(kind.name) + (rest == std::string::npos ? "" : " " + entrance.substr(rest)));
        }
    }
    return GetText("WARPS_WAY", {ToWide(std::to_string(number))});
}

struct Way {
    std::string name, nextMap;
};
std::vector<Way> GetWays(const std::string& map) {
    std::vector<Way> ways;
    const std::string path = "contents:/data/map/" + map + "/data_MapLink.elf";
    fs::ElfFile* const file = fs::g_Manager->exists(path.c_str()) ? fs::g_Manager->openNow<fs::ElfFile>(path.c_str(), &fs::g_Memory) : nullptr;
    if (file == nullptr) {
        return ways;
    }
    const wld::fld::maplink::MapLinkData* const links = wld::fld::maplink::FindMapLinks(file, map.c_str());
    for (u32 i = 0; links != nullptr && i < links->m_Count; i++) {
        const wld::fld::maplink::LinkData& link = links->m_Links[i];
        if (link.m_Name != nullptr) {
            ways.push_back({link.m_Name, link.m_NextMap != nullptr ? link.m_NextMap : ""});
        }
    }
    file->m_Manager->release(file);
    return ways;
}

void OpenEntrances(const std::string& map) {
    const std::vector<Way> ways = GetWays(map);
    std::vector<ListRow> rows = {{GetText("WARPS_START"), u"", GetText("WARPS_GO_HELP"), [map, ways] { AskToGo(map, ways.empty() ? "" : ways[0].name); }}};
    size_t number = 0;
    for (const Way& way : ways) {
        rows.push_back({GetWayText(way.name, ++number), HasAreaName(way.nextMap) ? GetFullRoomText(way.nextMap) : u"", GetText("WARPS_GO_HELP"),
                        [map, way] { AskToGo(map, way.name); }});
    }
    ListPage page;
    page.title = [map] { return GetFullRoomText(map); };
    page.rows = [rows] { return rows; };
    game_ui::OpenList(page);
}

void OpenRooms(const std::string& area) {
    ListPage page;
    std::vector<ListRow> rows;
    for (const std::string& map : GetRooms(area)) {
        if (IsHere(map)) {
            page.cursor = rows.size();
        }
        rows.push_back({GetFullRoomText(map), IsHere(map) ? GetText("WARPS_HERE") : u"", GetText("WARPS_ROOM_HELP"), [map] { OpenEntrances(map); }});
    }
    page.title = [area] { return GetAreaText(area); };
    page.rows = [rows] { return rows; };
    game_ui::OpenList(page);
}

/** All areas by name, also those that have no place on the map. */
std::vector<std::string> GetAreas() {
    std::vector<std::string> areas;
    for (const std::string& map : tools::GetMaps()) {
        const std::string area = GetArea(map);
        if (std::find(areas.begin(), areas.end(), area) == areas.end() && HasAreaName(map)) {
            areas.push_back(area);
        }
    }
    return areas;
}

void OpenAreas(const std::string& at) {
    ListPage page;
    std::vector<ListRow> rows;
    for (const std::string& area : GetAreas()) {
        if (area == at) {
            page.cursor = rows.size();
        }
        rows.push_back({GetAreaText(area), GetRoomNumber(area), GetRoomCount(area) + u"\n" + GetText("WARPS_AREA_HELP"), [area] { OpenRooms(area); }});
    }
    page.title = [] { return GetText("WARPS_WHICH_AREA"); };
    page.rows = [rows] { return rows; };
    game_ui::OpenList(page);
}

// ---------------------------------------------------------------------------------------------------------------------
// The map
// ---------------------------------------------------------------------------------------------------------------------

void PlaySe(const char* name) {
    if (snd::Manager::s_Instance != nullptr) {
        snd::se::Play("", name, snd::Fade(0.0f), 0.0f, 1.0f);
    }
}

const f32 WHOLE = 0.4f;  // the size at which the Journal shows the whole world

class MapSheet : public game_ui::Sheet {
public:
    bool load(game_ui::Layouts* layouts, ui::Layer* window) override {
        if (!layouts->add(&m_Map, "MainMenu_Log_Map") || !layouts->add(&m_World, "MainMenu_Log_Map_World") ||
            !layouts->add(&m_Mario, "Menu_Chr_Mario") || !m_Hand.load(layouts)) {
            return false;
        }
        window->attach("Lct_IO", &m_Map);
        m_Map.attach("Lct_Map", &m_World);
        return true;
    }

    void open() override {
        m_Map.setScissor("Lct_ScissorTop", "Lct_ScissorBottom");
        m_Map.show();
        for (const char* part : {"Arrow_Up", "Arrow_Down", "Arrow_Left", "Arrow_Right", "Lct_Zoom", "Txt_StarPiece", "Txt_StarPiece_Percent",
                                 "Txt_StarPiece_Percent_Sdw", "Txt_Shine", "Txt_Shine_Percent", "Txt_Shine_Percent_Sdw"}) {
            m_Map.hideLocator(part);
        }
        m_Map.playAnim("MainMenu_Log_Map_BaseKey_In", 1, false, false, false);
        game_ui::Print(m_Map, nullptr, "Txt_Title", "MainMenuLog_List_Title01", {{GetText("WARPS_MAP"), 0.0f, 600.0f, msg::DRAW_FLAG_CENTERED}});
        game_ui::Print(m_Map, nullptr, "Txt_Select_Keyassign", "MainMenuCommon_Key_Select",
                       {{GetText("WARPS_LIST_KEY"), 0.0f, 420.0f, msg::DRAW_FLAG_ORIGIN_MIDDLE}});
        m_World.show();
        if (::gfx::lct::Locator* const zoom = m_World.findLocator("Lct_Zoom")) {
            zoom->m_IsEnabled = true;
            zoom->m_Scale->setX(WHOLE);
            zoom->m_Scale->setY(WHOLE);
        }
        const char* const open[] = {"Map_World_Open_Map", "Map_World_Open_Stage", "Map_World_Open_StarStone"};
        for (int channel = 0; channel < 3; channel++) {
            m_World.playAnim(open[channel], channel, false, false, false);
            m_World.setAnimSpeed(channel, 0.0f);
            m_World.setAnimFrame(channel, channel == 0 ? static_cast<f32>(wld::fld::data::AREA_NUM - 1) : 0.0f);
        }
        const std::string here = g_PouchData != nullptr ? GetArea(g_PouchData->mapName.c_str()) : "";
        for (const std::string& area : GetAreas()) {
            const s32 index = wld::fld::data::GetAreaIndex(area);
            const wld::fld::data::UIMapData* const place = index < wld::fld::data::AREA_NUM ? wld::fld::data::GetUIMapPlace(index) : nullptr;
            if (place != nullptr && m_World.findLocator(place->locator) != nullptr) {
                m_At = area == here ? m_Places.size() : m_At;
                m_Places.push_back({area, place->locator});
                m_World.playPartAnim(place->locator, "Map_Place_Default", 0, false, false, false);
            }
        }
        const s32 mine = wld::fld::data::GetCurrentAreaIndex();
        const wld::fld::data::UIMapData* const place = mine < wld::fld::data::AREA_NUM ? wld::fld::data::GetUIMapPlace(mine) : nullptr;
        if (place != nullptr && m_Mario.m_Model != nullptr) {
            m_World.attach(place->locator, &m_Mario, math::Vec3(0.0f, 0.0f, 10.0f));
            m_Mario.m_Model->m_Scale = float32x4_t{20.0f, 20.0f, 20.0f, 0.0f};
            m_Mario.show();
            m_Mario.playAnim("N_WaitA1", 0, false, false, false);
        }
        choose(m_At, true);
    }

    void work(const game_ui::SheetInput& input) override {
        const game_ui::Pointer& pointer = input.pointer;
        const bool isLow = pointer.isPress && pointer.y < -370.0f;
        if ((input.pressed & game_ui::SHEET_B) != 0 || pointer.isBack || (isLow && pointer.x > 350.0f)) {
            game_ui::HideHelp();
            game_ui::CloseSheet();
            return;
        }
        if (m_Places.empty() || (input.pressed & game_ui::SHEET_X) != 0 || (isLow && pointer.x < -350.0f)) {
            game_ui::Play(game_ui::SOUND_CHOOSE);
            OpenAreas(m_Places.empty() ? "" : m_Places[m_At].area);
            return;
        }
        if (pointer.isPress || pointer.isHover) {
            size_t best = m_Places.size();
            f32 far = 60.0f;
            for (size_t i = 0; i < m_Places.size(); i++) {
                const math::Vec3 at = getPlace(i);
                const f32 distance = hypotf(at.get_x() - pointer.x, at.get_y() - pointer.y);
                if (distance < far) {
                    far = distance;
                    best = i;
                }
            }
            if (best < m_Places.size()) {
                choose(best, false);
                if (pointer.isPress) {
                    look();
                }
            }
            return;
        }
        if ((input.pressed & game_ui::SHEET_A) != 0) {
            look();
            return;
        }
        const size_t count = m_Places.size();
        const int turn = (input.pressed & game_ui::SHEET_R) != 0 || pointer.rows < 0 ? 1 : (input.pressed & game_ui::SHEET_L) != 0 || pointer.rows > 0 ? -1 : 0;
        if (turn != 0) {
            choose((m_At + count + static_cast<size_t>(turn + 1) - 1) % count, false);
            return;
        }
        const f32 x = (input.pressed & game_ui::SHEET_RIGHT) != 0 ? 1.0f : (input.pressed & game_ui::SHEET_LEFT) != 0 ? -1.0f : 0.0f;
        const f32 y = (input.pressed & game_ui::SHEET_UP) != 0 ? 1.0f : (input.pressed & game_ui::SHEET_DOWN) != 0 ? -1.0f : 0.0f;
        if (x != 0.0f || y != 0.0f) {
            choose(findNext(x, y), false);
        }
    }

    void draw(f32 z) override {
        if (!game_ui::IsSheetOnTop() || m_Places.empty()) {
            m_Hand.hide();
            m_IsHelped = false;
        } else {
            const math::Vec3 at = getPlace(m_At);
            m_Hand.pointAt(at.get_x() - 30.0f, at.get_y(), z + 48.0f);
            if (!m_IsHelped) {
                m_IsHelped = true;
                game_ui::ShowHelp(GetRoomCount(m_Places[m_At].area) + u"\n" + GetText("WARPS_MAP_HELP"), true);
            }
        }
        m_Hand.draw();
    }

private:
    struct Place {
        std::string area;
        const char* locator;
    };

    math::Vec3 getPlace(size_t at) {
        ::gfx::lct::Locator* const place = m_World.findLocator(m_Places[at].locator);
        return place != nullptr ? math::Vec3(place->m_WorldPos) : math::Vec3Static::Zero();
    }

    /** The place that is nearest in that direction: one to the side counts as farther. */
    size_t findNext(f32 x, f32 y) {
        const math::Vec3 from = getPlace(m_At);
        size_t best = m_At;
        f32 least = 1e9f;
        for (size_t i = 0; i < m_Places.size(); i++) {
            const math::Vec3 to = getPlace(i);
            const f32 dx = to.get_x() - from.get_x(), dy = to.get_y() - from.get_y();
            const f32 ahead = dx * x + dy * y, aside = fabsf(dx * y) + fabsf(dy * x);
            if (i != m_At && ahead > 4.0f && ahead * 2.0f > aside && ahead + aside * 2.0f < least) {
                least = ahead + aside * 2.0f;
                best = i;
            }
        }
        return best;
    }

    void choose(size_t at, bool isFirst) {
        if (m_Places.empty() || (at == m_At && !isFirst)) {
            return;
        }
        m_World.playPartAnim(m_Places[m_At].locator, "Map_Place_Default", 0, false, false, false);
        m_At = at;
        m_IsHelped = false;
        m_World.playPartAnim(m_Places[m_At].locator, "Map_Place_Select", 0, false, false, false);
        const std::u16string name = GetAreaText(m_Places[m_At].area);
        game_ui::Print(m_Map, nullptr, "Txt_Placename", "MainMenuLog_Map_Title_unknown", {{name, 0.0f, 680.0f, msg::DRAW_FLAG_CENTERED}});
        portSpeechMenu(shared::ToUtf8(name + u", " + GetRoomCount(m_Places[m_At].area)).c_str());
        if (!isFirst) {
            PlaySe("SE_SYS_Menu_Map_Point");
        }
    }

    void look() {
        game_ui::Play(game_ui::SOUND_CHOOSE);
        OpenRooms(m_Places[m_At].area);
    }

    ui::Layer m_Map, m_World, m_Mario;
    game_ui::Hand m_Hand;
    std::vector<Place> m_Places;
    size_t m_At = 0;
    bool m_IsHelped = false;
};

features::OnButton s_Open("warps.map", [] { tools::WhenFree(OpenMap); });

}  // namespace

bool HasAreaName(const std::string& map) {
    return features::FindText(("WARPS_AREA_" + features::ToCapitals(GetArea(map))).c_str()) != nullptr;
}

std::u16string GetAreaName(const std::string& map) { return GetAreaText(GetArea(map)); }

void OpenMap() {
    features::CloseAllPages();
    game_ui::OpenSheet(std::make_unique<MapSheet>());
}

}  // namespace warps
}  // namespace pce
