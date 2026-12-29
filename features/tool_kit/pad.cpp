#include "pad.h"

#include <algorithm>
#include <vector>

#include "encore/tools.h"
#include "hid/manager.h"
#include "pce/hotkeys.h"

namespace pce {
namespace tools {
namespace {

struct Filter {
    PadOrder order;
    void (*run)(Pad*);
};
// A function, because the global objects of other files fill it before main.
std::vector<Filter>& GetFilters() {
    static std::vector<Filter> s_Filters;
    return s_Filters;
}

bool s_IsPastFilters = false;

}  // namespace

PadFilter::PadFilter(PadOrder order, void (*filter)(Pad* pad)) {
    std::vector<Filter>& filters = GetFilters();
    filters.insert(std::find_if(filters.begin(), filters.end(), [order](const Filter& other) { return other.order > order; }),
                   {order, filter});
}

Pad ReadPlayersPad() {
    Pad pad;
    alignas(16) f32 sticks[4] = {};  // the game adds them up as one vector
    s_IsPastFilters = true;
    hid::g_Manager->m_Pads.m_JoyPad.read(&pad.hold, &sticks);
    s_IsPastFilters = false;
    std::copy(sticks, sticks + 4, pad.sticks);
    return pad;
}

bool IsKeyDown(int key) {
    return input::IsKeyHeld(key);
}

}  // namespace tools
}  // namespace pce

void pce_FilterPad(u32* hold, f32* sticks) {
    using namespace pce::tools;
    if (s_IsPastFilters) {
        return;
    }
    Pad pad;
    pad.hold = *hold;
    std::copy(sticks, sticks + 4, pad.sticks);
    for (const Filter& filter : GetFilters()) {
        filter.run(&pad);
    }
    *hold = pad.hold;
    std::copy(pad.sticks, pad.sticks + 4, sticks);
}
