// "Export characters" (Paper Cut's row on the Mods tab): any character of this game as a folder in "exports", in a form that other
// programs open and that this game takes back as a mod:
//   romfs/character/pera/NAME.bfres.zst  the game's own file: the model with its bones
//   textures/FILE/TEXTURE.png            its pictures; painted over, the folder in "mods" shows them (docs/MODDING.md)
//   NAME.obj, NAME.mtl                   its shape as it stands, for a look at it in Blender
//   manifest.json                        what is what
// The vertices of the .obj are moved here as the game's shaders do it, from what the shaders are given. An .obj has no bones, and
// what only the shaders know (light, textures that move) isn't in it.
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <deque>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include <imgui.h>

#include "../../sdk/src/g3d/layout.h"
#include "../framework/kit.h"
#include "../mods/pictures.h"
#include "../shared/desktop.h"
#include "../shared/shared.h"
#include "../wardrobe/png.h"
#include "../wardrobe_costumes/figure.h"
#include "gfx/models/default_obj.h"
#include "nn/fs/fs_Directory.h"
#include "nn/fs/fs_File.h"
#include "port/tr.h"
#include "settings_ui.h"
#include "wld/base/model.h"
#include "wld/chr/chr.h"
#include "wld/fld/player/player.h"

namespace pce {
namespace export_characters {
namespace {

namespace stdfs = std::filesystem;
namespace layout = nn::g3d::layout;

struct Point {
    float x, y, z;
};

/** One kind of number of each vertex, such as its place ("_p0"). */
struct Attribute {
    const u8* data = nullptr;
    int stride = 0;
    u32 channels = 0, type = 0;

    Attribute(const layout::VertexRes& vertex, const char* name) {
        struct Entry {
            const nn::util::BinString* name;
            u32 format;
            u16 offset;
            u8 buffer;
        };
        const Entry* entries = static_cast<const Entry*>(vertex.attrs);
        for (int i = 0; i < vertex.attrCount; i++) {
            if (strcmp(entries[i].name->chars, name) == 0) {
                stride = static_cast<const s32*>(vertex.bufferStates)[4 * entries[i].buffer];
                data = static_cast<const u8*>(vertex.buffers[entries[i].buffer]->Map()) + entries[i].offset;
                channels = entries[i].format >> 8;
                type = entries[i].format & 0xff;
            }
        }
    }

