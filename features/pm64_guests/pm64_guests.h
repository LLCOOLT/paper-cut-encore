#pragma once
// Public interface for Paper Mario 64 Guests and the Roguelike floors hook.
// Safe null-checked when no cartridge is linked.

#include <stdint.h>

namespace pce {
namespace pm64_guests {

enum PartnersMode {
    PARTNERS_OFF = 0,
    PARTNERS_BOSS = 1,
    PARTNERS_WITH_PARTNER = 2,
    PARTNERS_ALL_START = 3,
};

// --- Feature option queries (Paper Cut's settings) ---
bool IsRomLinked();
int GetPartnersMode();
bool ArePartnersActive();
bool IsPartnerUnlocked(int partnerId);   // 1..8
bool IsPartnerWorn(int partnerId);       // 1..8
int GetPartnerOnHost(int ttydPartyId);   // returns 1..8 or 0
bool IsFullFieldAbilities();
bool IsStylishOn();
bool IsStarSpiritsCameoOn();
bool IsSpiritMovesOn();
bool IsStarBeamOn();
bool IsReunionsOn();
bool IsDojoOn();
bool IsBadgesOn();
bool IsRecipesOn();
bool IsTtydLookOn();
bool IsSpritesSmooth();

// --- Runtime state shared across pm64_guests modules ---
int GetCurrentSaveSlot();
int GetActiveBossIndex();       // -1 none, 0..BossCount-1
int GetActiveDojoIndex();       // -1 none, 0..4
void SetActiveBossFight(int bossIndex, int loadout, bool earlyVersion);
void SetActiveDojoFight(int dojoIndex);
void ClearActiveSpecialFight();
int GetCurrentChapterDepth();

// --- Roguelike Paper Mario 64 floors hook ---
bool IsReadyForRoguelike();
void SetRoguelikeFloorActive(bool active, int chapterDepth);
bool IsRoguelikeFloorActive();
int GetRoguelikeFloorChapter();

void MarkBossBeaten(int bossIndex);
void MarkDojoBeaten(int dojoIndex);
void RecordDamageTaken(int dmg);
int ConsumeDamageTakenForPayOff();

}  // namespace pm64_guests
}  // namespace pce
