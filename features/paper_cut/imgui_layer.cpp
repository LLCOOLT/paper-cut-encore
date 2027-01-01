// Dear ImGui's shapes as pictures: everything Paper Cut draws over the game, on the hud's layer (hud/hud.h).
#include "imgui_layer.h"

#include <imgui_internal.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <numeric>
#include <string>
#include <thread>
#include <vector>

#include "hud/hud.h"
#include "launcher_style.h"
#include "page_host.h"
#include "pce/finish.h"
#include "port/mode_hud.h"
#include "port/settings.h"
#include "port/ui_kit.h"

// (gLauncherFonts itself is the launcher's, which leaves it empty when it closes, before the game starts)

void portTrFontsCleared();  // extern/paper_cut/settings/tr.cpp

bool pce_LeavesNextPictureOut();  // features/fast_forward

namespace pce {
namespace paper_cut {
namespace {

typedef void (*Overlay)(int pageOpen);

std::vector<Overlay>& Overlays() {
    static std::vector<Overlay> s_Overlays;
    return s_Overlays;
}

void (*s_Kit)(ImDrawList* list) = nullptr;
void (*s_WindowDraw)() = nullptr;

// ---------------------------------------------------------------------------------------------------------------------
// Textures
// ---------------------------------------------------------------------------------------------------------------------

/** A picture and its copies of half the size each, so that it stays clean where it is drawn small. */
struct Texture {
    struct Level {
        int width = 0, height = 0;
        std::vector<u8> pixels;  // four bytes each, colours multiplied by the alpha
    };
    std::vector<Level> levels;
    // the part that the smaller copies don't have yet; nothing when `right` is 0
    int left = 0, top = 0, right = 0, bottom = 0;

