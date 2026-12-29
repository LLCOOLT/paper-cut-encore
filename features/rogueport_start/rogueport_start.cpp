// Paper Cut's "Start in Rogueport" (rogueport_start: 0 off, 1 offered, 2 always): a new file begins in the plaza, just after
// Goombella has joined. Both ask in the file select, "always" with Rogueport first, as in Paper Cut (port/src/common/new_file_pick_pc.c); a new
// file from the launcher, which passes the file select by, is asked on the field.

#include <algorithm>
#include <cstring>
#include <utility>

#include "encore/features.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "game_ui/game_ui.h"
#include "port/achievements.h"
#include "port/settings.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "travel/travel.h"
#include "wld/fld/manager.h"
#include "wld/fld/party/manager.h"
#include "wld/fld/party/party.h"
#include "wld/fld/player/player.h"

s32 pce_RunAdventureSetup(s32 slot);  // features/adventure_setup
int pce_TakeBootRogueport();  // features/paper_cut/launcher_saves.cpp

namespace {
// The file's own mark that it began here. The achievement for this start and chapter 1 needs it: a file begun in the file
// select has no record yet to count in.
const char MARK[] = "GSWF_PCE_ROGUEPORT_START";

bool s_Offered = false;
int s_Choice = -1;  // what the file select was told: 1 Rogueport, 0 the beginning, -1 nothing
bool s_IsAsking = false;
bool s_HasToPlace = false;  // the file has just begun: Goombella isn't beside Mario yet

/** The question in the file select, before the file begins: 1 while it is up, 0 answered, -1 back to the files. */
int Ask() {
    const int* const setting = portSettingsFind("rogueport_start");
    if (!s_IsAsking) {
        s_Choice = -1;
        if (setting == nullptr || *setting == 0) {
            return 0;
        }
        s_IsAsking = true;
        const auto choose = [](int choice) {
            return [choice] {
                s_Choice = choice;
                pce::game_ui::CloseList();
            };
        };
        const auto text = [](const char* english) { return pce::features::ToWide(portTr(english)); };
        pce::game_ui::ListPage page;
        page.title = [text] { return text("Start in Rogueport"); };
        const bool isFirst = *setting == 2;  // both ways are always there: "Always" only puts Rogueport first
        page.rows = [text, choose, isFirst] {
            std::vector<pce::game_ui::ListRow> rows = {
                {text("Start from the beginning"), u"", text("The whole opening: the letter, the ship and the harbour."), choose(0)},
                {text("Start in Rogueport"), u"", text("In the plaza with Goombella: the opening done."), choose(1)},
            };
            if (isFirst) {
                std::swap(rows[0], rows[1]);
            }
            return rows;
        };
        pce::game_ui::OpenList(page);
        return 1;
    }
    if (pce::game_ui::IsListOpen()) {
        return 1;
    }
    s_IsAsking = false;
    return s_Choice >= 0 ? 0 : -1;
}
void ApplyRogueportStart() {
    pouch::PouchData& pouch = *pouch::g_PouchData;
    strcpy(pouch.gswEvent, "STG0_07");
    pouch::g_Switch->setGswf("GSWF_GOR_00_KURI_START", true);
    // (no Magical Map: this game never hands it out as an item, and a file that has played the opening has none)
    pouch.starPoint = static_cast<s16>(std::min(pouch.starPoint + pce_RunEvent("star_points", std::max(0, (20 - pouch.level) / 2)), 99));
    pouch::PouchParty& goombella = pouch.party[pouch::PARTY_CHRISTINE];
    goombella.joined = true;
    pouch.followingParty = pouch::PARTY_CHRISTINE;
    pouch.revisePartyParam();
    goombella.hp = goombella.maxHp;
    pouch::g_Switch->setGswf(MARK, true);
    s_HasToPlace = true;
}
}  // namespace

/** The pages of an empty file, one after the other, as the file select asks for them in each frame; as Ask. */
s32 pce_RunNewFilePages(s32 slot) {
    static bool s_IsSetUp = false;
    if (!s_IsSetUp) {
        const s32 result = pce_RunAdventureSetup(slot);
        if (result != 0) {
            return result;
        }
        s_IsSetUp = true;
    }
    const int result = Ask();
    s_IsSetUp = result == 1;
    return result;
}

bool pce_StartInRogueport() {
    const int* const setting = portSettingsFind("rogueport_start");
    // The launcher asks before the game starts, so there is nothing to offer then.
    const int asked = s_Choice, booted = pce_TakeBootRogueport();
    s_Choice = -1;
    const int chosen = booted >= 0 ? booted : asked;
    const int mode = chosen >= 0 ? chosen * 2 : setting != nullptr ? *setting : 0;
    if (mode == 0) {
        return false;
    }
    if (mode == 1) {  // offer
        s_Offered = true;
        return false;
    }
    ApplyRogueportStart();
    return true;
}

pce::features::EachFrame s_CountFrame([] {
    if (pce::features::IsInGame() && !pce::features::IsModeOn() && pouch::g_Switch != nullptr && portAchievementCounter("quick_start") == 0 &&
        pouch::g_Switch->getGswf(MARK)) {
        portAchievementCounterMax("quick_start", 1);
    }
});

pce::features::EachFrame s_OfferFrame([] {
    if (!s_Offered || !pce::features::IsFieldFree() || pce::features::IsPageOpen()) {
        return;
    }
    s_Offered = false;
    pce::features::Page page;
    page.text = [] { return pce::features::GetText("ROGUEPORT_START_ASK"); };
    page.rows = [] {
        return std::vector<pce::features::Page::Row>{
            {pce::features::GetText("ROGUEPORT_START_YES"), [] {
                ApplyRogueportStart();
                pce::features::ClosePage();
                pce::travel::RequestTravel("gor_01", "s_bero");  // (the file has begun at home)
            }},
            {pce::features::GetText("ROGUEPORT_START_NO"), [] { pce::features::ClosePage(); }},
        };
    };
    pce::features::OpenPage(page);
});

// A partner begins where Mario stands and only steps aside once he walks. Here nobody has walked in, so she is put beside him.
pce::features::EachFrame s_PlaceFrame([] {
    if (!s_HasToPlace || !pce::features::IsInGame() || wld::fld::g_Manager == nullptr || wld::fld::g_Manager->m_PartyManager == nullptr) {
        return;
    }
    const wld::fld::player::Player* const mario = pce::features::GetPlayer();
    wld::fld::party::Party* const partner = wld::fld::g_Manager->m_PartyManager->m_Following;
    if (mario == nullptr || partner == nullptr) {
        return;
    }
    s_HasToPlace = !pce::features::IsFieldFree();  // (from the first picture on, and once more when the way in is over)
    const f32 BESIDE = 4.0f;
    const math::Vec3 at(mario->m_Position.get_x() - BESIDE, mario->m_Position.get_y(), mario->m_Position.get_z());
    partner->m_Position = partner->m_SetPos = partner->m_SetPosPrev = at;
    partner->markPositionChanged();
    partner->resetFollow(true);
});
