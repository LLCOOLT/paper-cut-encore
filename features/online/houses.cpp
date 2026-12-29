// The houses of the host's map on the screens of those who play in his game or watch it. A script opens a house as he goes in: its wall
// goes, what is inside is shown, what is outside is hidden, and its lights come on. A guest's own game has nobody at the door, so he
// would look at the wall from outside. The host's game says what the doors hide at him, and the guest's hides the same (Paper Cut tells
// the door with the player's place, statesync_coop_pc.inc).
#include <string.h>

#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "encore/online_lists.h"
#include "gfx/manager.h"
#include "gfx/models/default_obj.h"
#include "gfx/shape.h"
#include "online.h"
#include "paper_cut/online_seats.h"
#include "snd/fnd/crc32.h"
#include "tool_kit/tools.h"
#include "wld/chr/chr.h"
#include "wld/fld/gmap/gmap.h"
#include "wld/fld/gmap/manager.h"
#include "wld/fld/item/item.h"
#include "wld/fld/item/manager.h"
#include "wld/fld/manager.h"
#include "wld/fld/mobj/manager.h"
#include "wld/fld/mobj/mobj.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"

namespace pce {
namespace online {
namespace {

using ::wld::chr::Chr;

const double LOOK_SECONDS = 0.1, AGAIN_SECONDS = 3.0, LOST_SECONDS = 10.0;
const int MOST_HIDDEN = 4000, MOST_LIGHTS = 200, MOST_CHANNELS = 16;

struct Light {
    std::string house, name;
    bool isAnime = false;
    f32 intensity = 0.0f;
    bool operator==(const Light& other) const { return house == other.house && name == other.name && isAnime == other.isAnime && intensity == other.intensity; }
};
std::string GetKey(const Light& light) { return light.name.empty() || light.isAnime ? light.house : light.house + "|" + light.name; }
struct Houses {
    std::string map;
    bool isOutsideDrawn = true;  // the map's own model
    std::set<u32> hidden;        // characters and things, by their names
    std::map<std::string, Light> lights;  // the last word for each house, and for each light that has one of its own
    std::map<std::string, bool> masks;    // the houses that filters leave alone
    std::map<std::string, std::vector<std::string>> walls;  // what plays on each channel of a house's own model: its walls fold, its inside is shown
    std::set<u16> parts;  // of the map itself that are not drawn
};
Houses s_Own;    // the host's lights and masks since he came into the map
Houses s_Heard;  // a guest: the host's
double s_HeardAt = -100.0;

/** What a door had hidden here before the host's word. */
struct Before {
    bool isShown;
    s32 count;
};
std::map<Chr*, Before> s_Before;
std::map<Chr*, std::vector<std::string>> s_WallsBefore;
std::set<u16> s_PartsHidden;  // by this, not by this game's own doors
bool s_WasOutsideDrawn = true, s_IsTaken = false;
std::string s_TakenMap;

template <typename F>
void EachThing(F run) {
    ::wld::fld::Manager* const field = ::wld::fld::g_Manager;
    const auto each = [&run](auto* manager, char kind) {
        if (manager == nullptr) {
            return;
        }
        for (Chr& chr : manager->m_ChrList) {
            if (chr.m_ExistState != ::wld::chr::EXIST_STATE_REMOVED && chr.m_StateReady) {
                const std::string name = kind + std::string(&chr.m_Name[0]);
                run(&chr, ::snd::fnd::CalcCrc32(name.c_str(), 0));
            }
        }
    };
    if (field != nullptr) {
        each(field->m_MobjManager, 'm');
        each(field->m_NpcManager, 'n');
        each(field->m_ItemManager, 'i');
    }
}

::gfx::models::DefaultObj* GetMapModel() {
    auto* const maps = ::wld::fld::g_Manager != nullptr ? ::wld::fld::g_Manager->m_GmapManager : nullptr;
    auto* const map = maps != nullptr ? maps->getGmap() : nullptr;
    return map != nullptr && map->m_ModelLoads.m_Model.get() != nullptr ? map->m_ModelLoads.m_Model->getCurrentObj() : nullptr;
}

size_t GetPartCount(::gfx::models::DefaultObj* model) { return static_cast<size_t>(static_cast<::nn::g3d::ModelObj*>(model->getG3dModel())->GetShapeCount()); }

void SetParts(const std::set<u16>& hidden) {
    ::gfx::models::DefaultObj* const model = GetMapModel();
    for (size_t i = 0; model != nullptr && i < GetPartCount(model); i++) {
        const u16 part = static_cast<u16>(i);
        if (hidden.count(part) != 0 && model->m_Shapes[i]->m_Visible) {
            model->m_Shapes[i]->m_Visible = false;
            s_PartsHidden.insert(part);
        } else if (hidden.count(part) == 0 && s_PartsHidden.erase(part) != 0) {
            model->m_Shapes[i]->m_Visible = true;
        }
    }
}

/** The models of the houses themselves: "Mobj_" and the name of the house that they belong to. */
template <typename F>
void EachHouse(F run) {
    ::wld::fld::Manager* const field = ::wld::fld::g_Manager;
    if (field == nullptr || field->m_MobjManager == nullptr) {
        return;
    }
    for (Chr& chr : field->m_MobjManager->m_ChrList) {
        if (chr.m_ExistState != ::wld::chr::EXIST_STATE_REMOVED && chr.m_StateReady && !chr.m_HouseId.empty() && "Mobj_" + chr.m_HouseId == &chr.m_Name[0]) {
            run(&chr);
        }
    }
}

void SetWalls(Chr* chr, const std::vector<std::string>& names) {
    const std::vector<std::string>& now = chr->m_ModelLoads.m_AnimeNames;
    for (size_t i = 0; i < now.size(); i++) {
        const std::string name = i < names.size() ? names[i] : "";
        if (now[i] == name) {
            continue;
        }
        if (name.empty()) {
            ::wld::chr::DestroyModelAnime(chr->m_ModelLoads, static_cast<s32>(i));
        } else if (chr->m_ModelLoads.hasAnime(name.c_str(), chr->m_ModelLoads.m_ModelStyle, true)) {
            chr->changeAnime(name.c_str(), static_cast<s32>(i), 0.0f, false, false);
        }
    }
}

Bytes ReadOwn() {
    s_Own.isOutsideDrawn = ::gfx::g_Manager->m_GobjManager->m_DrawsModel;
    s_Own.hidden.clear();
    EachThing([](Chr* chr, u32 name) {
        if (!chr->isHouseOut()) {
            s_Own.hidden.insert(name);
        }
    });
    Writer writer;
    writer.text(s_Own.map).put<u8>(s_Own.isOutsideDrawn).put<u16>(static_cast<u16>(std::min<size_t>(s_Own.hidden.size(), MOST_HIDDEN)));
    int count = 0;
    for (const u32 name : s_Own.hidden) {
        if (count++ < MOST_HIDDEN) {
            writer.put(name);
        }
    }
    writer.put<u8>(static_cast<u8>(std::min<size_t>(s_Own.lights.size(), MOST_LIGHTS)));
    count = 0;
    for (const auto& [key, light] : s_Own.lights) {
        if (count++ < MOST_LIGHTS) {
            writer.text(light.house).text(light.name).put<u8>(light.isAnime).put(light.intensity);
        }
    }
    writer.put<u8>(static_cast<u8>(std::min<size_t>(s_Own.masks.size(), MOST_LIGHTS)));
    count = 0;
    for (const auto& [house, isMasked] : s_Own.masks) {
        if (count++ < MOST_LIGHTS) {
            writer.text(house).put<u8>(isMasked);
        }
    }
    s_Own.walls.clear();
    EachHouse([](Chr* chr) { s_Own.walls[&chr->m_Name[0]] = chr->m_ModelLoads.m_AnimeNames; });
    writer.put<u8>(static_cast<u8>(std::min<size_t>(s_Own.walls.size(), MOST_LIGHTS)));
    count = 0;
    for (const auto& [name, animes] : s_Own.walls) {
        if (count++ < MOST_LIGHTS) {
            // (a channel that plays nothing says so with an empty name)
            size_t used = animes.size();
            while (used > 0 && animes[used - 1].empty()) {
                used--;
            }
            used = std::min<size_t>(used, MOST_CHANNELS);
            writer.text(name).put<u8>(static_cast<u8>(used));
            for (size_t i = 0; i < used; i++) {
                writer.text(animes[i]);
            }
        }
    }
    s_Own.parts.clear();
    ::gfx::models::DefaultObj* const model = GetMapModel();
    for (size_t i = 0; model != nullptr && i < std::min<size_t>(GetPartCount(model), MOST_HIDDEN); i++) {
        if (!model->m_Shapes[i]->m_Visible) {
            s_Own.parts.insert(static_cast<u16>(i));
        }
    }
    writer.put<u16>(static_cast<u16>(s_Own.parts.size()));
    for (const u16 part : s_Own.parts) {
        writer.put(part);
    }
    return writer.bytes;
}

void Take(const Room::Message& message) {
    Reader reader(message.bytes);
    Houses houses;
    houses.map = reader.text();
    houses.isOutsideDrawn = reader.get<u8>() != 0;
    for (int left = reader.get<u16>(); left > 0 && reader.isGood; left--) {
        houses.hidden.insert(reader.get<u32>());
    }
    for (int left = reader.get<u8>(); left > 0 && reader.isGood; left--) {
        Light light;
        light.house = reader.text();
        light.name = reader.text();
        light.isAnime = reader.get<u8>() != 0;
        light.intensity = std::clamp(reader.get<f32>(), 0.0f, 10.0f);
        houses.lights[GetKey(light)] = light;
    }
    for (int left = reader.get<u8>(); left > 0 && reader.isGood; left--) {
        const std::string house = reader.text();
        houses.masks[house] = reader.get<u8>() != 0;
    }
    for (int left = reader.get<u8>(); left > 0 && reader.isGood; left--) {
        std::vector<std::string>& animes = houses.walls[reader.text()];
        for (int channels = std::min<int>(reader.get<u8>(), MOST_CHANNELS); channels > 0 && reader.isGood; channels--) {
            animes.push_back(reader.text());
        }
    }
    for (int left = reader.get<u16>(); left > 0 && reader.isGood; left--) {
        houses.parts.insert(reader.get<u16>());
    }
    if (message.from == 0 && !GetRoom().isHost() && reader.isGood) {
        s_Heard = std::move(houses);
        s_HeardAt = GetTime();
    }
}

void SetShown(Chr* chr, bool isShown, s32 count) {
    if (isShown) {
        chr->setHouseOut();
    } else {
        chr->clearHouseOut();
    }
    chr->m_HouseDoorRefCnt = count;
}

/** Everything is as this game's own doors had it. */
void GiveBack() {
    if (!s_IsTaken) {
        return;
    }
    s_IsTaken = false;
    if (GetMapName() == s_TakenMap && !tools::IsLoadingMap()) {
        EachThing([](Chr* chr, u32) {
            if (const auto before = s_Before.find(chr); before != s_Before.end()) {
                SetShown(chr, before->second.isShown, before->second.count);
            }
        });
        EachHouse([](Chr* chr) {
            if (const auto before = s_WallsBefore.find(chr); before != s_WallsBefore.end()) {
                SetWalls(chr, before->second);
            }
        });
        SetParts({});
        ::gfx::g_Manager->m_GobjManager->m_DrawsModel = s_WasOutsideDrawn;
    }
    s_Before.clear();
    s_WallsBefore.clear();
    s_PartsHidden.clear();
}

void Show() {
    static std::map<std::string, Light> s_Lights;  // as set here
    static std::map<std::string, bool> s_Masks;
    if (!s_IsTaken) {
        s_IsTaken = true;
        s_TakenMap = GetMapName();
        s_WasOutsideDrawn = ::gfx::g_Manager->m_GobjManager->m_DrawsModel;
        s_Before.clear();
        s_WallsBefore.clear();
        s_PartsHidden.clear();
        s_Lights.clear();
        s_Masks.clear();
    }
    ::gfx::g_Manager->m_GobjManager->m_DrawsModel = s_Heard.isOutsideDrawn;
    SetParts(s_Heard.parts);
    EachThing([](Chr* chr, u32 name) {
        const bool isShown = s_Heard.hidden.count(name) == 0;
        if (isShown == chr->isHouseOut()) {
            return;
        }
        s_Before.insert({chr, {chr->isHouseOut(), chr->m_HouseDoorRefCnt}});
        SetShown(chr, isShown, isShown ? 0 : 1);
    });
    EachHouse([](Chr* chr) {
        if (const auto walls = s_Heard.walls.find(&chr->m_Name[0]); walls != s_Heard.walls.end()) {
            s_WallsBefore.insert({chr, chr->m_ModelLoads.m_AnimeNames});
            SetWalls(chr, walls->second);
        }
    });
    for (const auto& [key, light] : s_Heard.lights) {
        if (const auto known = s_Lights.find(key); known == s_Lights.end() || !(known->second == light)) {
            s_Lights[key] = light;
            pce_SetHouseLight(light.house.c_str(), light.name.c_str(), light.isAnime, light.intensity);
        }
    }
    for (const auto& [house, isMasked] : s_Heard.masks) {
        if (const auto known = s_Masks.find(house); known == s_Masks.end() || known->second != isMasked) {
            s_Masks[house] = isMasked;
            pce_SetHouseMask(house.c_str(), isMasked);
        }
    }
}

tools::Task s_Task([] {
    static const bool s_IsListening = (Listen(MESSAGE_HOUSE, Take), true);
    static_cast<void>(s_IsListening);
    static Bytes s_Told;
    static double s_LookedAt = 0.0, s_ToldAt = 0.0;
    if (!tools::IsInGame() || tools::IsLoadingMap() || GetMapName().empty()) {
        s_Before.clear();
        s_WallsBefore.clear();
        s_PartsHidden.clear();
        s_IsTaken = false;
        return;
    }
    if (s_Own.map != GetMapName()) {
        s_Own = Houses();
        s_Own.map = GetMapName();
        s_Told.clear();
    }
    const double now = GetTime();
    if (HasRiders() && !tools::IsInBattle() && now - s_LookedAt > LOOK_SECONDS) {
        s_LookedAt = now;
        const Bytes bytes = ReadOwn();
        if (bytes != s_Told || now - s_ToldAt > AGAIN_SECONDS) {
            GetRoom().send(MESSAGE_HOUSE, bytes, EVERYONE, true);
            s_Told = bytes;
            s_ToldAt = now;
        }
    }
    if (IsRiding() && s_Heard.map == GetMapName() && now - s_HeardAt < LOST_SECONDS) {
        if (!tools::IsInBattle()) {
            Show();
        }
    } else {
        GiveBack();
    }
});

}  // namespace
}  // namespace online
}  // namespace pce

void pce_TellHouseLight(const char* house, const char* light, bool isAnime, f32 intensity) {
    using namespace pce::online;
    if (s_Own.map != GetMapName()) {
        s_Own = Houses();
        s_Own.map = GetMapName();
    }
    const Light word = {house, light, isAnime, intensity};
    s_Own.lights[GetKey(word)] = word;
}

void pce_TellHouseMask(const char* house, bool isMasked) {
    using namespace pce::online;
    if (s_Own.map == GetMapName()) {
        s_Own.masks[house] = isMasked;
    }
}
