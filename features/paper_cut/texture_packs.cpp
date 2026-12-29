// "Texture pack list" (Paper Cut's row, its settings/features/texture_packs.cpp): the packs of the textures folder one by one, on or
// off, with their names and pictures, and the order in which they win. features/mods/packs.h reads them.
#include <stdio.h>

#include <atomic>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "../framework/kit.h"
#include "imgui.h"
#include "imgui_layer.h"
#include "mods/mods.h"
#include "mods/packs.h"
#include "mods/pictures.h"
#include "port/pause_forms.h"
#include "port/settings.h"
#include "port/tr.h"
#include "settings_ui.h"

namespace pce {
namespace paper_cut {
namespace {

const char ROW[] = "Texture pack list";
const char NOTE[] =
    "The packs in your textures folder one by one: a folder or a .zip is a pack, and a pack.json in it may give its name, author, description "
    "and picture (\"thumbnail\"). Where two have the same picture the upper one counts.";
const int UP = 0x4000;  // added to a pack's number in the form: its row for moving it up

struct List {
    std::mutex mutex;
    std::vector<mods::Pack> packs;
    std::atomic<bool> isShown{false};  // since the last frame
    std::atomic<bool> isChanged{false};
};
List& GetList() {
    static List& s_List = *new List;
    return s_List;
}

std::vector<mods::Pack> GetPacks() {
    List& list = GetList();
    list.isShown = true;
    const std::lock_guard<std::mutex> lock(list.mutex);
    return list.packs;
}

void Change(const std::string& id, int step) {
    mods::ChangePack(id, step);
    List& list = GetList();
    list.isChanged = true;
    const std::lock_guard<std::mutex> lock(list.mutex);
    list.packs = mods::ReadPacks();
}

std::string GetTitle(const mods::Pack& pack) { return pack.id.empty() ? portTr("Loose pictures") : pack.name; }

/** The pack's picture, made small enough for the page; read once. */
ImTextureID GetThumbnail(const mods::Pack& pack, float* aspect) {
    static auto& s_Known = *new std::map<std::string, std::pair<ImTextureID, float>>;
    const std::string key = pack.thumbnail.u8string();
    auto known = s_Known.find(key);
    if (known == s_Known.end()) {
        std::pair<ImTextureID, float> made = {ImTextureID{}, 1.0f};
        mods::Picture picture;
        if (mods::ReadPicture(pack.thumbnail, &picture) && picture.blockSize == 1) {
            size_t level = 0;
            while (level + 1 < picture.levels.size() && (picture.width >> level) > 256) {
                level++;
            }
            const int width = std::max(static_cast<int>(picture.width >> level), 1), height = std::max(static_cast<int>(picture.height >> level), 1);
            made = {AddTexture(width, height, picture.levels[level].data()), static_cast<float>(width) / static_cast<float>(height)};
        }
        known = s_Known.emplace(key, made).first;
    }
    *aspect = known->second.second;
    return known->second.first;
}

void Draw(int) {
    const std::vector<mods::Pack> packs = GetPacks();
    if (packs.empty()) {
        portui::hint(portTr("No texture packs yet. A pack is a folder or a .zip in the textures folder; a "
                            "pack.json in it may give its name, author, description and a thumbnail."));
    }
    for (size_t i = 0; i < packs.size(); i++) {
        const mods::Pack& pack = packs[i];
        ImGui::PushID(static_cast<int>(i));
        float aspect = 1.0f;
        const ImTextureID picture = pack.thumbnail.empty() ? ImTextureID{} : GetThumbnail(pack, &aspect);
        if (picture != ImTextureID{}) {
            const float height = ImGui::GetFrameHeight() * 2.0f;
            ImGui::Image(picture, ImVec2(height * aspect, height));
            ImGui::SameLine();
        }
        ImGui::BeginGroup();
        bool isOn = pack.isOn;
        if (ImGui::Checkbox(GetTitle(pack).c_str(), &isOn)) {
            Change(pack.id, 0);
        }
        if (i > 0 && !pack.id.empty() && !packs[i - 1].id.empty()) {
            ImGui::SameLine();
            if (portui::button(portTr("Move up"), true)) {
                Change(pack.id, -1);
            }
        }
        std::string line = pack.problem.empty() ? std::string(portTrf("%d textures", pack.count)) : pack.problem;
        line += pack.author.empty() ? "" : ", " + pack.author;
        portui::hint(line.c_str());
        if (!pack.description.empty()) {
            portui::hint(pack.description.c_str());
        }
        ImGui::EndGroup();
        ImGui::PopID();
    }
}

int GetRows(PortPauseRow* out, int max) {
    int count = 0;
    const std::vector<mods::Pack> packs = GetPacks();
    for (size_t i = 0; i < packs.size() && count < max; i++) {
        PortPauseRow row = {};
        row.note = NOTE;
        snprintf(row.text, sizeof(row.text), "%s", GetTitle(packs[i]).c_str());
        row.valueTr = packs[i].isOn ? "On" : "Off";
        row.id = static_cast<int>(i);
        out[count++] = row;
        if (i > 0 && count < max && !packs[i].id.empty() && !packs[i - 1].id.empty()) {
            PortPauseRow up = {};
            up.note = NOTE;
            snprintf(up.text, sizeof(up.text), "  %s", portTr("Move up"));
            up.id = static_cast<int>(i) + UP;
            out[count++] = up;
        }
    }
    return count;
}

const char* Act(int id, int) {
    const std::vector<mods::Pack> packs = GetPacks();
    const size_t index = static_cast<size_t>(id >= UP ? id - UP : id);
    if (id >= 0 && index < packs.size()) {
        Change(packs[index].id, id >= UP ? -1 : 0);
    }
    return nullptr;
}

const bool s_IsAdded = [] {
    static const PortPauseForm s_Form = {"Mods", ROW, GetRows, Act, PORT_PAUSE_FORM_OWN};
    portSettingsAddSection("Mods", ROW, NOTE, 0, Draw, "texture packs list hd png zip pack.json thumbnail order");
    portPauseSetForm(ROW, &s_Form);
    return true;
}();

features::EachFrame s_Frame([] {
    List& list = GetList();
    // (the folder is read while the list is looked at, once a second)
    static int s_Wait = 0;
    if (list.isShown && s_Wait-- <= 0) {
        s_Wait = 60;
        std::vector<mods::Pack> packs = mods::ReadPacks();
        const std::lock_guard<std::mutex> lock(list.mutex);
        list.packs = std::move(packs);
        list.isShown = false;
    } else if (!list.isShown) {
        s_Wait = std::max(s_Wait - 1, 0);
    }
    if (list.isChanged.exchange(false)) {
        mods::RefreshPictures();
    }
});

}  // namespace
}  // namespace paper_cut
}  // namespace pce
