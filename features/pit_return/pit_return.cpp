// Back to the rest floor of the Pit of 100 Trials that Mario left by its pipe. The floors are kept in pit_return.txt in the
// save folder, one line for each file: its place and the floor.

#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "encore/features.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "hud/hud.h"
#include "paper_cut/online_rows.h"
#include "port/discover.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "wld/fld/gmap/gmap.h"
#include "wld/fld/gmap/manager.h"
#include "wld/fld/manager.h"
#include "wld/fld/maplink/manager.h"

namespace {

using namespace pce;

const paper_cut::Row s_Return("pit_return", 0);  // Paper Cut's "Back to your Pit floor"

const char FILE_NAME[] = "pit_return.txt";
const char FLOOR[] = "GSW_JON_FLOOR";  // the game's word for the floor, counted from 0
const char DEEPEST[] = "GSW_MAP_JON_MAX_FLOOR";  // the deepest floor reached, counted from 1
const char ROOM_ABOVE[] = "tik_06";    // where the pipes lead

std::string GetKey() { return std::to_string(pouch::g_PouchData->config.saveSlot + 1) + "\t"; }

/** The floor Mario left, counted from 1; 0: none. */
int ReadFloor() {
    const std::string key = GetKey();
    for (const std::string& line : features::ReadLines(FILE_NAME)) {
        if (line.compare(0, key.size(), key) == 0) {
            const int floor = atoi(line.c_str() + key.size());
            // A new file in the place of an old one hasn't been that deep.
            const bool isKnown = floor <= pouch::g_Switch->getGsw(DEEPEST);
            return isKnown && floor >= 10 && floor <= 90 && floor % 10 == 0 ? floor : 0;
        }
    }
    return 0;
}

void WriteFloor(int floor) {
    const std::string key = GetKey();
    std::vector<std::string> lines;
    for (const std::string& line : features::ReadLines(FILE_NAME)) {
        if (line.compare(0, key.size(), key) != 0) {
            lines.push_back(line);
        }
    }
    if (floor != 0) {
        lines.push_back(key + std::to_string(floor));
    }
    features::WriteLines(FILE_NAME, lines);
}

/** As the Mover does it: every room of the Pit has a way to each of the others. */
void GoDown(int floor) {
    const char* link = floor <= 40 ? "idouya_jon_03" : floor <= 70 ? "idouya_jon_04" : "idouya_jon_05";
    pouch::g_Switch->setGsw(FLOOR, floor - 1);
    wld::fld::g_Manager->m_MaplinkManager->exitEvent(wld::fld::g_Manager->m_GmapManager->getGmap(), link,
                                                     wld::fld::maplink::Manager::EXIT_EVENT_PRIORITY);
}

std::string s_Room;     // where Mario was
int s_Floor = 0;        // the floor he was on, from 1
int s_NextFloor = 0;    // chosen on the page

void Ask(int floor) {
    features::Page page;
    page.text = [floor] { return features::GetText("PIT_RETURN_PAGE", {hud::ToText(floor)}); };
    page.rows = [floor] {
        return std::vector<features::Page::Row>{
            {features::GetText("PIT_RETURN_DOWN", {hud::ToText(floor)}),
             [floor] {
                 s_NextFloor = floor;
                 portDiscoverUsed("pit_return");
                 features::CloseAllPages();
             }},
            {features::GetText("PIT_RETURN_FIRST"), [] { features::CloseAllPages(); }},
        };
    };
    features::OpenPage(page);
}

features::EachFrame s_Frame([] {
    if (!features::IsInGame()) {
        s_Room.clear();
        s_Floor = s_NextFloor = 0;
        return;
    }
    if (!features::IsFieldFree() || features::IsModeOn()) {
        return;
    }
    const bool isOn = s_Return != 0;
    const std::string room = pouch::g_PouchData->mapName;
    if (s_NextFloor != 0 && !features::IsPageOpen()) {
        GoDown(s_NextFloor);
        s_NextFloor = 0;
        s_Room = room;
        return;
    }
    if (room == s_Room) {
        if (room.compare(0, 4, "jon_") == 0) {
            s_Floor = pouch::g_Switch->getGsw(FLOOR) + 1;
        }
        return;
    }
    if (isOn && room == ROOM_ABOVE && s_Room.compare(0, 4, "jon_") == 0 && s_Floor % 10 == 0 && s_Floor > 0) {
        WriteFloor(s_Floor < 100 ? s_Floor : 0);  // the last floor ends the visit
        if (s_Floor < 100) {
            portDiscoverReady("pit_return");
        }
    }
    if (isOn && s_Room == ROOM_ABOVE && room == "jon_00" && pouch::g_Switch->getGsw(FLOOR) == 0) {
        if (const int floor = ReadFloor()) {
            Ask(floor);
        }
    }
    s_Room = room;
    s_Floor = room.compare(0, 4, "jon_") == 0 ? pouch::g_Switch->getGsw(FLOOR) + 1 : 0;
});

}  // namespace
