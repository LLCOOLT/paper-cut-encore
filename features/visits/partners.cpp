// After the story, each partner who isn't walking with Mario waits at a place of his own, talks, and comes along if asked.
#include <string>
#include <vector>

#include "achievements/achievements.h"
#include "as/context.h"
#include "as/handle.h"
#include "as/manager.h"
#include "as/string.h"
#include "encore/features.h"
#include "framework/kit.h"
#include "pages/pages.h"
#include "port/discover.h"
#include "pouch/pouch.h"
#include "story_extras/people.h"
#include "wld/fld/constants.h"
#include "wld/fld/manager.h"
#include "wld/fld/party/party.h"

namespace pce {
namespace {

using pages::GetText;

bool IsHome(s32 partner) {
    const pouch::PouchData* pouch = pouch::g_PouchData;
    return pce_GetOption("visits.partners_home") != 0 && pouch->party[partner].joined && !pouch->party[partner].away &&
           pouch->followingParty != partner && people::IsStoryAt("STG8_END");
}

/** "A" at first, "B" from half of the Star Pieces and Shine Sprites on, "C" with all of them. */
const char* GetLine() {
    const achievements::Totals totals = achievements::GetTotals();
    const s32 found = totals.starPieces.count + totals.shines.count;
    const s32 all = totals.starPieces.all + totals.shines.all;
    return found >= all ? "C" : found * 2 >= all ? "B" : "A";
}

/** The partner who joins once the window is closed and Mario can walk again; 0 for none. */
s32 s_Joining = 0;

/** Changes the partner in the way the game's own partner menu does. */
void Join(s32 partner) {
    as::ContextHandle context = as::g_Manager->createNamedContext("ui_party_change", as::ScriptHandle(), "void party::ui_party_change()", 0,
                                                                  wld::fld::RUN_CTRL_MENU, as::CONTEXT_MAIN_THREAD);
    if (as::Context* change = context.get()) {
        change->m_LocalWork[0] = as::string(wld::fld::party::g_PartyNames[partner]);
        as::g_Manager->executeContext(context);
    }
}
features::EachFrame s_Frame([] {
    if (s_Joining == 0) {
        return;
    }
    if (!features::IsInGame()) {
        s_Joining = 0;
    } else if (features::IsFieldFree()) {
        Join(s_Joining);
        s_Joining = 0;
    }
});

template <s32 Partner>
bool IsWanted() {
    return IsHome(Partner);
}
template <s32 Partner>
void Talk() {
    portDiscoverUsed("partners_home");
    const std::string label = "VISITS_" + std::to_string(Partner) + "_" + GetLine();
    pages::Page page;
    page.text = [label] { return GetText(label); };
    page.rows = [] {
        return std::vector<pages::Row>{{GetText("VISITS_JOIN"),
                                        [] {
                                            pages::CloseAll();
                                            people::Dismiss();
                                            s_Joining = Partner;
                                            pages::OpenText(GetText("VISITS_GO"));
                                        }},
                                       {GetText(Partner == pouch::PARTY_YOSHI ? "VISITS_BYE_GONZALES" : "VISITS_BYE"), [] { pages::CloseAll(); }}};
    };
    pages::Open(page);
}

// The places are those of the GameCube version of this feature, moved as the game moved its own people there. That nothing
// is in the way in this version is not proven.
const people::Register s_Goombella({"visits_1", "クリスチーヌ", "gor_02", 40.0f, 0.0f, 2.5f, 270.0f, IsWanted<1>, Talk<1>});
const people::Register s_Koops({"visits_2", "ノコタロウ", "nok_01", 60.0f, 0.0f, -10.0f, 270.0f, IsWanted<2>, Talk<2>});
const people::Register s_Bobbery({"visits_3", "バレル", "gor_00", 35.0f, 0.0f, -45.5f, 270.0f, IsWanted<3>, Talk<3>});
const people::Register s_Yoshi({"visits_4", "チビヨッシー", "tou_01", 45.0f, 1.0f, -15.0f, 270.0f, IsWanted<4>, Talk<4>});
const people::Register s_Flurrie({"visits_5", "クラウダ", "win_03", 74.0f, 0.0f, 4.0f, 270.0f, IsWanted<5>, Talk<5>});
const people::Register s_Vivian({"visits_6", "ビビアン", "usu_00", -5.0f, 0.0f, -13.0f, 90.0f, IsWanted<6>, Talk<6>});
const people::Register s_Mowz({"visits_7", "チュチュリーナ", "gor_03", -40.0f, 0.5f, 7.5f, 90.0f, IsWanted<7>, Talk<7>});

}  // namespace
}  // namespace pce
