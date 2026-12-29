// The Star Finder: a badge from Dazzle that chimes near Star Pieces and Shine Sprites that are still out there, faster as
// Mario comes nearer, with a picture over his head that glows at each chime.
#include <math.h>
#include <string.h>

#include <algorithm>

#include "encore/features.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "hud/hud.h"
#include "new_items/badge_pictures.h"
#include "new_items/items.h"
#include "pages/pages.h"
#include "port/discover.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "snd/fade.h"
#include "snd/snd.h"
#include "star_finder.h"
#include "story_extras/people.h"
#include "wld/fld/data.h"
#include "wld/fld/item/data.h"
#include "wld/fld/item/item.h"
#include "wld/fld/item/manager.h"
#include "wld/fld/manager.h"
#include "wld/fld/mobj/manager.h"
#include "wld/fld/mobj/mobj.h"
#include "wld/fld/player/player.h"
#include "wld/res/res.h"

namespace pce {
namespace star_finder {
namespace {

const char BADGE[] = "PCE_STAR_FINDER";
// Set in the save once Mario got the badge, so that he can't sell it and take the next one.

// A room is about 100 long and Mario 4 tall.
const f32 RANGE = 28.0f, NEAR = 3.0f;
/** How many frames there are between two chimes at the end of the range, and close by. */
const f32 SLOW = 36.0f, FAST = 4.5f;
const f32 QUIET = 0.54f;         // how loud the chime is at the end of the range
const f32 LIGHT_STEP = 0.125f;   // the glow lasts eight frames
const f32 HEAD = 6.2f;           // the picture's height over Mario's feet
// One of the menu's own sounds, which are always there. Not proven in play: how it sounds so many times.
const char CHIME[] = "SE_SYS_Menu_StarStone_Ring_Turn";

bool IsWorn() {
    for (const std::string& badge : pouch::g_PouchData->equipBadges) {
        if (badge == BADGE) {
            return true;
        }
    }
    return false;
}

/** Height counts for half: a block above Mario's head is near. */
f32 GetDistance(const math::Vec3& a, const math::Vec3& b) {
    const f32 x = a.get_x() - b.get_x(), y = (a.get_y() - b.get_y()) * 0.5f, z = a.get_z() - b.get_z();
    return sqrtf(x * x + y * y + z * z);
}

/** Whether the flag stands for a Star Piece or Shine Sprite that isn't found yet. */
bool IsOpen(const char* flag) {
    return flag != nullptr && (strncmp(flag, "GSWF_STARPIECE_", 15) == 0 || strncmp(flag, "GSWF_SHINE_", 11) == 0) && !pouch::g_Switch->getGswf(flag);
}

/** What is near: how far it is, and whether it is a Shine Sprite. */
struct Near {
    f32 distance = RANGE;
    bool isSprite = false;
};

/**
 * The nearest one on this map. The rooms' own tables name the place of each, also of one that is only made when a panel is
 * turned over; those that somebody gives to Mario are nowhere on the map. An object may have been moved from its place.
 */
Near FindNearest(const math::Vec3& place) {
    Near nearest;
    const wld::fld::Manager* field = wld::fld::g_Manager;
    const std::string& map = pouch::g_PouchData->mapName;
    const auto look = [&](const char* flag, const math::Vec3& at) {
        const f32 distance = GetDistance(place, at);
        if (distance < nearest.distance && IsOpen(flag)) {
            nearest = {distance, strncmp(flag, "GSWF_SHINE_", 11) == 0};
        }
    };
    if (field->m_MobjManager != nullptr) {
        for (wld::chr::Chr& chr : field->m_MobjManager->m_ChrList) {
            const auto& object = static_cast<const wld::fld::mobj::Mobj&>(chr);
            if (object.m_Dispos != nullptr) {
                look(object.m_Dispos->flagGroupId, chr.m_Position);
            }
        }
    }
    if (field->m_ItemElf != nullptr) {
        const auto* item = static_cast<const wld::fld::item::DisposData*>(field->m_ItemElf->getSymbol("wld::fld::data::s_disposItem"));
        const s32* number = static_cast<const s32*>(field->m_ItemElf->getSymbol("wld::fld::data::disposItem_num"));
        for (s32 i = 0; item != nullptr && number != nullptr && i < *number; i++, item++) {
            if (item->map != nullptr && map == item->map) {
                look(item->getFlag, math::Vec3(item->pos[0], item->pos[1], item->pos[2]));
            }
        }
    }
    // One that jumped out of its block and lies elsewhere now.
    if (field->m_ItemManager != nullptr) {
        for (wld::chr::Chr& chr : field->m_ItemManager->m_ChrList) {
            const auto& item = static_cast<const wld::fld::item::Item&>(chr);
            if (item.m_Data != nullptr && item.m_Data->id != nullptr && strcmp(item.m_Data->id, "ITEM_USE_STARPIECE") == 0) {
                const f32 distance = GetDistance(place, chr.m_Position);
                if (distance < nearest.distance) {
                    nearest = {distance, false};
                }
            }
        }
    }
    return nearest;
}

Near s_Near;
f32 s_Light = 0.0f;  // of the picture's glow: 1 at a chime, then less

void Update() {
    static f32 s_Wait = 0.0f;
    static int s_Frames = 0;
    s_Light = std::max(s_Light - LIGHT_STEP, 0.0f);
    if (pce_GetOption("star_finder.on") == 0 || !features::IsInGame() || !IsWorn()) {
        s_Wait = 0.0f;
        s_Near = {};
        return;
    }
    if (!features::IsFieldFree()) {
        s_Near = {};
        return;
    }
    if (++s_Frames % 6 == 0 || s_Near.distance >= RANGE) {
        s_Near = FindNearest(features::GetPlayer()->getPos());
    }
    s_Wait -= 1.0f;
    if (s_Near.distance >= RANGE || s_Wait > 0.0f) {
        s_Wait = std::max(s_Wait, -1.0f);
        return;
    }
    const f32 far = std::min(std::max((s_Near.distance - NEAR) / (RANGE - NEAR), 0.0f), 1.0f);
    s_Wait += FAST + (SLOW - FAST) * far;  // (what the last frame was too long by counts)
    s_Light = 1.0f;
    portDiscoverUsed("star_finder");
    snd::se::Play("", CHIME, snd::Fade(0.0f), 0.0f, 1.0f + (QUIET - 1.0f) * far);
}
features::EachFrame s_Update(Update);

/** The picture over Mario's head, for who plays without sound: there while one is near, and lit at each chime. */
hud::Painter s_Painter([](hud::Canvas& canvas) {
    wld::fld::player::Player* const mario = features::IsInGame() ? features::GetPlayer() : nullptr;
    hud::Point at;
    if (mario == nullptr || s_Near.distance >= RANGE || !hud::Project(mario->getPos() + math::Vec3(0.0f, HEAD, 0.0f), &at)) {
        return;
    }
    for (int ring = 3; ring > 0 && s_Light > 0.0f; ring--) {
        const f32 radius = 20.0f + 11.0f * ring + 14.0f * s_Light;
        canvas.box(at.x - radius, at.y - radius, radius * 2.0f, radius * 2.0f, radius, 0xffe89000u | static_cast<u32>(72.0f * s_Light));
    }
    const u32 alpha = static_cast<u32>(255.0f * (0.75f + 0.25f * s_Light));
    canvas.icon(at.x, at.y, 58.0f, s_Near.isSprite ? "ITEM_KEY_POWERUP" : "ITEM_USE_STARPIECE", 0xffffff00u | alpha);
});

bool IsGiftWanted() { return pce_GetOption("star_finder.on") != 0 && pouch::g_PouchData->checkItem(BADGE) == 0; }

/** "Things to try": from the day Dazzle has the badge to give. */
features::EachFrame s_Tell([] {
    static s32 s_Wait = 0;
    if (features::IsInGame() && ++s_Wait % 60 == 0 && IsGiftWanted()) {
        portDiscoverReady("star_finder");
    }
});

/** Dazzle gives it whenever Mario has none, and trades as always while he has it. */
void Talk() {
    const bool isGiven = pouch::AddItem(BADGE);
    pages::OpenText(pages::GetText(isGiven ? "STAR_FINDER_GIFT" : "STAR_FINDER_NO_ROOM"));
    people::TalkAsUsual();
    if (isGiven) {
        people::HandBack();
    }
}
const people::Register s_Dazzle({"星マニア", nullptr, "tik_00", 0.0f, 0.0f, 0.0f, 0.0f, IsGiftWanted, Talk});

}  // namespace

void AddBadge() {
    // Heart Finder's picture, its red turned to the gold of a star; it stands for no other badge. The row is always there, since a
    // file may have the badge.
    new_items::PutBadge({BADGE, "ITEM_BADGE_HEART_DERU", "STAR_FINDER_BADGE", {}, 1, 20});
    new_items::ShowTurned(BADGE, "ITEM_BADGE_HEART_DERU", 48.0f);
}

}  // namespace star_finder
}  // namespace pce
