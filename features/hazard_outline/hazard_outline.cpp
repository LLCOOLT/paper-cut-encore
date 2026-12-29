// Shades the floors that hurt and marks moving spikes, fire bars and Bullet Bills, all in one bright pink. The floors' marks are
// see-through sheets of paper in the room itself, so whatever stands before them hides them. The others are painted over the
// picture and left out behind something: the mark would seem to be on what is in front.
#include "wardrobe_costumes/figure.h"

#include <math.h>
#include <string.h>

#include <algorithm>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "collision/mesh/mesh_data.h"
#include "collision/manager.h"
#include "framework/kit.h"
#include "gfx/camera.h"
#include "gfx/models/default_obj.h"
#include "global/c_collision_scene.h"
#include "global/collision_result.h"
#include "hud/hud.h"
#include "math/matrix.h"
#include "paper_cut/comfort_setting.h"
#include "paper_cut/linked_paper.h"
#include "pouch/pouch.h"
#include "wld/base/model.h"
#include "wld/fld/constants.h"
#include "wld/fld/mobj/manager.h"
#include "wld/fld/mobj/mobj.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/player/manager.h"
#include "wld/fld/player/player.h"
#include "wld/gfx_obj.h"
#include "wld/manager.h"

using pce::hud::Canvas;
using pce::hud::Color;
using pce::hud::Point;

