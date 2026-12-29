#pragma once
// Super Paper Mario bosses and foes catalog, progression tracker, and battle-mode hooks.

#include "types.h"

namespace pce {
namespace spm_guests {

struct SpmBossDef {
    const char* name;
    int unlockChapter;
    int hp;
    int atk;
    int def;
    int coinReward;
    const char* badgeReward;
};

struct SpmFoeDef {
    const char* name;
    const char* hostTtydKind;
    bool isCousin;
    int atkAdd;
    int defAdd;
    const char* tattle;
};

int GetSpmBossCount();
const SpmBossDef* GetSpmBoss(int index);
bool IsSpmBossBeaten(int index);
int GetSpmBossesBeatenCount();
void OpenSpmBossesHubPage();

int GetSpmFoeCount();
const SpmFoeDef* GetSpmFoe(int index);
bool IsSpmFoeSeen(int index);
int GetSpmFoesSeenCount();
void MarkSpmFoeSeen(int index);
bool ShouldUseSpmFoe(u32 battleSeed);

}  // namespace spm_guests
}  // namespace pce