    void addNewPart(int x, int y, int width, int height) {
        const bool isFirst = right == 0;
        left = isFirst ? x : std::min(left, x);
        top = isFirst ? y : std::min(top, y);
        right = std::max(right, x + width);
        bottom = std::max(bottom, y + height);
    }
};

std::vector<std::unique_ptr<Texture>>& Textures() {
    static std::vector<std::unique_ptr<Texture>> s_Textures;
    return s_Textures;
}

/** The numbers of the textures begin at 1: 0 is none. */
Texture* GetTexture(ImTextureID id) {
    Texture* const texture = id >= 1 && id <= Textures().size() ? Textures()[id - 1].get() : nullptr;
    return texture != nullptr && !texture->levels.empty() ? texture : nullptr;  // (letters of before are empty)
}

void CopyPart(Texture::Level* level, int left, int top, int width, int height, const u8* rgba) {
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            const u8* const from = rgba + (static_cast<size_t>(y) * width + x) * 4;
            u8* const to = &level->pixels[(static_cast<size_t>(top + y) * level->width + left + x) * 4];
            for (int k = 0; k < 3; k++) {
                to[k] = static_cast<u8>((from[k] * from[3] + 127) / 255);
            }
            to[3] = from[3];
        }
    }
}

/** Brings the new part into the smaller copies, and only that: a letter more isn't a reason to go through a whole sheet. */
void MakeSmallerCopies(Texture* texture) {
    while (std::max(texture->levels.back().width, texture->levels.back().height) > 1) {
        Texture::Level level;
        level.width = std::max(texture->levels.back().width / 2, 1);
        level.height = std::max(texture->levels.back().height / 2, 1);
        level.pixels.resize(static_cast<size_t>(level.width) * level.height * 4);
        texture->levels.push_back(std::move(level));
    }
    int left = texture->left, top = texture->top, right = texture->right, bottom = texture->bottom;
    for (size_t i = 1; i < texture->levels.size(); i++) {
        const Texture::Level& from = texture->levels[i - 1];
        Texture::Level& to = texture->levels[i];
        left = std::min(left / 2, to.width - 1);
        top = std::min(top / 2, to.height - 1);
        right = std::min((right + 1) / 2, to.width);
        bottom = std::min((bottom + 1) / 2, to.height);
        for (int y = top; y < bottom; y++) {
            for (int x = left; x < right; x++) {
                const int x0 = std::min(x * 2, from.width - 1), x1 = std::min(x * 2 + 1, from.width - 1);
                const int y0 = std::min(y * 2, from.height - 1), y1 = std::min(y * 2 + 1, from.height - 1);
                for (int k = 0; k < 4; k++) {
                    const auto at = [&](int s, int t) -> int { return from.pixels[(static_cast<size_t>(t) * from.width + s) * 4 + k]; };
                    to.pixels[(static_cast<size_t>(y) * to.width + x) * 4 + k] = static_cast<u8>((at(x0, y0) + at(x1, y0) + at(x0, y1) + at(x1, y1) + 2) / 4);
                }
            }
        }
    }
    texture->left = texture->top = texture->right = texture->bottom = 0;
}

/** Whether Dear ImGui can read this font: tried beside its own small one, as a font that adds no letter can't be built alone. */
bool IsReadable(const ImFontConfig& source) {
    static const ImWchar ONE[] = {' ', ' ', 0};
    ImFontAtlas trial;
    trial.AddFontDefault();
    ImFontConfig font = source;
    font.DstFont = nullptr;
    font.GlyphRanges = ONE;
    font.FontDataOwnedByAtlas = true;  // (else it is copied)
    trial.AddFont(&font);
    const bool isReadable = trial.Build();
    trial.Sources[1].FontDataOwnedByAtlas = false;
    return isReadable;
}

/** The letters' texture, which takes the place of the one before when the fonts were made again. */
void MakeFontTexture() {
    ImGuiIO& io = ImGui::GetIO();
    if (Texture* const old = GetTexture(io.Fonts->TexID)) {
        old->levels.clear();
        old->left = old->top = old->right = old->bottom = 0;
    }
    unsigned char* pixels;
    int width, height;
    BuildLetters();
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    io.Fonts->SetTexID(AddTexture(width, height, pixels));
    // The sheet is copied now. Its own pixels (160 MB with all languages' letters) and the font files it was made from are only
    // needed to build it again, and that begins with fonts added anew.
    io.Fonts->ClearTexData();
    io.Fonts->ClearInputData();
}

bool s_HasContext = false;

ImGuiContext* GetContext() {
    static ImGuiContext* const s_Context = [] {
        s_HasContext = true;
        ImGuiContext* const before = ImGui::GetCurrentContext();
        ImGuiContext* const context = ImGui::CreateContext();
        ImGui::SetCurrentContext(context);
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.BackendFlags |= ImGuiBackendFlags_RendererHasVtxOffset;  // (GetTriangles minds it: no end at 65536 corners)
        io.DisplaySize = ImVec2(hud::WIDTH, hud::HEIGHT);
        portUiInit();
        MakeFontTexture();
        ImGui::SetCurrentContext(before);
        return context;
    }();
    return s_Context;
}

// ---------------------------------------------------------------------------------------------------------------------
// Painting
// ---------------------------------------------------------------------------------------------------------------------

/** A part of the screen that shapes cover, with colours multiplied by their alpha while it is painted. */
struct Paper {
    int left = 0, top = 0, width = 0, height = 0;
    std::vector<float> pixels;
};

struct Area {
    int left, top, right, bottom;
};

struct Triangle {
    ImDrawVert corners[3];
    ImTextureID texture;
    Area area;  // what it can paint at most
};

/** Twice the area to the left of the edge from `a` to `b`. */
float Edge(const ImVec2& a, const ImVec2& b, float x, float y) { return (b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x); }

/** Whether a point right on this edge belongs to the triangle: of two that share it only one paints there. */
bool OwnsEdge(const ImVec2& a, const ImVec2& b) { return a.y > b.y || (a.y == b.y && a.x < b.x); }

/** Reads a texture between four of its pixels; `out` is red, green, blue and alpha, multiplied. */
void Sample(const Texture::Level& level, float u, float v, float* out) {
    const float x = u * level.width - 0.5f, y = v * level.height - 0.5f;
    const float floorX = std::floor(x), floorY = std::floor(y);
    const float fx = x - floorX, fy = y - floorY;
    const int x0 = std::clamp(static_cast<int>(floorX), 0, level.width - 1), x1 = std::clamp(static_cast<int>(floorX) + 1, 0, level.width - 1);
    const int y0 = std::clamp(static_cast<int>(floorY), 0, level.height - 1), y1 = std::clamp(static_cast<int>(floorY) + 1, 0, level.height - 1);
    const u8* const a = &level.pixels[(static_cast<size_t>(y0) * level.width + x0) * 4];
    const u8* const b = &level.pixels[(static_cast<size_t>(y0) * level.width + x1) * 4];
    const u8* const c = &level.pixels[(static_cast<size_t>(y1) * level.width + x0) * 4];
    const u8* const d = &level.pixels[(static_cast<size_t>(y1) * level.width + x1) * 4];
    for (int k = 0; k < 4; k++) {
        out[k] = ((a[k] * (1 - fx) + b[k] * fx) * (1 - fy) + (c[k] * (1 - fx) + d[k] * fx) * fy) / 255.0f;
    }
}

void PaintTriangle(Paper* paper, const Triangle& triangle) {
    const Texture* const texture = GetTexture(triangle.texture);
    ImDrawVert a = triangle.corners[0], b = triangle.corners[1], c = triangle.corners[2];
    float area = Edge(a.pos, b.pos, c.pos.x, c.pos.y);
    if (texture == nullptr || area == 0.0f || !std::isfinite(area)) {
        return;
    }
    if (area < 0.0f) {
        std::swap(b, c);
        area = -area;
    }
    const ImVec4 colours[3] = {ImGui::ColorConvertU32ToFloat4(a.col), ImGui::ColorConvertU32ToFloat4(b.col), ImGui::ColorConvertU32ToFloat4(c.col)};
    const bool ownsA = OwnsEdge(b.pos, c.pos), ownsB = OwnsEdge(c.pos, a.pos), ownsC = OwnsEdge(a.pos, b.pos);
    // How many of the texture's pixels come together on one of the screen's says which of its copies is the right one.
    const float covered = std::fabs(Edge(a.uv, b.uv, c.uv.x, c.uv.y)) * texture->levels[0].width * texture->levels[0].height;
    const int small = covered > area ? static_cast<int>(0.5f * std::log2(covered / area) + 0.5f) : 0;
    const Texture::Level& level = texture->levels[std::min<size_t>(small, texture->levels.size() - 1)];
    // Plain shapes take the same white pixel everywhere.
    const bool isPlain = a.uv.x == b.uv.x && b.uv.x == c.uv.x && a.uv.y == b.uv.y && b.uv.y == c.uv.y;
    float texel[4];
    if (isPlain) {
        Sample(level, a.uv.x, a.uv.y, texel);
    }
    const int bottom = std::min(triangle.area.bottom, paper->top + paper->height);
    for (int y = std::max(triangle.area.top, paper->top); y < bottom; y++) {
        // The part of the row between the sides, a pixel wider: long thin shapes have mostly empty rows.
        float from = triangle.area.left, to = triangle.area.right;
        const ImVec2* const sides[3][2] = {{&b.pos, &c.pos}, {&c.pos, &a.pos}, {&a.pos, &b.pos}};
        for (const auto& side : sides) {
            const float slope = side[0]->y - side[1]->y;  // how much the distance to the side grows with x
            if (slope != 0.0f) {
                const float crossing = side[0]->x - (side[1]->x - side[0]->x) * (y + 0.5f - side[0]->y) / slope - 0.5f;
                slope > 0.0f ? from = std::max(from, crossing - 1.0f) : to = std::min(to, crossing + 2.0f);
            }
        }
        if (!(from < to)) {
            continue;
        }
        const int right = static_cast<int>(to);
        for (int x = static_cast<int>(from); x < right; x++) {
            const float px = x + 0.5f, py = y + 0.5f;
            float wa = Edge(b.pos, c.pos, px, py), wb = Edge(c.pos, a.pos, px, py), wc = Edge(a.pos, b.pos, px, py);
            if (wa < 0.0f || wb < 0.0f || wc < 0.0f || (wa == 0.0f && !ownsA) || (wb == 0.0f && !ownsB) || (wc == 0.0f && !ownsC)) {
                continue;
            }
            wa /= area, wb /= area, wc /= area;
            if (!isPlain) {
                Sample(level, a.uv.x * wa + b.uv.x * wb + c.uv.x * wc, a.uv.y * wa + b.uv.y * wb + c.uv.y * wc, texel);
            }
            const float strength = colours[0].w * wa + colours[1].w * wb + colours[2].w * wc;
            const float alpha = strength * texel[3];
            float* const pixel = &paper->pixels[(static_cast<size_t>(y - paper->top) * paper->width + (x - paper->left)) * 4];
            pixel[0] = pixel[0] * (1 - alpha) + (colours[0].x * wa + colours[1].x * wb + colours[2].x * wc) * strength * texel[0];
            pixel[1] = pixel[1] * (1 - alpha) + (colours[0].y * wa + colours[1].y * wb + colours[2].y * wc) * strength * texel[1];
            pixel[2] = pixel[2] * (1 - alpha) + (colours[0].z * wa + colours[1].z * wb + colours[2].z * wc) * strength * texel[2];
            pixel[3] = pixel[3] * (1 - alpha) + alpha;
        }
    }
}

const int BAND = 32;  // rows that are painted at once, by one thread

struct Picture {
    u64 shown = 0;  // what decides how it looks
    std::vector<u64> bands;  // the same for each band
    int left = 0, top = 0, width = 0, height = 0;
    std::shared_ptr<const std::vector<u8>> pixels;
};

struct Hash {
    u64 value = 0xcbf29ce484222325ull;
    void add(const void* bytes, size_t size) {
        for (size_t i = 0; i < size; i++) {
            value = (value ^ static_cast<const u8*>(bytes)[i]) * 0x100000001b3ull;
        }
    }
};

/** All triangles that can be seen on a sheet of this size, in their order. A place of `data` is `scale` times as far on it. */
std::vector<Triangle> GetTriangles(const ImDrawData& data, float width, float height, float scale) {
    std::vector<Triangle> triangles;
    triangles.reserve(data.TotalIdxCount / 3);
    for (const ImDrawList* list : data.CmdLists) {
        for (const ImDrawCmd& command : list->CmdBuffer) {
            if (command.UserCallback != nullptr) {
                continue;
            }
            for (unsigned int i = 0; i + 2 < command.ElemCount; i += 3) {
                Triangle triangle;
                for (unsigned int n = 0; n < 3; n++) {
                    triangle.corners[n] = list->VtxBuffer[command.VtxOffset + list->IdxBuffer[command.IdxOffset + i + n]];
                    triangle.corners[n].pos.x *= scale;
                    triangle.corners[n].pos.y *= scale;
                }
                const ImVec2 &a = triangle.corners[0].pos, &b = triangle.corners[1].pos, &c = triangle.corners[2].pos;
                // (first within the screen as they are: what is far outside doesn't fit into a whole number)
                const auto place = [](float value, float most) { return static_cast<int>(std::clamp(value, 0.0f, most)); };
                triangle.area.left = std::max(place(std::floor(std::min({a.x, b.x, c.x})), width), place(command.ClipRect.x * scale, width));
                triangle.area.top = std::max(place(std::floor(std::min({a.y, b.y, c.y})), height), place(command.ClipRect.y * scale, height));
                triangle.area.right = std::min(place(std::ceil(std::max({a.x, b.x, c.x})), width), place(command.ClipRect.z * scale, width));
                triangle.area.bottom = std::min(place(std::ceil(std::max({a.y, b.y, c.y})), height), place(command.ClipRect.w * scale, height));
                triangle.texture = command.GetTexID();
                if (triangle.area.left < triangle.area.right && triangle.area.top < triangle.area.bottom) {
                    triangles.push_back(triangle);
                }
            }
        }
    }
    return triangles;
}

/**
 * Sorts the triangles into groups that don't touch each other: a clock that runs in one corner isn't a reason to paint a
 * map in another one again. The screen's fields that a triangle touches belong together.
 */
std::vector<std::vector<const Triangle*>> GetGroups(const std::vector<Triangle>& triangles, int width, int height) {
    const int FIELD = 40, COLUMNS = (width + FIELD - 1) / FIELD, ROWS = (height + FIELD - 1) / FIELD;
    std::vector<int> leaders(COLUMNS * ROWS);
    std::iota(leaders.begin(), leaders.end(), 0);
    const auto find = [&leaders](int field) {
        while (leaders[field] != field) {
            field = leaders[field] = leaders[leaders[field]];
        }
        return field;
    };
    const auto getField = [&](const Triangle& triangle) { return triangle.area.top / FIELD * COLUMNS + triangle.area.left / FIELD; };
    for (const Triangle& triangle : triangles) {
        const int first = find(getField(triangle));
        for (int row = triangle.area.top / FIELD; row <= (triangle.area.bottom - 1) / FIELD; row++) {
            for (int column = triangle.area.left / FIELD; column <= (triangle.area.right - 1) / FIELD; column++) {
                leaders[find(row * COLUMNS + column)] = first;
            }
        }
    }
    std::vector<int> numbers(leaders.size(), -1);
    std::vector<std::vector<const Triangle*>> groups;
    for (const Triangle& triangle : triangles) {
        int& number = numbers[find(getField(triangle))];
        if (number < 0) {
            number = static_cast<int>(groups.size());
            groups.emplace_back();
        }
        groups[number].push_back(&triangle);
    }
    return groups;
}

/** Threads that paint bands, asleep in between. */
class Painters {
public:
    Painters() {
        const unsigned int count = std::clamp(std::thread::hardware_concurrency() / 2, 1u, 8u);
        for (unsigned int i = 1; i < count; i++) {
            std::thread([this] { work(); }).detach();
        }
    }
    /** Runs `job` with every number below `count`, and comes back when all are done. */
    void run(int count, const std::function<void(int)>& job) {
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_Job = &job;
            m_Count = m_Left = count;
            m_Next = 0;
        }
        m_Wake.notify_all();
        std::unique_lock<std::mutex> lock(m_Mutex);
        while (takeOne(&lock)) {
        }
        m_Done.wait(lock, [this] { return m_Left == 0; });
        m_Job = nullptr;
    }

private:
    bool takeOne(std::unique_lock<std::mutex>* lock) {
        if (m_Job == nullptr || m_Next >= m_Count) {
            return false;
        }
        const int number = m_Next++;
        const std::function<void(int)>& job = *m_Job;
        lock->unlock();
        job(number);
        lock->lock();
        if (--m_Left == 0) {
            m_Done.notify_all();
        }
        return true;
    }
    void work() {
        std::unique_lock<std::mutex> lock(m_Mutex);
        while (true) {
            m_Wake.wait(lock, [this] { return m_Job != nullptr && m_Next < m_Count; });
            while (takeOne(&lock)) {
            }
        }
    }