namespace {

const pce::paper_cut::Setting s_IsOn("hazard_outline");

const f32 CELL = 2.0f;
/** Two fields round Mario are looked over bit by bit: the near one again and again, the wide one for what lies ahead in a long room. */
struct Field {
    s32 columns, rows, checks;  // checks: in a frame
    s32 next;
};
Field s_Near = {40, 24, 80, 0}, s_Wide = {180, 60, 120, 0};
const f32 ABOVE = 5.0f;
const f32 BELOW = 25.0f;
const f32 LIFT = 0.1f;
// The water that is seen has waves, and stands over the one that is touched: far under the ground by more than close to it.
const f32 LIQUID_LIFT = 0.15f, MOST_LIQUID_LIFT = 2.5f, OTHER_GROUND = 8.0f;
const f32 STEP = 1.0f;
const f32 DEG_TO_RAD = 0.017453292f;
const f32 TWO_PI = 6.2831853f;

enum HazardKind : u8 { HAZARD_SPIKE, HAZARD_FIRE };

struct FloorCell {
    f32 y = 0.0f;
    HazardKind kind = HAZARD_SPIKE;
};

typedef std::pair<s32, s32> Place;
std::map<Place, FloorCell> s_Heights;
std::string s_Map;
bool s_HasChanged;  // s_Heights, since the sheets were made

/**
 * Whether a map object hurts Mario, by the script it has in the game's own data: the ones that take his HP are those of the
 * moving spikes and of the fire bars, his and Bowser's. The spiked ceiling and floor of Hooktail Castle's trap room have none,
 * the room does it for them. Words in the names would take in toilets ("oil"), breakwater blocks ("trap") and every lamp of
 * the Pianta Parlor ("electric").
 */
bool IsHazard(const wld::fld::mobj::Mobj& mobj, HazardKind* kind) {
    const wld::fld::mobj::MobjData* data = mobj.m_Data;
    if (data == nullptr) {
        return false;
    }
    const std::string script = data->script != nullptr ? data->script : "", id = data->id != nullptr ? data->id : "";
    *kind = script == "mobj_Fireber" || script == "kpa/mobj_kpa_FireBar" ? HAZARD_FIRE : HAZARD_SPIKE;
    return *kind == HAZARD_FIRE || script == "mobj_Trap" || id == "Mobj_TrapNeedleCeiling" || id == "Mobj_TrapNeedleFloor";
}

const Color MARK = pce::hud::PINK;
Color WithAlpha(Color col, u32 alpha) { return (col & 0xffffff00u) | std::min<u32>(alpha, 255u); }

const math::Vec3* GetMario() {
    if (!pce::hud::IsFieldFree()) {
        return nullptr;
    }
    for (wld::chr::Chr& chr : wld::fld::player::g_Manager->m_ChrList) {
        return &chr.m_Position;
    }
    return nullptr;
}

bool GetCameraEye(math::Vec3* eye) {
    if (::g_Wld == nullptr || ::g_Wld->m_GfxObj == nullptr) {
        return false;
    }
    gfx::Camera* cam = ::g_Wld->m_GfxObj->getCamera3d();
    if (cam == nullptr || cam->m_View == nullptr) {
        return false;
    }
    *eye = math::Vec3(cam->m_View->m_Eye.GetX(), cam->m_View->m_Eye.GetY(), cam->m_View->m_Eye.GetZ());
    return true;
}

bool IsOccluded(const math::Vec3& eye, const math::Vec3& target) {
    if (g_CollisionScene == nullptr) {
        return false;
    }
    const math::Vec3 diff = target - eye;
    const f32 dist = diff.Length();
    if (dist < 2.0f) {
        return false;
    }
    // A room ends in walls that nobody sees, and the camera stands outside of them: a face that shows its back hides nothing.
    math::Vec3 from = eye;
    for (s32 i = 0; i < 6; i++) {
        CollisionResult hit;
        if (!g_CollisionScene->checkSegment(&hit, CollisionSegment(from, target), nullptr, 0) ||
            (hit.m_Hit.m_Pos - eye).Length() >= dist - 1.6f) {
            return false;
        }
        const math::Vec3& normal = hit.m_Hit.m_Normal;
        if (normal.get_x() * diff.get_x() + normal.get_y() * diff.get_y() + normal.get_z() * diff.get_z() < 0.0f) {
            return true;
        }
        from = hit.m_Hit.m_Pos + diff * (0.05f / dist);
    }
    return false;
}

bool IsHurting(u32 material, u64 flags, HazardKind* kind) {
    if ((flags & wld::fld::COL_FLAG_TOGE_FALL) != 0) {
        *kind = HAZARD_SPIKE;
        return true;
    }
    switch (material & 0xff) {
    case wld::fld::COL_MATERIAL_LAVA:
        *kind = HAZARD_FIRE;
        return true;
    case wld::fld::COL_MATERIAL_OIL:
    case wld::fld::COL_MATERIAL_THORN:
    case wld::fld::COL_MATERIAL_REALOIL:
    case wld::fld::COL_MATERIAL_WATERDEEP:
        *kind = HAZARD_SPIKE;
        return true;
    }
    return false;
}

s32 ToCell(f32 at) { return static_cast<s32>(floorf(at / CELL)); }

void LookOver(Field* field, const math::Vec3& mario) {
    static f32 s_Ground = 0.0f;  // (not that of each jump)
    s_Ground = fabsf(mario.get_y() - s_Ground) > OTHER_GROUND ? mario.get_y() : s_Ground;
    const s32 left = ToCell(mario.get_x()) - field->columns / 2, back = ToCell(mario.get_z()) - field->rows / 2;
    for (s32 i = 0; i < field->checks; i++) {
        field->next = (field->next + 1) % (field->columns * field->rows);
        const Place place(left + field->next % field->columns, back + field->next / field->columns);
        const f32 x = (place.first + 0.5f) * CELL, z = (place.second + 0.5f) * CELL;
        const CollisionSegment segment(math::Vec3(x, mario.get_y() + ABOVE, z), math::Vec3(x, mario.get_y() - BELOW, z));
        CollisionResult result;
        HazardKind kind = HAZARD_SPIKE;
        if (g_CollisionScene->checkSegment(&result, segment, nullptr, 0) &&
            IsHurting(result.m_Hit.m_PartWord, result.m_Hit.m_Attribute, &kind)) {
            const u32 material = result.m_Hit.m_PartWord & 0xff;
            const bool isLiquid = material != wld::fld::COL_MATERIAL_THORN && (result.m_Hit.m_Attribute & wld::fld::COL_FLAG_TOGE_FALL) == 0;
            const f32 touched = result.m_Hit.m_Pos.get_y();
            const f32 y = touched + (isLiquid ? std::clamp((s_Ground - touched) * LIQUID_LIFT, LIFT, MOST_LIQUID_LIFT) : LIFT);
            const auto known = s_Heights.find(place);
            s_HasChanged = s_HasChanged || known == s_Heights.end() || fabsf(known->second.y - y) > 0.05f;
            s_Heights[place] = {y, kind};
        } else {
            s_HasChanged = s_Heights.erase(place) != 0 || s_HasChanged;
        }
    }
}

pce::hud::Updater s_Updater([] {
    if (!s_IsOn.IsOn()) {
        s_HasChanged = s_HasChanged || !s_Heights.empty();
        s_Heights.clear();
        return;
    }
    const math::Vec3* mario = GetMario();
    if (mario == nullptr || g_CollisionScene == nullptr) {
        return;
    }
    if (s_Map != pouch::g_PouchData->mapName) {
        s_Map = pouch::g_PouchData->mapName;
        s_HasChanged = true;
        s_Heights.clear();
    }
    LookOver(&s_Near, *mario);
    LookOver(&s_Wide, *mario);
    const s32 left = ToCell(mario->get_x()) - s_Wide.columns / 2, back = ToCell(mario->get_z()) - s_Wide.rows / 2;
    for (auto it = s_Heights.begin(); it != s_Heights.end();) {
        const bool isNear = it->first.first >= left && it->first.first < left + s_Wide.columns && it->first.second >= back &&
                            it->first.second < back + s_Wide.rows;
        s_HasChanged = s_HasChanged || !isNear;
        it = isNear ? std::next(it) : s_Heights.erase(it);
    }
});

bool IsJoined(s32 x, s32 z, f32 height) {
    const auto found = s_Heights.find(Place(x, z));
    return found != s_Heights.end() && fabsf(found->second.y - height) < STEP;
}

void DrawRing3D(Canvas& canvas, const math::Vec3& center, f32 radius, Color color, f32 width) {
    Point c, top;
    const math::Vec3 up(center.get_x(), center.get_y() + radius, center.get_z());
    if (!pce::hud::Project(center, &c) || !pce::hud::Project(up, &top)) {
        return;
    }
    const f32 pr = fmaxf(fabsf(c.y - top.y), 18.0f);
    std::vector<Point> ring;
    for (s32 i = 0; i < 20; i++) {
        const f32 ang = static_cast<f32>(i) / 20.0f * TWO_PI;
        ring.push_back({c.x + cosf(ang) * pr, c.y + sinf(ang) * pr});
    }
    canvas.polygon(ring, 0, color, width);
}

void DrawOrientedBoxFloor(Canvas& canvas, const math::Vec3& pos, f32 hx, f32 hz, f32 yawDeg, Color edge, Color fill, f32 width) {
    const f32 rad = yawDeg * DEG_TO_RAD;
    const f32 ca = cosf(rad), sa = sinf(rad);
    const auto pt = [&](f32 lx, f32 lz) {
        return math::Vec3(pos.get_x() + lx * ca + lz * sa, pos.get_y() + 0.25f, pos.get_z() - lx * sa + lz * ca);
    };
    std::vector<Point> corners(4);
    if (pce::hud::Project(pt(-hx, -hz), &corners[0]) && pce::hud::Project(pt(hx, -hz), &corners[1]) &&
        pce::hud::Project(pt(hx, hz), &corners[2]) && pce::hud::Project(pt(-hx, hz), &corners[3])) {
        canvas.polygon(corners, fill, edge, width);
    }
}

const s32 CELL_PIXELS = 4;
const size_t MAX_SHEETS = 4;       // for floors of so many heights
const int FRAMES_BETWEEN = 12;     // while the fields are looked over for the first time every frame finds more

/** The marks of all floors of one height, as one picture that lies there. */
class Sheet {
public:
    void Draw(const std::vector<std::pair<Place, f32>>& cells) {
        s32 left = cells[0].first.first, right = left, back = cells[0].first.second, front = back;
        m_Height = cells[0].second;
        for (const auto& cell : cells) {
            left = std::min(left, cell.first.first);
            right = std::max(right, cell.first.first);
            back = std::min(back, cell.first.second);
            front = std::max(front, cell.first.second);
            m_Height = std::max(m_Height, cell.second);
        }
        const s32 width = (right - left + 1) * CELL_PIXELS, height = (front - back + 1) * CELL_PIXELS;
        std::vector<u8> rgba(static_cast<size_t>(width) * height * 4, 0);
        for (const auto& cell : cells) {
            const s32 x = cell.first.first, z = cell.first.second;
            const bool isLeft = !IsJoined(x - 1, z, cell.second), isRight = !IsJoined(x + 1, z, cell.second);
            const bool isBack = !IsJoined(x, z - 1, cell.second), isFront = !IsJoined(x, z + 1, cell.second);
            for (s32 py = 0; py < CELL_PIXELS; py++) {
                for (s32 px = 0; px < CELL_PIXELS; px++) {
                    const bool isEdge = (isLeft && px == 0) || (isRight && px == CELL_PIXELS - 1) || (isBack && py == 0) ||
                                        (isFront && py == CELL_PIXELS - 1);
                    u8* const pixel = &rgba[(static_cast<size_t>((z - back) * CELL_PIXELS + py) * width + (x - left) * CELL_PIXELS + px) * 4];
                    pixel[0] = static_cast<u8>(MARK >> 24);
                    pixel[1] = static_cast<u8>(MARK >> 16);
                    pixel[2] = static_cast<u8>(MARK >> 8);
                    pixel[3] = isEdge ? 0xff : 0x70;
                }
            }
        }
        m_Picture = linked::MakePicture(rgba.data(), width, height, 0.0f, 0.0f, CELL / CELL_PIXELS, false);
        m_Left = left * CELL;
        m_Front = (front + 1) * CELL;
    }

