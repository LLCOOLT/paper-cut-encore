// Which way out of a room leads to where the story goes on: the shortest one over the rooms that join each other. The rooms
// are joined as this game's own list of ways out has it; the places of the story's events are the GameCube version's. Of the
// ways that are closed for now, only the pipes under Rogueport are known here.
#include "way_on.h"

#include <algorithm>
#include <iterator>
#include <map>
#include <sstream>
#include <vector>

#include "pouch/switch.h"
#include "story_events/story_events.h"

namespace {

/** A room, then the rooms its ways out lead to. */
const char* const s_Joined[] = {
    "aji_00 aji_19 aji_01",
    "aji_01 aji_00 aji_02 aji_03 aji_04 aji_06 aji_07 aji_08 aji_09 aji_05 aji_10 aji_12 aji_18 aji_16 aji_17",
    "aji_02 aji_01",
    "aji_03 aji_01",
    "aji_04 aji_01",
    "aji_05 aji_01",
    "aji_06 aji_01",
    "aji_07 aji_01",
    "aji_08 aji_01 aji_06 aji_07 aji_09",
    "aji_09 aji_01",
    "aji_10 aji_01 aji_11",
    "aji_11 aji_10",
    "aji_12 aji_01",
    "aji_13 aji_18 aji_14",
    "aji_14 aji_13",
    "aji_15 aji_16",
    "aji_16 aji_01 aji_15",
    "aji_17 aji_01",
    "aji_18 aji_01 aji_13",
    "aji_19 moo_02 aji_00",
    "bom_00 tik_07 bom_03",
    "bom_01 bom_04 bom_02",
    "bom_02 bom_01 tik_22",
    "bom_03 bom_00 bom_04",
    "bom_04 bom_03 bom_01",
    "dou_00 muj_05 dou_01",
    "dou_01 dou_00 dou_02",
    "dou_02 dou_01 dou_12",
    "dou_03 dou_12 dou_04 dou_05 dou_09",
    "dou_04 dou_03",
    "dou_05 dou_03 dou_06",
    "dou_06 dou_05 dou_10",
    "dou_07 dou_08",
    "dou_08 dou_13 dou_07",
    "dou_09 dou_10 dou_13",
    "dou_10 dou_06 dou_09 dou_11",
    "dou_11 muj_10 muj_00",
    "dou_12 dou_02 dou_03",
    "dou_13 dou_09 dou_08",
    "eki_00 hom_00 eki_01",
    "eki_01 eki_00 eki_03 eki_02",
    "eki_02 eki_01",
    "eki_03 eki_01 eki_04",
    "eki_04 eki_03 eki_05",
    "eki_05 eki_04 eki_06",
    "eki_06 eki_05",
    "gon_00 hei_00 gon_01",
    "gon_01 gon_00 gon_02",
    "gon_02 gon_01 gon_03",
    "gon_03 gon_02 gon_04",
    "gon_04 gon_03 gon_08 gon_05",
    "gon_05 gon_04 gon_09 gon_10 gon_06",
    "gon_06 gon_05 gon_07",
    "gon_07 gon_06 gon_13",
    "gon_08 gon_12 gon_04 gon_09",
    "gon_09 gon_08 gon_05",
    "gon_10 gon_11 gon_05",
    "gon_11 gon_10",
    "gon_12 gon_08",
    "gon_13 gon_07",
    "gor_00 gor_01",
    "gor_01 gor_00 gor_02 gor_03 tik_22",
    "gor_02 gor_01 tik_01",
    "gor_03 gor_01 gor_04 tik_07 yuu_00",
    "gor_04 gor_03 rsh_01",
    "gra_00 usu_01 gra_01",
    "gra_01 gra_00 gra_02",
    "gra_02 gra_01 gra_03",
    "gra_03 gra_02 gra_04",
    "gra_04 gra_03 gra_05",
    "gra_05 gra_04 gra_06",
    "gra_06 gra_05 jin_00 jin_09",
    "hei_00 tik_02 hei_13 gon_00",
    "hei_01 hei_13 nok_00",
    "hei_02 nok_01 hei_03",
    "hei_03 hei_02 hei_04",
    "hei_04 hei_03 hei_05",
    "hei_05 hei_04 hei_06",
    "hei_06 hei_05 hei_07",
    "hei_07 hei_06 hei_10",
    "hei_08 hei_09",
    "hei_09 hei_10 hei_08",
    "hei_10 hei_07 hei_09 hei_11",
    "hei_11 hei_10 hei_12",
    "hei_12 hei_11",
    "hei_13 hei_00 hei_01",
    "hom_00 rsh_01 eki_00",
    "jin_00 gra_06 jin_05 jin_06 jin_01 jin_02 jin_04 jin_03 usu_00",
    "jin_01 jin_00 jin_03",
    "jin_02 jin_00 jin_03",
    "jin_03 jin_01 jin_02 jin_00",
    "jin_04 jin_00",
    "jin_05 jin_00",
    "jin_06 jin_00 jin_07",
    "jin_07 jin_06 jin_08 usu_01",
    "jin_08 jin_07",
    "jin_09 gra_06 jin_10",
    "jin_10 jin_09 jin_11",
    "jin_11 jin_10 jin_07",
    "jon_01 jon_00",
    "jon_02 jon_00",
    "jon_03 jon_00 tik_06",
    "jon_04 jon_00 tik_06",
    "jon_05 jon_00 tik_06",
    "jon_06 tik_06",
    "las_00 tik_05 las_01 las_30",
    "las_01 las_00 las_02",
    "las_02 las_01 las_03",
    "las_03 las_02 las_04",
    "las_04 las_03 las_05",
    "las_05 las_04 las_06",
    "las_06 las_05 las_07",
    "las_07 las_06 las_08",
    "las_08 las_07 las_09",
    "las_09 las_08 las_19 las_10",
    "las_10 las_09 las_11 las_12 las_13 las_14 las_15 las_16 las_17 las_18",
    "las_11 las_10",
    "las_12 las_10",
    "las_13 las_10",
    "las_14 las_10",
    "las_15 las_10",
    "las_16 las_10",
    "las_17 las_10",
    "las_18 las_10",
    "las_19 las_09 las_21 las_20",
    "las_20 las_19 las_21 las_22",
    "las_21 las_19 las_23 las_20",
    "las_22 las_23 las_20 las_24",
    "las_23 las_21 las_25 las_22 las_24",
    "las_24 las_22 las_23 las_25",
    "las_25 las_23 las_26 las_27 las_24",
    "las_26 las_25",
    "las_27 las_25 las_28",
    "las_28 las_27 las_30",
    "las_29 las_30",
    "las_30 las_28 las_29 las_00",
    "moo_00 moo_07 moo_01",
    "moo_01 moo_00 moo_05",
    "moo_02 moo_05 moo_06 aji_19",
    "moo_03 moo_04",
    "moo_05 moo_01 moo_02",
    "moo_06 moo_02 moo_07",
    "moo_07 moo_06 moo_00",
    "mri_00 win_01 mri_01 tik_22 win_03",
    "mri_01 mri_00 mri_05 mri_02",
    "mri_02 mri_01 mri_05 mri_20",
    "mri_03 mri_20 mri_04",
    "mri_04 mri_03",
    "mri_05 mri_02 mri_01 mri_19",
    "mri_06 mri_19 mri_15 mri_07 mri_08 mri_11",
    "mri_07 mri_06",
    "mri_08 mri_06 mri_09",
    "mri_09 mri_08 mri_10 mri_03",
    "mri_10 mri_09",
    "mri_11 mri_06 mri_12",
    "mri_12 mri_11 mri_17 mri_18",
    "mri_13 mri_16 mri_14",
    "mri_14 mri_13 mri_15",
    "mri_15 mri_14 mri_06",
    "mri_16 mri_18 mri_13",
    "mri_17 mri_12",
    "mri_18 mri_12 mri_16",
    "mri_19 mri_05 mri_06",
    "mri_20 mri_02 mri_03",
    "muj_00 muj_01 muj_10 dou_11",
    "muj_01 muj_00 muj_02 tik_22",
    "muj_02 muj_01 muj_03",
    "muj_03 muj_02 muj_04",
    "muj_04 muj_03 muj_05",
    "muj_05 muj_04 dou_00",
    "muj_10 dou_11 muj_11",
    "muj_11 muj_10 muj_12",
    "muj_12 muj_11",
    "nok_00 hei_01 nok_01",
    "nok_01 nok_00 hei_02 tik_22",
    "pik_00 rsh_01 pik_04",
    "pik_01 pik_04 pik_02 tik_22",
    "pik_02 pik_01 pik_03",
    "pik_03 pik_02",
    "pik_04 pik_00 pik_01",
    "rsh_00 rsh_01",
    "rsh_01 rsh_02 rsh_00 pik_00 hom_00 gor_04",
    "rsh_02 rsh_03 rsh_01",
    "rsh_03 rsh_02 rsh_04",
    "rsh_04 rsh_03 rsh_05 rsh_07",
    "rsh_05 rsh_04 rsh_06",
    "rsh_06 rsh_05",
    "rsh_07 rsh_04",
    "tik_00 tik_01 tik_07",
    "tik_01 gor_02 tik_02 tik_11 tik_00 tik_12 tik_15",
    "tik_02 tik_01 tik_13 hei_00",
    "tik_03 tik_04 win_06",
    "tik_04 tik_15 tik_03 tik_19 tik_05",
    "tik_05 tik_04 tik_06 las_00",
    "tik_06 tik_05 jon_00 tik_18",
    "tik_07 tik_00 tik_08 bom_00 tik_18 gor_03",
    "tik_08 tik_07 usu_00",
    "tik_11 tik_01",
    "tik_12 tik_01",
    "tik_13 tik_02",
    "tik_15 tik_01 tik_22 tik_21 tik_20 tik_04",
    "tik_18 tik_07 tik_22 tik_06",
    "tik_19 tik_04",
    "tik_21 tik_15",
    "tik_22 tik_15 tik_18 nok_01 mri_00 tou_01 usu_01 muj_01 pik_01 bom_02 gor_01",
    "tou_01 tou_02 tik_22",
    "tou_02 tou_01 tou_03 tou_04",
    "tou_03 tou_02 tou_04",
    "tou_04 tou_02 tou_11 tou_09 tou_07 tou_06 tou_05 tou_08 tou_10 tou_03",
    "tou_05 tou_04 tou_13 tou_06",
    "tou_06 tou_04 tou_12 tou_05",
    "tou_07 tou_04 tou_13 tou_06",
    "tou_08 tou_04",
    "tou_09 tou_04 tou_11",
    "tou_10 tou_04",
    "tou_11 tou_04 tou_09",
    "tou_12 tou_06",
    "tou_13 tou_07 tou_05",
    "usu_00 tik_08 usu_01",
    "usu_01 usu_00 gra_00 tik_22 jin_07",
    "win_00 win_06 win_01",
    "win_01 win_00 win_02 mri_00",
    "win_02 win_01 win_03",
    "win_03 win_02 win_04",
    "win_04 win_03 win_05 win_00",
    "win_05 win_04",
    "win_06 win_00 tik_03",
};

/** Where each event of the story takes place, by its number; "" for one without a room. */
const char* const s_Events[] = {
    "aaa_00", "aaa_00", "aaa_00", "gor_00", "gor_00", "gor_00", "gor_00", "gor_01", "gor_02", "gor_02", "gor_02",
    "gor_02", "tik_01", "tik_04", "tik_04", "tik_19", "tik_04", "tik_05", "tik_05", "gor_02", "gor_02", "tik_02",
    "tik_02", "", "hei_00", "hei_01", "nok_00", "nok_01", "nok_01", "hei_03", "hei_05", "hei_07", "hei_10", "hei_01",
    "hei_00", "gon_01", "gon_01", "gon_01", "gon_03", "gon_03", "gon_04", "gon_04", "gon_04", "gon_07", "gon_06",
    "gon_06", "gon_03", "gon_05", "gon_04", "gon_04", "gon_12", "gon_12", "gon_08", "gon_05", "gon_05", "gon_11",
    "gon_11", "aji_10", "aji_16", "aji_17", "kpa_01", "", "nok_01", "hei_01", "gor_01", "gor_02", "tik_04", "tik_03",
    "tik_03", "tik_03", "tik_03", "", "win_00", "win_01", "mri_00", "mri_00", "mri_00", "win_03", "win_03", "win_01",
    "win_02", "win_04", "win_04", "win_04", "win_00", "win_00", "win_00", "win_04", "mri_00", "mri_01", "mri_01",
    "mri_04", "mri_03", "mri_04", "mri_03", "mri_01", "mri_05", "mri_07", "", "mri_03", "mri_03", "mri_03", "",
    "mri_17", "mri_09", "mri_10", "mri_17", "mri_16", "mri_14", "mri_14", "mri_15", "mri_01", "mri_01", "", "aji_17",
    "hei_00", "kpa_02", "nok_00", "mri_00", "win_01", "tik_05", "gor_02", "", "gor_00", "gor_03", "gor_03", "gor_04",
    "tou_20", "tou_03", "tou_02", "tou_05", "tou_05", "tou_10", "tou_03", "", "tou_01", "tou_01", "tou_08", "",
    "tou_08", "tou_01", "tou_04", "tou_10", "", "tou_08", "tou_04", "tou_01", "tou_04", "tou_06", "tou_06", "tou_06",
    "tou_06", "", "tou_08", "tou_02", "tou_06", "tou_12", "tou_08", "tou_08", "tou_07", "tou_13", "tou_13", "tou_13",
    "tou_05", "tou_03", "aji_10", "aji_17", "aji_09", "aji_10", "aji_17", "mri_01", "", "tou_02", "gor_03", "tik_05",
    "gor_02", "gor_02", "tik_07", "", "usu_01", "usu_00", "usu_01", "usu_01", "usu_01", "gra_02", "usu_01", "",
    "usu_01", "gra_02", "gra_04", "gra_05", "gra_05", "gra_05", "gra_06", "jin_00", "jin_00", "jin_07", "jin_00",
    "jin_00", "jin_00", "jin_04", "jin_04", "usu_00", "gra_00", "usu_00", "usu_00", "usu_00", "gra_00", "jin_11",
    "jin_08", "gra_00", "jin_04", "jin_04", "jin_04", "usu_00", "", "gor_04", "kpa_03", "gor_00", "usu_00", "tik_07",
    "tik_05", "gor_02", "gor_01", "gor_00", "gor_02", "gor_01", "gor_02", "gor_02", "gor_00", "", "muj_20", "muj_00",
    "", "muj_04", "", "muj_01", "muj_01", "muj_05", "muj_05", "muj_01", "muj_05", "", "dou_00", "", "dou_05", "",
    "dou_07", "dou_02", "dou_10", "", "muj_10", "muj_11", "muj_12", "muj_10", "dou_11", "dou_11", "muj_00", "",
    "muj_10", "muj_00", "muj_00", "aji_10", "aji_06", "aji_11", "aji_17", "usu_00", "", "muj_00", "gor_00", "gor_00",
    "", "gor_02", "gor_03", "muj_00", "muj_02", "muj_02", "muj_00", "gor_00", "gor_03", "gor_03", "gor_04", "",
    "rsh_04", "rsh_03", "rsh_03", "rsh_02", "rsh_02", "rsh_04", "rsh_04", "rsh_04", "rsh_04", "rsh_04", "rsh_00",
    "rsh_04", "rsh_04", "rsh_02", "rsh_02", "rsh_04", "rsh_05", "rsh_02", "rsh_04", "rsh_02", "rsh_02", "rsh_04",
    "rsh_01", "rsh_04", "rsh_02", "rsh_02", "rsh_02", "hom_00", "hom_00", "hom_00", "eki_01", "eki_02", "eki_01",
    "eki_03", "eki_06", "eki_06", "eki_05", "eki_05", "eki_00", "eki_00", "eki_00", "eki_00", "eki_00", "hom_00",
    "rsh_02", "rsh_02", "rsh_00", "rsh_05", "rsh_05", "rsh_06", "", "rsh_01", "pik_01", "pik_02", "pik_02", "pik_03",
    "pik_02", "aji_10", "aji_17", "gor_01", "kpa_05", "kpa_07", "gor_04", "gor_04", "tik_05", "gor_02", "gor_02",
    "gor_01", "", "", "bom_01", "bom_02", "", "bom_02", "bom_01", "moo_00", "moo_02", "aji_19", "aji_00", "aji_02",
    "aji_01", "aji_09", "aji_01", "aji_04", "aji_04", "", "aji_18", "aji_13", "aji_13", "aji_13", "aji_14", "pik_01",
    "", "aji_18", "aji_07", "tik_00", "tik_05", "tik_05", "tik_05", "", "las_05", "las_05", "las_05", "las_08",
    "las_09", "las_26", "las_10", "las_10", "las_09", "las_19", "las_22", "las_22", "las_20", "las_24", "las_24",
    "las_25", "las_28", "las_28", "", "las_29", "", "end_00", "gor_00",
};

/** The room of short cuts under Rogueport, and where its pipes lead in the order they open; the one to Rogueport has a switch. */
const char SHORT_CUTS[] = "tik_22";
const char* const s_Pipes[] = {"nok_01", "mri_00", "tou_01", "usu_01", "muj_01", "pik_01", "bom_02"};
s32 GetOpenPipes() { return pouch::g_Switch != nullptr ? pouch::g_Switch->getGsw("GSW_TIK_22_DOKAN_OPEN") : 0; }

bool IsRogueportOpen() { return pouch::g_Switch != nullptr && pouch::g_Switch->getGswf("GSWF_TIK_22_SWITCH"); }

/** Whether the way between the two is one of those pipes, and still shut. */
bool IsShut(const std::string& from, const std::string& to) {
    if (from != SHORT_CUTS && to != SHORT_CUTS) {
        return false;
    }
    const std::string& other = from == SHORT_CUTS ? to : from;
    const auto* const pipe = std::find(std::begin(s_Pipes), std::end(s_Pipes), other);
    return pipe != std::end(s_Pipes) ? GetOpenPipes() < pipe - std::begin(s_Pipes) + 1 : other == "gor_01" && !IsRogueportOpen();
}

/** How many ways each room is from `target`. */
std::map<std::string, s32> GetDistances(const std::string& target) {
    static std::map<std::string, std::vector<std::string>> s_From;  // the rooms that lead to a room
    if (s_From.empty()) {
        for (const char* line : s_Joined) {
            std::istringstream words(line);
            std::string from, to;
            words >> from;
            while (words >> to) {
                s_From[to].push_back(from);
            }
        }
    }
    std::map<std::string, s32> distances = {{target, 0}};
    std::vector<std::string> open = {target};
    for (size_t i = 0; i < open.size(); i++) {
        const s32 next = distances[open[i]] + 1;
        const auto rooms = s_From.find(open[i]);
        for (size_t k = 0; rooms != s_From.end() && k < rooms->second.size(); k++) {
            if (!IsShut(rooms->second[k], open[i]) && distances.emplace(rooms->second[k], next).second) {
                open.push_back(rooms->second[k]);
            }
        }
    }
    return distances;
}

}  // namespace

std::string sound_guide::GetNextPlace() {
    // An event without a room, such as the end of a chapter, passes by itself: the one after it is where to go.
    for (size_t next = static_cast<size_t>(story_events::GetHere()) + 1; next < std::size(s_Events); next++) {
        if (s_Events[next][0] != '\0') {
            return s_Events[next];
        }
    }
    return "";
}

s32 sound_guide::GetDistance(const std::string& room) {
    static std::string s_Target;
    static std::map<std::string, s32> s_Distances;
    const std::string target = GetNextPlace();
    static s32 s_OpenPipes;
    const s32 openPipes = GetOpenPipes() * 2 + IsRogueportOpen();
    if (target != s_Target || openPipes != s_OpenPipes) {
        s_Target = target;
        s_OpenPipes = openPipes;
        s_Distances = target.empty() ? std::map<std::string, s32>() : GetDistances(target);
    }
    const auto found = s_Distances.find(room);
    return found != s_Distances.end() ? found->second : -1;
}