    std::mutex m_Mutex;
    std::condition_variable m_Wake, m_Done;
    const std::function<void(int)>* m_Job = nullptr;
    int m_Count = 0, m_Next = 0, m_Left = 0;
};

/** Of what `before` shows in the same place, the bands that stay the same are copied. */
Picture Paint(const std::vector<const Triangle*>& triangles, const std::vector<Picture>& before) {
    static Painters* const s_Painters = new Painters;  // (never ended: its threads sleep until the program does)
    Area area = triangles[0]->area;
    for (const Triangle* triangle : triangles) {
        area = {std::min(area.left, triangle->area.left), std::min(area.top, triangle->area.top), std::max(area.right, triangle->area.right),
                std::max(area.bottom, triangle->area.bottom)};
    }
    Picture picture;
    picture.left = area.left;
    picture.top = area.top;
    picture.width = area.right - area.left;
    picture.height = area.bottom - area.top;
    const size_t rowSize = static_cast<size_t>(picture.width) * 4;
    const int count = (picture.height + BAND - 1) / BAND;
    picture.bands.resize(count);
    const auto pixels = std::make_shared<std::vector<u8>>(rowSize * picture.height);
    const auto old = std::find_if(before.begin(), before.end(), [&picture](const Picture& other) {
        return other.left == picture.left && other.top == picture.top && other.width == picture.width && other.pixels != nullptr;
    });
    s_Painters->run(count, [&](int band) {
        Paper paper;
        paper.left = area.left;
        paper.top = area.top + band * BAND;
        paper.width = picture.width;
        paper.height = std::min(BAND, area.bottom - paper.top);
        std::vector<const Triangle*> seen;
        Hash hash;
        for (const Triangle* triangle : triangles) {
            if (triangle->area.top < paper.top + paper.height && triangle->area.bottom > paper.top) {
                seen.push_back(triangle);
                hash.add(triangle->corners, sizeof(triangle->corners));
                hash.add(&triangle->texture, sizeof(triangle->texture));
                hash.add(&triangle->area, sizeof(triangle->area));
            }
        }
        hash.add(&paper.height, sizeof(paper.height));
        picture.bands[band] = hash.value;
        u8* const to = pixels->data() + rowSize * band * BAND;
        if (old != before.end() && band < static_cast<int>(old->bands.size()) && old->bands[band] == hash.value) {
            memcpy(to, old->pixels->data() + rowSize * band * BAND, rowSize * paper.height);
            return;
        }
        paper.pixels.resize(rowSize * paper.height);
        for (const Triangle* triangle : seen) {
            PaintTriangle(&paper, *triangle);
        }
        for (size_t i = 0; i < paper.pixels.size(); i += 4) {
            const float alpha = paper.pixels[i + 3];
            for (int k = 0; k < 3 && alpha > 0.0f; k++) {
                to[i + k] = static_cast<u8>(std::clamp(paper.pixels[i + k] / alpha, 0.0f, 1.0f) * 255.0f + 0.5f);
            }
            to[i + 3] = static_cast<u8>(std::clamp(alpha, 0.0f, 1.0f) * 255.0f + 0.5f);
        }
    });
    picture.pixels = pixels;
    return picture;
}

