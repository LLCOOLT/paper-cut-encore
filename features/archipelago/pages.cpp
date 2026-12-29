// "archipelago.open", which a button can be bound to: Paper Cut's own page of the settings (extern/paper_cut/settings/features/
// archipelago_page.cpp). The client is the shared one, too; what it asks of this game is in features/paper_cut/world_archipelago.cpp.
#include "framework/mode.h"
#include "paper_cut/settings_tab.h"
#include "tool_kit/tools.h"

namespace pce {
namespace archipelago {
namespace {

tools::Task s_Task([] {
    if (tools::IsInGame() && !features::IsModeOn() && tools::TakeAction("archipelago.open")) {
        pce_OpenPaperCutSettings("Archipelago", nullptr);
    }
});

}  // namespace
}  // namespace archipelago
}  // namespace pce
