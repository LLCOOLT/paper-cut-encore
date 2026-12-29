#include "sticker_star.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include "encore/features.h"
#include "paper_cut/linked_flip.h"
using linked::GetFlipSecretsCount;
using linked::GetFlipSecretsFound;
#include "framework/kit.h"
#include "framework/package.h"
#include "hud/hud.h"
#include "pouch/pouch.h"
#include "shared/places.h"
#include "shared/shared.h"
#include "wld/fld/player/manager.h"
#include "wld/fld/player/player.h"

namespace pce {
namespace spm_guests {
namespace {

constexpr char SS_BOSSES_FILE[] = "spm_guests_ss_bosses.txt";
constexpr char SS_THINGS_FILE[] = "spm_guests_ss_things.txt";

const SsBossDef kSsBosses[] = {
    {"Megasparkle Goomba", "World 1 Royal Sticker", 1, 60, 5, 75},
    {"Tower Power Pokey", "World 2 Royal Sticker", 2, 70, 6, 85},
    {"Gooper Blooper", "World 3 Royal Sticker", 3, 85, 7, 100},
    {"Mizzter Blizzard", "World 4 Royal Sticker", 4, 90, 7, 110},
    {"Petey Piranha", "World 5 Royal Sticker", 5, 105, 8, 125},
    {"Kamek", "Royal Magikoopa Trial", 6, 85, 8, 130},
    {"Bowser Jr.", "Skyship Duel", 7, 95, 9, 145},
    {"Bowser", "World 6 Royal Sticker", 8, 135, 10, 200},
};
constexpr int SS_BOSS_COUNT = static_cast<int>(sizeof(kSsBosses) / sizeof(kSsBosses[0]));

// 11 collectible Things totaling exactly 420 coins.
const SsThingDef kSsThings[] = {
    {"Fan", 30, 1, "Wind blast across all foes"},
    {"Scissors", 35, 1, "Heavy slice ignoring paper armor"},
    {"Trumpet", 30, 2, "Sonic horn stun wave"},
    {"Lightbulb", 35, 2, "Bright flash that blinds enemies"},
    {"Bowling Ball", 40, 3, "Line strike through ground foes"},
    {"Sponge", 30, 3, "Absorbs elemental splash hazards"},
    {"Baseball Bat", 45, 4, "Home-run single target smash"},
    {"Lighter", 45, 5, "Scorching flame burst on all foes"},
    {"Shaved Ice", 40, 5, "Chilling frost burst on all foes"},
    {"Battery", 45, 6, "High-voltage shock chain"},
    {"Pocket Watch", 45, 7, "Freezes turn order briefly"},
};
constexpr int SS_THING_COUNT = static_cast<int>(sizeof(kSsThings) / sizeof(kSsThings[0]));

const char* const kLookTribes[] = {
    "Goomba", "Paragoomba", "Spiky Goomba", "Koopa Troopa", "Paratroopa",
    "Boo", "Swooper", "Bob-omb", "Hammer Bro", "Fuzzy",
    "Magikoopa", "Bullet Bill", "Buzzy Beetle", "Spike Top", "Spiny",
    "Piranha Plant", "Dull Bones", "Chain Chomp", "Lakitu", "Fire/Boomerang Bros",
};
constexpr int LOOK_TRIBE_COUNT = static_cast<int>(sizeof(kLookTribes) / sizeof(kLookTribes[0]));

u32 s_SsBossMask = 0;
u32 s_SsThingsMask = 0;
bool s_Loaded = false;
float s_KerstiPhase = 0.0f;

void EnsureLoaded() {
    if (s_Loaded) return;
    s_Loaded = true;
    const std::vector<std::string> bossLines = shared::ReadLines(shared::GetSaveFolder() / SS_BOSSES_FILE);
    if (!bossLines.empty()) s_SsBossMask = static_cast<u32>(strtoul(bossLines[0].c_str(), nullptr, 16));
    const std::vector<std::string> thingLines = shared::ReadLines(shared::GetSaveFolder() / SS_THINGS_FILE);
    if (!thingLines.empty()) s_SsThingsMask = static_cast<u32>(strtoul(thingLines[0].c_str(), nullptr, 16));
}

void SaveSsBossMask() {
    char hex[32];
    snprintf(hex, sizeof(hex), "%08x", s_SsBossMask);
    shared::WriteLines(shared::GetSaveFolder() / SS_BOSSES_FILE, {hex});
}

void SaveSsThingsMask() {
    char hex[32];
    snprintf(hex, sizeof(hex), "%08x", s_SsThingsMask);
    shared::WriteLines(shared::GetSaveFolder() / SS_THINGS_FILE, {hex});
}

void DrawKerstiEmblem(hud::Canvas& canvas, float x, float y, float bob) {
    const float cy = y + bob;
    // Geometric floating paper-sticker crown emblem (original vector shapes).
    canvas.polygon({{x - 16.0f, cy + 10.0f}, {x - 18.0f, cy - 8.0f}, {x - 8.0f, cy - 1.0f},
                    {x, cy - 15.0f}, {x + 8.0f, cy - 1.0f}, {x + 18.0f, cy - 8.0f}, {x + 16.0f, cy + 10.0f}},
                   0xffe860ff, hud::INK, 2.5f);
    canvas.box(x - 14.0f, cy + 4.0f, 28.0f, 8.0f, 3.0f, 0xffd040ff, hud::INK, 2.0f);
    canvas.star(x, cy - 19.0f, 7.0f, hud::WHITE, 0xffe860ff);
}

void UpdateKersti() {
    s_KerstiPhase += 0.06f;
    if (s_KerstiPhase > 6283.185f) {
        s_KerstiPhase = 0.0f;
    }
}

void PaintKerstiHud(hud::Canvas& canvas) {
    if (!hud::IsInGame() || !IsKerstiEnabled()) return;
    const float bob = sinf(s_KerstiPhase) * 7.0f;
    if (hud::IsFieldFree() && wld::fld::player::g_Manager != nullptr) {
        wld::fld::player::Player* mario = wld::fld::player::GetMario();
        if (mario != nullptr && mario->m_SystemCtrl != nullptr) {
            const math::Vec3 anchor = math::Vec3(mario->m_SystemCtrl->pos) + math::Vec3(28.0f, 54.0f, 0.0f);
            hud::Point screen;
            if (hud::Project(anchor, &screen)) {
                DrawKerstiEmblem(canvas, screen.x, screen.y, bob);
            }
        }
    }
    DrawKerstiEmblem(canvas, 60.0f, 174.0f, bob * 0.35f);
    canvas.plate(90.0f, 152.0f, hud::GetText("SPM_GUESTS_KERSTI_NAME"),
                 {.size = 24.0f, .color = hud::YELLOW, .align = hud::ALIGN_LEFT}, hud::DARK);
}

void OpenThingsShopPage() {
    shared::Page page;
    page.text = [] {
        const int coins = pouch::g_PouchData != nullptr ? pouch::g_PouchData->coin : 0;
        return shared::GetText("SPM_GUESTS_SS_HUB_TEXT",
                               {features::ToWide(std::to_string(GetSsBossesBeatenCount())),
                                features::ToWide(std::to_string(GetSsThingsOwnedCount())),
                                features::ToWide(std::to_string(coins))});
    };
    page.rows = [] {
        std::vector<shared::Row> rows;
        for (int i = 0; i < SS_THING_COUNT; i++) {
            const SsThingDef& t = kSsThings[i];
            const bool owned = IsSsThingOwned(i);
            const std::u16string text = owned ? shared::GetText("SPM_GUESTS_THING_OWNED", {features::ToWide(t.name)})
                                              : shared::GetText("SPM_GUESTS_THING_BUY",
                                                                {features::ToWide(t.name),
                                                                 features::ToWide(std::to_string(t.price)),
                                                                 features::ToWide(t.effect)});
            rows.push_back({text, [i] {
                EnsureLoaded();
                const SsThingDef& item = kSsThings[i];
                if ((s_SsThingsMask & (1u << i)) != 0) {
                    shared::OpenMessage(shared::GetText("SPM_GUESTS_THING_ALREADY", {features::ToWide(item.name)}));
                    return;
                }
                const int coins = pouch::g_PouchData != nullptr ? pouch::g_PouchData->coin : 0;
                if (coins < item.price) {
                    shared::OpenMessage(shared::GetText("SPM_GUESTS_THING_NO_COINS",
                                                        {features::ToWide(std::to_string(item.price)),
                                                         features::ToWide(item.name)}));
                    return;
                }
                if (pouch::g_PouchData != nullptr) {
                    pouch::g_PouchData->coin = static_cast<s16>(pouch::g_PouchData->coin - item.price);
                }
                s_SsThingsMask |= (1u << i);
                SaveSsThingsMask();
                shared::ShowNotice(shared::GetText("SPM_GUESTS_THING_BOUGHT",
                                                   {features::ToWide(item.name),
                                                    features::ToWide(std::to_string(item.price))}));
            }});
        }
        return rows;
    };
    shared::OpenPage(page);
}

void OpenSsBossesPage() {
    shared::Page page;
    page.text = [] {
        const int coins = pouch::g_PouchData != nullptr ? pouch::g_PouchData->coin : 0;
        return shared::GetText("SPM_GUESTS_SS_HUB_TEXT",
                               {features::ToWide(std::to_string(GetSsBossesBeatenCount())),
                                features::ToWide(std::to_string(GetSsThingsOwnedCount())),
                                features::ToWide(std::to_string(coins))});
    };
    page.rows = [] {
        std::vector<shared::Row> rows;
        for (int i = 0; i < SS_BOSS_COUNT; i++) {
            const SsBossDef& b = kSsBosses[i];
            const std::u16string state = shared::GetText(IsSsBossBeaten(i) ? "SPM_GUESTS_DONE" : "SPM_GUESTS_WAITING");
            rows.push_back({shared::GetText("SPM_GUESTS_BOSS_STATUS",
                                            {features::ToWide(b.name), features::ToWide(std::to_string(b.unlockChapter)), state}),
                            [i] {
                                EnsureLoaded();
                                if ((s_SsBossMask & (1u << i)) == 0) {
                                    s_SsBossMask |= (1u << i);
                                    SaveSsBossMask();
                                    if (pouch::g_PouchData != nullptr) {
                                        pouch::g_PouchData->coin = static_cast<s16>(std::min<int>(
                                            pouch::g_PouchData->coin + kSsBosses[i].coinReward, pouch::COIN_MAX));
                                    }
                                    shared::ShowNotice(shared::GetText(
                                        "SPM_GUESTS_BOSS_BEATEN_NOTICE",
                                        {features::ToWide(kSsBosses[i].name),
                                         features::ToWide(std::to_string(kSsBosses[i].coinReward))}));
                                } else {
                                    s_SsBossMask &= ~(1u << i);
                                    SaveSsBossMask();
                                }
                            }});
        }
        return rows;
    };
    shared::OpenPage(page);
}

void OpenLooksTribesPage() {
    shared::Page page;
    page.text = [] { return shared::GetText("SPM_GUESTS_SS_LOOKS_ABOUT"); };
    page.rows = [] {
        std::vector<shared::Row> rows;
        for (int i = 0; i < LOOK_TRIBE_COUNT; i++) {
            rows.push_back({features::ToWide(kLookTribes[i]), [] {}});
        }
        return rows;
    };
    shared::OpenPage(page);
}

hud::Updater s_KerstiUpdater(UpdateKersti);
hud::Painter s_KerstiPainter(PaintKerstiHud);
features::OnButton s_KerstiAskButton("spm_guests.ss_kersti_ask", AskKersti);
features::OnButton s_SsShopButton("spm_guests.ss_things_shop", OpenSsShopHubPage);

}  // namespace

bool IsKerstiEnabled() { return pce_GetOption("spm_guests.ss_kersti") != 0; }

void AskKersti() {
    if (!IsKerstiEnabled()) {
        shared::OpenMessage(shared::GetText("SPM_GUESTS_KERSTI_OFF"));
        return;
    }
    const std::string map = pouch::g_PouchData != nullptr ? pouch::g_PouchData->mapName : "";
    std::string area = shared::GetAreaName(map);
    if (area.empty()) area = map.empty() ? "Unknown" : map;
    std::string chapter = shared::GetChapterName();
    if (chapter.empty()) chapter = "Adventure";
    const std::string tip = GetFlipSecretsFound() < GetFlipSecretsCount()
                                ? "Try Flip to 3D with Tippi to spot hidden depth caches!"
                                : "Every Flip Secret cache is collected!";
    shared::OpenMessage(shared::GetText("SPM_GUESTS_KERSTI_LINE",
                                        {features::ToWide(area), features::ToWide(chapter),
                                         features::ToWide(std::to_string(GetFlipSecretsFound())),
                                         features::ToWide(tip)}));
}

int GetSsBossCount() { return SS_BOSS_COUNT; }
const SsBossDef* GetSsBoss(int index) { return index >= 0 && index < SS_BOSS_COUNT ? &kSsBosses[index] : nullptr; }

bool IsSsBossBeaten(int index) {
    EnsureLoaded();
    return index >= 0 && index < SS_BOSS_COUNT && (s_SsBossMask & (1u << index)) != 0;
}

int GetSsBossesBeatenCount() {
    EnsureLoaded();
    int count = 0;
    for (int i = 0; i < SS_BOSS_COUNT; i++) {
        if ((s_SsBossMask & (1u << i)) != 0) count++;
    }
    return count;
}

int GetSsThingCount() { return SS_THING_COUNT; }
const SsThingDef* GetSsThing(int index) { return index >= 0 && index < SS_THING_COUNT ? &kSsThings[index] : nullptr; }

bool IsSsThingOwned(int index) {
    EnsureLoaded();
    return index >= 0 && index < SS_THING_COUNT && (s_SsThingsMask & (1u << index)) != 0;
}

int GetSsThingsOwnedCount() {
    EnsureLoaded();
    int count = 0;
    for (int i = 0; i < SS_THING_COUNT; i++) {
        if ((s_SsThingsMask & (1u << i)) != 0) count++;
    }
    return count;
}

void OpenSsShopHubPage() {
    shared::Page page;
    page.text = [] {
        const int coins = pouch::g_PouchData != nullptr ? pouch::g_PouchData->coin : 0;
        return shared::GetText("SPM_GUESTS_SS_HUB_TEXT",
                               {features::ToWide(std::to_string(GetSsBossesBeatenCount())),
                                features::ToWide(std::to_string(GetSsThingsOwnedCount())),
                                features::ToWide(std::to_string(coins))});
    };
    page.rows = [] {
        return std::vector<shared::Row>{
            {shared::GetText("SPM_GUESTS_SS_THINGS_MENU"), OpenThingsShopPage},
            {shared::GetText("SPM_GUESTS_SS_BOSSES_MENU"), OpenSsBossesPage},
            {shared::GetText("SPM_GUESTS_SS_LOOKS_MENU", {features::ToWide(std::to_string(LOOK_TRIBE_COUNT))}),
             OpenLooksTribesPage},
        };
    };
    shared::OpenPage(page);
}

int GetSsLookTribeCount() { return LOOK_TRIBE_COUNT; }
const char* GetSsLookTribeName(int index) { return index >= 0 && index < LOOK_TRIBE_COUNT ? kLookTribes[index] : ""; }
bool AreSsLooksEnabled() { return pce_GetOption("spm_guests.ss_looks") != 0; }

}  // namespace spm_guests
}  // namespace pce