u64 s_TextureChanges = 0;

/** The pictures that show `data`; those of the frame before that still look the same are taken over. */
void PaintAll(const ImDrawData& data, std::vector<Picture>* pictures, int width, int height, float scale) {
    for (const auto& texture : Textures()) {
        if (texture->right != 0) {
            MakeSmallerCopies(texture.get());
            s_TextureChanges++;
        }
    }
    static std::map<const std::vector<Picture>*, u64> s_Seen;
    u64& seen = s_Seen[pictures];
    if (seen != s_TextureChanges) {
        seen = s_TextureChanges;
        pictures->clear();  // the same corners can show something else now
    }
    const std::vector<Triangle> triangles = GetTriangles(data, static_cast<float>(width), static_cast<float>(height), scale);
    std::vector<Picture> next;
    for (const auto& group : GetGroups(triangles, width, height)) {
        Hash hash;
        for (const Triangle* triangle : group) {
            hash.add(triangle->corners, sizeof(triangle->corners));
            hash.add(&triangle->texture, sizeof(triangle->texture));
            hash.add(&triangle->area, sizeof(triangle->area));
        }
        const u64 shown = hash.value | 1;
        const auto known = std::find_if(pictures->begin(), pictures->end(), [shown](const Picture& picture) { return picture.shown == shown; });
        next.push_back(known != pictures->end() ? *known : Paint(group, *pictures));
        next.back().shown = shown;
    }
    *pictures = std::move(next);
}

