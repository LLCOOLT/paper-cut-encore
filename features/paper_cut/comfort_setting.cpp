#include "comfort_setting.h"

#include "port/settings.h"
#include "port/soft_crash.h"  // (portSettingsFieldValue)

namespace pce {
namespace paper_cut {

int Setting::Get() const {
    if (m_Value == nullptr) {
        // (the oldest settings are fields of one struct, the others are declared by their features)
        m_Value = portSettingsFieldValue(m_Key);
        m_Value = m_Value != nullptr ? m_Value : portSettingsFind(m_Key);
    }
    return m_Value != nullptr ? *m_Value : 0;
}

void Setting::Set(int value) const {
    if (Get() != value && m_Value != nullptr) {
        *m_Value = value;
        portSettingsSave();
    }
}

}  // namespace paper_cut
}  // namespace pce
