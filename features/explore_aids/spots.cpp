// Marks where a partner's move does something: the partner's name, faint, over the place.
// Flurrie's and Bobbery's places are known from the room itself, which waits there for a gust or a blast. The others are a
// list of the switches and items that only their moves get at.
#include <math.h>
#include <string.h>

#include <algorithm>
#include <iterator>
#include <string>
#include <vector>

#include "collision/hit/check_c_tree.h"
#include "collision/hit/hit_place.h"
#include "collision/manager.h"
#include "collision/mesh/mesh_data.h"
#include "floor.h"
#include "framework/kit.h"
#include "global/c_b_shape_data.h"
#include "global/c_collision_scene.h"
#include "hud/hud.h"
#include "port/labs.h"
#include "port/settings.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "wld/chr/chr.h"
#include "wld/fld/cases/manager.h"
#include "wld/fld/manager.h"

using namespace explore_aids;
using namespace pce::hud;

namespace {

const f32 NEAR = 22.0f;  // in full sight up to here, Mario is about 4 high
const f32 FAR = 42.0f;   // gone from here on
const f32 FAINT = 0.7f;
const f32 LIFT = 3.0f;

struct Listed {
    const char* room;
    s32 partner;
    const char* thing;  // a character of the room: a switch or an item. It is there as long as the place matters.
    const char* flag;   // set once it does not matter any more, null: when the thing is gone
};
// The names are the ones that this version's rooms have. That the places are the ones of the GameCube version was not
// checked in each room.
const Listed LISTED[] = {
    {"hei_00", pouch::PARTY_NOKOTARO, "sw_1", nullptr},
    {"hei_00", pouch::PARTY_NOKOTARO, "sw_2", nullptr},
    {"hei_13", pouch::PARTY_NOKOTARO, "バッジ", nullptr},
    {"gon_01", pouch::PARTY_NOKOTARO, "item00", nullptr},
    {"tou_01", pouch::PARTY_NOKOTARO, "item_04", nullptr},
    {"jin_00", pouch::PARTY_NOKOTARO, "key00", nullptr},
    {"eki_02", pouch::PARTY_NOKOTARO, "key", nullptr},
    {"aji_07", pouch::PARTY_NOKOTARO, "haguruma", nullptr},
    {"gon_06", pouch::PARTY_NOKOTARO, "mobj_switch1", "GSWF_HINT_GON_06_CAGE_CLEAR"},
    {"win_02", pouch::PARTY_NOKOTARO, "シャインブロック", "GSWF_SHINE_16"},
    {"dou_10", pouch::PARTY_NOKOTARO, "pblk00", "GSWF_SHINE_33"},
    {"gor_02", pouch::PARTY_YOSHI, "item_star2", nullptr},
    {"gor_02", pouch::PARTY_YOSHI, "pblk1", "GSWF_SHINE_00"},
    {"tik_07", pouch::PARTY_YOSHI, "pblk2", "GSWF_SHINE_08"},
    {"muj_03", pouch::PARTY_YOSHI, "pblk01", "GSWF_SHINE_27"},
    {"muj_04", pouch::PARTY_YOSHI, "pblk00", "GSWF_SHINE_28"},
    {"dou_04", pouch::PARTY_YOSHI, "pblk00", "GSWF_SHINE_30"},
    {"dou_05", pouch::PARTY_YOSHI, "pblk1", "GSWF_SHINE_31"},
    {"tik_07", pouch::PARTY_YOSHI, "item00", nullptr},
    {"tik_20", pouch::PARTY_YOSHI, "item_01", nullptr},
    {"tou_06", pouch::PARTY_YOSHI, "item_01", nullptr},
    {"las_18", pouch::PARTY_VIVIAN, "switch", "GSWF_LAS_18_SWITCH"},
};

struct Spot {
    math::Vec3 place;
    s32 partner;
};
std::vector<Spot> s_Spots;

bool IsInParty(s32 partner) {
    const pouch::PouchParty& member = pouch::g_PouchData->party[partner];
    return member.joined && !member.away;
}

/** The middle of the room's area `name`, false when there is none or it is off. */
bool FindArea(const char* name, math::Vec3* place) {
    const auto& tree = g_CollisionScene->m_Scene->m_Tree;
    if (tree == nullptr || tree->m_MeshData == nullptr || tree->m_MeshData->m_Scene == nullptr) {
        return false;
    }
    const CBShapeData& shapes = tree->m_MeshData->m_Scene->m_ShapeData;
    const u64 count = shapes.CountAabbs();
    for (u64 i = 0; i < count; i++) {
        const CBShapeData::Shape shape = shapes.GetAabb(i);
        const size_t slash = shape.m_Name.rfind('/');
        if (shape.m_Name.compare(slash == std::string::npos ? 0 : slash + 1, std::string::npos, name) == 0) {
            if (*shape.m_Mark != CBShapeData::MARK_ON) {
                return false;
            }
            *place = math::Vec3(shape.m_Aabb->m_CenterVec._v);
            return true;
        }
    }
    return false;
}

bool FindThing(const char* name, math::Vec3* place) {
    wld::chr::Chr* thing = wld::chr::GetManagerHandle(name, wld::chr::ChrHandle()).get();
    if (thing == nullptr) {
        return false;
    }
    *place = thing->m_Position;
    return true;
}

void Add(const math::Vec3& place, s32 partner) {
    for (const Spot& spot : s_Spots) {
        if (spot.partner == partner && (spot.place - place).Length() < 2.0f) {
            return;  // two events at one wall
        }
    }
    s_Spots.push_back({place, partner});
}

void FindSpots() {
    using namespace collision::hit;
    using wld::fld::cases::Obj;
    s_Spots.clear();
    const wld::fld::cases::Manager* cases = wld::fld::cases::g_Manager;
    for (const Obj* event : cases->m_Active) {
        if (event == nullptr || (event->m_Flags & Obj::FLAG_ENABLED) == 0) {
            continue;
        }
        const s32 partner = event->m_CaseType == HIT_PLACE_WINDHIT    ? pouch::PARTY_CLOUD
                            : event->m_CaseType == HIT_PLACE_BLASTHIT ? pouch::PARTY_BARREL
                                                                      : 0;
        math::Vec3 place;
        if (partner != 0 && IsInParty(partner) && (FindThing(event->m_Locate, &place) || FindArea(event->m_Locate, &place))) {
            Add(place, partner);
        }
    }
    for (const Listed& listed : LISTED) {
        math::Vec3 place;
        if (pouch::g_PouchData->mapName == listed.room && IsInParty(listed.partner) &&
            (listed.flag == nullptr || !pouch::g_Switch->getGswf(listed.flag)) && FindThing(listed.thing, &place)) {
            Add(place, listed.partner);
        }
    }
}

/** Paper Cut's own row, which has no function to ask. */
bool IsOn() {
    static int* s_IsOn = nullptr;
    if (s_IsOn == nullptr) {
        s_IsOn = portSettingsFind("partner_spots");
    }
    return s_IsOn != nullptr && *s_IsOn != 0 && portLabOn("partner_spots");
}

Painter s_PartnerSpots([](Canvas& canvas) {
    if (!IsOn() || !IsFieldFree() || wld::fld::cases::g_Manager == nullptr) {
        return;
    }
    const wld::fld::player::Player* mario = GetMario();
    if (mario == nullptr) {
        return;
    }
    // Anew in every frame: what was opened or taken is gone at once.
    FindSpots();
    for (const Spot& spot : s_Spots) {
        const f32 x = spot.place.get_x() - mario->m_Position.get_x(), z = spot.place.get_z() - mario->m_Position.get_z();
        const f32 share = std::clamp((FAR - sqrtf(x * x + z * z)) / (FAR - NEAR), 0.0f, 1.0f);
        const u32 alpha = static_cast<u32>(share * FAINT * 10.0f) * 25;  // in steps, so that it is not drawn anew each time
        const char* label = pouch::g_PouchData->getPartyName(spot.partner);
        Point point;
        if (alpha == 0 || label == nullptr ||
            !Project(math::Vec3(spot.place.get_x(), spot.place.get_y() + LIFT, spot.place.get_z()), &point)) {
            continue;
        }
        const std::u16string name = GetGameText(label);
        if (name.empty()) {
            continue;  // (one who has no name yet)
        }
        // The partner's face from the battle's menus stands before the name.
        static const char* const FACES[] = {"",
                                            "ICON_ID_BATTLE_KURIBO", "ICON_ID_BATTLE_KAME",   "ICON_ID_BATTLE_BOMB",  "ICON_ID_BATTLE_YOSHI",
                                            "ICON_ID_BATTLE_CLOUD",  "ICON_ID_BATTLE_VIVIAN", "ICON_ID_BATTLE_CHUCHU"};
        const Canvas::Area area = canvas.plate(point.x, std::max(point.y, 120.0f), name,
                                               {.size = 26.0f, .color = (INK & ~0xffu) | alpha, .align = ALIGN_CENTER}, (PAPER & ~0xffu) | alpha);
        if (spot.partner > 0 && spot.partner < static_cast<s32>(std::size(FACES))) {
            canvas.icon(area.left - 4.0f, (area.top + area.bottom) * 0.5f, 60.0f, FACES[spot.partner], 0xffffff00u | alpha);
        }
    }
});

}  // namespace
