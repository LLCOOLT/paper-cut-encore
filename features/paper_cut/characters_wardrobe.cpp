// Paper Cut's Wardrobe in this game: its settings and page (settings/features/cosmetics_*.cpp), and what its list of rows
// (port/wardrobe_rows.h) asks of the game. The pictures are changed in features/wardrobe, the list is drawn in
// features/pause_tabs.
#include <stdio.h>

#include <string>

#include "features/cosmetics_rules.h"
#include "framework/kit.h"
#include "port/brothers.h"
#include "port/costume.h"
#include "port/gold_look.h"
#include "port/peach_hair.h"
#include "port/pm64.h"
#include "port/pm64_media.h"
#include "port/savestate.h"
#include "port/wardrobe_rows.h"
#include "pouch/pouch.h"
#include "shared/shared.h"
#include "wld/chr/chr.h"
#include "wld/fld/party/manager.h"
#include "wld/fld/party/party.h"

using namespace pce;

namespace {

const int YOSHI_COLOURS = 7;

bool s_IsYoshiOld = false;  // the one in the field still has the colour before

// The rows have to be there before the settings are read.
const bool s_IsAdded = [] {
    cosmetics::addPage();
    portGoldLookChosen();
    portPeachPonytailOn();
    portCostumeCurrent();
    return true;
}();

/**
 * The Yoshi who walks behind Mario is made anew where he stands, in his new colour: his files are chosen as he is made.
 * Not proven in play.
 */
void RenewYoshi() {
    wld::fld::party::Manager* manager = wld::fld::party::g_Manager;
    if (!s_IsYoshiOld || manager == nullptr || !features::IsFieldFree()) {
        return;
    }
    s_IsYoshiOld = false;
    for (wld::fld::party::Party* old : manager->getActivePartyList()) {
        if (old->m_PartyMemberType != pouch::PARTY_YOSHI || !old->m_Target.isSecond) {
            continue;
        }
        const std::string name = old->m_Name;
        wld::fld::party::EntryParam param;
        param.first = true;
        param.follower = false;
        param.name = name.c_str();
        param.data = old->m_Data;
        param.pos = old->getPos();
        manager->removeParty(old);
        old->m_StatusFlags |= wld::chr::STATUS_REMOVABLE;
        manager->addParty(manager->create(param).get(), false);
        return;
    }
}

features::EachFrame s_Frame(RenewYoshi);

}  // namespace

extern "C" {

// A row with nothing behind it: Mario as Paper Mario 64's sprite without that game. (A partner's skin row stays without any
// skin too: it tells the player that a character pack goes in the mods folder.)
int portWardrobeRowFits(const PortWardrobeRow* row) { return row->kind != PORT_WARD_PM64 || portPm64Linked() != PM64_NONE; }

int portWardrobeYoshiColour(void) {
    return pouch::g_PouchData != nullptr ? pouch::g_PouchData->party[pouch::PARTY_YOSHI].color % YOSHI_COLOURS : 0;
}

void portWardrobeYoshiStep(int dir) {
    if (pouch::g_PouchData == nullptr || !features::IsInGame() || portWardrobeYoshiLocked()) {
        return;
    }
    const int colour = ((portWardrobeYoshiColour() + dir) % YOSHI_COLOURS + YOSHI_COLOURS) % YOSHI_COLOURS;
    pouch::g_PouchData->party[pouch::PARTY_YOSHI].color = static_cast<u8>(colour);
    s_IsYoshiOld = true;
}

// Missing: the colours that the others of an online session wear. Everybody's Mario has the same pictures in this game, and a
// colour is painted on them, so each player sees his own.
int portCosmeticsSlotPlayer(int) { return 0; }
int portCosmeticsOthersShown(void) { return 0; }

// Luigi is the second player's while the brothers play. (Weak: whoever has more to say about them says it instead.)
__attribute__((weak)) int portBrothersOn(void) { return portBrothersSetting(); }

// A notice that is already in the menu's language.
__attribute__((weak)) void portSaveStateNotice(const char* text) { portSaveStateNoticeMade(text, text); }

}  // extern "C"