    /** The numbers of a vertex. False: a format that no model of the game has here. */
    bool read(u32 vertex, float out[4]) const {
        // The low byte of the format: how a number is meant; the high byte: how many of which size there are.
        enum { UNORM = 1, SNORM = 2, UINT = 3, FLOAT = 5 };
        const u8* at = data + static_cast<size_t>(vertex) * stride;
        const int bytes = channels == 0x02 ? 1 : channels == 0x09 ? 2 : channels == 0x0b ? 4 : 0;
        const int shorts = channels == 0x0a ? 1 : channels == 0x12 ? 2 : channels == 0x15 ? 4 : 0;
        const int words = channels == 0x17 ? 2 : channels == 0x18 ? 3 : channels == 0x19 ? 4 : 0;
        for (int i = 0; i < bytes; i++) {
            out[i] = type == UNORM ? at[i] / 255.0f : type == SNORM ? std::max(static_cast<s8>(at[i]) / 127.0f, -1.0f) : at[i];
        }
        for (int i = 0; i < shorts; i++) {
            u16 value;
            memcpy(&value, at + 2 * i, sizeof(value));
            if (type == FLOAT) {
                out[i] = vgetq_lane_f32(vcvt_f32_f16(vreinterpret_f16_u16(vdup_n_u16(value))), 0);
            } else {
                out[i] = type == UNORM ? value / 65535.0f : type == SNORM ? std::max(static_cast<s16>(value) / 32767.0f, -1.0f) : value;
            }
        }
        if (words != 0 && type == FLOAT) {
            memcpy(out, at, words * sizeof(float));
        }
        return bytes + shorts != 0 || (words != 0 && type == FLOAT);
    }
};

/** The vertices of a shape in the world (see docs/MODELS.md on the uniform blocks). None: it can't be done. */
std::vector<Point> MovePoints(nn::g3d::ModelObj* model, int shapeIndex) {
    nn::g3d::ShapeObj* object = model->GetShape(shapeIndex);
    const layout::ShapeRes& shape = layout::As<const layout::ShapeRes>(*object->GetResource());
    const layout::VertexRes& vertex = *shape.vertex;
    const Attribute place(vertex, "_p0");
    const Attribute bones[] = {Attribute(vertex, "_i0"), Attribute(vertex, "_i1")};
    const Attribute weights[] = {Attribute(vertex, "_w0"), Attribute(vertex, "_w1")};
    layout::SkeletonData& skeleton = reinterpret_cast<layout::SkeletonData&>(*model->GetSkeleton());
    const int count = shape.vtxSkinCount;
    // Matrices of three rows with four numbers each.
    const nn::gfx::Buffer* block = count == 0 ? object->GetShapeBlock(0) : skeleton.blocks;
    if (place.data == nullptr || count > 8 || block == nullptr || (count > 0 && !model->GetSkeleton()->IsBlockBufferValid())) {
        return {};
    }
    const float* matrices = static_cast<const float*>(const_cast<nn::gfx::Buffer*>(block)->Map());
    const size_t matrixCount = count == 0 ? 1 : model->GetSkeleton()->GetMtxBlockSize() / 48;
    std::vector<Point> points(vertex.vertexCount);
    for (u32 v = 0; v < vertex.vertexCount; v++) {
        float p[4] = {}, rows[12] = {};
        if (!place.read(v, p)) {
            return {};
        }
        for (int i = 0; i < std::max(count, 1); i++) {
            float bone[4] = {}, weight[4] = {};
            const int set = i / 4;
            if (count > 0 && (bones[set].data == nullptr || !bones[set].read(v, bone))) {
                return {};
            }
            if (count > 1 && (weights[set].data == nullptr || !weights[set].read(v, weight))) {
                return {};
            }
            const size_t matrix = static_cast<size_t>(bone[i % 4]);
            const float part = count > 1 ? weight[i % 4] : 1.0f;
            for (int k = 0; k < 12 && matrix < matrixCount; k++) {
                rows[k] += part * matrices[matrix * 12 + k];
            }
        }
        float moved[3];
        for (int k = 0; k < 3; k++) {
            moved[k] = rows[4 * k] * p[0] + rows[4 * k + 1] * p[1] + rows[4 * k + 2] * p[2] + rows[4 * k + 3];
        }
        points[v] = {moved[0], moved[1], moved[2]};
    }
    return points;
}

/** A name that files and .obj lines can have. */
std::string Clean(std::string name) {
    for (char& c : name) {
        const bool isPlain = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '-';
        c = isPlain ? c : '_';
    }
    return name.empty() ? "model" : name;
}

/** Writes the material's textures, each once. Returns the one with its colours, or nothing. */
std::string WriteTextures(const layout::MaterialRes& material, const stdfs::path& folder, std::map<const void*, std::string>* written) {
    int index = material.samplerDic != nullptr ? material.samplerDic->FindIndex("_a0") : -1;  // the colours are always called so
    index = index < 0 ? 0 : index;
    std::string colours;
    for (int i = 0; i < material.textureCount; i++) {
        // The game notes with each view which texture of a file it shows (gfx::Manager::registerTextureFile).
        const auto* texture = material.textures[i] != nullptr ? static_cast<const nn::gfx::ResTexture*>(material.textures[i]->GetUserPtr()) : nullptr;
        if (texture == nullptr) {
            continue;
        }
        const auto [known, isNew] = written->emplace(texture, "");
        if (isNew) {
            png::Picture picture;
            // (with the game's own names, by which the mods find them again)
            const std::string name = "textures/" + mods::GetPicturePath(*texture);
            std::error_code error;
            stdfs::create_directories((folder / stdfs::u8path(name)).parent_path(), error);
            if (mods::ReadTexture(*texture, &picture.pixels, &picture.width, &picture.height) && png::Write(folder / stdfs::u8path(name), picture)) {
                known->second = name;
            }
        }
        colours = i == index ? known->second : colours;
    }
    return colours;
}

bool WriteModel(nn::g3d::ModelObj* model, const std::string& name, const stdfs::path& folder, std::map<const void*, std::string>* written) {
    struct Part {
        const layout::ShapeRes* shape;
        std::vector<Point> points;
    };
    std::vector<Part> parts;
    Point least = {1e9f, 1e9f, 1e9f}, most = {-1e9f, -1e9f, -1e9f};
    for (int i = 0; i < model->GetShapeCount(); i++) {
        const nn::g3d::ResShape* shape = model->GetShape(i)->GetResource();
        if (!model->IsBoneVisible(shape) || !model->IsMatVisible(shape->GetMaterialIndex())) {
            continue;
        }
        Part part = {&layout::As<const layout::ShapeRes>(*shape), MovePoints(model, i)};
        for (const Point& p : part.points) {
            least = {std::min(least.x, p.x), std::min(least.y, p.y), std::min(least.z, p.z)};
            most = {std::max(most.x, p.x), std::max(most.y, p.y), std::max(most.z, p.z)};
        }
        if (!part.points.empty()) {
            parts.push_back(std::move(part));
        }
    }
    if (parts.empty()) {
        return false;
    }
    std::ostringstream text, materials;
    text << "mtllib " << name << ".mtl\n";
    std::set<int> done;
    const layout::ModelRes& res = layout::As<const layout::ModelRes>(*model->GetResource());
    size_t base = 1;  // the first vertex of a file is 1, and they are counted through all parts
    for (const Part& part : parts) {
        const layout::ShapeRes& shape = *part.shape;
        const std::string material = "m" + std::to_string(shape.material);
        text << "o " << Clean(shape.name->chars) << "\n";
        const Attribute picture(*shape.vertex, "_u0");
        for (size_t v = 0; v < part.points.size(); v++) {
            const Point& p = part.points[v];
            float uv[4] = {};
            if (picture.data != nullptr) {
                picture.read(static_cast<u32>(v), uv);
            }
            // It stands in the middle, on the floor. An .obj counts a picture's rows from below.
            text << "v " << p.x - (least.x + most.x) / 2 << " " << p.y - least.y << " " << p.z - (least.z + most.z) / 2 << "\n"
                 << "vt " << uv[0] << " " << 1.0f - uv[1] << "\n";
        }
        text << "usemtl " << material << "\n";
        const layout::MeshRes& mesh = shape.meshes[0];
        const u8* indices = static_cast<const u8*>(mesh.indexBuffer->Map());
        for (u32 i = 0; i + 2 < mesh.indexCount; i += 3) {
            text << "f";
            for (u32 k = i; k < i + 3; k++) {
                const u32 index = mesh.indexFormat == 2 ? reinterpret_cast<const u32*>(indices)[k] : reinterpret_cast<const u16*>(indices)[k];
                const size_t v = base + mesh.firstVertex + index;
                text << " " << v << "/" << v;
            }
            text << "\n";
        }
        base += part.points.size();
        if (done.insert(shape.material).second) {
            const std::string file = WriteTextures(layout::As<const layout::MaterialRes>(res.materials[shape.material]), folder, written);
            materials << "newmtl " << material << "\nKd 1 1 1\n";
            if (!file.empty()) {
                materials << "map_Kd " << file << "\nmap_d " << file << "\n";
            }
        }
    }
    std::ofstream(folder / (name + ".mtl"), std::ios::binary) << materials.str();
    std::ofstream file(folder / (name + ".obj"), std::ios::binary);
    file << text.str();
    file.flush();
    return static_cast<bool>(file);
}

const char FOLDER[] = "character/pera/", ENDING[] = ".bfres.zst";

/** The game's characters by the names of their files. */
const std::vector<std::string>& GetNames() {
    static std::vector<std::string> s_Names;
    static bool s_IsRead = false;
    nn::fs::DirectoryHandle folder = {};
    if (!s_IsRead && nn::fs::OpenDirectory(&folder, (std::string("contents:/") + FOLDER).c_str(), nn::fs::OpenDirectoryMode_File).IsSuccess()) {
        s_IsRead = true;
        nn::fs::DirectoryEntry entry;
        s64 count = 0;
        while (nn::fs::ReadDirectory(&count, &entry, folder, 1).IsSuccess() && count > 0) {
            const std::string name = entry.name;
            const size_t ending = sizeof(ENDING) - 1;
            if (name.size() > ending && name.compare(name.size() - ending, ending, ENDING) == 0) {
                s_Names.push_back(name.substr(0, name.size() - ending));
            }
        }
        nn::fs::CloseDirectory(folder);
        std::sort(s_Names.begin(), s_Names.end());
    }
    return s_Names;
}

bool CopyGameFile(const std::string& name, const stdfs::path& to) {
    nn::fs::FileHandle file = {};
    if (!nn::fs::OpenFile(&file, ("contents:/" + name).c_str(), nn::fs::OpenMode_Read).IsSuccess()) {
        return false;
    }
    s64 size = 0;
    std::vector<char> bytes;
    bool isRead = nn::fs::GetFileSize(&size, file).IsSuccess();
    bytes.resize(isRead ? static_cast<size_t>(size) : 0);
    isRead = isRead && (bytes.empty() || nn::fs::ReadFile(file, 0, bytes.data(), bytes.size()).IsSuccess());
    nn::fs::CloseFile(file);
    std::error_code error;
    stdfs::create_directories(to.parent_path(), error);
    std::ofstream stream(to, std::ios::binary);
    stream.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    stream.flush();
    return isRead && static_cast<bool>(stream);
}

stdfs::path GetFolder() { return shared::GetSaveFolder() / "exports"; }

std::string Quote(const std::string& text) { return "\"" + text + "\""; }  // (only names of files, which have no signs of their own)

std::deque<std::string> s_Waiting;
std::vector<std::string> s_Done;  // a line for each
std::unique_ptr<wardrobe::Figure> s_Figure;
int s_Frames = 0;

/** The figure of the first one that waits is made; what it says of it. */
std::string Write(const std::string& name, wld::base::Model* figure) {
    const stdfs::path folder = GetFolder() / name;
    std::error_code error;
    stdfs::create_directories(folder / "textures", error);
    const std::string own = "romfs/" + std::string(FOLDER) + name + ENDING;
    const bool hasFile = CopyGameFile(FOLDER + name + ENDING, folder / own);
    std::map<const void*, std::string> written;
    std::vector<std::string> models;
    for (size_t i = 0; i < figure->m_Objs.size(); i++) {
        gfx::models::DefaultObj* const obj = wardrobe::GetObj(figure, i);
        auto* const model = obj != nullptr ? static_cast<nn::g3d::ModelObj*>(obj->getG3dModel()) : nullptr;
        const std::string shape = i == 0 ? name : name + "_" + std::to_string(i + 1);
        if (model != nullptr && WriteModel(model, shape, folder, &written)) {
            models.push_back(shape + ".obj");
        }
    }
    std::ostringstream text;
    text << "{\n \"format\": 1,\n \"exported_by\": \"Paper Cut Encore\",\n \"character\": " << Quote(name) << ",\n \"model\": " << (hasFile ? Quote(own) : "null")
         << ",\n \"shapes\": [";
    for (size_t i = 0; i < models.size(); i++) {
        text << (i != 0 ? ", " : "") << Quote(models[i]);
    }
    text << "],\n \"textures\": [";
    int count = 0;
    for (const auto& [texture, file] : written) {
        if (!file.empty()) {
            text << (count++ != 0 ? ", " : "") << Quote(file);
        }
    }
    text << "],\n \"help\": \"Paint over the pictures and put this folder into mods: the character wears them.\"\n}\n";
    std::ofstream manifest(folder / "manifest.json", std::ios::binary);
    manifest << text.str();
    manifest.flush();
    fprintf(stderr, "[export] %s: %d shapes, %d textures, %s\n", name.c_str(), static_cast<int>(models.size()), count, hasFile ? "its file" : "without its file");
    return hasFile && manifest ? name + ": " + std::to_string(count) + " PNG, " + std::to_string(models.size()) + " OBJ" : name + ": " + portTr("not written");
}

/** One after the other: each is made as a figure that nobody sees, far below the room, and written once it stands. */
void Update() {
    if (s_Waiting.empty()) {
        return;
    }
    const wld::fld::player::Player* const player = features::GetPlayer();
    const wld::base::Model* const host = player != nullptr ? player->m_ModelLoads.m_Model.get() : nullptr;
    if (s_Figure != nullptr && (s_Figure->isGone() || host == nullptr)) {
        s_Figure.reset();  // (another room: once more)
    }
    if (host == nullptr) {
        return;
    }
    if (s_Figure == nullptr) {
        s_Figure = std::make_unique<wardrobe::Figure>(host, std::vector<std::string>{s_Waiting.front()}, false);
        s_Frames = 0;
        return;
    }
    if (s_Figure->build()) {
        s_Figure->setPlace(math::Mtx43(1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, -5000.0f, 0.0f));
        s_Figure->show(true);
    }
    const bool isMade = s_Figure->getModel() != nullptr;
    if (++s_Frames > 600) {
        s_Done.push_back(s_Waiting.front() + ": " + portTr("not read"));
    } else if (isMade && s_Frames > 0) {
        // (its bones are reckoned a frame after it is made)
        static int s_Standing = 0;
        s_Standing = s_Frames == 1 ? 0 : s_Standing + 1;
        if (s_Standing < 4) {
            return;
        }
        s_Standing = 0;
        s_Done.push_back(Write(s_Waiting.front(), s_Figure->getModel()));
    } else {
        return;
    }
    s_Figure.reset();
    s_Waiting.pop_front();
}
features::EachFrame s_EachFrame(Update);

/** Tests: PCE_EXPORT_CHARACTERS=NAME,NAME: written once Mario stands somewhere. */
[[maybe_unused]] const bool s_IsAsked = [] {
    std::string names = getenv("PCE_EXPORT_CHARACTERS") != nullptr ? getenv("PCE_EXPORT_CHARACTERS") : "";
    std::istringstream stream(names);
    for (std::string name; std::getline(stream, name, ',');) {
        s_Waiting.push_back(name);
    }
    return true;
}();

std::string ToSmall(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
    return text;
}

}  // namespace
}  // namespace export_characters
}  // namespace pce

