// The theatre frame: a red curtain in folds at the sides, or a valance above and boards with footlights below when the
// window is higher than the picture. It is painted here by rule, once for each size of the window.
#include "theatre.h"

#include <math.h>

#include <algorithm>
#include <atomic>
#include <vector>

#include "renderer.h"

namespace pce {
namespace vk {

/** The painted frame as large as the window, kept as an image. Only used with the renderer's lock held. */
struct TheatreFrame {
    VkExtent2D size = {};
    Region picture = {};
    Ref<Texture> texture;

    bool Make(VkExtent2D windowSize, const Region& place);
};

namespace {

std::atomic<bool> s_IsOn{false};
TheatreFrame s_Frame;

struct Color {
    float r, g, b;
    Color operator*(float f) const { return {r * f, g * f, b * f}; }
    Color operator+(const Color& other) const { return {r + other.r, g + other.g, b + other.b}; }
};
Color Mix(const Color& a, const Color& b, float t) { return a * (1.0f - t) + b * t; }
float Smooth(float from, float to, float v) {
    const float t = std::clamp((v - from) / (to - from), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

const Color VELVET = {0.62f, 0.05f, 0.08f};
const Color GOLD = {0.86f, 0.66f, 0.24f};
const Color BOARDS = {0.34f, 0.20f, 0.11f};
const Color LAMP = {1.0f, 0.90f, 0.62f};

/** A curtain's cloth: `across` runs over the folds, in their widths. */
Color Cloth(float across, float along) {
    const float sway = across + 0.12f * sinf(along * 5.0f + floorf(across) * 1.7f);
    const float fold = 0.5f + 0.5f * sinf(sway * 6.2831853f);
    return VELVET * (0.30f + 0.85f * fold * fold);
}

/**
 * The frame's colour. `away` is how far from the picture the place is, `depth` how deep the bar is there and `along` runs
 * beside the picture; all in 1080ths of the picture's height.
 */
Color PaintSide(float away, float depth, float along) {
    // A gold edge next to the picture, and a fringe of light on the cloth from the stage.
    if (away < 5.0f) {
        return GOLD * (0.7f + 0.3f * sinf(away * 0.63f));
    }
    const Color cloth = Cloth((depth - away) / 46.0f, along / 540.0f);
    return cloth * (0.75f + 0.45f * (1.0f - Smooth(5.0f, 90.0f, away))) * (0.7f + 0.3f * Smooth(0.0f, 60.0f, 1080.0f - along));
}

Color PaintTop(float away, float across) {
    // The valance hangs in bows, with a gold hem along them.
    const float bow = fabsf(sinf(across / 240.0f * 3.1415927f));
    const float hem = 4.0f + 26.0f * (1.0f - bow);
    if (away < hem) {
        return {0.02f, 0.01f, 0.02f};
    }
    if (away < hem + 9.0f) {
        return GOLD * (0.65f + 0.35f * sinf(across * 0.5f));
    }
    return Cloth(across / 40.0f, away / 300.0f);
}

Color PaintBottom(float away, float across) {
    // Boards, and a row of footlights that shine on them.
    const float lamp = fmodf(across + 90.0f, 180.0f) - 90.0f;
    const float distance = sqrtf(lamp * lamp + (away - 18.0f) * (away - 18.0f));
    if (distance < 11.0f) {
        return Mix(LAMP, {1.0f, 1.0f, 0.95f}, 1.0f - distance / 11.0f);
    }
    const float board = fmodf(across + floorf(away / 34.0f) * 97.0f, 260.0f);
    const float seam = std::min(Smooth(0.0f, 3.0f, fmodf(away, 34.0f)), Smooth(0.0f, 3.0f, board));
    const Color wood = BOARDS * ((0.7f + 0.3f * seam) * (0.92f + 0.08f * sinf(across * 0.11f + away * 0.9f)));
    return wood + LAMP * (0.5f * expf(-distance / 42.0f));
}

}  // namespace

bool TheatreFrame::Make(VkExtent2D windowSize, const Region& place) {
    if (texture && size.width == windowSize.width && size.height == windowSize.height && picture.x == place.x &&
        picture.y == place.y) {
        return true;
    }
    size = windowSize;
    picture = place;
    TextureDescription description;
    description.format = 0x0b01;  // nn::gfx::ImageFormat_R8_G8_B8_A8_Unorm
    description.width = size.width;
    description.height = size.height;
    Texture* made = new Texture(description, nullptr, false);
    made->name = "theatre frame";
    texture = Ref<Texture>(made);
    made->Release();
    if (!texture->Prepare()) {
        texture = Ref<Texture>();
        return false;
    }
    const int width = static_cast<int>(size.width), height = static_cast<int>(size.height);
    const float unit = 1080.0f / std::max(place.height, 1);
    Renderer& renderer = Renderer::Get();
    Renderer::Staging staging = renderer.AllocateStaging(VkDeviceSize(4) * width * height);
    uint8_t* to = staging.mapped;
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++, to += 4) {
            Color color = {0.0f, 0.0f, 0.0f};
            if (y < place.y) {
                color = PaintTop((place.y - y) * unit, x * unit);
            } else if (y >= place.y + place.height) {
                color = PaintBottom((y - place.y - place.height) * unit, x * unit);
            } else if (x < place.x) {
                color = PaintSide((place.x - x) * unit, place.x * unit, (y - place.y) * unit);
            } else if (x >= place.x + place.width) {
                color = PaintSide((x - place.x - place.width + 1) * unit, (width - place.x - place.width) * unit,
                                  (y - place.y) * unit);
            }
            to[0] = static_cast<uint8_t>(std::clamp(color.r, 0.0f, 1.0f) * 255.0f + 0.5f);
            to[1] = static_cast<uint8_t>(std::clamp(color.g, 0.0f, 1.0f) * 255.0f + 0.5f);
            to[2] = static_cast<uint8_t>(std::clamp(color.b, 0.0f, 1.0f) * 255.0f + 0.5f);
            to[3] = 255;
        }
    }
    // The uploads run before the commands that are being recorded.
    renderer.m_Uploads.emplace_back();
    Renderer::Upload& upload = renderer.m_Uploads.back();
    upload.kind = Renderer::Upload::TEXELS;
    upload.texture = texture;
    upload.staging = staging;
    VkBufferImageCopy copy = {};
    copy.bufferOffset = staging.offset;
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {size.width, size.height, 1};
    upload.copies.push_back(copy);
    return true;
}

void SetTheatreFrame(bool isOn) { s_IsOn = isOn; }
bool HasTheatreFrame() { return s_IsOn; }

void DrawTheatreFrame(VkCommandBuffer commands, VkImage window, VkExtent2D size, const Region& picture) {
    if (!s_Frame.Make(size, picture)) {
        return;
    }
    // A blit and not a copy: the window's format may have red and blue the other way round.
    VkImageBlit blit = {};
    blit.srcSubresource = blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    blit.srcOffsets[1] = blit.dstOffsets[1] = {static_cast<int32_t>(size.width), static_cast<int32_t>(size.height), 1};
    vkCmdBlitImage(commands, s_Frame.texture->image, VK_IMAGE_LAYOUT_GENERAL, window, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                   &blit, VK_FILTER_NEAREST);
}

Texture* GetTheatreFrame(VkExtent2D size, const Region& picture) { return s_Frame.Make(size, picture) ? s_Frame.texture.get() : nullptr; }

void DestroyTheatreFrame() { s_Frame = TheatreFrame(); }

}  // namespace vk
}  // namespace pce
