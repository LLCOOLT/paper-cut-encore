// The Playbill's tickets, goals and gifts (port/playbill.h) are Paper Cut's own code; here is what it asks of this game
// (port/playbill_game.h): the names of the gifts, the way into Mario's bag, which file is played and how far its story is.
#include <stdio.h>
#include <string.h>

#include <string>

#include "adventure_core/core.h"
#include "evt/evt_story.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "hud/hud.h"
#include "mode_kit/kit.h"
#include "mode_kit/story.h"
#include "port/achievements.h"
#include "port/badge_builder.h"
#include "port/playbill.h"
#include "port/playbill_game.h"
#include "port/player_trouble.h"
#include "port/practice.h"
#include "port/statesync.h"
#include "pouch/pouch.h"
#include "shared/shared.h"
#include "ui/hud/hud.h"
#include "wld/fld/item/data.h"

namespace {

const char FILE_NUMBER[] = "PLAYBILL_FILE";  // in the player's save, by adventure::SetRecord

/** This game's name of a gift, by the number it has in the GameCube's version. */
const char* GetGift(int number) {
    static const struct {
        int number;
        const char* item;
    } GIFTS[] = {
        {PB_ITEM_LIFE_SHROOM, "ITEM_USE_KINKYUU_KINOKO"}, {PB_ITEM_TIMING_TUTOR, "ITEM_BADGE_TIMING_OSHIEERU"},
        {PB_ITEM_ATTACK_FX_B, "ITEM_BADGE_PIKKYORO_B"},   {PB_ITEM_ATTACK_FX_G, "ITEM_BADGE_PIKKYORO_G"},
        {PB_ITEM_ATTACK_FX_Y, "ITEM_BADGE_PIKKYORO_Y"},   {PB_ITEM_ATTACK_FX_P, "ITEM_BADGE_PIKKYORO_P"},
    };
    for (const auto& gift : GIFTS) {
        if (gift.number == number) {
            return wld::fld::item::GetData(gift.item) != nullptr ? gift.item : nullptr;
        }
    }
    return nullptr;
}

/** A mode lends Mario another bag and story: nothing of a file's own may be read or given then. */
bool IsOwnFile() { return pce::adventure::IsOwnFile() && pouch::g_PouchData != nullptr; }

int s_Loads = 0;
// Every way to another file leads through the title or the file select, where no file is played.
pce::features::EachFrame s_Frame([] {
    static bool s_WasInGame = false;
    const bool isInGame = pce::features::IsInGame();
    if (isInGame && !s_WasInGame) {
        s_Loads++;
    }
    s_WasInGame = isInGame;
});

}  // namespace

extern "C" {

int portPlaybillMenuUp(void) {
    return pce::features::IsInGame() && ui::hud::g_WinWork.openStep == ui::hud::WIN_OPEN_STEP_RUN ? 1 : 0;
}

int portPlaybillGameTainted(void) { return portPracticeTainted(); }

const char* portPlaybillGameItemName(int item) {
    const char* const gift = GetGift(item);
    if (gift == nullptr) {
        return nullptr;
    }
    // (who asks keeps the text for a moment only, but may have asked for another before)
    static std::string s_Names[8];
    static size_t s_Next = 0;
    std::string& name = s_Names[s_Next++ % 8];
    name = pce::modes::GetItemName(gift);
    return name.c_str();
}

// The GameCube's files are known by their place and the player's name. Here all are Mario's, so each has a number of its
// own instead, in its save: a new file in the place of an old one gets its gifts again.
void portPlaybillGameFile(char* out, size_t size) {
    out[0] = '\0';
    if (!IsOwnFile()) {
        return;
    }
    if (pce::adventure::GetRecord(FILE_NUMBER) == 0) {
        pce::adventure::SetRecord(FILE_NUMBER, 1 + pce::adventure::Random(0x7ffffffe));
    }
    snprintf(out, size, "%s:%d:%d", PORT_GAME_ID, static_cast<int>(pouch::g_PouchData->config.saveSlot),
             static_cast<int>(pce::adventure::GetRecord(FILE_NUMBER)));
}

int portPlaybillGameInField(void) { return IsOwnFile() && !pce::hud::IsInBattle() ? 1 : 0; }

int portPlaybillGameItemGive(int item) {
    const char* const gift = GetGift(item);
    return gift != nullptr && pouch::g_PouchData->getItem(gift) ? 1 : 0;
}

void portPlaybillGameCoinsGive(int coins) { pce::modes::AddCoins(coins); }

void portPlaybillGameCounterMax(const char* key, int value) { portAchievementCounterMax(key, value); }

int portPlaybillGameStory(int* loads) {
    *loads = s_Loads;
    if (!IsOwnFile()) {
        return -1;
    }
    const auto has = [](int step) { return pce::modes::HasReached(step); };
    return (has(STORY_STG2_00_BOGGLY_WOODS) ? 1 : 0) | (has(STORY_STG5_00_LOGBOOK) ? 2 : 0) | (has(STORY_STG8_END_AFTER_THE_BATTLE) ? 4 : 0);
}

void (*gPortBadgeComboMade)(void) = nullptr;  // (features/new_items/folding.cpp: two badges were fused)

void portPlaybillGameHooks(const PortPlaybillHooks* hooks) {
    gPortTroublePlaybill = hooks->trouble;
    gPortBadgeComboMade = hooks->badgeMade;
    portStateSyncTitleSource(hooks->titleOwn, hooks->titleNameOf);
}

}  // extern "C"