/** The section of the Mods tab: what Paper Cut's has, over this game's characters. */
void portCharacterExportSection(int isInGame) {
    using namespace pce::export_characters;
    if (isInGame == 0) {
        return;
    }
    static char s_Filter[64];
    static std::string s_Chosen;
    portui::hint("A character's file, its pictures as PNG and its shape as OBJ, to exports in the save folder. Paint over the pictures and "
                 "put the folder into mods: the character wears them.");
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14);
    ImGui::InputTextWithHint("##filter", portTr("Filter"), s_Filter, sizeof(s_Filter));
    const std::vector<std::string>& names = GetNames();
    std::vector<const std::string*> shown;
    for (const std::string& name : names) {
        if (ToSmall(name).find(ToSmall(s_Filter)) != std::string::npos) {
            shown.push_back(&name);
        }
    }
    ImGui::SameLine();
    ImGui::TextDisabled(portTr("%zu of %zu"), shown.size(), names.size());
    if (ImGui::BeginListBox("##models", ImVec2(-1, ImGui::GetTextLineHeightWithSpacing() * 8))) {
        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(shown.size()));
        while (clipper.Step()) {
            for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; i++) {
                const std::string& name = *shown[static_cast<size_t>(i)];
                if (ImGui::Selectable(name.c_str(), name == s_Chosen)) {
                    s_Chosen = name;
                }
            }
        }
        ImGui::EndListBox();
    }
    ImGui::BeginDisabled(s_Chosen.empty() || !s_Waiting.empty());
    if (ImGui::Button((std::string(portTr("Export")) + " " + s_Chosen + "###export").c_str())) {
        s_Done.clear();
        s_Waiting.push_back(s_Chosen);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(shown.empty() || !s_Waiting.empty());
    if (ImGui::Button((std::string(portTrf("Export the %zu shown", shown.size())) + "###exportshown").c_str())) {
        s_Done.clear();
        for (const std::string* const name : shown) {
            s_Waiting.push_back(*name);
        }
    }
    ImGui::EndDisabled();
#if !defined(__ANDROID__) && !defined(__APPLE__)
    portui::sameLineOrButton(portTrLabel("Open the exports folder"));
    if (ImGui::Button(portTrLabel("Open the exports folder"))) {
        std::error_code error;
        stdfs::create_directories(GetFolder(), error);
        pce::shared::ShowFolder(GetFolder().u8string());
    }
#endif
    if (!s_Waiting.empty()) {
        ImGui::TextUnformatted((s_Waiting.front() + "... (" + std::to_string(s_Waiting.size()) + ")").c_str());
    }
    const size_t first = s_Done.size() > 12 ? s_Done.size() - 12 : 0;
    for (size_t i = first; i < s_Done.size(); i++) {
        ImGui::BulletText("%s", s_Done[i].c_str());
    }
}
