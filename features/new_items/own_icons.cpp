// The game looks an icon up by its name, takes the place of its texture in an archive and hands that texture to a model. An own icon
// goes along with its look-alike's until the last step, where its picture is put instead (pce_PutOwnIcon).
#include "own_icons.h"

#include <stdio.h>
#include <string.h>

#include <map>
#include <memory>

#include "encore/items.h"
#include "paper_cut/linked_paper.h"
#include "pce/testing.h"

namespace pce {
namespace new_items {
namespace {

const char PREFIX_ICON[] = "ICON_PCE_";

struct Icon {
    const char* like = nullptr;
    std::function<bool(u8* rgba)> read;
    bool isRead = false;
    std::vector<u8> pixels;
    std::shared_ptr<const linked::Picture> picture;
};
std::map<std::string, Icon>& GetIcons() {
    static std::map<std::string, Icon>& s_Icons = *new std::map<std::string, Icon>;
    return s_Icons;
}
// Models go on showing a picture that has been changed since: none of them is given back.
std::vector<std::shared_ptr<const linked::Picture>>& GetOldPictures() {
    static auto& s_Old = *new std::vector<std::shared_ptr<const linked::Picture>>;
    return s_Old;
}

Icon* Find(const char* name) {
    if (name == nullptr || strncmp(name, PREFIX_ICON, sizeof(PREFIX_ICON) - 1) != 0) {
        return nullptr;
    }
    const auto found = GetIcons().find(name);
    return found != GetIcons().end() ? &found->second : nullptr;
}

/** Tries again the next time when it fails: a picture made from the game's own can't be had before the game has loaded those. */
void Read(Icon* icon) {
    if (icon->isRead) {
        return;
    }
    icon->pixels.assign(static_cast<size_t>(ICON_SIZE) * ICON_SIZE * 4, 0);
    icon->isRead = icon->read && icon->read(icon->pixels.data());
    if (!icon->isRead) {
        icon->pixels.clear();
        if (pce::testing::IsOn()) {
            printf("[icons] no picture yet in place of %s\n", icon->like != nullptr ? icon->like : "none");
        }
    }
}

// The own icon that was looked up last, and the name of the texture that the game was told.
Icon* s_Asked = nullptr;
std::string s_AskedTexture;

}  // namespace

const char* PutIcon(const std::string& name, const char* like, std::function<bool(u8* rgba)> read) {
    const auto place = GetIcons().emplace(name, Icon()).first;
    Icon& icon = place->second;
    if (icon.picture != nullptr) {
        GetOldPictures().push_back(icon.picture);
    }
    icon = Icon();
    icon.like = like;
    icon.read = std::move(read);
    return place->first.c_str();
}

const std::vector<u8>* GetIconPixels(const char* name) {
    Icon* const icon = Find(name);
    if (icon == nullptr) {
        return nullptr;
    }
    Read(icon);
    return icon->pixels.empty() ? nullptr : &icon->pixels;
}

}  // namespace new_items
}  // namespace pce

using namespace pce::new_items;

const char* pce_GetIconLook(const char* name) {
    const Icon* const icon = Find(name);
    return icon != nullptr ? icon->like : name;
}

void pce_NoteIcon(const char* name, const char* texture) {
    s_Asked = Find(name);
    s_AskedTexture = texture != nullptr ? texture : "";
}

void pce_PutOwnIcon(const char* texture, void* ref) {
    Icon* const icon = s_Asked;
    if (icon == nullptr || (texture != nullptr && s_AskedTexture != texture)) {
        return;
    }
    s_Asked = nullptr;
    Read(icon);
    if (icon->picture == nullptr && !icon->pixels.empty()) {
        icon->picture = linked::MakePicture(icon->pixels.data(), ICON_SIZE, ICON_SIZE, 0.0f, 0.0f, 1.0f, false);
    }
    if (icon->picture != nullptr) {
        linked::GetTextureRef(*icon->picture, ref);
    }
}