/** What decides how all of it looks, to go through it only when it changed. */
u64 Describe(const ImDrawData& data) {
    Hash hash;
    for (const ImDrawList* list : data.CmdLists) {
        hash.add(list->VtxBuffer.Data, list->VtxBuffer.size_in_bytes());
        hash.add(list->IdxBuffer.Data, list->IdxBuffer.size_in_bytes());
        for (const ImDrawCmd& command : list->CmdBuffer) {
            const ImTextureID texture = command.GetTexID();
            hash.add(&command.ClipRect, sizeof(command.ClipRect));
            hash.add(&texture, sizeof(texture));
        }
    }
    return hash.value;
}

hud::Painter s_Painter([](hud::Canvas& canvas) {
    ImGuiContext* const before = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(GetContext());
    ImGui::GetIO().DeltaTime = 1.0f / 60.0f;
    portUiFontsFrame();
    FeedPage();
    ImGui::NewFrame();
    portModeHudPass();  // the last picture's boxes give way to this one's
    portUiPassBegin();  // what the overlays post to the kit counts until they run again
    for (const Overlay draw : Overlays()) {
        draw(portSettingsIsOpen());
    }
    DrawPage();
    portUiPassEnd();
    if (s_Kit != nullptr) {
        s_Kit(ImGui::GetBackgroundDrawList());
    }
    if (s_WindowDraw != nullptr) {
        s_WindowDraw();
    }
    ImGui::Render();
    static u64 s_Shown = 0;
    static std::vector<Picture> s_Pictures;
    const ImDrawData& data = *ImGui::GetDrawData();
    if (data.TotalVtxCount == 0) {
        s_Shown = 0;
        s_Pictures.clear();
    } else if (pce_LeavesNextPictureOut()) {
        // (painted once a frame is shown again)
    } else if (const u64 shown = Describe(data); shown != s_Shown) {
        s_Shown = shown;
        static const bool s_IsTimed = getenv("TTYD_PAGE_TIMES") != nullptr;
        const auto began = std::chrono::steady_clock::now();
        PaintAll(data, &s_Pictures, static_cast<int>(hud::WIDTH), static_cast<int>(hud::HEIGHT), 1.0f);
        if (s_IsTimed) {
            printf("[page] painted in %.1f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count());
        }
    }
    ImGui::SetCurrentContext(before);
    for (const Picture& picture : s_Pictures) {
        hud::ImageStyle style;
        style.cacheId = picture.shown;
        canvas.image(picture.left, picture.top, picture.width, picture.height, picture.width, picture.height, picture.pixels, style);
    }
});

}  // namespace

