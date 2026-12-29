// Flip to 3D (Paper Cut's pixl_flip3d_pc.c and flip_secrets_pc.c): with Tippi beside Mario, the partner's button held swings the
// camera a quarter round him, as in Super Paper Mario, and the room is seen down its old depth. The stick and Mario's paper follow the
// camera; the others stand as they stood and are seen edge-on. A tap turns it back, and so does all that takes the camera or the
// controls from the player.
//
// 24 rooms hide something that only this view shows: ten coins or more, an item, or a scrap that is worth five coins. It lies down the
// depth, on ground that Mario can walk to from where he flipped.
#include "linked_flip.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include "framework/package.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "game_ui/game_ui.h"
#include "gfx/manager.h"
#include "global/c_collision_scene.h"
#include "linked_flip_box.h"
#include "linked_members.h"
#include "online/online.h"
#include "port/members.h"
#include "port/players.h"
#include "port/replay.h"
#include "port/tr.h"
#include "port/pixl.h"
#include "port/spm.h"
#include "pouch/pouch.h"
#include "script/game.h"
#include "snd/snd.h"
#include "wld/cam/manager.h"
#include "wld/chr/chr.h"
#include "wld/fld/constants.h"
#include "wld/fld/item/item.h"
#include "wld/fld/item/manager.h"
#include "wld/fld/manager.h"
#include "wld/fld/party/party.h"
#include "wld/fld/player/player.h"

extern "C" int portSpmSfxPlay(const char* label, int volume, int pan, float pitch);

