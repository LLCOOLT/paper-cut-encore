// Badge totals: what the badges add that Mario wears, after each badge's description in the help window of the Badges page.

#include <algorithm>
#include <map>
#include <string>
#include <utility>

#include "encore/features.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "game_ui/game_ui.h"
#include "hud/hud.h"
#include "msg/manager.h"
#include "msg/pm2.h"
#include "paper_cut/comfort_setting.h"
#include "port/discover.h"
#include "pouch/pouch.h"
#include "wld/btl/data/unit_data.h"

const char* pce_GetExactLabel(const char* label);  // features/exact_numbers

namespace {

using namespace pce;

const paper_cut::Setting s_IsOn("badge_totals");

s32 GetParam(const char* name) {
    const auto* param = wld::btl::data::GetParamData(name, 0);
    return param != nullptr ? static_cast<s32>(param->m_Value) : 0;
}

s32 Count(const char* badge) { return pouch::g_PouchData->equipCheckBadge(badge); }

void Add(std::u16string* text, const char* label, s32 number) {
    if (number == 0) {
        return;
    }
    if (!text->empty()) {
        *text += u"   ";
    }
    *text += hud::GetText(label, {(number > 0 ? u"+" : u"") + hud::ToText(number)});
}

/** The rules are those of the battle's damage (battle_damage.cpp) and of the pouch. All or Nothing counts as if it worked. */
std::u16string MakeText() {
    std::u16string text;
    Add(&text, "BADGE_SETS_ATTACK",
        Count("ITEM_BADGE_POWER_PLUS") + Count("ITEM_BADGE_MOROHA_NO_YAIBA") + Count("ITEM_BADGE_ITI_KA_BATI_KA") -
            Count("ITEM_BADGE_NAMAKURA_YAIBA"));
    // P-Up, D-Down has Mario take as much more as it gives; P-Down, D-Up the other way round.
    Add(&text, "BADGE_SETS_DEFENSE",
        Count("ITEM_BADGE_BOUGYO_PLUS") - Count("ITEM_BADGE_MOROHA_NO_YAIBA") + Count("ITEM_BADGE_NAMAKURA_YAIBA"));
    Add(&text, "BADGE_SETS_HP", GetParam("HEART_FUERU_VALUE") * Count("ITEM_BADGE_HEART_FUERU"));
    Add(&text, "BADGE_SETS_FP", GetParam("FLOWER_FUERU_VALUE") * Count("ITEM_BADGE_FLOWER_FUERU"));
    Add(&text, "BADGE_SETS_DANGER_ATTACK", GetParam("PINCH_POWER") * Count("ITEM_BADGE_PINCH_DE_GANBARU"));
    Add(&text, "BADGE_SETS_PERIL_ATTACK", GetParam("KIKEN_POWER") * Count("ITEM_BADGE_KIKEN_DE_POWER"));
    Add(&text, "BADGE_SETS_PARTNER_ATTACK",
        Count("ITEM_BADGE_POWER_PLUS_P") + Count("ITEM_BADGE_MOROHA_NO_YAIBA_P") + Count("ITEM_BADGE_ITI_KA_BATI_KA_P") -
            Count("ITEM_BADGE_NAMAKURA_YAIBA_P"));
    Add(&text, "BADGE_SETS_PARTNER_DEFENSE",
        Count("ITEM_BADGE_BOUGYO_PLUS_P") - Count("ITEM_BADGE_MOROHA_NO_YAIBA_P") + Count("ITEM_BADGE_NAMAKURA_YAIBA_P"));
    Add(&text, "BADGE_SETS_PARTNER_HP", 5 * Count("ITEM_BADGE_HEART_FUERU_P"));
    Add(&text, "BADGE_SETS_PARTNER_DANGER_ATTACK", GetParam("PINCH_POWER") * Count("ITEM_BADGE_PINCH_DE_GANBARU_P"));
    Add(&text, "BADGE_SETS_PARTNER_PERIL_ATTACK", GetParam("KIKEN_POWER") * Count("ITEM_BADGE_KIKEN_DE_POWER_P"));
    return text;
}

}  // namespace

/**
 * For the Badges page's help window: the badge's own description, with what all worn badges add on its next page. The label of
 * that text, or `label` itself.
 */
const char* pce_GetBadgeTotalsLabel(const char* label) {
    if (label == nullptr || *label == 0 || !s_IsOn.IsOn() || pouch::g_PouchData == nullptr) {
        return label;
    }
    const std::u16string totals = MakeText();
    if (totals.empty()) {
        return label;
    }
    const std::string own = pce_GetExactLabel(label);
    static std::map<std::pair<std::string, std::u16string>, std::string> s_Made;
    std::string& made = s_Made[{own, totals}];
    if (made.empty()) {
        made = "pc_badge_totals_" + std::to_string(s_Made.size());
        portDiscoverUsed("badge_totals");
        // The game puts the item's own numbers into the text by its label, which this one won't have: so that is done here.
        char16_t words[0x400];
        msg::pm2::InsertValues values;
        const s32 length = msg::pm2::ExpandText(values, words, static_cast<s32>(sizeof(words)), own.c_str());
        std::u16string text(words, static_cast<size_t>(std::max(length, 0)));
        const bool isPageOpen = std::count(text.begin(), text.end(), u'\n') % 2 == 0;  // (a page has two lines)
        text += (isPageOpen ? u"\n\n" : u"\n") + game_ui::WrapHelp(totals);
        features::SetText(made, text);
    }
    return made.c_str();
}
