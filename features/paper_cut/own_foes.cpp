// Goombella's Tattle of Paper Cut's own foes in a battle (own_foes.h), after its port/src/aurora/tattles_plus_aurora.c.
#include "own_foes.h"

#include <stdio.h>

#include <vector>

#include "encore/tattles.h"
#include "framework/package.h"
#include "port/tattles_log.h"
#include "port/tattles_plus.h"
#include "port/tr.h"
#include "text_tags.h"

namespace pce {
namespace paper_cut {
namespace {

std::vector<FindOwnFoe>& GetFinders() {
    static std::vector<FindOwnFoe> s_Finders;  // (built when the first static asks)
    return s_Finders;
}

const OwnFoe* Find(const wld::btl::unit::BTLUNIT* unit) {
    for (FindOwnFoe find : GetFinders()) {
        if (const OwnFoe* const foe = unit != nullptr ? find(unit) : nullptr) {
            return foe;
        }
    }
    return nullptr;
}

}  // namespace

OwnFoes::OwnFoes(const OwnFoe* foes, int count, FindOwnFoe find) {
    GetFinders().push_back(find);
    for (int i = 0; i < count; i++) {
        portTattlesPlusAddEntry(foes[i].key, foes[i].english, foes[i].words, foes[i].lab);
    }
}

}  // namespace paper_cut
}  // namespace pce

const char* pce_GetOwnFoeTattle(const wld::btl::unit::BTLUNIT* unit, const char* label) {
    using namespace pce;
    const paper_cut::OwnFoe* const foe = paper_cut::Find(unit);
    if (foe == nullptr || foe->words == nullptr) {
        return label;
    }
    static const char s_Label[] = "PCE_OWN_FOE_TATTLE";
    features::SetText(s_Label, paper_cut::ToGameText(portTrMessage(foe->words)));
    return s_Label;
}

bool pce_NoteOwnFoeTattled(const wld::btl::unit::BTLUNIT* unit) {
    const pce::paper_cut::OwnFoe* const foe = pce::paper_cut::Find(unit);
    if (foe == nullptr) {
        return false;
    }
    fprintf(stderr, "[tattles+] %s tattled%s\n", foe->key, portTattlesPlusKeyMark(foe->key) != 0 ? ", new in the log" : "");
    return true;
}
