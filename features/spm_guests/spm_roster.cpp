#include "spm_roster.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include "encore/features.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "pouch/pouch.h"
#include "shared/shared.h"

namespace pce {
namespace spm_guests {
namespace {

constexpr char BOSSES_FILE[] = "spm_guests_spm_bosses.txt";
constexpr char FOES_FILE[] = "spm_guests_spm_foes.txt";

const SpmBossDef kSpmBosses[] = {
    {"Fracktail", 1, 55, 5, 1, 80, "BADGE_POWER_PLUS"},
    {"O'Chunks", 2, 65, 6, 1, 90, "BADGE_DAMAGE_DODGE"},
    {"Francis", 3, 75, 6, 0, 100, "BADGE_HP_PLUS"},
    {"Mimi", 4, 80, 7, 2, 110, "BADGE_FP_PLUS"},
    {"Mr. L & Brobot", 5, 95, 8, 2, 125, "BADGE_DEFEND_PLUS"},
    {"Dimentio", 6, 105, 9, 1, 140, "BADGE_QUICK_CHANGE"},
    {"Bonechill", 7, 115, 9, 2, 160, "BADGE_FEELING_FINE"},
    {"Count Bleck", 8, 130, 10, 2, 200, "BADGE_ALL_OR_NOTHING"},
};
constexpr int BOSS_COUNT = static_cast<int>(sizeof(kSpmBosses) / sizeof(kSpmBosses[0]));

const SpmFoeDef kSpmFoes[] = {
    {"Goomba (SPM)", "Goomba", true, 0, 0, "A classic Goomba flipped straight out of Flipside."},
    {"Koopa Troopa (SPM)", "Koopa Troopa", true, 0, 0, "A shell-spinning cousin from the Bitlands."},
    {"Koopatrol (SPM)", "Koopatrol", true, 0, 1, "Armored guard patrolling Castle Bleck."},
    {"Dull Bones (SPM)", "Dull Bones", true, 0, 0, "Rattling skeleton straight from the Underwhere."},
    {"Ruff Puff (SPM)", "Ruff Puff", true, 1, 0, "Crackling cloud roaming high above the clouds."},
    {"Squiglet", "Spiky Goomba", false, 0, 0, "Tiny stubby pest that likes to hop in squads."},
    {"Sproing-Oing", "Hyper Goomba", false, 1, 0, "Springy hopper whose landing leaves foes dizzy."},
    {"Cherbil", "Frost Piranha", false, 0, 1, "Icy breath cloud that chills and lulls to sleep."},
    {"Tileoid", "Cleft", false, 0, 2, "Geometric block crawler with rigid plating."},
    {"Ninjoe", "Shy Guy", false, 2, 0, "Stealthy throwing-star rogue from Sammer's Kingdom."},
    {"Skellobit", "Dry Bones", false, 1, 1, "Tough spear-toting guard from the Underwhere."},
    {"Shlurp", "Chain Chomp", false, 0, 3, "Gulp-happy brute defeated by heavy blasts."},
};
constexpr int FOE_COUNT = static_cast<int>(sizeof(kSpmFoes) / sizeof(kSpmFoes[0]));

u32 s_BossMask = 0;
u32 s_FoeSeenMask = 0;
bool s_Loaded = false;

void EnsureLoaded() {
    if (s_Loaded) return;
    s_Loaded = true;
    const std::vector<std::string> bossLines = shared::ReadLines(shared::GetSaveFolder() / BOSSES_FILE);
    if (!bossLines.empty()) s_BossMask = static_cast<u32>(strtoul(bossLines[0].c_str(), nullptr, 16));
    const std::vector<std::string> foeLines = shared::ReadLines(shared::GetSaveFolder() / FOES_FILE);
    if (!foeLines.empty()) s_FoeSeenMask = static_cast<u32>(strtoul(foeLines[0].c_str(), nullptr, 16));
}

void SaveBossMask() {
    char hex[32];
    snprintf(hex, sizeof(hex), "%08x", s_BossMask);
    shared::WriteLines(shared::GetSaveFolder() / BOSSES_FILE, {hex});
}

void SaveFoeMask() {
    char hex[32];
    snprintf(hex, sizeof(hex), "%08x", s_FoeSeenMask);
    shared::WriteLines(shared::GetSaveFolder() / FOES_FILE, {hex});
}

void OpenFoesListPage() {
    shared::Page page;
    page.text = [] {
        return shared::GetText("SPM_GUESTS_SPM_BOSSES_TEXT",
                               {features::ToWide(std::to_string(GetSpmBossesBeatenCount())),
                                features::ToWide(std::to_string(GetSpmFoesSeenCount())),
                                features::ToWide(std::to_string(FOE_COUNT))});
    };
    page.rows = [] {
        std::vector<shared::Row> rows;
        for (int i = 0; i < FOE_COUNT; i++) {
            const SpmFoeDef& foe = kSpmFoes[i];
            const std::u16string kind = foe.isCousin ? u"Cousin" : u"Original";
            const std::u16string label = shared::GetText("SPM_GUESTS_FOE_STATUS",
                                                         {features::ToWide(foe.name), kind, features::ToWide(foe.hostTtydKind)});
            rows.push_back({label, [i] {
                MarkSpmFoeSeen(i);
                shared::OpenMessage(features::ToWide(kSpmFoes[i].tattle));
            }});
        }
        return rows;
    };
    shared::OpenPage(page);
}

void OpenSingleBossPage(int index) {
    shared::Page page;
    page.text = [index] {
        const SpmBossDef& b = kSpmBosses[index];
        return features::ToWide(std::string(b.name) + " (Ch." + std::to_string(b.unlockChapter) +
                                ")\nHP " + std::to_string(b.hp) + " | ATK " + std::to_string(b.atk) +
                                " | DEF " + std::to_string(b.def) + "\nFirst-win reward: " +
                                std::to_string(b.coinReward) + " coins");
    };
    page.rows = [index] {
        std::vector<shared::Row> rows;
        const bool beaten = IsSpmBossBeaten(index);
        if (!beaten) {
            rows.push_back({shared::GetText("SPM_GUESTS_BOSS_MARK_BEATEN",
                                            {features::ToWide(std::to_string(kSpmBosses[index].coinReward))}),
                            [index] {
                                EnsureLoaded();
                                if ((s_BossMask & (1u << index)) == 0) {
                                    s_BossMask |= (1u << index);
                                    SaveBossMask();
                                    if (pouch::g_PouchData != nullptr) {
                                        pouch::g_PouchData->coin = static_cast<s16>(std::min<int>(
                                            pouch::g_PouchData->coin + kSpmBosses[index].coinReward, pouch::COIN_MAX));
                                    }
                                    shared::ShowNotice(shared::GetText(
                                        "SPM_GUESTS_BOSS_BEATEN_NOTICE",
                                        {features::ToWide(kSpmBosses[index].name),
                                         features::ToWide(std::to_string(kSpmBosses[index].coinReward))}));
                                }
                                shared::ClosePage();
                            }});
        } else {
            rows.push_back({shared::GetText("SPM_GUESTS_BOSS_RESET"), [index] {
                EnsureLoaded();
                s_BossMask &= ~(1u << index);
                SaveBossMask();
                shared::ClosePage();
            }});
        }
        return rows;
    };
    shared::OpenPage(page);
}

features::OnButton s_BossHubButton("spm_guests.spm_bosses_hub", OpenSpmBossesHubPage);

}  // namespace

int GetSpmBossCount() { return BOSS_COUNT; }
const SpmBossDef* GetSpmBoss(int index) { return index >= 0 && index < BOSS_COUNT ? &kSpmBosses[index] : nullptr; }

bool IsSpmBossBeaten(int index) {
    EnsureLoaded();
    return index >= 0 && index < BOSS_COUNT && (s_BossMask & (1u << index)) != 0;
}

int GetSpmBossesBeatenCount() {
    EnsureLoaded();
    int count = 0;
    for (int i = 0; i < BOSS_COUNT; i++) {
        if ((s_BossMask & (1u << i)) != 0) count++;
    }
    return count;
}

void OpenSpmBossesHubPage() {
    shared::Page page;
    page.text = [] {
        return shared::GetText("SPM_GUESTS_SPM_BOSSES_TEXT",
                               {features::ToWide(std::to_string(GetSpmBossesBeatenCount())),
                                features::ToWide(std::to_string(GetSpmFoesSeenCount())),
                                features::ToWide(std::to_string(FOE_COUNT))});
    };
    page.rows = [] {
        std::vector<shared::Row> rows;
        rows.push_back({shared::GetText("SPM_GUESTS_FOES_VIEW", {features::ToWide(std::to_string(FOE_COUNT))}),
                        OpenFoesListPage});
        for (int i = 0; i < BOSS_COUNT; i++) {
            const SpmBossDef& b = kSpmBosses[i];
            const std::u16string state = shared::GetText(IsSpmBossBeaten(i) ? "SPM_GUESTS_DONE" : "SPM_GUESTS_WAITING");
            rows.push_back({shared::GetText("SPM_GUESTS_BOSS_STATUS",
                                            {features::ToWide(b.name), features::ToWide(std::to_string(b.unlockChapter)), state}),
                            [i] { OpenSingleBossPage(i); }});
        }
        return rows;
    };
    shared::OpenPage(page);
}

int GetSpmFoeCount() { return FOE_COUNT; }
const SpmFoeDef* GetSpmFoe(int index) { return index >= 0 && index < FOE_COUNT ? &kSpmFoes[index] : nullptr; }

bool IsSpmFoeSeen(int index) {
    EnsureLoaded();
    return index >= 0 && index < FOE_COUNT && (s_FoeSeenMask & (1u << index)) != 0;
}

int GetSpmFoesSeenCount() {
    EnsureLoaded();
    int count = 0;
    for (int i = 0; i < FOE_COUNT; i++) {
        if ((s_FoeSeenMask & (1u << i)) != 0) count++;
    }
    return count;
}

void MarkSpmFoeSeen(int index) {
    EnsureLoaded();
    if (index < 0 || index >= FOE_COUNT || (s_FoeSeenMask & (1u << index)) != 0) return;
    s_FoeSeenMask |= (1u << index);
    SaveFoeMask();
}

bool ShouldUseSpmFoe(u32 battleSeed) {
    return pce_GetOption("spm_guests.spm_foes") != 0 && (battleSeed & 1u) != 0;
}

}  // namespace spm_guests
}  // namespace pce
