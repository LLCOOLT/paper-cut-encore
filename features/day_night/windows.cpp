// The light that comes in: the bright sky behind the windows and the painted shafts of light follow the hour in the rooms
// where Paper Cut's do (its port/src/aurora/daynight_shafts_aurora.c; the numbers are from there). A room's sky stands
// close behind its windows here, so the pass over the finished scene (pce/look.h) takes it for a wall.
//
// TTYD_DAYNIGHT_OBJS=1 lists the materials and what is set.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include "day_night/day_night.h"
#include "nn/g3d/g3d_MaterialObj.h"
#include "gfx/models/default_obj.h"
#include "hud/hud.h"
#include "port/daynight.h"
#include "pouch/pouch.h"
#include "wld/fld/gmap/gmap.h"
#include "wld/fld/gmap/manager.h"
#include "wld/fld/manager.h"

namespace pce {
namespace day_night {

namespace {

/** A value of a material: the game's own, and what the hour made of it. */
struct Value {
    nn::g3d::MaterialObj* material;
    int index, count;
    f32 own[3], set[3];
};
std::vector<Value> s_Values;
std::string s_Map;
::gfx::models::DefaultObj* s_First = nullptr;  // (another one: the room was made anew)

bool IsLight(const char* name) {
    return strstr(name, "Sky") != nullptr || (strstr(name, "Shaft") != nullptr && strstr(name, "Fence") == nullptr);
}

std::vector<::gfx::models::DefaultObj*> GetRoomObjs() {
    std::vector<::gfx::models::DefaultObj*> objs;
    wld::fld::gmap::Gmap* const room = wld::fld::gmap::g_Manager != nullptr ? wld::fld::gmap::g_Manager->getGmap() : nullptr;
    if (room != nullptr) {
        room->forEachModelLoads([&](wld::chr::ModelCtrl& loads) {
            if (loads.m_Model.get() == nullptr) {
                return;
            }
            for (const auto& unit : loads.m_Model->m_Objs) {
                if (unit != nullptr && unit->obj != nullptr) {
                    objs.push_back(unit->obj);
                }
            }
        });
    }
    return objs;
}

void Collect(const std::vector<::gfx::models::DefaultObj*>& objs) {
    static const bool s_Lists = getenv("TTYD_DAYNIGHT_OBJS") != nullptr;
    s_Values.clear();
    for (::gfx::models::DefaultObj* const obj : objs) {
        for (int m = 0; m < obj->m_G3dModel.GetMaterialCount(); m++) {
            nn::g3d::MaterialObj* const material = obj->m_G3dModel.GetMaterial(m);
            const char* const name = material->GetResource()->GetName();
            if (!IsLight(name)) {
                continue;
            }
            const nn::g3d::ResDic* const all = s_Lists ? material->GetResource()->GetShaderParamDic() : nullptr;
            for (int i = 0; all != nullptr && i < all->GetCount(); i++) {
                f32 value[3] = {};
                memcpy(value, material->GetShaderParam(i), sizeof(value));
                printf("[daynight] %s %s has %s %g %g %g\n", s_Map.c_str(), name, all->GetKey(i).data(), static_cast<double>(value[0]),
                       static_cast<double>(value[1]), static_cast<double>(value[2]));
            }
            for (const char* const param : {"diffuse", "emission"}) {
                const int index = material->FindShaderParamIndex(param);
                if (index < 0) {
                    continue;
                }
                Value value = {material, index, strcmp(param, "diffuse") == 0 ? 3 : 1, {}, {}};
                memcpy(value.own, material->GetShaderParam(index), sizeof(f32) * static_cast<size_t>(value.count));
                memcpy(value.set, value.own, sizeof(value.set));
                if (s_Lists) {
                    printf("[daynight] %s %s %s %g %g %g\n", s_Map.c_str(), name, param, static_cast<double>(value.own[0]),
                           static_cast<double>(value.own[1]), static_cast<double>(value.own[2]));
                    fflush(stdout);
                }
                s_Values.push_back(value);
            }
        }
    }
}

void Set(Value* value, const f32 (&share)[3], f32 fade) {
    f32 now[3] = {};
    const size_t size = sizeof(f32) * static_cast<size_t>(value->count);
    memcpy(now, value->material->GetShaderParam(value->index), size);
    if (memcmp(now, value->set, size) != 0) {
        memcpy(value->own, now, size);  // (the room's script has given it another one)
    }
    for (int i = 0; i < value->count; i++) {
        // (some glow far more than the picture can show: without that excess first, a share of it would be as white)
        value->set[i] = value->own[i] + (std::min(value->own[i], 1.0f) * share[i] - value->own[i]) * fade;
    }
    if (memcmp(now, value->set, size) != 0) {
        memcpy(value->material->EditShaderParam(value->index), value->set, size);
    }
}

hud::Updater s_Updater([] {
    const std::string map = pouch::g_PouchData != nullptr ? pouch::g_PouchData->mapName.c_str() : "";
    f32 fade = 0.0f, dusk = 0.0f;
    const bool isOn = GetWindowLight(&fade, &dusk);
    if (!isOn && s_Values.empty()) {
        return;
    }
    const std::vector<::gfx::models::DefaultObj*> objs = hud::IsInGame() ? GetRoomObjs() : std::vector<::gfx::models::DefaultObj*>();
    ::gfx::models::DefaultObj* const first = objs.empty() ? nullptr : objs.front();
    if (map != s_Map || first != s_First) {
        s_Values.clear();
        s_Map = map;
        s_First = first;
        if (first != nullptr) {
            Collect(objs);
        }
    }
    // The moon's light: cool and dim; at dusk warmer.
    const f32 cool = 1.0f - dusk, warm = dusk, dim = 1.0f - 0.82f;
    const f32 colour[3] = {(1.0f - 0.45f * cool - 0.10f * warm) * dim, (1.0f - 0.25f * cool - 0.30f * warm) * dim,
                           (1.0f - 0.45f * warm) * dim};
    // (the glow of a sky; dark rooms are exposed so long that a fifth of it is still nearly white)
    const f32 NIGHT = 0.04f, DUSK = 0.18f, glow = NIGHT + (DUSK - NIGHT) * dusk;
    const f32 strength[3] = {glow, glow, glow};
    for (Value& value : s_Values) {
        Set(&value, value.count == 3 ? colour : strength, fade);
    }
});

}  // namespace

}  // namespace day_night
}  // namespace pce
