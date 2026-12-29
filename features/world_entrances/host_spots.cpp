// The hosts of Paper Cut's modes are Toads with spots of their own colour, so that nobody takes them for townspeople (its toad_spots_pc.c).
// The colours are made from the game's own pictures as they are needed.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "framework/kit.h"
#include "gfx/models/default_obj.h"
#include "mods/pictures.h"
#include "paper_cut/linked_paper.h"
#include "pouch/pouch.h"
#include "wld/fld/manager.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/base/model.h"

namespace pce {
namespace {

struct Host {
    const char* name;
    const char* map;  // null: in every room
    float hue, value;  // degrees turned from red; 1, or deeper
};

// Two who stand in one room never share a colour, and none is red or pink as ordinary Toads are.
const Host HOSTS[] = {
    {"paper_cut_guide", nullptr, 172.0f, 1.0f},          // teal
    {"world_entrances_plaza", nullptr, 258.0f, 1.0f},    // violet
    {"people_wanted_toad", nullptr, 80.0f, 1.0f},        // lime
    {"new_items_merchant", nullptr, 208.0f, 1.0f},       // sky blue
    {"after_story_editor", nullptr, 305.0f, 0.75f},      // magenta
    {"after_story_reader", nullptr, 305.0f, 0.75f},
    {"linked_things_toad", "gor_01", 130.0f, 1.0f},      // green: the merchant stands there too
    {"linked_things_toad", nullptr, 208.0f, 1.0f},
    {"star_haven_board", nullptr, 172.0f, 1.0f},
    {"world_entrances_pit", nullptr, 150.0f, 1.0f},      // jade
    {"people_coach", nullptr, 80.0f, 1.0f},
    {"world_entrances_door", nullptr, 185.0f, 1.0f},     // cyan
    {"world_entrances_arena", nullptr, 262.0f, 1.0f},    // violet
};

const Host* FindHost(const char* name, const char* map) {
    for (const Host& host : HOSTS) {
        if (strcmp(host.name, name) == 0 && (host.map == nullptr || strcmp(host.map, map) == 0)) {
            return &host;
        }
    }
    return nullptr;
}

/** A spot's red in the host's colour. False for any other colour: the cap's white, the face, the vest. */
bool Shift(u8* rgb, float hue, float value) {
    float r = rgb[0] / 255.0f, g = rgb[1] / 255.0f, b = rgb[2] / 255.0f;
    const float most = std::max({r, g, b}), range = most - std::min({r, g, b});
    if (range <= 0.0f || most != r) {
        return false;
    }
    float h = 60.0f * (g - b) / range;  // -60..60
    float s = range / most, v = most;
    if (fabsf(h) > 14.0f || s <= 0.55f || v <= 0.3f) {
        return false;
    }
    const float light = (0.299f * r + 0.587f * g + 0.114f * b) * value;
    h = fmodf(h + hue + 720.0f, 360.0f);
    v *= value;
    s += (1.0f - s) * 0.5f;
    const auto part = [h, s, v](float n) {
        const float k = fmodf(n + h / 60.0f, 6.0f);
        return v - v * s * std::clamp(std::min(k, 4.0f - k), 0.0f, 1.0f);
    };
    r = part(5.0f), g = part(3.0f), b = part(1.0f);
    // Red is darker than most colours: half way back to its own lightness.
    const float now = 0.299f * r + 0.587f * g + 0.114f * b, want = light + (now - light) * 0.5f, scale = now > want && now > 0.0f ? want / now : 1.0f;
    rgb[0] = static_cast<u8>(r * scale * 255.0f + 0.5f);
    rgb[1] = static_cast<u8>(g * scale * 255.0f + 0.5f);
    rgb[2] = static_cast<u8>(b * scale * 255.0f + 0.5f);
    return true;
}

/** The host's copy of one of his pictures; null when it has no spots. */
std::shared_ptr<const linked::Picture> GetCopy(const nn::gfx::ResTexture& texture, const std::string& name, const Host& host) {
    static auto& s_Copies = *new std::map<std::string, std::shared_ptr<const linked::Picture>>;
    const std::string key = name + "/" + std::to_string(static_cast<int>(host.hue));
    const auto known = s_Copies.find(key);
    if (known != s_Copies.end()) {
        return known->second;
    }
    std::shared_ptr<const linked::Picture>& copy = s_Copies[key];
    std::vector<u8> rgba;
    int width = 0, height = 0, count = 0;
    if (mods::HasColours(texture, &width, &height) && mods::ReadTexture(texture, &rgba, &width, &height)) {
        for (size_t i = 0; i + 3 < rgba.size(); i += 4) {
            count += Shift(&rgba[i], host.hue, host.value);
        }
        if (count > 0) {
            copy = linked::MakeWholePicture(rgba.data(), width, height);
        }
    }
    fprintf(stderr, "[spots] %s: %s, %d of %d x %d turned\n", host.name, name.c_str(), count, width, height);
    return copy;
}

void Colour(gfx::models::DefaultObj* obj, const Host& host) {
    const nn::g3d::ResDic* const files = obj->m_G3dFile->GetExternalFileDic();
    const std::string model = obj->m_G3dFile->GetName();
    const int file = files != nullptr ? files->FindIndex((model + ".bntx").c_str()) : -1;
    if (file < 0) {
        return;
    }
    nn::gfx::ResTextureFile* const pictures = nn::gfx::ResTextureFile::ResCast(obj->m_G3dFile->GetExternalFile(file)->pData);
    for (int i = 0; i < obj->m_G3dModel.GetMaterialCount(); i++) {
        nn::g3d::MaterialObj* const material = obj->m_G3dModel.GetMaterial(i);
        for (int j = 0; j < material->GetResource()->GetTextureCount(); j++) {
            const char* const name = material->GetResource()->GetTextureName(j);
            const int index = pictures->FindTextureIndex(name);
            if (index < 0) {
                continue;
            }
            if (const auto copy = GetCopy(*pictures->GetResTexture(index), model + "/" + name, host)) {
                nn::g3d::TextureRef ref;
                linked::GetTextureRef(*copy, &ref);
                material->SetTexture(j, ref);
            }
        }
    }
}

// Each half second again: his model can have been loaded anew.
features::EachFrame s_Frame([] {
    static int s_Wait = 0;
    if (++s_Wait < 30 || features::GetPlayer() == nullptr || pouch::g_PouchData == nullptr || wld::fld::npc::g_Manager == nullptr) {
        return;
    }
    s_Wait = 0;
    for (wld::fld::npc::Npc* const npc : wld::fld::npc::g_Manager->getNpcList()) {
        const Host* const host = FindHost(npc->m_Name, pouch::g_PouchData->mapName.c_str());
        wld::base::Model* const model = host != nullptr ? npc->m_ModelLoads.m_Model.get() : nullptr;
        if (model == nullptr) {
            continue;
        }
        for (const auto& one : model->m_Objs) {  // from the front, from behind and so on
            if (one != nullptr && one->obj != nullptr) {
                Colour(one->obj, *host);
            }
        }
    }
});

}  // namespace
}  // namespace pce
