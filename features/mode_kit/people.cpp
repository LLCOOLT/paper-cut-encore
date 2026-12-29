// People of ours on the game's maps: the hosts of the modes, and those who ask for something.
#include <list>
#include <memory>

#include "../framework/mode.h"
#include "kit.h"
#include "../story_extras/clear_spot.h"
#include "pouch/pouch.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/player/manager.h"
#include "wld/fld/player/player.h"

namespace pce {
namespace modes {
namespace {

std::list<Person>& GetPeople() {
    static std::list<Person> s_People;
    return s_People;
}

bool GetMarioPlace(float* x, float* y, float* z) {
    for (wld::chr::Chr& chr : wld::fld::player::g_Manager->m_ChrList) {
        const math::Vec3 at = FromRoom(pouch::g_PouchData->mapName, chr.getPos());
        *x = at.get_x();
        *y = at.get_y();
        *z = at.get_z();
        return true;
    }
    return false;
}

void Update(bool isFree) {
    if (!isFree || features::IsModeOn() || wld::fld::npc::g_Manager == nullptr) {
        return;
    }
    const std::string map = pouch::g_PouchData->mapName;
    if (!GetScriptValue("person.talks").empty()) {
        SetScriptValue("person.talks", "");
        // The one who stands next to Mario.
        float x = 0.0f, y = 0.0f, z = 0.0f;
        GetMarioPlace(&x, &y, &z);
        const Person* nearest = nullptr;
        float distance = 0.0f;
        for (const Person& person : GetPeople()) {
            const float dx = person.x - x, dz = person.z - z;
            if (person.map == map && wld::fld::npc::g_Manager->find(person.name.c_str()) != nullptr &&
                (nearest == nullptr || dx * dx + dz * dz < distance)) {
                nearest = &person;
                distance = dx * dx + dz * dz;
            }
        }
        if (nearest != nullptr) {
            Talk(nearest->talk);
        }
        return;
    }
    static int s_Frames = 0;
    if (++s_Frames % 10 != 0) {
        return;
    }
    for (const Person& person : GetPeople()) {
        if (person.map != map || !person.isWanted() || wld::fld::npc::g_Manager->find(person.name.c_str()) != nullptr) {
            continue;
        }
        SetScriptValue("person.name", person.name);
        SetScriptValue("person.model", person.model);
        const math::Vec3 place = people::FindClearSpot(ToRoom(map, person.x, person.y, person.z), person.name.c_str());
        SetScriptValue("person.x", std::to_string(place.get_x()));
        SetScriptValue("person.y", std::to_string(place.get_y()));
        SetScriptValue("person.z", std::to_string(place.get_z()));
        RunScript("mode_kit/people.as", "mode_kit_people::place");
        return;  // the next one when he stands
    }
}
FrameFunction s_Update(Update);

}  // namespace

void AddPerson(const Person& person) { GetPeople().push_back(person); }

bool GetPlace(float* x, float* y, float* z) {
    return IsFree() && GetMarioPlace(x, y, z);
}

}  // namespace modes
}  // namespace pce
