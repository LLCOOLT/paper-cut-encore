#include "active.h"

#include <stdlib.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <mutex>
#include <utility>

#include "../shared/shared.h"
#include "encore/features.h"

namespace pce {
namespace linked_cartridge {
namespace {

const char SAVE_STATE_FILE[] = "linked_cartridge_save.txt";
const char PARCEL_FILE[] = "linked_cartridge_parcel.txt";

std::mutex& GetMutex() {
    static std::mutex* m = new std::mutex;
    return *m;
}

std::shared_ptr<const cartridge::Cartridge> s_Active;
uint32_t s_Generation = 0;

// Caches owned by the main thread, cleared whenever s_Generation changes.
uint32_t s_CacheGen = 0;
std::map<int, std::unique_ptr<cartridge::Sprite>> s_Sprites;
std::map<uint64_t, SpriteFrame> s_Pictures;
std::map<uint64_t, SpriteFrame> s_Icons;
uint64_t s_NextCompositeId = 0x8000000000000000ull;

struct SaveState {
    bool loaded = false;
    bool found = false;
    uint32_t ownedMask = 0;
    std::map<int, uint32_t> claimedBySlot;
};
SaveState s_SaveState;

void SyncCache() {
    const uint32_t gen = GetGeneration();
    if (s_CacheGen != gen) {
        s_CacheGen = gen;
        s_Sprites.clear();
        s_Pictures.clear();
        s_Icons.clear();
    }
}

void EnsureSaveStateLoaded() {
    if (s_SaveState.loaded) {
        return;
    }
    s_SaveState.loaded = true;
    for (const std::string& line : shared::ReadLines(shared::GetSaveFolder() / SAVE_STATE_FILE)) {
        const size_t eq = line.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        const std::string key = line.substr(0, eq);
        const std::string val = line.substr(eq + 1);
        if (key == "found") {
            s_SaveState.found = atoi(val.c_str()) != 0;
        } else if (key == "badges") {
            s_SaveState.ownedMask = static_cast<uint32_t>(strtoul(val.c_str(), nullptr, 10));
        }
    }
    for (const std::string& line : shared::ReadLines(shared::GetSaveFolder() / PARCEL_FILE)) {
        const size_t eq = line.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        const int slot = atoi(line.substr(0, eq).c_str());
        const uint32_t mask = static_cast<uint32_t>(strtoul(line.substr(eq + 1).c_str(), nullptr, 10));
        if (slot >= 0 && slot < 32) {
            s_SaveState.claimedBySlot[slot] = mask;
        }
    }
}

void WriteSaveState() {
    shared::WriteLines(shared::GetSaveFolder() / SAVE_STATE_FILE, {
        "# Paper Mario 64 save detection (no file contents or paths kept)",
        std::string("found=") + (s_SaveState.found ? "1" : "0"),
        "badges=" + std::to_string(s_SaveState.ownedMask),
    });
}

void WriteParcelState() {
    std::vector<std::string> lines = {"# Rowf's parcel claimed masks by save slot"};
    for (const auto& entry : s_SaveState.claimedBySlot) {
        lines.push_back(std::to_string(entry.first) + "=" + std::to_string(entry.second));
    }
    shared::WriteLines(shared::GetSaveFolder() / PARCEL_FILE, lines);
}

SpriteFrame ConvertPicture(const cartridge::Picture& pic, uint64_t cacheId) {
    SpriteFrame frame;
    if (pic.width <= 0 || pic.height <= 0 || pic.pixels.size() < static_cast<size_t>(pic.width) * pic.height * 4) {
        return frame;
    }
    auto data = std::make_shared<std::vector<uint8_t>>(pic.pixels.begin(), pic.pixels.end());
    frame.width = pic.width;
    frame.height = pic.height;
    frame.rgba = std::move(data);
    frame.cacheId = cacheId;
    return frame;
}

}  // namespace

std::shared_ptr<const cartridge::Cartridge> GetActiveShared() {
    std::lock_guard<std::mutex> lock(GetMutex());
    return s_Active;
}

const cartridge::Cartridge* GetActive() {
    std::lock_guard<std::mutex> lock(GetMutex());
    return s_Active.get();
}

bool IsActive() {
    std::lock_guard<std::mutex> lock(GetMutex());
    return s_Active != nullptr && s_Active->IsOpen();
}

uint32_t GetGeneration() {
    std::lock_guard<std::mutex> lock(GetMutex());
    return s_Generation;
}

void SetActiveCartridge(std::shared_ptr<const cartridge::Cartridge> cart) {
    std::lock_guard<std::mutex> lock(GetMutex());
    if (cart != nullptr && !cart->IsOpen()) {
        cart.reset();
    }
    s_Active = std::move(cart);
    s_Generation++;
}

const cartridge::Sprite* GetSprite(int spriteIndex) {
    const std::shared_ptr<const cartridge::Cartridge> cart = GetActiveShared();
    if (cart == nullptr || spriteIndex < 0) {
        return nullptr;
    }
    SyncCache();
    auto found = s_Sprites.find(spriteIndex);
    if (found != s_Sprites.end()) {
        return found->second.get();
    }
    std::unique_ptr<cartridge::Sprite> sprite(new cartridge::Sprite());
    if (!cartridge::OpenSprite(cart->GetSprites(), spriteIndex, sprite.get())) {
        s_Sprites[spriteIndex] = nullptr;
        return nullptr;
    }
    const cartridge::Sprite* ptr = sprite.get();
    s_Sprites[spriteIndex] = std::move(sprite);
    return ptr;
}

bool GetSpritePicture(int spriteIndex, int pictureIndex, int palette, SpriteFrame* out) {
    if (out == nullptr) {
        return false;
    }
    const cartridge::Sprite* sprite = GetSprite(spriteIndex);
    if (sprite == nullptr) {
        return false;
    }
    const uint64_t key = (static_cast<uint64_t>(s_CacheGen & 0xffffu) << 48) |
                         (static_cast<uint64_t>(spriteIndex & 0xffff) << 32) |
                         (static_cast<uint64_t>(pictureIndex & 0xffff) << 16) |
                         static_cast<uint64_t>((palette + 1) & 0xffff);
    auto found = s_Pictures.find(key);
    if (found != s_Pictures.end()) {
        *out = found->second;
        return out->rgba != nullptr;
    }
    cartridge::Picture pic;
    if (!sprite->GetPicture(pictureIndex, palette, &pic)) {
        return false;
    }
    SpriteFrame frame = ConvertPicture(pic, key + 1);
    s_Pictures[key] = frame;
    *out = std::move(frame);
    return out->rgba != nullptr;
}

bool ComposeSpriteFrame(int spriteIndex, const cartridge::AnimationPlayer& player, int palette, SpriteFrame* out) {
    if (out == nullptr) {
        return false;
    }
    const cartridge::Sprite* sprite = GetSprite(spriteIndex);
    if (sprite == nullptr) {
        return false;
    }
    const auto& parts = player.GetParts();
    if (parts.empty()) {
        return false;
    }
    // Single-part fast path uses the cached picture directly.
    if (parts.size() == 1 && parts[0].picture >= 0) {
        const int pal = parts[0].palette >= 0 ? parts[0].palette : palette;
        return GetSpritePicture(spriteIndex, parts[0].picture, pal, out);
    }

    struct Layer {
        SpriteFrame frame;
        int dstX = 0;
        int dstY = 0;
    };
    std::vector<Layer> layers;
    int minX = 100000, minY = 100000, maxX = -100000, maxY = -100000;
    for (const auto& part : parts) {
        if (part.picture < 0) {
            continue;
        }
        SpriteFrame pic;
        const int pal = part.palette >= 0 ? part.palette : palette;
        if (!GetSpritePicture(spriteIndex, part.picture, pal, &pic) || !pic.rgba) {
            continue;
        }
        // Center horizontally around x, anchor vertically upward (y is upward from feet).
        const int x0 = static_cast<int>(std::lround(part.x)) - pic.width / 2;
        const int y0 = static_cast<int>(std::lround(-part.y)) - pic.height;
        minX = std::min(minX, x0);
        minY = std::min(minY, y0);
        maxX = std::max(maxX, x0 + pic.width);
        maxY = std::max(maxY, y0 + pic.height);
        layers.push_back({std::move(pic), x0, y0});
    }
    if (layers.empty()) {
        return false;
    }
    const int width = std::min(std::max(maxX - minX, 1), 256);
    const int height = std::min(std::max(maxY - minY, 1), 256);
    auto rgba = std::make_shared<std::vector<uint8_t>>(static_cast<size_t>(width) * height * 4, 0);
    for (const Layer& layer : layers) {
        const auto& src = *layer.frame.rgba;
        for (int sy = 0; sy < layer.frame.height; sy++) {
            const int dy = layer.dstY - minY + sy;
            if (dy < 0 || dy >= height) {
                continue;
            }
            for (int sx = 0; sx < layer.frame.width; sx++) {
                const int dx = layer.dstX - minX + sx;
                if (dx < 0 || dx >= width) {
                    continue;
                }
                const size_t sIdx = (static_cast<size_t>(sy) * layer.frame.width + sx) * 4;
                if (src[sIdx + 3] == 0) {
                    continue;
                }
                const size_t dIdx = (static_cast<size_t>(dy) * width + dx) * 4;
                (*rgba)[dIdx + 0] = src[sIdx + 0];
                (*rgba)[dIdx + 1] = src[sIdx + 1];
                (*rgba)[dIdx + 2] = src[sIdx + 2];
                (*rgba)[dIdx + 3] = src[sIdx + 3];
            }
        }
    }
    out->width = width;
    out->height = height;
    out->rgba = std::move(rgba);
    out->cacheId = ++s_NextCompositeId;
    return true;
}

bool GetIconFrame(uint32_t offset, int paletteVariant, SpriteFrame* out) {
    if (out == nullptr) {
        return false;
    }
    const std::shared_ptr<const cartridge::Cartridge> cart = GetActiveShared();
    if (cart == nullptr) {
        return false;
    }
    SyncCache();
    const uint64_t key = (static_cast<uint64_t>(s_CacheGen & 0xffffu) << 48) |
                         (static_cast<uint64_t>(paletteVariant > 0 ? 1 : 0) << 32) | offset;
    auto found = s_Icons.find(key);
    if (found != s_Icons.end()) {
        *out = found->second;
        return out->rgba != nullptr;
    }
    cartridge::Picture pic;
    if (!cart->GetIconPicture(offset, paletteVariant, &pic)) {
        return false;
    }
    SpriteFrame frame = ConvertPicture(pic, key + 0x4000000000000000ull);
    s_Icons[key] = frame;
    *out = std::move(frame);
    return out->rgba != nullptr;
}

bool GetSoundbankInfo(cartridge::SoundbankInfo* out) {
    const std::shared_ptr<const cartridge::Cartridge> cart = GetActiveShared();
    return cart != nullptr && cart->GetSoundbankInfo(out);
}

std::string GetMessageUtf8(uint32_t msgId, int lang) {
    const std::shared_ptr<const cartridge::Cartridge> cart = GetActiveShared();
    std::string text;
    if (cart != nullptr && cart->ReadMessageUtf8(msgId, lang, &text)) {
        return text;
    }
    return "";
}

bool GetMoveRecord(int index, cartridge::MoveRecord* out) {
    const std::shared_ptr<const cartridge::Cartridge> cart = GetActiveShared();
    return cart != nullptr && cart->GetMoveRecord(index, out);
}

bool GetItemRecord(int index, cartridge::ItemRecord* out) {
    const std::shared_ptr<const cartridge::Cartridge> cart = GetActiveShared();
    return cart != nullptr && cart->GetItemRecord(index, out);
}

bool IsSaveFound() {
    EnsureSaveStateLoaded();
    return s_SaveState.found;
}

uint32_t GetOwnedBadgeMask() {
    EnsureSaveStateLoaded();
    return s_SaveState.ownedMask;
}

int GetOwnedBadgeCount() { return cartridge::CountBits(GetOwnedBadgeMask()); }

bool IsRowfParcelActive() {
    return IsSaveFound() && IsActive() && pce_GetOption("linked_cartridge.rowf_parcel") != 0 && GetOwnedBadgeMask() != 0;
}

bool IsRowfBadgeClaimed(int saveSlot, int badgeIndex) {
    EnsureSaveStateLoaded();
    if (badgeIndex < 0 || badgeIndex >= cartridge::ROWF_BADGE_COUNT) {
        return true;
    }
    auto found = s_SaveState.claimedBySlot.find(saveSlot);
    if (found == s_SaveState.claimedBySlot.end()) {
        return false;
    }
    return (found->second & (1u << badgeIndex)) != 0;
}

void MarkRowfBadgeClaimed(int saveSlot, int badgeIndex) {
    EnsureSaveStateLoaded();
    if (saveSlot < 0 || badgeIndex < 0 || badgeIndex >= cartridge::ROWF_BADGE_COUNT) {
        return;
    }
    s_SaveState.claimedBySlot[saveSlot] |= (1u << badgeIndex);
    WriteParcelState();
}

void MoveRowfClaims(int from, int to) {
    EnsureSaveStateLoaded();
    const auto taken = s_SaveState.claimedBySlot.find(from);
    const uint32_t mask = taken != s_SaveState.claimedBySlot.end() ? taken->second : 0;
    if (s_SaveState.claimedBySlot.erase(to) == 0 && mask == 0) {
        return;
    }
    if (mask != 0) {
        s_SaveState.claimedBySlot[to] = mask;
    }
    WriteParcelState();
}

void StoreSaveResult(bool found, uint32_t ownedMask) {
    EnsureSaveStateLoaded();
    s_SaveState.found = found;
    s_SaveState.ownedMask = found ? ownedMask : 0;
    WriteSaveState();
}

void ForgetSave() {
    EnsureSaveStateLoaded();
    s_SaveState.found = false;
    s_SaveState.ownedMask = 0;
    WriteSaveState();
}

}  // namespace linked_cartridge
}  // namespace pce
