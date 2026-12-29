#include "reader.h"

#include <string.h>

#include <algorithm>
#include <vector>

#include "as/context.h"
#include "as/script.h"
#include "paper_cut/comfort_setting.h"
#include "wld/btl/command.h"

using wld::btl::CommandOperation;

namespace battle_info {
namespace {

// The kinds of the entries in Tactics: this and the page's number among those that are there. The game's own end at 7.
const s32 FIRST_KIND = 0x40;

std::vector<Page>& GetAllPages() {
    static std::vector<Page>* pages = new std::vector<Page>;
    return *pages;
}

std::vector<const Page*> GetPages() {
    static const pce::paper_cut::Setting s_Extras("tactics_extras");
    std::vector<const Page*> pages;
    if (!s_Extras.IsOn()) {
        return pages;
    }
    for (const Page& page : GetAllPages()) {
        if (page.isThere()) {
            pages.push_back(&page);
        }
    }
    return pages;
}

}  // namespace

PageEntry::PageEntry(const Page& page) {
    std::vector<Page>& pages = GetAllPages();
    pages.insert(std::find_if(pages.begin(), pages.end(), [&page](const Page& other) { return other.order > page.order; }), page);
}

}  // namespace battle_info

s32 pce_AddRetry(CommandOperation* entries, s32 count);  // features/battle_retry

/** Puts Paper Cut's entries behind the `count` of the game's in Tactics, as far as there is `room`. */
s32 pce_AddTactics(CommandOperation* entries, s32 count, s32 room) {
    using namespace battle_info;
    const std::vector<const Page*> pages = GetPages();
    const size_t retryAt = !pages.empty() && pages[0]->order == 0 ? 1 : 0;  // after Badges, or first
    for (size_t i = 0; i <= pages.size() && count < room; i++) {
        if (i == retryAt) {
            count = pce_AddRetry(entries, count);
        }
        if (i == pages.size() || count >= room) {
            break;
        }
        const Page& page = *pages[i];
        CommandOperation& entry = entries[count++];
        entry.m_Kind = FIRST_KIND + static_cast<s32>(i);
        entry.m_Enable = true;
        entry.m_Disable = 0;
        entry.m_Cost = 0;
        entry.m_Icon = page.getIcon();
        entry.m_Help = page.getHelp();
        strcpy(entry.m_Name, page.head);
    }
    return count;
}

/** An entry of Tactics was chosen. True: it is one of the pages, which opens over the list. */
bool pce_OpenTactics(s32 kind) {
    if (kind < battle_info::FIRST_KIND) {
        return false;
    }
    const std::vector<const battle_info::Page*> pages = battle_info::GetPages();
    const size_t page = static_cast<size_t>(kind - battle_info::FIRST_KIND);
    if (page < pages.size()) {
        pages[page]->open();
    }
    return true;
}
