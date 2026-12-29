// An enemy that hangs from the ceiling does so only on a stage that has one. The game's own battles see to that themselves; those
// of the modes, the battle maker and the remix put any enemy on any stage.
#include "encore/foe_place.h"

#include <stdio.h>
#include <string.h>

#include "versus/sides.h"
#include "wld/btl/battle.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/unit_fix_data.h"

using wld::btl::data::ENTRYUNIT;

namespace {

const f32 FLY_HEIGHT = 40.0f;  // of every winged one of this family in the game's battles

bool EndsWith(const char* text, const char* end) {
    const size_t length = strlen(text), rest = strlen(end);
    return length >= rest && strcmp(text + length - rest, end) == 0;
}

/** The Buzzy Beetles' family: their first number is not 0 for those who cling to the ceiling. */
bool IsBeetle(const char* name) { return EndsWith(name, "メット"); }
bool HasWings(const char* name) { return strstr(name, "パタ") != nullptr; }

}  // namespace

ENTRYUNIT* pce_PlaceFoe(ENTRYUNIT* entry, ENTRYUNIT* own) {
    // The Swoopers' kinds: their first number is 1 for those who start in flight, else they hang.
    const char SWOOPER[] = "バサバサ";
    const char CEILING_STAGE[] = "stg3_2";  // the only stage on which the game itself hangs one
    entry = pce::versus::Mirror(entry, own);
    if (entry->m_Name == nullptr || entry->m_Alliance != wld::btl::unit::BTL_BELONG_MONSTER ||
        wld::btl::g_BattleWork->m_FieldBattleInfo == nullptr) {
        return entry;
    }
    const bool isSwooper = strncmp(entry->m_Name, SWOOPER, sizeof(SWOOPER) - 1) == 0;
    const bool hangs = isSwooper ? entry->m_UnitWork[0] != 1 : IsBeetle(entry->m_Name) && entry->m_UnitWork[0] != 0;
    const std::string& stage = wld::btl::g_BattleWork->m_FieldBattleInfo->m_StageModelName;
    if (!hangs || stage.empty() || stage == CEILING_STAGE) {
        return entry;
    }
    memcpy(static_cast<void*>(own), entry, sizeof(ENTRYUNIT));
    own->m_UnitWork[0] = isSwooper ? 1 : 0;
    if (!isSwooper) {
        own->m_Position.set_y(HasWings(entry->m_Name) ? FLY_HEIGHT : 0.0f);
    }
    fprintf(stderr, "[battle] no ceiling on %s: %s\n", stage.c_str(),
            isSwooper ? "a Swooper starts in flight" : HasWings(entry->m_Name) ? "a Parabuzzy flies" : "a Buzzy Beetle stands on the floor");
    return own;
}
