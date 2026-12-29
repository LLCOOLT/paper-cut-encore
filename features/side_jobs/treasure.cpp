// The weekly treasure map: the keeper of Rogueport's shop shows a torn map with an X in a room of a chapter that is over.
// Who hits the ground there with the hammer, or lands on it hard, digs up coins and an item.
#include <math.h>
#include <stdio.h>

#include <algorithm>
#include <vector>

#include "paper_cut/journal_quests.h"
#include "achievements/achievements.h"
#include "collision/mesh/mesh_data.h"
#include "collision/manager.h"
#include "encore/features.h"
#include "explore_aids/ways.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "global/c_collision_scene.h"
#include "global/collision_result.h"
#include "mode_kit/kit.h"
#include "pages/pages.h"
#include "places.h"
#include "port/discover.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "story_extras/people.h"
#include "tool_kit/tools.h"
#include "wld/fld/item/item.h"
#include "wld/fld/item/manager.h"
#include "wld/fld/manager.h"
#include "wld/fld/maplink/manager.h"
#include "wld/fld/player/player.h"

namespace pce {
namespace side_jobs {

const char* const CHAPTER_ENDS[CHAPTER_COUNT] = {"STG1_END", "STG2_END", "STG3_END", "STG4_END", "STG5_END", "STG6_END", "STG7_END", "STG8_END"};

std::string GetPlaceName(const char* map) { return tools::ToUtf8(explore_aids::GetRoomName(map)); }

bool FindPlace(const char* from, const char* to, f32 part, f32* x, f32* y, f32* z) {
    wld::fld::maplink::Manager* links = wld::fld::g_Manager != nullptr ? wld::fld::g_Manager->m_MaplinkManager : nullptr;
    if (links == nullptr) {
        return false;
    }
    const s32 first = links->findIndex(from), last = links->findIndex(to);
    f32 a[3], b[3];
    if (first < 0 || last < 0 || !links->getPos(first, a[0], a[1], a[2], true) || !links->getPos(last, b[0], b[1], b[2], true)) {
        return false;
    }
    *x = a[0] + (b[0] - a[0]) * part;
    *y = a[1] + (b[1] - a[1]) * part;
    *z = a[2] + (b[2] - a[2]) * part;
    // The ground between the two may be higher or lower.
    CollisionResult ground;
    if (g_CollisionScene != nullptr && g_CollisionScene->checkFloor(CollisionSegment(math::Vec3(*x, *y + 10.0f, *z), math::Vec3(*x, *y - 60.0f, *z)), &ground)) {
        *y = ground.m_Hit.m_Pos.get_y();
    }
    return true;
}

namespace {

using modes::FormatLabel;
using modes::GetText;

/** Where an X can be. */
const struct Spot {
    const char* map;
    const char* from;
    const char* to;
    f32 part;
    int chapter;  // from the end of this one on
} SPOTS[] = {
    {"hei_03", "w_bero", "e_bero", 0.3f, 1},  {"hei_04", "w_bero", "e_bero", 0.65f, 1}, {"hei_05", "w_bero", "e_bero", 0.4f, 1},
    {"win_00", "w_bero", "e_bero", 0.75f, 2}, {"win_04", "w_bero", "e_bero", 0.35f, 2}, {"mri_08", "e_bero", "w_bero", 0.65f, 2},
    {"gra_00", "e_bero", "w_bero", 0.25f, 4}, {"gra_00", "e_bero", "w_bero", 0.75f, 4}, {"dou_00", "e_bero", "w_bero", 0.3f, 5},
    {"muj_05", "e_bero", "w_bero", 0.75f, 5}, {"muj_03", "e_bero", "w_bero", 0.3f, 5},  {"las_00", "w_bero", "e_bero", 0.6f, 8},
    {"las_04", "w_bero", "e_bero", 0.3f, 8},
};
const char* const PRIZES[] = {"ITEM_USE_GOLD_INGOT",       "ITEM_USE_ULTRA_KINOKO", "ITEM_USE_ROYAL_JELLY",   "ITEM_USE_KIRAKIRA_OTOSHI",
                              "ITEM_USE_KAMINARI_GOROGORO", "ITEM_USE_GOLDEN_HAPPA", "ITEM_USE_WONDERFUL_EGG", "ITEM_USE_KINKYUU_KINOKO",
                              "ITEM_USE_DEKADEKA_DRINK",    "ITEM_USE_SUPER_KINOKO"};

// Ours, in the save: the week whose map Mario has seen, its spot (from 1), and the last week he has dug in.
const char SEEN_WEEK[] = "GSW_PCE_TREASURE_WEEK";
const char SEEN_SPOT[] = "GSW_PCE_TREASURE_SPOT";
const char DUG_WEEK[] = "GSW_PCE_TREASURE_DUG";

const f32 DIG_REACH = 4.8f, NEAR_REACH = 16.0f, HEIGHT = 4.0f;

bool IsOn() { return pce_GetOption("side_jobs.treasure") != 0; }

/** The spots Mario can have reached. */
std::vector<int> GetSpots() {
    std::vector<int> spots;
    for (int i = 0; i < static_cast<int>(sizeof(SPOTS) / sizeof(SPOTS[0])); i++) {
        if (people::IsStoryAt(CHAPTER_ENDS[SPOTS[i].chapter - 1])) {
            spots.push_back(i);
        }
    }
    return spots;
}

bool HasMap() { return pouch::g_Switch->getGsw(SEEN_WEEK) == modes::GetWeek() && pouch::g_Switch->getGsw(SEEN_SPOT) > 0; }
bool IsDug() { return pouch::g_Switch->getGsw(DUG_WEEK) == modes::GetWeek(); }
bool IsWanted() { return IsOn() && !IsDug() && !GetSpots().empty(); }

void Talk() {
    pouch::Switch* flags = pouch::g_Switch;
    const bool isOld = HasMap();
    if (!isOld) {
        // The same for everyone who is as far in the story.
        const std::vector<int> spots = GetSpots();
        modes::Random random("treasure" + std::to_string(modes::GetWeek()));
        flags->setGsw(SEEN_SPOT, spots[random.below(static_cast<int>(spots.size()))] + 1);
        flags->setGsw(SEEN_WEEK, modes::GetWeek());
    }
    const Spot& spot = SPOTS[flags->getGsw(SEEN_SPOT) - 1];
    const std::string way = GetText(spot.from[0] == 'w' ? "SIDE_JOBS_WEST" : "SIDE_JOBS_EAST");
    const std::string part = GetText(spot.part < 0.42f ? "SIDE_JOBS_A_THIRD" : spot.part < 0.58f ? "SIDE_JOBS_HALF" : "SIDE_JOBS_TWO_THIRDS");
    std::string text = FormatLabel(isOld ? "SIDE_JOBS_MAP_AGAIN" : "SIDE_JOBS_MAP", {GetPlaceName(spot.map)});
    text += "\n" + FormatLabel("SIDE_JOBS_MAP_WAY", {way, part}) + "\n" + GetText("SIDE_JOBS_MAP_HOW") + "\n" + GetText("SIDE_JOBS_MAP_JOURNAL");
    pages::OpenText(modes::MakePages(text));
    // The shop goes on, and doesn't tell it again before Mario comes back.
    people::TalkAsUsual();
    people::HandBack();
}
// The shop's keeper stands on this map by himself.
const people::Register s_Keeper({"店長", nullptr, "gor_01", 0.0f, 0.0f, 0.0f, 0.0f, IsWanted, Talk});

/** Mario hits the ground, with a hammer or himself. */
bool IsHitting(const wld::fld::player::Player* player) {
    using namespace wld::fld::player;
    return player->isState(STATE_HAMMER) || player->isState(STATE_KAITEN_HAMMER_SWING) || player->isState(STATE_HIP_ATTACK) ||
           player->isState(STATE_JABARA_JUMP);
}

/** The coins are his at once; the item hops out of the ground and lies there until he takes it, with a full bag too. */
void Dig(const Spot& spot, const math::Vec3& place) {
    modes::Random random("prize" + std::to_string(modes::GetWeek()));
    const std::string prize = PRIZES[random.below(sizeof(PRIZES) / sizeof(PRIZES[0]))];
    wld::fld::item::SetupParam param;
    param.name = "pce_treasure";
    param.itemId = prize.c_str();
    param.pos = place + math::Vec3(0.0f, 1.0f, 0.0f);
    param.entryType = wld::fld::item::ENTRY_TYPE_DROP;
    if (wld::fld::g_Manager->m_ItemManager->entry(&param).get() == nullptr) {
        return;
    }
    const int coins = 20 + 20 * spot.chapter;
    people::AddCoins(coins);
    pouch::g_Switch->setGsw(DUG_WEEK, modes::GetWeek());
    achievements::Count("treasure_maps");
    portDiscoverUsed("treasure_maps");
    modes::ShowNotice(FormatLabel("SIDE_JOBS_DUG", {std::to_string(coins), modes::GetItemName(prize)}));
    fprintf(stderr, "[treasure] dug up on %s: %d coins, %s\n", spot.map, coins, prize.c_str());
}

void Update() {
    static std::string s_Told;  // the map on which the X was said to be near
    static bool s_WasHitting = false;
    if (!features::IsInGame() || !IsOn() || features::IsModeOn() || !HasMap() || IsDug() || wld::fld::g_Manager->isBattle()) {
        return;
    }
    const Spot& spot = SPOTS[pouch::g_Switch->getGsw(SEEN_SPOT) - 1];
    if (pouch::g_PouchData->mapName != spot.map) {
        s_Told.clear();
        return;
    }
    wld::fld::player::Player* player = features::GetPlayer();
    f32 x, y, z;
    if (player == nullptr || pouch::g_PouchData->side != pouch::SIDE_MARIO || !FindPlace(spot.from, spot.to, spot.part, &x, &y, &z)) {
        return;
    }
    const math::Vec3 place = player->getPos();
    const f32 distance = hypotf(place.get_x() - x, place.get_z() - z);
    if (distance < NEAR_REACH && s_Told.empty() && features::IsFieldFree()) {
        s_Told = spot.map;
        modes::ShowNotice(GetText("SIDE_JOBS_NEAR"));
    }
    const bool isHitting = IsHitting(player);
    if (isHitting && !s_WasHitting && distance < DIG_REACH && fabsf(place.get_y() - y) < HEIGHT) {
        Dig(spot, math::Vec3(x, y, z));
    }
    s_WasHitting = isHitting;
}
features::EachFrame s_Update(Update);

}  // namespace

std::string GetTreasureArea() {
    return IsOn() && HasMap() && !IsDug() ? std::string(SPOTS[pouch::g_Switch->getGsw(SEEN_SPOT) - 1].map, 3) : std::string();
}

}  // namespace side_jobs
}  // namespace pce
