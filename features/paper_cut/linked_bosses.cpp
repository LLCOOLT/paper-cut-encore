// What Paper Cut's pages and lists ask about Paper Mario 64's bosses (port/pm64_foes.h, pm64.h): the fights themselves are in
// linked_fights.cpp. A boss's star is kept with the rest of the linked games for the file that is played.
#include "linked_boss.h"

#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "framework/kit.h"
#include "linked_enemies.h"
#include "linked_fights.h"
#include "linked_members.h"
#include "mode_kit/kit.h"
#include "port/achievements.h"
#include "port/pm64.h"
#include "port/pm64_foes.h"
#include "port/pm64_tattle.h"
#include "port/pm64_text.h"
#include "port/replay.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "wld/btl/constants.h"

extern "C" int portPm64BossesReady(void);

namespace linked {
namespace {

using fights::FIGHT_DOJO;
using fights::FIGHT_SPM;

const int BOWSER_FIGHT_END = 10;  // (the rematch behind them has no award of its own)

std::string GetKey(int fight) {
    return (fight < FIGHT_DOJO ? "pm64_boss_" + std::to_string(fight)
            : fight < FIGHT_SPM ? "pm64_dojo_" + std::to_string(fight - FIGHT_DOJO)
                                : "linked_boss_" + std::to_string(fight));
}

/** The bosses with a page in the Tattle Log: every one that the ROM has a Tattle for, once. */
const std::vector<const Pm64Boss*>& GetEntries() {
    static const std::vector<const Pm64Boss*>& s_Entries = *[] {
        auto* const entries = new std::vector<const Pm64Boss*>;
        for (int i = 0; const Pm64Boss* const boss = fights::GetPm64Unit(i); i++) {
            bool isNew = boss->tattleMsg > 0 && boss->home == 0;
            for (const Pm64Boss* const other : *entries) {
                isNew = isNew && other->tattleMsg != boss->tattleMsg;
            }
            if (isNew) {
                entries->push_back(boss);
            }
        }
        return entries;
    }();
    return s_Entries;
}
const Pm64Boss* GetEntry(int i) { return i >= 0 && i < static_cast<int>(GetEntries().size()) ? GetEntries()[i] : nullptr; }

const char* Put(const std::string& text, char* out, int size) {
    snprintf(out, static_cast<size_t>(size), "%s", text.c_str());
    return out;
}

// A boss that is beaten gets his star, wherever he was fought. (The fight's name says which it was.)
const pce::modes::BattleFunction s_Ended([](const pce::modes::Battle& battle) {
    const int fight = fights::GetFightOf(battle.id.c_str());
    if (fight >= 0 && battle.result == wld::btl::BATTLERESULT_WIN) {
        if (!IsBossBeaten(fight)) {
            SetBossBeaten(fight);
        }
    }
});

}  // namespace

bool HasPm64Bosses() { return portPm64BossesReady() != 0; }
bool IsPm64BossBeaten(int fight) { return IsBossBeaten(fight); }

bool IsBossBeaten(int fight) { return GetKept(GetKey(fight)) != 0; }
void SetBossBeaten(int fight) {
    Keep(GetKey(fight), 1);
    if (fight < BOWSER_FIGHT_END) {
        portAchievementCounterBit("pm64_bosses", fight);
    }
    fprintf(stderr, "[linked fight] %s has a star now\n", fights::GetEnglishName(fight));
}

std::string GetBossPage(const Pm64Boss& boss) { return "PM64_BOSS_" + std::to_string(boss.tattleMsg); }
std::string GetEntryPage(int entry) { return GetEntry(entry) != nullptr ? GetBossPage(*GetEntry(entry)) : std::string(); }
bool IsBossTattled(const Pm64Boss& boss) { return GetKept("boss_tattled_" + std::to_string(boss.tattleMsg)) != 0; }
void SetBossTattled(const Pm64Boss& boss, bool isTattled) { Keep("boss_tattled_" + std::to_string(boss.tattleMsg), isTattled ? 1 : 0); }

}  // namespace linked

using namespace linked;