namespace linked {
namespace {

using namespace pce;

using math::Vec3;
using wld::fld::player::Player;

const f32 TURN = -90.0f, NEAR = 0.6f;  // the eye to the room's left, and closer
const int FRAMES = 18, HOLD_FRAMES = 24;

const char SCRAP[] = "ITEM_KEY_DAIJISOUNA_KAMI";  // (only its picture: Mario never gets this item from here)

struct Room {
    const char* map;
    const char* item;  // null: coins; SCRAP: a scrap of paper, worth some
    int coins;
};
const Room ROOMS[] = {
    {"gor_01", nullptr, 10}, {"gor_02", SCRAP, 5}, {"gor_03", "ITEM_USE_KINOKO", 10},    {"tik_01", nullptr, 10},
    {"hei_00", SCRAP, 5},  {"nok_00", "ITEM_USE_HONEY_SYRUP", 10}, {"hei_01", nullptr, 15}, {"gon_00", SCRAP, 5},
    {"win_00", "ITEM_USE_FIRE_FLOWER", 10}, {"win_01", nullptr, 15}, {"mri_00", SCRAP, 5},  {"tou_01", "ITEM_USE_KINOKO", 10},
    {"tou_03", nullptr, 20}, {"usu_00", SCRAP, 5}, {"gra_00", "ITEM_USE_HONEY_SYRUP", 10}, {"jin_00", nullptr, 20},
    {"muj_01", SCRAP, 5},  {"dou_00", "ITEM_USE_FIRE_FLOWER", 10}, {"eki_00", nullptr, 25}, {"hom_00", SCRAP, 5},
    {"pik_00", "ITEM_USE_KINOKO", 10}, {"bom_00", nullptr, 25}, {"moo_00", SCRAP, 5},     {"aji_00", "ITEM_USE_HONEY_SYRUP", 10},
};
const int ROOM_COUNT = static_cast<int>(sizeof(ROOMS) / sizeof(ROOMS[0]));
const char FOUND[] = "flip_secrets", COIN[] = "ITEM_USE_COIN", SECRET[] = "pce_flip_secret";

bool s_IsFlipped = false;
f32 s_Turned = 0.0f;  // 0 to 1
std::string s_Map;
int s_Held = 0;  // frames for which the controls have been taken

// ----- the secrets -----

const f32 CELL = 1.6f, STEP_UP = 1.2f, MIN_DEPTH = 4.8f, TAKE = 2.6f, TAKE_SCRAP = 3.4f;
const int REACH = 14, SIDE = REACH * 2 + 1;
const int STEPS[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};

struct Secret {
    int room = -1;
    std::string map;
    bool isPlaced = false, hasPlace = false;
    Vec3 at = Vec3(0.0f, 0.0f, 0.0f);
    wld::fld::item::ItemHandle item;
    bool hadPaper = false;  // the story had given him that paper before
};
Secret s_Secret;

bool HasGround(const Vec3& at, f32* height) {
    CollisionSegment segment(at + Vec3(0.0f, 4.0f, 0.0f), at - Vec3(0.0f, 8.0f, 0.0f));
    CollisionResult result;
    if (!g_CollisionScene->checkSegment(&result, segment, nullptr, wld::fld::COL_FLAG_IGNORE_PLAYER_MASK & ~wld::fld::COL_FLAG_IGNORE_WATERSURFACE)) {
        return false;
    }
    const u32 material = static_cast<u8>(result.m_Hit.m_PartWord);
    if (material == wld::fld::COL_MATERIAL_WATERDEEP || material == wld::fld::COL_MATERIAL_LAVA || material == wld::fld::COL_MATERIAL_THORN) {
        return false;
    }
    *height = result.m_Hit.m_Pos.get_y();
    return true;
}

bool IsWallBetween(const Vec3& from, const Vec3& to) {
    const Vec3 up(0.0f, 2.0f, 0.0f);
    CollisionSegment segment(from + up, to + (to - from) * 0.5f + up);
    CollisionResult result;
    return g_CollisionScene->checkSegment(&result, segment, nullptr, wld::fld::COL_FLAG_IGNORE_PLAYER_MASK);
}

/** The deepest spot that Mario can walk to from `from`: outward step by step, with no wall and no drop between two of them. */
bool FindPlace(const Vec3& from, Vec3* place) {
    std::vector<f32> heights(SIDE * SIDE, 0.0f);
    std::vector<bool> isSeen(SIDE * SIDE, false);
    std::vector<int> queue = {REACH * SIDE + REACH};
    f32 height = from.get_y(), best = MIN_DEPTH;
    bool isFound = false;
    HasGround(from, &height);
    heights[queue[0]] = height;
    isSeen[queue[0]] = true;
    const auto locate = [&](int cell, f32 y) { return Vec3(from.get_x() + (cell % SIDE - REACH) * CELL, y, from.get_z() + (cell / SIDE - REACH) * CELL); };
    for (size_t head = 0; head < queue.size(); head++) {
        const int cell = queue[head];
        const Vec3 here = locate(cell, heights[cell]);
        const f32 depth = fabsf(here.get_z() - from.get_z()) - 0.25f * fabsf(here.get_x() - from.get_x());
        if (depth > best) {
            best = depth;
            *place = here;
            isFound = true;
        }
        for (const auto& step : STEPS) {
            const int x = cell % SIDE + step[0], z = cell / SIDE + step[1], next = z * SIDE + x;
            if (x < 0 || z < 0 || x >= SIDE || z >= SIDE || isSeen[next]) {
                continue;
            }
            Vec3 there = locate(next, heights[cell]);
            f32 y = 0.0f;
            if (!HasGround(there, &y) || fabsf(y - heights[cell]) > STEP_UP || IsWallBetween(here, there)) {
                continue;
            }
            isSeen[next] = true;
            heights[next] = y;
            queue.push_back(next);
        }
    }
    fprintf(stderr, "[flip secrets] %d places seen, the deepest %.1f away\n", static_cast<int>(queue.size()), best);
    return isFound;
}

void TakeAway() {
    if (wld::fld::item::Item* const item = s_Secret.item.get()) {
        if (item->m_ModelLoads.m_Model.get() != nullptr) {
            item->m_ModelLoads.m_Model.get()->m_Visible = false;
        }
        item->m_StatusFlags |= wld::chr::STATUS_REMOVABLE;
    }
    s_Secret.item = wld::fld::item::ItemHandle();
    s_Secret.isPlaced = false;
}

void UpdateSecret(const Player* mario) {
    const std::string map = pouch::g_PouchData->mapName.c_str();
    if (s_Secret.map != map) {
        s_Secret = Secret();  // (what was there went with its room)
        s_Secret.map = map;
        for (int i = 0; i < ROOM_COUNT; i++) {
            if (map == ROOMS[i].map) {
                s_Secret.room = i;
            }
        }
    }
    const int found = GetKept(FOUND);
    if (s_Secret.room < 0 || (found >> s_Secret.room & 1) != 0 || GetSetting("flip_secrets", 1, 0, 1) == 0) {
        return;
    }
    const Room& room = ROOMS[s_Secret.room];
    if (!s_IsFlipped) {
        if (!s_Secret.isPlaced) {
            return;
        }
        // The view turns back as Mario takes it, and the game's own scene for that still needs the item: it goes by itself.
        const wld::fld::item::Item* const item = s_Secret.item.get();
        const auto* const state = item != nullptr && item->m_StateManager != nullptr ? item->m_StateManager->m_Current : nullptr;
        if (state != nullptr && (state->m_Id == wld::fld::item::ITEM_STATE_GET_ACTION || state->m_Id == wld::fld::item::ITEM_STATE_GET_QUICK)) {
            return;
        }
        if (item != nullptr && !item->m_GetItem) {
            TakeAway();
            return;
        }
    }
    if (!s_Secret.isPlaced) {
        if (!s_Secret.hasPlace) {
            if (!FindPlace(mario->m_Position, &s_Secret.at)) {
                fprintf(stderr, "[flip secrets] %s: no ground to lie on from %.1f %.1f %.1f\n", room.map, mario->m_Position.get_x(),
                        mario->m_Position.get_y(), mario->m_Position.get_z());
                s_Secret.room = -1;
                return;
            }
            s_Secret.hasPlace = true;
            fprintf(stderr, "[flip secrets] %s: at %.1f %.1f %.1f\n", room.map, s_Secret.at.get_x(), s_Secret.at.get_y(), s_Secret.at.get_z());
        }
        s_Secret.hadPaper = pouch::g_PouchData->checkItem(SCRAP) > 0;
        wld::fld::item::SetupParam param;
        param.name = SECRET;
        param.itemId = room.item != nullptr ? room.item : COIN;
        param.pos = s_Secret.at;
        param.fromType = wld::fld::item::FROM_TYPE_STAY;
        s_Secret.item = wld::fld::g_Manager->m_ItemManager->entry(&param);
        s_Secret.isPlaced = true;
        return;
    }
    // It is an item of the game's own, which Mario picks up as any other: gone, he has it. Of coins the one is a whole purse.
    const Vec3 apart = mario->m_Position - s_Secret.at;
    const bool isScrap = room.item == SCRAP, isMoney = room.item == nullptr || isScrap;
    if (s_Secret.item.get() == nullptr || (isMoney && apart.Length() < (isScrap ? TAKE_SCRAP : TAKE))) {
        if (isMoney) {
            const int rest = s_Secret.item.get() == nullptr && !isScrap ? room.coins - 1 : room.coins;
            if (isScrap && s_Secret.item.get() == nullptr && !s_Secret.hadPaper) {
                pouch::g_PouchData->removeItem(SCRAP);
            }
            pouch::g_PouchData->coin = static_cast<s16>(std::min<int>(pouch::g_PouchData->coin + rest, pouch::COIN_MAX));
            snd::se::Play("", "SE_SYS_Coin_Get", snd::Fade(0.0f), 0.0f, 1.0f);
        }
        TakeAway();
        Keep(FOUND, found | 1 << s_Secret.room);
        fprintf(stderr, "[flip secrets] taken in %s (%d of %d)\n", room.map, GetFlipSecretsFound(), ROOM_COUNT);
    }
}

// ----- behind the set, and in front of Mario -----

struct Sky {
    const char* map;  // a room, or an area by its first three letters
    u32 rgb;
};
#define FLIP_SKY(map, rgb, over) {map, rgb},
const Sky SKIES[] = {
#include "../../extern/paper_cut/src/common/pixl_flip3d_sky.inc"
};
#undef FLIP_SKY
const Sky AREA_SKIES[] = {
    {"aaa", 0x8FB8DE}, {"aji", 0x3A4458}, {"bom", 0xB9CCE0}, {"dou", 0x4E5E6E}, {"eki", 0x6E6458}, {"end", 0x2E3448}, {"gon", 0x5A6070},
    {"gor", 0x6A7488}, {"gra", 0x55506A}, {"hei", 0x8CC4E6}, {"hom", 0x8C7C66}, {"jin", 0x4A4060}, {"jon", 0x3C4452}, {"kpa", 0x7A6A58},
    {"las", 0x3E3050}, {"moo", 0x2A3050}, {"mri", 0x6E8A5C}, {"muj", 0x86B8D8}, {"nok", 0x9CC8E2}, {"pik", 0x8A9CB4}, {"rsh", 0x7A6A5E},
    {"tik", 0x4A5A62}, {"tou", 0x8A98B8}, {"usu", 0x6A7C70}, {"win", 0x7A8AB0}, {"yuu", 0x9CB8CC},
};
bool s_HasSky = false;       // the colour behind the set is ours
Vec3 s_OwnSky, s_ShownSky;  // the room's own, and what was put there last

u32 GetSkyColor(const char* map) {
    for (const Sky& sky : SKIES) {
        if (strcmp(sky.map, map) == 0) {
            return sky.rgb;
        }
    }
    for (const Sky& sky : AREA_SKIES) {
        if (strncmp(sky.map, map, 3) == 0) {
            return sky.rgb;
        }
    }
    return 0x6A7488;
}

/** The room's sky where the set ends: it comes with the turn, and the room's own colour is back after it. */
void UpdateSky() {
    if (::gfx::g_Manager == nullptr) {
        return;
    }
    nn::util::Vector3fType* const clear = &::gfx::g_Manager->m_ClearColor;
    const Vec3 now(clear->_v[0], clear->_v[1], clear->_v[2]);
    if (s_HasSky && (now - s_ShownSky).Length() > 0.001f) {
        s_HasSky = false;  // (another room, or a scene, has set its own)
    }
    if (s_Turned <= 0.0f) {
        if (s_HasSky) {
            nn::util::VectorSet(clear, s_OwnSky.get_x(), s_OwnSky.get_y(), s_OwnSky.get_z());
            s_HasSky = false;
        }
        return;
    }
    if (!s_HasSky) {
        s_OwnSky = now;
        s_HasSky = true;
    }
    const u32 rgb = GetSkyColor(pouch::g_PouchData->mapName.c_str());
    const Vec3 sky(static_cast<f32>(rgb >> 16 & 0xFF) / 255.0f, static_cast<f32>(rgb >> 8 & 0xFF) / 255.0f, static_cast<f32>(rgb & 0xFF) / 255.0f);
    s_ShownSky = s_OwnSky + (sky - s_OwnSky) * s_Turned;
    nn::util::VectorSet(clear, s_ShownSky.get_x(), s_ShownSky.get_y(), s_ShownSky.get_z());
}

const f32 HEIGHTS[] = {0.8f, 2.4f, 4.2f};  // of Mario's feet, middle and head
f32 s_Eye[3], s_Mario[3], s_Forward[2], s_Depth;
bool s_IsCutting = false;

bool IsInside(f32 height, const f32* low, const f32* high) {
    const f32 PAD = 0.4f, at[3] = {s_Mario[0], s_Mario[1] + height, s_Mario[2]};
    for (int i = 0; i < 3; i++) {
        if (at[i] < low[i] - PAD || at[i] > high[i] + PAD) {
            return false;
        }
    }
    return true;
}

/** The line from the eye to Mario at `height` goes through the box. */
bool IsCrossed(f32 height, const f32* low, const f32* high) {
    const f32 to[3] = {s_Mario[0], s_Mario[1] + height, s_Mario[2]};
    f32 first = 0.0f, last = 0.96f;
    for (int i = 0; i < 3; i++) {
        const f32 way = to[i] - s_Eye[i];
        if (fabsf(way) < 1e-6f) {
            if (s_Eye[i] < low[i] || s_Eye[i] > high[i]) {
                return false;
            }
            continue;
        }
        const f32 a = (low[i] - s_Eye[i]) / way, b = (high[i] - s_Eye[i]) / way;
        first = std::max(first, std::min(a, b));
        last = std::min(last, std::max(a, b));
        if (first > last) {
            return false;
        }
    }
    return true;
}

/** The set's front, built for the side: wholly nearer the eye than Mario, and higher than his feet. */
bool IsForeground(const f32* low, const f32* high) {
    if (high[1] < s_Mario[1] + 2.0f) {
        return false;
    }
    f32 farthest = -1e30f;
    for (int i = 0; i < 4; i++) {
        const f32 x = (i & 1) != 0 ? high[0] : low[0], z = (i & 2) != 0 ? high[2] : low[2];
        farthest = std::max(farthest, (x - s_Eye[0]) * s_Forward[0] + (z - s_Eye[2]) * s_Forward[1]);
    }
    return farthest < s_Depth - 2.4f;
}

// ----- the turn -----

bool HasTippi() {
    const Player* const mario = features::GetPlayer();
    const wld::fld::party::Party* const party = mario != nullptr ? mario->m_Party : nullptr;
    const int pixl = party != nullptr && party->m_PartyMemberType < pouch::PARTY_COUNT ? GetWornPixl(party->m_PartyMemberType) : 0;
    return pixl == PIXL_TIPPI || pixl == PIXL_TIPTRON;
}

/** The view turns, one way or the other. */
void Turn() {
    s_IsFlipped = !s_IsFlipped;
    portSpmSfxPlay(s_IsFlipped ? "SFX_P_MARIO_3D2D_CHANGE1" : "SFX_P_MARIO_3D2D_CHANGE2", 127, 64, 1.0f);
    if (IsFlipBoxOn()) {
        portSpmSfxPlay(s_IsFlipped ? "SFX_P_MARIO_3D1" : "SFX_P_MARIO_2D1", 127, 64, 1.0f);
    }
    fprintf(stderr, "[flip3d] %s in %s\n", s_IsFlipped ? "to 3D" : "back to 2D", s_Map.c_str());
}

void SnapBack(const char* why) {
    EndFlipBox();
    if (s_IsFlipped || s_Turned > 0.0f) {
        fprintf(stderr, "[flip3d] back to 2D at once (%s)\n", why);
    }
    s_IsFlipped = false;
    s_Turned = 0.0f;
}

features::EachFrame s_Frame([] {
    const Player* const mario = features::GetPlayer();
    if (mario == nullptr || !features::IsInGame()) {
        SnapBack("no room");
        UpdateSky();
        s_Secret = Secret();
        return;
    }
    if (IsFlipDue()) {
        Turn();
    }
    if (s_IsFlipped || s_Turned > 0.0f) {
        if (s_Map != pouch::g_PouchData->mapName.c_str()) {
            SnapBack("another room");
        } else if (wld::fld::g_Manager->isBattle()) {
            SnapBack("a battle");
        } else if (!CanFlip()) {
            SnapBack("the setting, or Tippi is gone");
        } else if (!features::IsFieldFree()) {
            // (the partner's button itself takes the controls for a moment)
            if (++s_Held > HOLD_FRAMES) {
                SnapBack("a scene, a talk or a menu");
            }
        } else {
            s_Held = 0;
        }
    }
    s_Turned = std::max(0.0f, std::min(1.0f, s_Turned + (s_IsFlipped ? 1.0f : -1.0f) / FRAMES));
    UpdateSky();
    if (!wld::fld::g_Manager->isBattle()) {
        UpdateSecret(mario);
    }
});

}  // namespace

bool CanFlip() { return GetSetting("flip_3d", 1, 0, 1) != 0 && !features::IsModeOn() && HasTippi(); }
bool IsFlipped3D() { return s_IsFlipped; }

void ToggleFlip3D() {
    if ((s_Turned > 0.0f && s_Turned < 1.0f) || IsFlipBoxOn()) {
        return;  // (one at a time, each to its end)
    }
    if (!s_IsFlipped && !CanFlip()) {
        return;
    }
    if (!s_IsFlipped && (portCoopPlayers() > 1 || online::IsTogether() || portReplayPlaying() != 0)) {
        fprintf(stderr, "[flip3d] refused: several players or a replay\n");
        snd::se::Play("", "SE_SYS_Menu_NG", snd::Fade(0.0f), 0.0f, 1.0f);
        game_ui::Notice(features::ToWide(portTr("No flipping in multiplayer or a replay.")));
        return;
    }
    s_Map = pouch::g_PouchData->mapName.c_str();
    if (!BeginFlipBox()) {
        Turn();
    }
}

f32 GetFlipTurn() { return TURN * s_Turned * s_Turned * (3.0f - 2.0f * s_Turned); }
f32 GetFlipDistance() { return 1.0f - (1.0f - NEAR) * GetFlipTurn() / TURN; }

void SetFlipView(const f32* eye, const f32* at) {
    const Player* const mario = features::GetPlayer();
    s_IsCutting = false;
    if (mario == nullptr || s_Turned < 0.5f) {
        return;  // (from the side the set's front is the picture's own)
    }
    const f32 x = at[0] - eye[0], z = at[2] - eye[2], length = sqrtf(x * x + z * z);
    if (length < 0.001f) {
        return;
    }
    for (int i = 0; i < 3; i++) {
        s_Eye[i] = eye[i];
    }
    s_Mario[0] = mario->m_Position.get_x();
    s_Mario[1] = mario->m_Position.get_y();
    s_Mario[2] = mario->m_Position.get_z();
    s_Forward[0] = x / length;
    s_Forward[1] = z / length;
    s_Depth = (s_Mario[0] - eye[0]) * s_Forward[0] + (s_Mario[2] - eye[2]) * s_Forward[1];
    s_IsCutting = true;
}

int GetFlipSecretsCount() { return ROOM_COUNT; }
int GetFlipSecretsFound() { return __builtin_popcount(static_cast<u32>(GetKept(FOUND))); }

}  // namespace linked

/** A piece of the room that would stand before Mario in the flipped view, by its box in the world: it isn't drawn. */
bool pce_IsCutByFlip(const f32* low, const f32* high) {
    using namespace linked;
    if (!s_IsCutting || s_Turned < 0.5f || IsInside(HEIGHTS[0], low, high) || IsInside(HEIGHTS[1], low, high)) {
        return false;  // (what he stands in is the ground, or the room's shell)
    }
    return IsCrossed(HEIGHTS[0], low, high) || IsCrossed(HEIGHTS[1], low, high) || IsCrossed(HEIGHTS[2], low, high) || IsForeground(low, high);
}
