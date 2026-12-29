#include "encore/pages.h"
#include "pages.h"
#include "tool_kit/tools.h"

namespace pce {
namespace pages {

/** (not the game's mail notice, whose key would open the Mailbox SP, where nothing waits) */
void Notify(const std::u16string& title, const std::u16string& text) {
    tools::Notify(title.empty() || text.empty() ? title + text : title + u": " + text);
}

}  // namespace pages
}  // namespace pce

const wld::fld::data::UIMailData* pce_FindNotice(const char*) { return nullptr; }