extern "C" {

int portPm64BossesReady(void) { return portPm64Linked() != PM64_NONE && !portStateSyncOn() && !portReplayActive(); }
int portPm64BossesOn(void) { return portPm64BossesReady() && GetSetting("pm64_bosses", 0, 0, 1) != 0; }
int portPm64BossCount(void) { return PM64_BOSS_RUSH_FIGHTS; }
const char* portPm64BossEnglish(int boss) { return boss >= 0 && boss < PM64_BOSS_RUSH_FIGHTS ? fights::GetEnglishName(boss) : ""; }
int portPm64FightHasEarly(int fight) {
    const Pm64Boss* const lead = fight >= 0 && fight < PM64_BOSS_FIGHTS ? fights::GetLead(fight) : nullptr;
    return lead != nullptr && lead->early1 > 0;
}
void portPm64BossSetBeaten(int fight) {
    if (fight >= 0 && fight < PM64_BOSS_FIGHTS) {
        SetBossBeaten(fight);
    }
}

int portPm64BossEntryCount(void) { return portPm64Linked() != PM64_NONE ? static_cast<int>(GetEntries().size()) : 0; }
const char* portPm64BossEntryEnglish(int i) { return GetEntry(i) != nullptr ? GetEntry(i)->english : ""; }
const char* portPm64BossEntryName(int i, char* out, int size) {
    const Pm64Boss* const boss = GetEntry(i);
    if (boss == nullptr || portPm64MessageUtf8(PM64_MSG(0x29, boss->nameMsg), portPm64GameLanguage(), out, static_cast<size_t>(size)) <= 0) {
        Put(boss != nullptr ? boss->english : "", out, size);
    }
    return out;
}
const char* portPm64BossEntryTattle(int i, char* out, int size) {
    const Pm64Boss* const boss = GetEntry(i);
    if (boss == nullptr || portPm64TattleText(boss->tattleMsg, boss->hp, boss->moves[0].power, out, size) <= 0) {
        Put("", out, size);
    }
    return out;
}
const char* portPm64BossEntryOwnTattle(int, int, char*, int) { return nullptr; }
int portPm64BossEntryHp(int i) { return GetEntry(i) != nullptr ? GetEntry(i)->hp : 0; }
int portPm64BossEntryLook(int i, int* sprite, int* palette, int* idle) {
    const Pm64Boss* const boss = GetEntry(i);
    if (boss == nullptr) {
        return 0;
    }
    *sprite = boss->sprite;
    *palette = boss->palette;
    *idle = boss->idle;
    return 1;
}
int portPm64BossEntryRows(int i, int over[2], int* vineA, int* vineB, float* vine) {
    const Pm64Boss* const boss = GetEntry(i);
    if (boss == nullptr) {
        return 0;
    }
    over[0] = over[1] = -1;
    for (const signed char* layer = boss->layers; layer != nullptr && layer[0] >= 0; layer += 3) {
        if (layer[0] == boss->idle) {
            over[0] = layer[1];
            over[1] = layer[2];
        }
    }
    *vineA = boss->vineA - 1;
    *vineB = boss->vineB - 1;
    *vine = boss->vineA > 0 ? static_cast<float>(boss->vine) / 0.714f : 0.0f;
    return 1;
}
int portPm64BossEntryTattled(int i) { return GetEntry(i) != nullptr && IsBossTattled(*GetEntry(i)); }
void portPm64BossEntrySetTattled(int i, int on) {
    if (GetEntry(i) != nullptr) {
        SetBossTattled(*GetEntry(i), on != 0);
    }
}

int portPm64StoryFoeLook(const char* english, int* sprite, int* palette, int* idle, int* hp) {
    Newcomer newcomer;
    if (!GetNewcomer(english, &newcomer)) {
        return 0;
    }
    *sprite = newcomer.sprite;
    *palette = newcomer.palette;
    *idle = newcomer.idle;
    *hp = newcomer.hp;
    return 1;
}

}  // extern "C"

bool linked::GetNewcomer(const char* english, Newcomer* newcomer) {
    for (int i = 0; const Pm64Boss* const foe = fights::GetPm64Unit(i); i++) {
        if (foe->home != 0 && strcmp(foe->english, english) == 0) {
            *newcomer = {foe->sprite, foe->palette, foe->idle, foe->walk, foe->hurt, foe->moves[0].row, foe->home, foe->hp, foe->moves[0].power};
            return true;
        }
    }
    return false;
}
