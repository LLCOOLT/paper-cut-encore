// Noclip, room exit/trigger lists, and a live 3D-projected Developer View.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "encore/features.h"
#include "framework/package.h"
#include "framework/settings.h"
#include "gfx/camera.h"
#include "hid/manager.h"
#include "hud/hud.h"
#include "nn/util/util_MathTypes.h"
#include "pouch/pouch.h"
#include "tool_kit/tools.h"
#include "wld/btl/battle.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"
#include "wld/chr/chr.h"
#include "wld/fld/cases/manager.h"
#include "wld/fld/manager.h"
#include "wld/fld/maplink/manager.h"
#include "wld/fld/mobj/manager.h"
#include "wld/fld/mobj/mobj.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/party/manager.h"
#include "wld/fld/player/player.h"
#include "wld/gfx_obj.h"
#include "wld/manager.h"

namespace pce {
namespace developer_tools {
namespace {

using wld::fld::player::Player;

// A frame's way with a stick all the way over, and with R held.
const f32 SPEED = 3.0f;
const f32 FAST = 3.0f;
const f32 STICK_REST = 0.18f;
const f32 TWO_PI = 6.2831853f;
const f32 DEG_TO_RAD = 0.017453292f;
const f32 MAX_LABEL_DIST = 65.0f;
const size_t MAX_LABELS = 14;

bool s_IsFlying = false;
bool s_IsPlaced = false;  // Mario has been taken over in this room
bool s_HadTests = true;
math::Vec3 s_Place;
std::string s_Map;
tools::ScreenLine s_Help;

std::string GetMap() { return pouch::g_PouchData != nullptr ? pouch::g_PouchData->mapName : std::string(); }

std::u16string Wide(const std::string& text) { return std::u16string(text.begin(), text.end()); }

std::u16string FormatInt(s32 value) { return hud::ToText(value); }

std::u16string FormatFloat1(f32 value) {
    char buf[32];
    snprintf(buf, sizeof(buf), "%.1f", static_cast<double>(value));
    return Wide(buf);
}

bool IsFiniteVec(const math::Vec3& v) {
    return isfinite(v.get_x()) && isfinite(v.get_y()) && isfinite(v.get_z());
}

bool IsNonZeroVec(const math::Vec3& v) {
    return fabsf(v.get_x()) > 0.001f || fabsf(v.get_y()) > 0.001f || fabsf(v.get_z()) > 0.001f;
}

f32 ReadStick(int axis) {
    const f32 value = hid::g_Manager->m_Sticks[axis];
    return fabsf(value) < STICK_REST ? 0.0f : value;
}

void Land() {
    if (Player* mario = s_IsPlaced ? tools::GetMario() : nullptr) {
        mario->setCheckToHitMap(s_HadTests);
    }
    s_IsPlaced = false;
}

/** One frame of the flight. */
void Fly() {
    if (GetMap() != s_Map || tools::IsInBattle()) {
        Land();
        s_IsFlying = false;
        return;
    }
    Player* mario = tools::GetMario();
    if (mario == nullptr || !tools::IsFieldFree()) {
        return;
    }
    if (!s_IsPlaced) {
        s_IsPlaced = true;
        s_Place = mario->getPos();
        s_HadTests = mario->isCheckToHitMap();
        mario->setCheckToHitMap(false);
    }
    const f32 speed = SPEED * ((hid::g_Manager->m_PadHold & hid::PAD_R) != 0 ? FAST : 1.0f);
    const f32 right = ReadStick(0) * speed, away = ReadStick(1) * speed;
    const f32 angle = nn::util::DegreeToRadian(g_Wld->m_GfxObj->getCamera3d()->m_View->m_TargetRotDeg.GetY());
    s_Place = math::Vec3(s_Place.get_x() + right * cosf(angle) - away * sinf(angle), s_Place.get_y() + ReadStick(3) * speed,
                         s_Place.get_z() - right * sinf(angle) - away * cosf(angle));
    mario->setPos(s_Place.get_x(), s_Place.get_y(), s_Place.get_z());
}

const wld::fld::maplink::LinkNode* GetLink(size_t index) {
    if (wld::fld::g_Manager == nullptr || wld::fld::g_Manager->m_MaplinkManager == nullptr) {
        return nullptr;
    }
    const wld::fld::maplink::Manager* links = wld::fld::g_Manager->m_MaplinkManager;
    const wld::fld::maplink::LinkNode* link = index < links->m_Count ? links->m_Links[index] : nullptr;
    return link != nullptr && link->nameOrNull() != nullptr && !link->m_NextMap.empty() ? link : nullptr;
}

// The exit chosen in the list, taken once the list's window is gone.
std::string s_NextMap, s_NextEntrance;

std::vector<tools::List::Row> GetExits() {
    std::vector<tools::List::Row> rows;
    if (wld::fld::g_Manager == nullptr || wld::fld::g_Manager->m_MaplinkManager == nullptr) {
        return rows;
    }
    for (size_t i = 0; i < wld::fld::g_Manager->m_MaplinkManager->m_Count; i++) {
        if (const wld::fld::maplink::LinkNode* link = GetLink(i)) {
            const std::string map = link->m_NextMap, entrance = link->m_NextName;
            rows.push_back({tools::Format(tools::GetText("DEVELOPER_TOOLS_EXIT"),
                                          {features::ToWide(link->m_Name), features::ToWide(map + " " + entrance)}),
                            [map, entrance] {
                                s_NextMap = map;
                                s_NextEntrance = entrance;
                                tools::CloseLists();
                            }});
        }
    }
    return rows;
}

std::vector<tools::List::Row> GetTriggers() {
    std::vector<tools::List::Row> rows;
    const wld::fld::cases::Manager* cases = wld::fld::cases::g_Manager;
    for (u32 i = 0; cases != nullptr && i < wld::fld::cases::Manager::OBJ_NUM; i++) {
        const wld::fld::cases::Obj* trigger = cases->m_Active[i];
        if (trigger != nullptr && (trigger->m_Flags & wld::fld::cases::Obj::FLAG_ENABLED) != 0) {
            rows.push_back({tools::Format(tools::GetText("DEVELOPER_TOOLS_TRIGGER"),
                                          {features::ToWide(trigger->m_Name), features::ToWide(trigger->m_Func)}),
                            [] {}});
        }
    }
    return rows;
}

void OpenRows(const char* text, std::vector<tools::List::Row> (*rows)()) {
    tools::List list;
    list.text = [text] { return tools::GetText(text); };
    list.rows = rows;
    tools::OpenList(list);
}

tools::List::Row MakeToggleRow(const char* key, const char* label) {
    const bool isOn = pce_GetOption(key) != 0;
    return {tools::Format(tools::GetText(isOn ? "DEVELOPER_TOOLS_TOGGLE_ON" : "DEVELOPER_TOOLS_TOGGLE_OFF"),
                          {tools::GetText(label)}),
            [key] { features::SetSetting(key, pce_GetOption(key) != 0 ? 0 : 1); }};
}

void OpenLayersMenu() {
    tools::List list;
    list.text = [] { return tools::GetText("DEVELOPER_TOOLS_OVERLAY"); };
    list.rows = []() -> std::vector<tools::List::Row> {
        return {
            MakeToggleRow("developer_tools.overlay", "DEVELOPER_TOOLS_OVERLAY"),
            MakeToggleRow("developer_tools.actors", "DEVELOPER_TOOLS_ACTORS"),
            MakeToggleRow("developer_tools.triggers", "DEVELOPER_TOOLS_TRIGGERS_LAYER"),
            MakeToggleRow("developer_tools.exits", "DEVELOPER_TOOLS_EXITS_LAYER"),
            MakeToggleRow("developer_tools.sight_cones", "DEVELOPER_TOOLS_SIGHT_CONES"),
            MakeToggleRow("developer_tools.axes", "DEVELOPER_TOOLS_AXES"),
            MakeToggleRow("developer_tools.battle_debug", "DEVELOPER_TOOLS_BATTLE_DEBUG"),
        };
    };
    tools::OpenList(list);
}

void Open() {
    tools::List list;
    list.text = [] { return tools::Format(tools::GetText("DEVELOPER_TOOLS_LIST"), {features::ToWide(GetMap())}); };
    list.rows = []() -> std::vector<tools::List::Row> {
        const auto count = [](size_t number) { return std::vector<std::u16string>{features::ToWide(std::to_string(number))}; };
        return {
            {tools::GetText(s_IsFlying ? "DEVELOPER_TOOLS_NOCLIP_ON" : "DEVELOPER_TOOLS_NOCLIP_OFF"), [] {
                Land();
                s_IsFlying = !s_IsFlying;
                s_Map = GetMap();
                fprintf(stderr, "[developer] noclip %s\n", s_IsFlying ? "on" : "off");
            }},
            MakeToggleRow("developer_tools.overlay", "DEVELOPER_TOOLS_OVERLAY"),
            {tools::GetText("DEVELOPER_TOOLS_OVERLAY"), OpenLayersMenu},
            {tools::Format(tools::GetText("DEVELOPER_TOOLS_EXITS"), count(GetExits().size())),
             [] { OpenRows("DEVELOPER_TOOLS_EXITS_LIST", GetExits); }},
            {tools::Format(tools::GetText("DEVELOPER_TOOLS_TRIGGERS"), count(GetTriggers().size())),
             [] { OpenRows("DEVELOPER_TOOLS_TRIGGERS_LIST", GetTriggers); }},
        };
    };
    tools::OpenList(list);
}

// ---------------------------------------------------------------------------------------------------------------------
// 3D-projected Developer View
// ---------------------------------------------------------------------------------------------------------------------

typedef bool (*ProjectFn)(const math::Vec3&, hud::Point*);

void DrawSeg(hud::Canvas& canvas, ProjectFn project, const math::Vec3& a, const math::Vec3& b, f32 width, hud::Color color) {
    hud::Point sa, sb;
    if (project(a, &sa) && project(b, &sb)) {
        canvas.line(sa, sb, width, color);
    }
}

void DrawCylinder(hud::Canvas& canvas, ProjectFn project, const math::Vec3& base, f32 rx, f32 rz, f32 height, hud::Color color,
                  hud::Color fill = 0) {
    const s32 SEG = 16;
    std::vector<hud::Point> bot(SEG), top(SEG);
    bool allBot = true, allTop = true;
    for (s32 i = 0; i < SEG; i++) {
        const f32 ang = static_cast<f32>(i) / SEG * TWO_PI;
        const math::Vec3 pb(base.get_x() + cosf(ang) * rx, base.get_y() + 0.08f, base.get_z() + sinf(ang) * rz);
        const math::Vec3 pt(pb.get_x(), base.get_y() + height, pb.get_z());
        if (!project(pb, &bot[i])) allBot = false;
        if (!project(pt, &top[i])) allTop = false;
    }
    if (allBot && fill != 0) {
        canvas.polygon(bot, fill, 0);
    }
    for (s32 i = 0; i < SEG; i++) {
        const s32 next = (i + 1) % SEG;
        if (allBot) {
            canvas.line(bot[i], bot[next], 2.0f, color);
        }
        if (allTop) {
            canvas.line(top[i], top[next], 2.0f, color);
        }
        if (allBot && allTop && (i % 4 == 0)) {
            canvas.line(bot[i], top[i], 2.0f, color);
        }
    }
}

void DrawAxes(hud::Canvas& canvas, ProjectFn project, const math::Vec3& origin, f32 len) {
    DrawSeg(canvas, project, origin, math::Vec3(origin.get_x() + len, origin.get_y(), origin.get_z()), 3.5f, 0xff4444ff);
    DrawSeg(canvas, project, origin, math::Vec3(origin.get_x(), origin.get_y() + len, origin.get_z()), 3.5f, 0x44ee66ff);
    DrawSeg(canvas, project, origin, math::Vec3(origin.get_x(), origin.get_y(), origin.get_z() + len), 3.5f, 0x4499ffff);
    hud::Point p;
    if (project(math::Vec3(origin.get_x() + len + 0.4f, origin.get_y(), origin.get_z()), &p)) {
        canvas.text(p.x, p.y - 10.0f, u"X", {.size = 18.0f, .color = 0xff6666ff, .align = hud::ALIGN_CENTER, .outline = hud::INK});
    }
    if (project(math::Vec3(origin.get_x(), origin.get_y() + len + 0.4f, origin.get_z()), &p)) {
        canvas.text(p.x, p.y - 10.0f, u"Y", {.size = 18.0f, .color = 0x66ff88ff, .align = hud::ALIGN_CENTER, .outline = hud::INK});
    }
    if (project(math::Vec3(origin.get_x(), origin.get_y(), origin.get_z() + len + 0.4f), &p)) {
        canvas.text(p.x, p.y - 10.0f, u"Z", {.size = 18.0f, .color = 0x66bbffff, .align = hud::ALIGN_CENTER, .outline = hud::INK});
    }
}

void DrawDiamond(hud::Canvas& canvas, ProjectFn project, const math::Vec3& center, f32 radius, hud::Color color) {
    const math::Vec3 pts[6] = {
        math::Vec3(center.get_x(), center.get_y() + radius, center.get_z()),
        math::Vec3(center.get_x() + radius, center.get_y(), center.get_z()),
        math::Vec3(center.get_x(), center.get_y(), center.get_z() + radius),
        math::Vec3(center.get_x() - radius, center.get_y(), center.get_z()),
        math::Vec3(center.get_x(), center.get_y(), center.get_z() - radius),
        math::Vec3(center.get_x(), center.get_y() - radius, center.get_z()),
    };
    for (s32 i = 1; i <= 4; i++) {
        const s32 next = i == 4 ? 1 : i + 1;
        DrawSeg(canvas, project, pts[0], pts[i], 2.2f, color);
        DrawSeg(canvas, project, pts[5], pts[i], 2.2f, color);
        DrawSeg(canvas, project, pts[i], pts[next], 2.2f, color);
    }
}

void DrawAreaBox(hud::Canvas& canvas, const wld::fld::npc::NpcArea& area, hud::Color color) {
    if (fabsf(area.size.x) < 0.1f && fabsf(area.size.z) < 0.1f) {
        return;
    }
    const f32 rad = area.rot * DEG_TO_RAD;
    const f32 ca = cosf(rad), sa = sinf(rad);
    const f32 hx = area.size.x, hz = area.size.z;
    const f32 y = area.center.y + 0.15f;
    const auto corner = [&](f32 lx, f32 lz) {
        return math::Vec3(area.center.x + lx * ca + lz * sa, y, area.center.z - lx * sa + lz * ca);
    };
    const math::Vec3 c[4] = {corner(-hx, -hz), corner(hx, -hz), corner(hx, hz), corner(-hx, hz)};
    for (s32 i = 0; i < 4; i++) {
        DrawSeg(canvas, hud::Project, c[i], c[(i + 1) % 4], 2.0f, color);
    }
}

void DrawSightCone(hud::Canvas& canvas, wld::fld::npc::Npc& npc) {
    if (npc.m_View.dist < 0.5f || npc.m_View.angle < 1.0f || !npc.isVisible() || npc.m_Dead) {
        return;
    }
    const math::Vec3 dir = npc.getDirVec();
    const f32 mid = atan2f(dir.get_z(), dir.get_x());
    const f32 half = std::min(npc.m_View.angle, 179.0f) * 0.5f * DEG_TO_RAD;
    const f32 dist = std::min(npc.m_View.dist, 55.0f);
    const math::Vec3 origin(npc.m_Position.get_x(), npc.m_Position.get_y() + 0.35f, npc.m_Position.get_z());
    const hud::Color edge = npc.m_Chasing ? 0xff3030e0 : 0xffcc22c0;
    const hud::Color fill = npc.m_Chasing ? 0xff303040 : 0xffcc222c;

    std::vector<hud::Point> fan;
    hud::Point p0;
    if (hud::Project(origin, &p0)) {
        fan.push_back(p0);
    }
    const s32 STEPS = 12;
    math::Vec3 prev = origin;
    for (s32 i = 0; i <= STEPS; i++) {
        const f32 ang = mid - half + (2.0f * half * static_cast<f32>(i) / STEPS);
        const math::Vec3 pt(origin.get_x() + cosf(ang) * dist, origin.get_y(), origin.get_z() + sinf(ang) * dist);
        hud::Point sp;
        if (hud::Project(pt, &sp)) {
            fan.push_back(sp);
        }
        if (i == 0 || i == STEPS) {
            DrawSeg(canvas, hud::Project, origin, pt, 2.2f, edge);
        }
        if (i > 0) {
            DrawSeg(canvas, hud::Project, prev, pt, 2.2f, edge);
        }
        prev = pt;
    }
    if (fan.size() >= 3) {
        canvas.polygon(fan, fill, 0);
    }
    DrawAreaBox(canvas, npc.m_ProwlArea, 0x80e0ffff & 0xffffff90);
}

void DrawTag(hud::Canvas& canvas, ProjectFn project, const math::Vec3& world, const std::u16string& label, hud::Color fg,
             hud::Color bg) {
    hud::Point pt;
    if (project(world, &pt) && pt.x > -40.0f && pt.x < hud::WIDTH + 40.0f && pt.y > -20.0f && pt.y < hud::HEIGHT + 20.0f) {
        canvas.plate(pt.x, pt.y, label, {.size = 16.0f, .color = fg, .align = hud::ALIGN_CENTER}, bg);
    }
}

void PaintField(hud::Canvas& canvas) {
    const Player* mario = tools::GetMario();
    if (mario == nullptr) {
        return;
    }
    const bool showActors = pce_GetOption("developer_tools.actors") != 0;
    const bool showTriggers = pce_GetOption("developer_tools.triggers") != 0;
    const bool showExits = pce_GetOption("developer_tools.exits") != 0;
    const bool showCones = pce_GetOption("developer_tools.sight_cones") != 0;
    const bool showAxes = pce_GetOption("developer_tools.axes") != 0;

    const math::Vec3 mpos = mario->m_Position;
    s32 npcCount = 0, exitCount = 0, trigCount = 0;
    std::vector<std::pair<f32, std::pair<math::Vec3, std::u16string>>> labels;

    if (showAxes) {
        DrawAxes(canvas, hud::Project, math::Vec3(0.0f, 0.2f, 0.0f), 8.0f);
        DrawAxes(canvas, hud::Project, math::Vec3(mpos.get_x(), mpos.get_y() + 0.3f, mpos.get_z()), 3.8f);
    }

    if (showActors) {
        const f32 mrx = std::max(mario->m_HitWidth * 0.5f, 0.9f);
        const f32 mrz = std::max(mario->m_HitDepth * 0.5f, 0.9f);
        const f32 mh = std::max(mario->m_HitHeight, 3.6f);
        DrawCylinder(canvas, hud::Project, mpos, mrx, mrz, mh, 0x44ffffff, 0x44ffff24);

        if (wld::fld::g_Manager != nullptr && wld::fld::g_Manager->m_PartyManager != nullptr) {
            for (wld::chr::Chr& chr : wld::fld::g_Manager->m_PartyManager->m_ChrList) {
                if (!chr.isVisible()) continue;
                const f32 rx = std::max(chr.m_HitWidth * 0.5f, 0.8f);
                const f32 rz = std::max(chr.m_HitDepth * 0.5f, 0.8f);
                const f32 h = std::max(chr.m_HitHeight, 3.2f);
                DrawCylinder(canvas, hud::Project, chr.m_Position, rx, rz, h, 0x44ff77ff, 0x44ff7720);
            }
        }
        if (wld::fld::mobj::g_Manager != nullptr) {
            for (wld::chr::Chr& chr : wld::fld::mobj::g_Manager->m_ChrList) {
                if (!chr.isVisible()) continue;
                const f32 dist = (chr.m_Position - mpos).Length();
                if (dist > 90.0f) continue;
                const f32 rx = std::max(chr.m_HitWidth * 0.5f, 0.8f);
                const f32 rz = std::max(chr.m_HitDepth * 0.5f, 0.8f);
                const f32 h = std::max(chr.m_HitHeight, 2.2f);
                DrawCylinder(canvas, hud::Project, chr.m_Position, rx, rz, h, 0xc088ffff);
            }
        }
    }

    if (wld::fld::npc::g_Manager != nullptr) {
        for (wld::chr::Chr& chr : wld::fld::npc::g_Manager->m_ChrList) {
            auto& npc = static_cast<wld::fld::npc::Npc&>(chr);
            if (!chr.isVisible() || npc.m_Dead) continue;
            npcCount++;
            const f32 dist = (chr.m_Position - mpos).Length();
            if (dist > 95.0f) continue;
            if (showCones) {
                DrawSightCone(canvas, npc);
            }
            if (showActors) {
                const hud::Color col = npc.m_Chasing ? 0xff40b0ff : npc.m_IsEnemy ? 0xff8833ff : 0xffe048ff;
                const hud::Color fill = (col & 0xffffff00u) | 0x24u;
                const f32 rx = std::max(chr.m_HitWidth * 0.5f, 0.9f);
                const f32 rz = std::max(chr.m_HitDepth * 0.5f, 0.9f);
                const f32 h = std::max(chr.m_HitHeight, 3.4f);
                DrawCylinder(canvas, hud::Project, chr.m_Position, rx, rz, h, col, fill);
                if (dist <= MAX_LABEL_DIST) {
                    std::string tag = chr.m_Name[0] != '\0' ? chr.m_Name : (npc.m_Data && npc.m_Data->id ? npc.m_Data->id : "npc");
                    if (npc.m_Chasing) tag += " !";
                    labels.push_back({dist, {math::Vec3(chr.m_Position.get_x(), chr.m_Position.get_y() + h + 0.8f, chr.m_Position.get_z()), Wide(tag)}});
                }
            }
        }
    }

    if (wld::fld::g_Manager != nullptr && wld::fld::g_Manager->m_MaplinkManager != nullptr) {
        wld::fld::maplink::Manager* links = wld::fld::g_Manager->m_MaplinkManager;
        for (size_t i = 0; i < links->m_Count; i++) {
            wld::fld::maplink::LinkNode* link = links->m_Links[i];
            if (link == nullptr || link->nameOrNull() == nullptr) continue;
            exitCount++;
            if (!showExits) continue;
            const s32 type = link->getType();
            if (type == wld::fld::maplink::LINK_TYPE_SAVE || type == wld::fld::maplink::LINK_TYPE_EVENT) continue;
            if (type == wld::fld::maplink::LINK_TYPE_DOOR &&
                (link->locateOrNull() == nullptr || wld::chr::GetManagerHandle(link->locateOrNull(), wld::chr::ChrHandle()).get() == nullptr)) {
                continue;
            }
            if (link->locateOrNull() == nullptr && link->enterLocateOrNull() == nullptr) continue;
            f32 x = 0.0f, y = 0.0f, z = 0.0f;
            if (!links->getPos(static_cast<s32>(i), x, y, z, false)) continue;
            const math::Vec3 pos(x, y, z);
            if (!IsFiniteVec(pos) || !IsNonZeroVec(pos)) continue;
            const f32 dist = (pos - mpos).Length();
            if (dist > 110.0f) continue;
            const hud::Color col = type == wld::fld::maplink::LINK_TYPE_DOKAN || type == wld::fld::maplink::LINK_TYPE_DOKAN_BG
                                       ? 0x44ee88ff
                                       : 0x33ddffff;
            DrawCylinder(canvas, hud::Project, pos, 2.2f, 2.2f, 3.8f, col, (col & 0xffffff00u) | 0x26u);
            const f32 ang = link->m_Angle * DEG_TO_RAD;
            const math::Vec3 tip(pos.get_x() + sinf(ang) * 4.0f, pos.get_y() + 1.6f, pos.get_z() + cosf(ang) * 4.0f);
            DrawSeg(canvas, hud::Project, math::Vec3(pos.get_x(), pos.get_y() + 1.6f, pos.get_z()), tip, 3.2f, hud::YELLOW);
            if (dist <= MAX_LABEL_DIST) {
                labels.push_back({dist, {math::Vec3(x, y + 4.8f, z), Wide(link->m_Name + "->" + link->m_NextMap)}});
            }
        }
    }

    if (wld::fld::cases::g_Manager != nullptr) {
        const wld::fld::cases::Manager* cases = wld::fld::cases::g_Manager;
        for (u32 i = 0; i < wld::fld::cases::Manager::OBJ_NUM; i++) {
            const wld::fld::cases::Obj* trigger = cases->m_Active[i];
            if (trigger == nullptr || (trigger->m_Flags & wld::fld::cases::Obj::FLAG_ENABLED) == 0) continue;
            trigCount++;
            if (!showTriggers) continue;
            math::Vec3 pos = trigger->m_HasPos ? trigger->m_Pos : trigger->m_HitPos;
            if (!IsFiniteVec(pos) || !IsNonZeroVec(pos)) {
                if (trigger->m_Locate[0] != '\0') {
                    if (wld::chr::Chr* chr = wld::chr::GetManagerHandle(trigger->m_Locate, wld::chr::ChrHandle()).get()) {
                        pos = chr->m_Position;
                    }
                }
            }
            if (!IsFiniteVec(pos) || !IsNonZeroVec(pos)) continue;
            const f32 dist = (pos - mpos).Length();
            if (dist > 90.0f) continue;
            const bool isHit = (trigger->m_Flags & wld::fld::cases::Obj::FLAG_HIT) != 0;
            DrawDiamond(canvas, hud::Project, math::Vec3(pos.get_x(), pos.get_y() + 1.8f, pos.get_z()), isHit ? 1.8f : 1.2f,
                        isHit ? hud::YELLOW : 0xff55ccff);
            if (dist <= MAX_LABEL_DIST * 0.8f) {
                labels.push_back({dist, {math::Vec3(pos.get_x(), pos.get_y() + 3.4f, pos.get_z()), Wide(trigger->m_Name)}});
            }
        }
    }

    std::sort(labels.begin(), labels.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (size_t i = 0; i < labels.size() && i < MAX_LABELS; i++) {
        DrawTag(canvas, hud::Project, labels[i].second.first, labels[i].second.second, hud::WHITE, 0x161220c8);
    }

    if (showAxes) {
        const std::u16string info = hud::GetText(
            "DEVELOPER_TOOLS_HUD_FIELD",
            {Wide(GetMap()), FormatFloat1(mpos.get_x()), FormatFloat1(mpos.get_y()), FormatFloat1(mpos.get_z()),
             FormatFloat1(mario->m_Dir), FormatInt(npcCount), FormatInt(exitCount), FormatInt(trigCount)});
        canvas.plate(24.0f, 24.0f, info, {.size = 20.0f, .color = hud::BLUE, .align = hud::ALIGN_LEFT}, 0x14101ce0);
    }
}

void PaintBattle(hud::Canvas& canvas) {
    if (pce_GetOption("developer_tools.battle_debug") == 0 || wld::btl::g_BattleWork == nullptr) {
        return;
    }
    wld::btl::BattleWork* btl = wld::btl::g_BattleWork;
    DrawAxes(canvas, hud::ProjectBattle, math::Vec3(0.0f, 2.0f, 0.0f), 45.0f);
    s32 unitCount = 0;
    for (s32 i = 0; i < wld::btl::UNIT_MAX; i++) {
        wld::btl::unit::BTLUNIT* unit = btl->m_Units[i];
        if (unit == nullptr || (unit->m_UnitFlags & wld::btl::unit::UNITFLAG_Broken) != 0) continue;
        unitCount++;
        const bool isPlayer = unit->m_Belong == wld::btl::unit::BTL_BELONG_PLAYER;
        const bool isEnemy = unit->m_Belong == wld::btl::unit::BTL_BELONG_MONSTER;
        const hud::Color col = isPlayer ? 0x44eeffff : isEnemy ? 0xff7744ff : 0xccccccff;
        const f32 rad = std::max(static_cast<f32>(unit->m_Width) * 0.5f, 14.0f);
        const f32 h = std::max(static_cast<f32>(unit->m_Height), 36.0f);
        DrawCylinder(canvas, hud::ProjectBattle, unit->m_Position, rad, rad, h, col, (col & 0xffffff00u) | 0x22u);
        if (unit->m_MoveFrame > 0.0f) {
            DrawSeg(canvas, hud::ProjectBattle, unit->m_Position, unit->m_MoveTargetPosition, 3.0f, hud::YELLOW);
            DrawDiamond(canvas, hud::ProjectBattle, unit->m_MoveTargetPosition, 8.0f, hud::YELLOW);
        }
        const std::u16string tag = u"#" + FormatInt(unit->m_Id) + u" " + FormatInt(unit->m_Hp) + u"/" + FormatInt(unit->m_MaxHp);
        DrawTag(canvas, hud::ProjectBattle,
                math::Vec3(unit->m_Position.get_x(), unit->m_Position.get_y() + h + 12.0f, unit->m_Position.get_z()), tag,
                hud::WHITE, 0x181020d0);
    }
    const std::u16string info = hud::GetText(
        "DEVELOPER_TOOLS_HUD_BATTLE",
        {FormatInt(btl->m_Turn), FormatInt(btl->m_SeqStage), FormatInt(btl->m_Phase), FormatInt(btl->m_AttackUnitId),
         FormatInt(unitCount)});
    canvas.plate(24.0f, 24.0f, info, {.size = 20.0f, .color = hud::YELLOW, .align = hud::ALIGN_LEFT}, 0x14101ce0);
}

hud::Painter s_Overlay([](hud::Canvas& canvas) {
    if (pce_GetOption("developer_tools.overlay") == 0 || !hud::IsInGame()) {
        return;
    }
    if (hud::IsInBattle()) {
        PaintBattle(canvas);
    } else {
        PaintField(canvas);
    }
});

void Update() {
    if (tools::TakeAction("developer_tools.open")) {
        Open();
    }
    if (!tools::IsInGame() || hid::g_Manager == nullptr) {
        s_IsFlying = s_IsPlaced = false;
        s_NextMap.clear();
    } else if (!s_NextMap.empty() && tools::IsFieldFree()) {
        Land();
        s_IsFlying = false;
        if (!tools::Warp(s_NextMap, s_NextEntrance, nullptr)) {
            tools::Notify(tools::GetText("DEVELOPER_TOOLS_NO_WAY"));
        }
        s_NextMap.clear();
    }
    if (s_IsFlying) {
        Fly();
    }
    if (s_IsFlying) {
        s_Help.show(tools::GetText("DEVELOPER_TOOLS_NOCLIP_HELP"), tools::CORNER_BOTTOM_LEFT, 0);
    } else {
        s_Help.hide();
    }
    s_Help.update();
}
tools::Task s_Task(Update);

}  // namespace
}  // namespace developer_tools
}  // namespace pce
