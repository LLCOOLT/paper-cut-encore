// Small answers for Paper Cut's code: things of the GameCube game's rules, which this game doesn't
// have or has always, and a few numbers of the file in play.
#include "adventure_core/core.h"
#include "port/dual_text.h"
#include "port/gameplus.h"
#include "port/ledge_drops.h"
#include "port/player_menu.h"
#include "port/run_rules.h"
#include "port/settings.h"
#include "port/spring_ceiling.h"
#include "shared/shared.h"
#include "sys/system.h"

namespace {

using namespace pce;

/** The remake's own ways on the field, which Paper Cut adds as options. Here they are the game's; back to the original's leads original_rules.inc. */
const char* const OWN_WAYS[] = {
    "remake_ledge_drops", "remake_spring_ceiling", "remake_notice_range", "remake_projectile_hurt", "remake_pipe_a",
    "remake_field_hammer", "remake_koops_aim", "remake_plane_steady", "remake_yoshi", "remake_guard_stance",
};

int IsNeverShown() { return 0; }

void HideOwnWays() {
    static bool s_IsDone = false;
    if (!s_IsDone) {
        s_IsDone = true;
        for (const char* const key : OWN_WAYS) {
            portSettingsSetShown(key, IsNeverShown);
        }
    }
}
shared::EachFrame s_Frame(HideOwnWays);

int GetRecord(const char* name) { return shared::IsInGame() ? adventure::GetRecord(name) : 0; }

}  // namespace

extern "C" {

// ---------------------------------------------------------------------------------------------------------------------
// The second language
// Missing: Paper Cut's own line under a message. This game shows its second language itself (features/second_language).
// ---------------------------------------------------------------------------------------------------------------------

void portDualTextMessage(const void*, const char*) {}
void portDualTextAppend(const void*, const char*) {}
void portDualTextPage(const void*, int) {}
void portDualTextClosed(const void*) {}

// ---------------------------------------------------------------------------------------------------------------------
// The rules of a run, as the file keeps them (features/run_rules)
// ---------------------------------------------------------------------------------------------------------------------

int portRunRulesGone(void) { return GetRecord("RUN_GONE"); }
int portRunRulesBenched(void) { return GetRecord("RUN_BENCHED"); }
int portRunRulesOne(void) { return GetRecord("RUN_ONE"); }

// ---------------------------------------------------------------------------------------------------------------------
// The field
// ---------------------------------------------------------------------------------------------------------------------

// Mario can walk off the ledges here, and hits his head on a low ceiling: Paper Cut took both from this game.
int portLedgeDrops(void) { return 1; }
const char* portLedgeDropsKey(void) { return "remake_ledge_drops"; }
int portSpringCeiling(void) { return 1; }
const char* portSpringCeilingKey(void) { return "remake_spring_ceiling"; }

// (this game's touch controls run by the stick or by "Auto-run": there is no button of its own)
int gPortSprintTouch = 0;

int portPlayerMenuStartMenuUp(void) { return shared::IsInGame() && (sys::GetActiveSystemFlags() & sys::SYSTEM_FLAG_MENU) != 0 ? 1 : 0; }

}  // extern "C"
