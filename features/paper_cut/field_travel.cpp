// Fast travel as Paper Cut's page lists it (port/gameplus.h): Rogueport and the seven towns. The trip is this game's own
// travelling (features/travel), so where it lets Mario go is where he can go.
#include <iterator>
#include <string>

#include "port/fast_travel.h"
#include "port/gameplus.h"
#include "travel/travel.h"

namespace {

using namespace pce;

struct Hub {
    const char* name;
    const char* room;
    const char* entrance;
};
const Hub HUBS[] = {
    {"Rogueport", "gor_01", "s_bero"},       {"Petalburg", "nok_00", "w_bero"},     {"Boggly Woods", "win_00", "w_bero"},
    {"Glitzville", "tou_01", "a_door_mon"},  {"Twilight Town", "usu_00", "e_bero"}, {"Keelhaul Key", "muj_01", "w_bero"},
    {"Poshley Heights", "pik_00", "se_bero"}, {"Fahr Outpost", "bom_02", "w_bero"},
};

const Hub* GetHub(int i) { return i >= 0 && i < portFastTravelCount() ? &HUBS[i] : nullptr; }

}  // namespace

extern "C" {

int portFastTravelCount(void) { return static_cast<int>(std::size(HUBS)); }

const char* portFastTravelName(int i) { return GetHub(i) != nullptr ? GetHub(i)->name : ""; }

const char* portFastTravelWhyNot(int i) {
    if (const char* const why = portTravelDepartRefusal()) {
        return why;
    }
    return GetHub(i) != nullptr && travel::IsKnownTown(GetHub(i)->room) ? nullptr
                                                                       : "Not yet: walk there once (or the story keeps it closed now).";
}

int portFastTravelUnlocked(int i) { return portFastTravelWhyNot(i) == nullptr ? 1 : 0; }

void portFastTravelRequest(int i) {
    if (portFastTravelUnlocked(i)) {
        travel::RequestTravel(GetHub(i)->room, GetHub(i)->entrance);
    }
}

}  // extern "C"
