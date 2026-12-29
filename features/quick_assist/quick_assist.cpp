// A button for automatic action commands: Paper Cut's own switch of its two settings, which remembers what they were.
#include "../framework/kit.h"
#include "../framework/settings.h"
#include "../shared/shared.h"
#include "hid/manager.h"
#include "port/gameplus.h"

namespace pce {
namespace quick_assist {
namespace {

enum Button { BUTTON_NONE, BUTTON_LEFT_STICK, BUTTON_RIGHT_STICK };

void Update() {
    const int button = features::GetSetting("quick_assist.button");
    if (button == BUTTON_NONE || hid::g_Manager == nullptr || !features::IsInGame() || features::IsPageOpen() || shared::IsPageOpen()) {
        return;
    }
    if ((hid::g_Manager->m_PadTrigger & (button == BUTTON_LEFT_STICK ? hid::PAD_STICK_L : hid::PAD_STICK_R)) != 0) {
        portAcAutoToggle();  // (it says so itself)
    }
}

features::EachFrame s_EachFrame(Update);

}  // namespace
}  // namespace quick_assist
}  // namespace pce
