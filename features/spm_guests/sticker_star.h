#pragma once
// Sticker Star Kersti companion, Royal Sticker Bosses, Things shop, and Cousin Looks.

#include "types.h"

namespace pce {
namespace spm_guests {

struct SsBossDef {
    const char* name;
    const char* royalSticker;
    int unlockChapter;
    int hp;
    int atk;
    int coinReward;
};

struct SsThingDef {
    const char* name;
    int price;
    int unlockChapter;
    const char* effect;
};

bool IsKerstiEnabled();
void AskKersti();

int GetSsBossCount();
const SsBossDef* GetSsBoss(int index);
bool IsSsBossBeaten(int index);
int GetSsBossesBeatenCount();

int GetSsThingCount();
const SsThingDef* GetSsThing(int index);
bool IsSsThingOwned(int index);
int GetSsThingsOwnedCount();
void OpenSsShopHubPage();

int GetSsLookTribeCount();
const char* GetSsLookTribeName(int index);
bool AreSsLooksEnabled();

}  // namespace spm_guests
}  // namespace pce
