// Talk blips (Paper Cut's "pg_talk_blips", src/aurora/restorations_aurora.c): in this game everyone has a voice; in the original
// the letters came with the same plain sound for all. With the switch on the message window's own sound takes the place of the
// voices. Shadows in the dark and the scratching of a pen stay what they are: they are no voices.
#include <string>

#include "framework/kit.h"
#include "port/settings.h"

bool pce_HasPlainVoice(const std::string& voice) {
    static const int* const s_IsOn = portSettingsDeclare("pg_talk_blips", 0, 0, 1);
    return s_IsOn != nullptr && *s_IsOn != 0 && voice.compare(0, 14, "SE_SYS_MSG_KAG") != 0 && voice != "SE_SYS_MSG_Letter";
}
