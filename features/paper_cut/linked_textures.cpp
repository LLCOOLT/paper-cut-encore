// The texture packs of the linked games ("linked_tex", extern/paper_cut/settings/features/linked_tex.cpp finds and reads them): this
// game's half. The pictures of the linked games are put together as papers here, so a pack's picture takes the place of the
// game's before that: a sprite's when it is put together (linked_paper.cpp), a model's when its textures are read.
#include <stdlib.h>
#include <string.h>

#include <map>
#include <mutex>
#include <string>
#include <tuple>
#include <vector>

#include "framework/kit.h"
#include "hd/hd_core.h"
#include "linked_tex_game.h"
#include "port/linked_tex.h"
#include "port/mods.h"
#include "port/settings.h"
#include "port/spm_stage.h"
#include "port/zip_read.h"

namespace {

using namespace pce;

typedef std::tuple<uint64_t, uint32_t, uint32_t> Key;
struct Held {
    Key key;
    const std::vector<uint8_t>* pixels = nullptr;  // Sticker Star's: read already
    uint32_t width = 0, height = 0;
    PortLinkedTexReadFn read = nullptr;  // Super Paper Mario's: a file
    void* user = nullptr;
};

std::recursive_mutex s_Lock;  // (the models are read on threads of their own)
std::map<uint64_t, Held>& GetHeld() {
    static auto& s_Held = *new std::map<uint64_t, Held>;
    return s_Held;
}
uint64_t s_Next = 1;

uint64_t Hold(const Held& held) {
    const std::lock_guard<std::recursive_mutex> lock(s_Lock);
    GetHeld()[s_Next] = held;
    return s_Next++;
}

Key GetKey(const PortLinkedTexKey& key) { return {key.textureHash, key.width, key.height}; }

uint32_t Read32(const uint8_t* p) { return static_cast<uint32_t>(p[0]) << 24 | static_cast<uint32_t>(p[1]) << 16 | static_cast<uint32_t>(p[2]) << 8 | p[3]; }

/** The pack's picture of the texture. */
bool FindPicture(const Key& key, std::vector<uint8_t>* pixels, int* width, int* height) {
    const std::lock_guard<std::recursive_mutex> lock(s_Lock);
    for (const auto& entry : GetHeld()) {
        const Held& held = entry.second;
        if (held.key != key) {
            continue;
        }
        if (held.pixels != nullptr) {
            *pixels = *held.pixels;
            *width = static_cast<int>(held.width);
            *height = static_cast<int>(held.height);
            return true;
        }
        std::vector<uint8_t> file;
        if (held.read(held.user, nullptr, file) && portLinkedTexDecode(file, *pixels, *width, *height)) {
            return true;
        }
    }
    return false;
}

/** The packs are read once before the first model is, and again when the setting is another one. */
features::EachFrame s_Frame([] {
    static const int* const s_IsOn = portSettingsDeclare("linked_tex", 1, 0, 1);
    static int s_Read = -1;
    const int isOn = s_IsOn != nullptr ? *s_IsOn : 1;
    if (s_Read != isOn) {
        s_Read = isOn;
        portLinkedTexApply();
    }
});

}  // namespace

uint64_t portLinkedTexPut(const PortLinkedTexKey& key, const std::vector<uint8_t>& bytes, uint32_t w, uint32_t h) {
    Held held;
    held.key = GetKey(key);
    held.pixels = &bytes;
    held.width = w;
    held.height = h;
    return Hold(held);
}

void portLinkedTexTake(uint64_t id) {
    const std::lock_guard<std::recursive_mutex> lock(s_Lock);
    GetHeld().erase(id);
}

uint64_t portLinkedTexPutFile(const std::string& vpath, PortLinkedTexReadFn read, void* user) {
    Held held;
    PortLinkedTexKey key;
    if (!portLinkedTexDolphin(vpath.substr(vpath.rfind('/') + 1), key)) {
        return 0;
    }
    held.key = GetKey(key);
    held.read = read;
    held.user = user;
    return Hold(held);
}

void portLinkedTexTakeFiles(const std::vector<uint64_t>& ids) {
    for (const uint64_t id : ids) {
        portLinkedTexTake(id);
    }
}

/** "tex1_64x64_m_0123456789abcdef_14.png"; with a palette's hash behind the texture's, that is of no matter here. */
bool portLinkedTexDolphin(const std::string& name, PortLinkedTexKey& key) {
    unsigned width = 0, height = 0;
    int used = 0;
    if (sscanf(name.c_str(), "tex1_%ux%u_%n", &width, &height, &used) != 2 || used == 0 || width == 0 || height == 0) {
        return false;
    }
    std::string rest = name.substr(static_cast<size_t>(used));
    if (rest.compare(0, 2, "m_") == 0) {
        rest = rest.substr(2);
    }
    const size_t length = rest.find('_');
    if (length != 16 || rest.find_first_not_of("0123456789abcdefABCDEF") != length) {
        return false;
    }
    key.textureHash = strtoull(rest.substr(0, length).c_str(), nullptr, 16);
    key.width = width;
    key.height = height;
    return true;
}

/** A model's textures are decoded: those that a pack has are the pack's. */
extern "C" void portSpmStagePacks(const unsigned char* file, size_t size, PortSpmStageRaw* raw) {
    if (file == nullptr || size < 12) {
        return;
    }
    portLinkedTexSpmTpl(file, size);
    const uint32_t table = Read32(file + 8);
    for (int i = 0; i < raw->texCount && raw->texRgba[i] != nullptr; i++) {
        const uint32_t head = Read32(file + table + 8 * static_cast<size_t>(i));  // (it was decoded, so all this is inside)
        const uint32_t format = Read32(file + head + 4), data = Read32(file + head + 8);
        const size_t bytes = hd::gxBaseSize(raw->texW[i], raw->texH[i], static_cast<int>(format));
        std::vector<uint8_t> pixels;
        int width = 0, height = 0;
        if (bytes == 0 || data + bytes > size ||
            !FindPicture({hd::hashTexels(file + data, bytes), raw->texW[i], raw->texH[i]}, &pixels, &width, &height)) {
            continue;
        }
        unsigned char* const mine = static_cast<unsigned char*>(malloc(pixels.size()));
        if (mine == nullptr) {
            continue;
        }
        memcpy(mine, pixels.data(), pixels.size());
        free(raw->texRgba[i]);
        raw->texRgba[i] = mine;
        raw->texW[i] = width;
        raw->texH[i] = height;
    }
}

std::shared_ptr<const void> portModsZipOpen(const std::string& zip, std::vector<std::pair<std::string, uint32_t>>& out, std::string& why) {
    std::shared_ptr<portzip::Zip> file = portzip::Zip::open(zip, why);
    if (file != nullptr) {
        out.assign(file->files().begin(), file->files().end());
    }
    return file;
}

bool portModsZipRead(const void* zip, const std::string& member, std::vector<uint8_t>& out) {
    return zip != nullptr && static_cast<const portzip::Zip*>(zip)->read(member, out);
}