void RemakeFontTexture() { MakeFontTexture(); }

void BuildLetters() {
    ImFontAtlas* const fonts = ImGui::GetIO().Fonts;
    if (fonts->IsBuilt() || fonts->Build()) {
        return;
    }
    // One font that can't be read and there are no letters at all. The program's own are fine: it is one of the system's, whose kind
    // may change with an update, or a language pack's. The letters that only it has are missing then.
    for (int i = fonts->Sources.Size - 1; i >= 0; i--) {
        ImFontConfig& source = fonts->Sources[i];
        if (source.MergeMode && !IsReadable(source)) {
            fprintf(stderr, "[letters] a font can't be read and is left out: %s\n", source.Name);
            if (source.FontDataOwnedByAtlas) {
                ImGui::MemFree(source.FontData);
            }
            fonts->Sources.erase(&source);
        }
    }
    ImFontAtlasUpdateSourcesPointers(fonts);
    if (!fonts->Build()) {
        fprintf(stderr, "[letters] the letters can't be made\n");
    }
}

bool ReadTexture(ImTextureID id, int* width, int* height, std::vector<unsigned char>* rgba) {
    const Texture* const texture = GetTexture(id);
    if (texture == nullptr) {
        return false;
    }
    *width = texture->levels[0].width;
    *height = texture->levels[0].height;
    rgba->assign(texture->levels[0].pixels.begin(), texture->levels[0].pixels.end());
    for (size_t i = 0; i < rgba->size(); i += 4) {
        const int alpha = (*rgba)[i + 3];
        for (int k = 0; k < 3 && alpha > 0; k++) {
            (*rgba)[i + k] = static_cast<unsigned char>(std::min((*rgba)[i + k] * 255 / alpha, 255));
        }
    }
    return true;
}

