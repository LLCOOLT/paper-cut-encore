#include "sets.h"

#include <stdio.h>

#include "encore/features.h"
#include "framework/settings.h"

namespace pce {
namespace adventure {

bool OptionSets::isSet(size_t set) const {
    for (const SetValue& value : m_Sets[set]) {
        if (features::FindOption(value.key) != nullptr && pce_GetOption(value.key) != value.value) {
            return false;
        }
    }
    return true;
}

void OptionSets::update() {
    const s32 custom = static_cast<s32>(m_Sets.size());
    s32 choice = pce_GetOption(m_Key);
    if (m_Last >= 0 && choice != m_Last && choice < custom) {
        fprintf(stderr, "[adventure] %s: set %d\n", m_Key, choice);
        for (const SetValue& value : m_Sets[choice]) {
            if (features::FindOption(value.key) != nullptr && pce_GetOption(value.key) != value.value) {
                features::SetSetting(value.key, value.value);
            }
        }
    } else if (choice == custom || !isSet(choice)) {
        s32 now = 0;
        while (now < custom && !isSet(now)) {
            now++;
        }
        if (now != choice) {
            features::SetSetting(m_Key, now);
            choice = now;
        }
    }
    m_Last = choice;
}

}  // namespace adventure
}  // namespace pce
