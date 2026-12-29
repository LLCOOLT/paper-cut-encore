// The signposts: labels on the ways that were taken (ways.h).
#include <math.h>

#include <algorithm>

#include "floor.h"
#include "port/explore_aids.h"
#include "shared/shared.h"
#include "ways.h"

using namespace explore_aids;
using namespace pce::hud;

extern "C" int portSettingsIsOpen(void);  // port/settings_ui.h

namespace {

const f32 SIGN_DISTANCE = 16.0f;  // Mario is about 4 high
const f32 SIGN_HEIGHT = 7.0f;
const size_t SIGNS = 2;           // the nearest

Painter s_Signposts([](Canvas& canvas) {
    if (!portSignpostsOn() || !IsFieldFree() || GetRoom().empty() || pce::shared::IsPageOpen() || portSettingsIsOpen() != 0) {
        return;
    }
    const wld::fld::player::Player* mario = GetMario();
    if (mario == nullptr) {
        return;
    }
    std::vector<std::pair<f32, const Exit*>> near;
    for (const Exit& exit : GetExits()) {
        const f32 distance = (exit.place - mario->m_Position).Length();
        if (exit.isUsed && distance < SIGN_DISTANCE) {
            near.emplace_back(distance, &exit);
        }
    }
    std::sort(near.begin(), near.end());
    for (size_t i = 0; i < near.size() && i < SIGNS; i++) {
        const std::u16string name = GetRoomName(near[i].second->nextMap);
        math::Vec3 place = near[i].second->place;
        place.set_y(place.get_y() + SIGN_HEIGHT);
        Point point;
        if (!name.empty() && Project(place, &point)) {
            canvas.plate(point.x, std::max(point.y, 120.0f), name, {.size = 28.0f, .color = INK, .align = ALIGN_CENTER}, PAPER);
        }
    }
});

}  // namespace