    void Clear() { m_Picture.reset(); }

    /** Every frame. `host`: whose scene it is in. */
    void Update(wld::base::Model* host) {
        if (m_Figure != nullptr && (m_Figure->isGone() || m_Figure->getHost() != host)) {
            m_Figure.reset();
        }
        if (host == nullptr || m_Picture == nullptr) {
            if (m_Figure != nullptr) {
                m_Figure->show(false);
            }
            return;
        }
        if (m_Figure == nullptr) {
            m_Figure = std::make_unique<pce::wardrobe::Figure>(host, std::vector<std::string>{linked::PAPER_FILE}, false);
            m_Paper = linked::PaperPiece();
        }
        if (m_Figure->build()) {
            m_Paper = linked::PaperPiece();
        }
        math::Vec3 scale, move;
        gfx::models::DefaultObj* const paper = m_Figure->getModel() != nullptr ? pce::wardrobe::GetObj(m_Figure->getModel(), 0) : nullptr;
        if (paper == nullptr || !m_Paper.Put(paper, m_Picture, &scale, &move)) {
            return;
        }
        paper->m_CastShadow = false;
        paper->m_CastOmniShadow = false;
        // The picture's upper edge is the far one: what is up in it goes back into the room.
        const math::Mtx43 lying(math::Vec3(1.0f, 0.0f, 0.0f), math::Vec3(0.0f, 0.0f, -1.0f), math::Vec3(0.0f, 1.0f, 0.0f),
                                math::Vec3(m_Left, m_Height, m_Front));
        m_Figure->show(true);
        m_Figure->setPlace(math::Mtx43::MakeScale(scale) * math::Mtx43::MakeTranslation(move) * lying);
    }

private:
    std::unique_ptr<pce::wardrobe::Figure> m_Figure;
    linked::PaperPiece m_Paper;
    std::shared_ptr<const linked::Picture> m_Picture;
    f32 m_Left = 0.0f, m_Front = 0.0f, m_Height = 0.0f;
};

void DrawSheets(std::vector<Sheet>* sheets) {
    // Floors that are hardly higher than others share a sheet; the ones with the most to show come first.
    std::map<s32, std::vector<std::pair<Place, f32>>> levels;
    for (const auto& cell : s_Heights) {
        levels[static_cast<s32>(lroundf(cell.second.y / STEP))].push_back({cell.first, cell.second.y});
    }
    std::vector<const std::vector<std::pair<Place, f32>>*> order;
    for (const auto& level : levels) {
        order.push_back(&level.second);
    }
    std::sort(order.begin(), order.end(), [](const auto* a, const auto* b) { return a->size() > b->size(); });
    for (size_t i = 0; i < sheets->size(); i++) {
        if (i < order.size()) {
            (*sheets)[i].Draw(*order[i]);
        } else {
            (*sheets)[i].Clear();
        }
    }
}

linked::AfterWorld s_Floors([] {
    static auto& s_Sheets = *new std::vector<Sheet>(MAX_SHEETS);
    static int s_Age = 0;
    wld::fld::player::Player* const mario = pce::hud::IsInGame() && !pce::hud::IsInBattle() ? pce::features::GetPlayer() : nullptr;
    s_Age++;
    if (s_HasChanged && s_Age >= FRAMES_BETWEEN) {
        s_HasChanged = false;
        s_Age = 0;
        DrawSheets(&s_Sheets);
    }
    for (Sheet& sheet : s_Sheets) {
        sheet.Update(mario != nullptr && s_IsOn.IsOn() ? mario->m_ModelLoads.m_Model.get() : nullptr);
    }
});

pce::hud::Painter s_MovingAndShots([](Canvas& canvas) {
    if (!s_IsOn.IsOn() || GetMario() == nullptr) {
        return;
    }
    math::Vec3 eye;
    const bool hasEye = GetCameraEye(&eye);

    if (wld::fld::npc::g_Manager != nullptr) {
        for (wld::chr::Chr& chr : wld::fld::npc::g_Manager->m_ChrList) {
            const auto& npc = static_cast<const wld::fld::npc::Npc&>(chr);
            if (!chr.isVisible() || npc.m_Dead || npc.m_Data == nullptr) {
                continue;
            }
            // Bullet Bills and Bombshell Bills. Other enemies aren't marked: touching one begins a battle.
            if (npc.m_Data->script == nullptr || strcmp(npc.m_Data->script, "npc_killer") != 0) {
                continue;
            }
            math::Vec3 middle = npc.m_Position;
            middle.set_y(middle.get_y() + npc.m_HitHeight * 0.5f);
            if (hasEye && IsOccluded(eye, middle)) {
                continue;
            }
            const f32 rad = fmaxf(npc.m_HitWidth * 0.55f, 3.6f);
            DrawRing3D(canvas, middle, rad, WithAlpha(MARK, 0xf0), 7.0f);
        }
    }

    if (wld::fld::mobj::g_Manager != nullptr) {
        for (wld::chr::Chr& chr : wld::fld::mobj::g_Manager->m_ChrList) {
            const auto& mobj = static_cast<const wld::fld::mobj::Mobj&>(chr);
            if (!chr.isVisible() || mobj.m_Hidden) {
                continue;
            }
            HazardKind kind;
            if (!IsHazard(mobj, &kind)) {
                continue;
            }
            if (hasEye && IsOccluded(eye, math::Vec3(chr.m_Position.get_x(), chr.m_Position.get_y() + 1.5f, chr.m_Position.get_z()))) {
                continue;
            }
            const f32 hx = std::max(chr.m_HitWidth * 0.55f, 1.8f);
            const f32 hz = std::max(chr.m_HitDepth * 0.55f, 1.8f);
            DrawOrientedBoxFloor(canvas, chr.m_Position, hx, hz, chr.m_Dir, WithAlpha(MARK, 0xf0), WithAlpha(MARK, 0x44), 4.5f);
            if (kind == HAZARD_FIRE) {
                // How high the fire is.
                const f32 h = std::max(chr.m_HitHeight, 3.0f);
                Point a, b;
                if (pce::hud::Project(chr.m_Position, &a) &&
                    pce::hud::Project(math::Vec3(chr.m_Position.get_x(), chr.m_Position.get_y() + h, chr.m_Position.get_z()), &b)) {
                    canvas.line(a, b, 5.0f, WithAlpha(MARK, 0xe8));
                }
            }
        }
    }
});

}  // namespace
