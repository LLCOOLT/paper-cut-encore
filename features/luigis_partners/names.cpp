// The name of the friend who stands in a partner's place, in the menus, the battle and wherever a text puts in the name of the
// partner who is out, and what the party menu says about him. Only these texts change: what is written out in a scene stays as
// it is.
#include <string.h>

#include <map>
#include <string>

#include "encore/legend_moves.h"
#include "encore/linked.h"
#include "encore/texts.h"
#include "framework/package.h"
#include "port/attack_fx_text.h"

namespace {

/** What the Attack FX badges say about themselves, as Paper Cut has it: which sound each one makes. Null for other texts. */
const char* GetAttackFxLabel(const char* label) {
    if (label == nullptr || strstr(label, "_pikkyoro_") == nullptr) {
        return nullptr;
    }
    const char* const text = portAttackFxTextMsg(label);
    if (text == nullptr) {
        return nullptr;
    }
    static std::map<std::string, std::string> s_Labels, s_Texts;
    std::string& own = s_Labels[label];
    std::string& last = s_Texts[label];
    if (own.empty() || last != text) {
        own = std::string("PCE_") + label;
        last = text;
        pce::features::SetText(own, pce::features::ToWide(last));
    }
    return own.c_str();
}

}  // namespace

const char* pce_GetShownLabel(const char* label) {
    if (const char* const fx = GetAttackFxLabel(label)) {
        return fx;
    }
    const char* const merlon = pce_GetMerlonLabel(label);
    return merlon != nullptr ? merlon : pce_GetFriendLabel(label);
}
