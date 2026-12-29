// Lord Crump of the prologue, fought again: Goombella's lessons for the first battle aren't given anew. They are all that his
// phase event does (Paper Cut leaves them out by the same measure: the story is past that fight).
#include "encore/boss_lessons.h"

#include <string.h>

#include "framework/kit.h"
#include "mode_kit/kit.h"
#include "mode_kit/story.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"

namespace {

using namespace wld::btl;

const int STORY_AFTER_THE_FIGHT = 6;  // the prologue's "1000 X-Nauts (After)"
bool s_IsTeacherIdle = false;

/** The Goombella who gives the lessons stands where Mario's partner does: she stays unseen beside one. */
pce::features::EachFrame s_Frame([] {
    if (!s_IsTeacherIdle || g_BattleWork == nullptr) {
        return;
    }
    if (!g_BattleWork->m_Active) {
        s_IsTeacherIdle = false;
        return;
    }
    unit::BTLUNIT* teacher = nullptr;
    bool hasPartner = false;
    for (unit::BTLUNIT* unit : g_BattleWork->m_Units) {
        if (unit != nullptr && unit->m_KindId == UNITKIND_NPC && strstr(unit->m_Kind.c_str(), "CHRISTINE") != nullptr) {
            teacher = unit;
        }
        hasPartner = hasPartner || (unit != nullptr && unit->m_KindId == UNITKIND_PARTY);
    }
    if (teacher != nullptr && hasPartner) {
        teacher->m_Attribute |= unit::UNITATTR_DispOff | unit::UNITATTR_NoShadow;
    }
});

}  // namespace

bool pce_IsLessonOver(const char* name) {
    static const char LESSONS[] = "bossKanbu1_phase_event";
    if (name == nullptr || strcmp(name, LESSONS) != 0 || !pce::modes::HasReached(STORY_AFTER_THE_FIGHT)) {
        return false;
    }
    s_IsTeacherIdle = true;
    return true;
}