void PutLettersAway() {
    if (!s_HasContext) {
        return;
    }
    WithImGui([] {
        ImFontAtlas* const fonts = ImGui::GetIO().Fonts;
        if (Texture* const texture = GetTexture(fonts->TexID)) {
            texture->levels.clear();
            texture->left = texture->top = texture->right = texture->bottom = 0;
        }
        fonts->Clear();
    });
    gLauncherFonts = LauncherFonts{};
    portTrFontsCleared();
}

void MakeLettersAgain() {
    if (!s_HasContext) {
        return;
    }
    gLauncherFonts = LauncherFonts{};
    portTrFontsCleared();
    WithImGui([] {
        portUiInit();
        MakeFontTexture();
    });
}

void AddOverlay(Overlay draw) { Overlays().push_back(draw); }

void SetKit(void (*draw)(ImDrawList* list)) { s_Kit = draw; }

void SetWindowDraw(void (*draw)()) { s_WindowDraw = draw; }

void WithImGui(const std::function<void()>& run) {
    ImGuiContext* const before = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(GetContext());
    run();
    ImGui::SetCurrentContext(before);
}

bool PaintOnWindow(ImDrawList* list, int width, int height, float scale) {
    /** What the window has now. */
    static struct {
        int width = 0, height = 0;
        u64 shown = 0;
        std::vector<Picture> pictures;
    } s_Sheet;
    ImDrawData data;
    if (list != nullptr && width > 0 && height > 0) {
        list->_PopUnusedDrawCmd();
        data.AddDrawList(list);
    }
    if (data.TotalVtxCount == 0) {
        if (s_Sheet.width != 0) {
            s_Sheet.width = s_Sheet.height = 0;
            s_Sheet.shown = 0;
            s_Sheet.pictures.clear();
            gfx::SetWindowDrawing(0, 0, {});
        }
        return false;
    }
    Hash hash;
    const u64 described = Describe(data);
    hash.add(&described, sizeof(described));
    hash.add(&scale, sizeof(scale));
    const bool isNew = s_Sheet.width != width || s_Sheet.height != height;
    if (!isNew && hash.value == s_Sheet.shown) {
        return true;
    }
    s_Sheet.shown = hash.value;
    std::vector<Picture> before = s_Sheet.pictures;
    PaintAll(data, &s_Sheet.pictures, width, height, scale);
    // Only the places that changed are sent: where a picture went away and where a new one came.
    std::vector<Area> changed;
    const auto addMissing = [&changed](const std::vector<Picture>& from, const std::vector<Picture>& in) {
        for (const Picture& picture : from) {
            const bool isThere = std::any_of(in.begin(), in.end(), [&picture](const Picture& other) { return other.shown == picture.shown; });
            if (!isThere && picture.width > 0 && picture.height > 0) {
                changed.push_back({picture.left, picture.top, picture.left + picture.width, picture.top + picture.height});
            }
        }
    };
    if (isNew) {
        s_Sheet.width = width;
        s_Sheet.height = height;
        changed.push_back({0, 0, width, height});
    } else {
        addMissing(before, s_Sheet.pictures);
        addMissing(s_Sheet.pictures, before);
    }
    // Places that touch are sent as one: each is sent whole, and the later would lie over the earlier.
    std::vector<Area> apart;
    for (Area area : changed) {
        for (size_t i = 0; i < apart.size();) {
            const Area& other = apart[i];
            if (area.left < other.right && other.left < area.right && area.top < other.bottom && other.top < area.bottom) {
                area = {std::min(area.left, other.left), std::min(area.top, other.top), std::max(area.right, other.right), std::max(area.bottom, other.bottom)};
                apart.erase(apart.begin() + static_cast<std::ptrdiff_t>(i));
                i = 0;  // (larger now, it may touch one that was passed)
            } else {
                i++;
            }
        }
        apart.push_back(area);
    }
    std::vector<gfx::WindowPart> parts;
    for (const Area& area : apart) {
        gfx::WindowPart part;
        part.x = area.left;
        part.y = area.top;
        part.picture.width = area.right - area.left;
        part.picture.height = area.bottom - area.top;
        part.picture.pixels.assign(static_cast<size_t>(part.picture.width) * part.picture.height * 4, 0);
        for (const Picture& picture : s_Sheet.pictures) {
            const int left = std::max(area.left, picture.left), right = std::min(area.right, picture.left + picture.width);
            const int top = std::max(area.top, picture.top), bottom = std::min(area.bottom, picture.top + picture.height);
            for (int y = top; y < bottom; y++) {
                for (int x = left; x < right; x++) {
                    const u8* const from = picture.pixels->data() + (static_cast<size_t>(y - picture.top) * picture.width + (x - picture.left)) * 4;
                    if (from[3] == 0) {
                        continue;  // (another group's may be here: their places can lie in each other's corners)
                    }
                    u8* const to = part.picture.pixels.data() + (static_cast<size_t>(y - area.top) * part.picture.width + (x - area.left)) * 4;
                    for (int c = 0; c < 3; c++) {
                        to[c] = static_cast<u8>((from[c] * from[3] + 127) / 255);
                    }
                    to[3] = from[3];
                }
            }
        }
        parts.push_back(std::move(part));
    }
    gfx::SetWindowDrawing(width, height, std::move(parts));
    return true;
}

ImTextureID AddTexture(int width, int height, const void* rgba) {
    if (width <= 0 || height <= 0 || rgba == nullptr) {
        return ImTextureID{};
    }
    auto texture = std::make_unique<Texture>();
    texture->levels.resize(1);
    texture->levels[0].width = width;
    texture->levels[0].height = height;
    texture->levels[0].pixels.resize(static_cast<size_t>(width) * height * 4);
    CopyPart(&texture->levels[0], 0, 0, width, height, static_cast<const u8*>(rgba));
    texture->addNewPart(0, 0, width, height);
    Textures().push_back(std::move(texture));
    return Textures().size();
}

bool FillTexture(ImTextureID id, int x, int y, int width, int height, const void* rgba) {
    Texture* const texture = GetTexture(id);
    if (texture == nullptr || x < 0 || y < 0 || width <= 0 || height <= 0 || x + width > texture->levels[0].width ||
        y + height > texture->levels[0].height) {
        return false;
    }
    CopyPart(&texture->levels[0], x, y, width, height, static_cast<const u8*>(rgba));
    texture->addNewPart(x, y, width, height);
    return true;
}

}  // namespace paper_cut
}  // namespace pce
