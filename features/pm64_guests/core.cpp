#include "pm64_guests.h"

#include <stdlib.h>

#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include "../framework/kit.h"
#include "../framework/settings.h"
#include "../paper_cut/linked_boss.h"
#include "../paper_cut/linked_members.h"
#include "../shared/shared.h"
#include "data.h"
#include "encore/features.h"
#include "port/members.h"
#include "port/pm64.h"
#include "port/replay.h"
#include "port/statesync.h"
#include "port/versus.h"
#include "pouch/pouch.h"
#include "save/data/pouch.h"
#include "save/manager.h"

namespace pce {
namespace pm64_guests {

namespace {

const char BOSS_FILE[] = "pm64_guests_bosses.txt";
const char DOJO_FILE[] = "pm64_guests_dojo.txt";

bool s_StateLoaded = false;
// Beaten boss bitmasks & dojo cleared bitmasks per save slot.
std::map<int, uint32_t> s_BossBeaten;
std::map<int, uint32_t> s_DojoBeaten;

// Active special battle state.
int s_ActiveBoss = -1;
int s_ActiveBossLoadout = 0;
bool s_ActiveBossEarly = false;
int s_ActiveDojo = -1;
bool s_RogueFloorActive = false;
int s_RogueFloorChapter = 1;
int s_DamageTakenInBattle = 0;

void EnsureStateLoaded() {
    if (s_StateLoaded) {
        return;
    }
    s_StateLoaded = true;
    for (const std::string& line : shared::ReadLines(shared::GetSaveFolder() / BOSS_FILE)) {
        const size_t eq = line.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        s_BossBeaten[atoi(line.substr(0, eq).c_str())] = static_cast<uint32_t>(strtoul(line.substr(eq + 1).c_str(), nullptr, 10));
    }
    for (const std::string& line : shared::ReadLines(shared::GetSaveFolder() / DOJO_FILE)) {
        const size_t eq = line.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        s_DojoBeaten[atoi(line.substr(0, eq).c_str())] = static_cast<uint32_t>(strtoul(line.substr(eq + 1).c_str(), nullptr, 10));
    }
}

void SaveBosses() {
    std::vector<std::string> lines = {"# PM64 beaten boss bitmasks by save slot"};
    for (const auto& entry : s_BossBeaten) {
        lines.push_back(std::to_string(entry.first) + "=" + std::to_string(entry.second));
    }
    shared::WriteLines(shared::GetSaveFolder() / BOSS_FILE, lines);
}

void SaveDojo() {
    std::vector<std::string> lines = {"# PM64 dojo cleared bitmasks by save slot"};
    for (const auto& entry : s_DojoBeaten) {
        lines.push_back(std::to_string(entry.first) + "=" + std::to_string(entry.second));
    }
    shared::WriteLines(shared::GetSaveFolder() / DOJO_FILE, lines);
}

}  // namespace

// Everything here is asked of Paper Cut's settings and of who stands in the partners' places (features/paper_cut/linked_members.h).

namespace {
bool IsOn(const char* key, int standard) { return linked::GetSetting(key, standard, 0, 1) != 0; }
int GetMember(int partnerId) { return partnerId >= 1 && partnerId <= PARTNER_COUNT ? PORT_MEMBER_PM64_FIRST + partnerId - 1 : 0; }
}  // namespace

bool IsRomLinked() { return portPm64Linked() != PM64_NONE; }

int GetPartnersMode() {
    if (!IsOn("pm64_partners", 1)) {
        return PARTNERS_OFF;
    }
    return IsOn("pm64_met_all", 0) ? PARTNERS_ALL_START : IsOn("pm64_join", 1) && linked::HasPm64Bosses() ? PARTNERS_BOSS : PARTNERS_WITH_PARTNER;
}

bool ArePartnersActive() { return linked::HasPm64Partners(); }
bool IsPartnerUnlocked(int partnerId) { return linked::IsAvailable(GetMember(partnerId)); }

bool IsPartnerWorn(int partnerId) {
    const PartnerInfo* const info = GetPartnerInfo(partnerId);
    return info != nullptr && linked::GetWornPm64(info->ttydHost) == partnerId;
}

int GetPartnerOnHost(int ttydPartyId) { return linked::GetWornPm64(ttydPartyId); }

bool IsFullFieldAbilities() { return !IsOn("pm64_field", 0); }
bool IsStylishOn() { return IsOn("pm64_stylish", 1); }
bool IsStarSpiritsCameoOn() { return IsRomLinked() && IsOn("pm64_star_spirits", 1); }
/** Not in a session, a match or a replay, whose other side hasn't got them. */
bool IsAlone() { return !portStateSyncOn() && !portVersusOn() && !portReplayActive(); }
bool IsSpiritMovesOn() { return IsRomLinked() && IsOn("pm64_spirit_moves", 1) && IsAlone(); }
bool IsStarBeamOn() { return IsRomLinked() && IsOn("pm64_star_beam", 1) && IsAlone(); }
bool IsReunionsOn() { return IsRomLinked() && IsOn("pm64_reunions", 1); }
bool IsDojoOn() { return IsRomLinked() && IsOn("pm64_dojo", 1); }
bool IsBadgesOn() { return IsRomLinked() && IsOn("pm64_badges", 0); }
bool IsRecipesOn() { return IsRomLinked() && IsOn("pm64_recipes", 0); }
bool IsTtydLookOn() { return IsOn("pm64_paper_look", 0); }
bool IsSpritesSmooth() { return IsOn("pm64_sprite_smooth", 0); }

int GetCurrentSaveSlot() {
    if (save::g_Manager != nullptr && save::g_Manager->m_Pouch != nullptr) {
        return save::g_Manager->m_Pouch->m_Slot;
    }
    return 0;
}

int GetActiveBossIndex() { return s_ActiveBoss; }
int GetActiveDojoIndex() { return s_ActiveDojo; }

void SetActiveBossFight(int bossIndex, int loadout, bool earlyVersion) {
    s_ActiveBoss = bossIndex;
    s_ActiveBossLoadout = loadout;
    s_ActiveBossEarly = earlyVersion;
    s_ActiveDojo = -1;
}

void SetActiveDojoFight(int dojoIndex) {
    s_ActiveDojo = dojoIndex;
    s_ActiveBoss = -1;
}

void ClearActiveSpecialFight() {
    s_ActiveBoss = -1;
    s_ActiveDojo = -1;
}

int GetCurrentChapterDepth() {
    if (s_RogueFloorActive) {
        return s_RogueFloorChapter;
    }
    if (pouch::g_PouchData != nullptr) {
        return DepthOfLevel(pouch::g_PouchData->level);
    }
    return 0;
}

bool IsBossBeatenForSlot(int bossIndex) {
    EnsureStateLoaded();
    auto found = s_BossBeaten.find(GetCurrentSaveSlot());
    return found != s_BossBeaten.end() && (found->second & (1u << bossIndex)) != 0;
}

void MarkBossBeaten(int bossIndex) {
    if (bossIndex < 0 || bossIndex >= BOSS_COUNT) {
        return;
    }
    EnsureStateLoaded();
    s_BossBeaten[GetCurrentSaveSlot()] |= (1u << bossIndex);
    SaveBosses();
}

bool IsDojoBeatenForSlot(int dojoIndex) {
    EnsureStateLoaded();
    auto found = s_DojoBeaten.find(GetCurrentSaveSlot());
    return found != s_DojoBeaten.end() && (found->second & (1u << dojoIndex)) != 0;
}

void MarkDojoBeaten(int dojoIndex) {
    if (dojoIndex < 0 || dojoIndex >= DOJO_COUNT) {
        return;
    }
    EnsureStateLoaded();
    s_DojoBeaten[GetCurrentSaveSlot()] |= (1u << dojoIndex);
    SaveDojo();
}

bool IsReadyForRoguelike() { return IsRomLinked() && (IsOn("pm64_enemies", 0) || ArePartnersActive()); }

void SetRoguelikeFloorActive(bool active, int chapterDepth) {
    s_RogueFloorActive = active;
    s_RogueFloorChapter = std::min(std::max(chapterDepth, 0), 8);
}

bool IsRoguelikeFloorActive() { return s_RogueFloorActive && IsRomLinked(); }
int GetRoguelikeFloorChapter() { return s_RogueFloorChapter; }

void RecordDamageTaken(int dmg) {
    if (dmg > 0) {
        s_DamageTakenInBattle += dmg;
    }
}

int ConsumeDamageTakenForPayOff() {
    const int total = s_DamageTakenInBattle;
    s_DamageTakenInBattle = 0;
    return total;
}

}  // namespace pm64_guests
}  // namespace pce
