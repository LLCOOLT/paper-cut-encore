// The papers that Mario turns into, with the one played on them: the plane, the boat, the roll and the sheet he folds from. In this
// game they are models of their own with whole pictures of Mario. Here those pictures are made anew, from the parts of the
// character that is played, in the pose Mario has on them; the plane's folds show what lies there on the sheet.
//
// It is done on a thread of its own as soon as the models are there, and put in between two frames. The game's own pictures are
// kept, since a file can stay loaded when the player picks Mario again.
#include <math.h>
#include <string.h>

#include <algorithm>
#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "../wardrobe/bc7.h"
#include "../wardrobe/png.h"
#include "encore/play_as.h"
#include "figure.h"
#include "framework/kit.h"
#include "framework/ready.h"
#include "gfx/manager.h"
#include "gfx/models/default_obj.h"
#include "nn/g3d/g3d_ResFile.h"
#include "nn/gfx/gfx_CommandBuffer.h"
#include "nn/gfx/gfx_Texture.h"
#include "port/luigi.h"
#include "wld/base/model.h"
#include "wld/chr/chr.h"
#include "wld/fld/player/player.h"

bool pce_IsTextureReplaced(const nn::gfx::ResTexture* texture);  // features/mods

namespace pce {
namespace play_as_anims {
namespace {

using png::Picture;
typedef std::vector<u8> Bytes;

const int FRAMES_BETWEEN = 20;  // from one look at the models to the next
const u32 FORMAT_BC3 = 0x1c, FORMAT_BC7 = 0x20;

/** What a picture of Mario's shows, and how it lies on the paper. */
enum Fold {
    FLAT,          // the whole figure
    SEEN_THROUGH,  // the sheet's other side: the figure the other way round
    BOTTOM_UP,     // the front once the lower part is folded up
    CORNERS_UP,    // the front once the lower corners are folded up too
    DARK,          // the whole figure in the dark
};
struct Sheet {
    const char* texture;  // without "_gold"
    const char* recipe;   // whose end is Mario's pose there; null: standing
    Fold fold;
    bool isBack;
};
const char JUMP[] = "M_J_5A", ARMS_UP[] = "M_S_4";
const Sheet kSheets[] = {
    {"MAR_Plane_F1", JUMP, FLAT, false},         {"MAR_Plane_F2", JUMP, BOTTOM_UP, false},    {"MAR_Plane_F3", JUMP, CORNERS_UP, false},
    {"MAR_Plane_B1", JUMP, SEEN_THROUGH, false}, {"MAR_Plane_B2", JUMP, SEEN_THROUGH, false}, {"MAR_Plane_B3", JUMP, SEEN_THROUGH, false},
    {"MAR_Ship_F1", JUMP, FLAT, false},          {"MAR_Transform_A", JUMP, FLAT, false},      {"MAR_Transform_B", JUMP, FLAT, false},
    {"N_Bellows.001", "M_P_1", FLAT, false},     {"N_Bellows.002", JUMP, FLAT, false},        {"MAR_Roll.001", nullptr, FLAT, false},
    {"MAR_Roll.002", ARMS_UP, FLAT, false},      {"MAR_Roll.003", ARMS_UP, DARK, false},      {"MAR_Roll.004", "M_N_5A", FLAT, false},
    {"MAR_Roll.005", ARMS_UP, FLAT, true},
};
const char* const kFiles[] = {"MAR_Plane", "MAR_Ship", "MAR_Transform", "MAR_Bellows", "MAR_Roll", "MAR_RollV", "MAR_R_Roll"};
const char* const kFronts[] = {"LUG", "PCH", "KPA"};
const char* const kBacks[] = {nullptr, "PCH_Back", "KPA_Back"};

const Sheet* FindSheet(const std::string& texture) {
    const size_t end = texture.size() > 5 && texture.compare(texture.size() - 5, 5, "_gold") == 0 ? texture.size() - 5 : texture.size();
    for (const Sheet& sheet : kSheets) {
        if (texture.compare(0, end, sheet.texture) == 0) {
            return &sheet;
        }
    }
    return nullptr;
}

/** A compressed picture, and where its sizes begin in its bytes. */
struct Packed {
    u32 format;
    s32 width, height, pieces;
    std::vector<size_t> levels;
    Bytes bytes;
};

/** The parts of a texture in a file that the game's header keeps to itself (as in features/wardrobe/live.cpp). */
struct TextureParts {
    u8 reserved00[0x16];
    u16 levelCount;
    u8 reserved18[0x24 - 0x18];
    s32 width, height;
    u8 reserved2c[0x34 - 0x2c];
    s32 layout;
    u8 reserved38[0x68 - 0x38];
    struct Pool {
        u8 reserved00[0x10];
        u8* memory;
        u8 reserved18[0x28 - 0x18];
        nn::gfx::MemoryPool* pool;
        u32 offset;
    }* pool;
    u8* const* levels;
};
const TextureParts& GetParts(const nn::gfx::ResTexture* texture) { return *reinterpret_cast<const TextureParts*>(texture); }

Packed Copy(const nn::gfx::ResTexture* texture) {
    const TextureParts& parts = GetParts(texture);
    Packed packed = {static_cast<u32>(texture->GetTextureInfo().GetImageFormat()) >> 8, parts.width, parts.height, 1 << (parts.layout & 7), {}, {}};
    for (int i = 0; i < parts.levelCount; i++) {
        packed.levels.push_back(static_cast<size_t>(parts.levels[i] - parts.levels[0]));
    }
    packed.bytes.assign(parts.levels[0], parts.levels[0] + texture->GetDataSize());
    return packed;
}

/** Runs `run(left, top, data)` for each block of 4 by 4 pixels of one size. They lie in pieces of 64 bytes by 8 rows. */
template <class T>
void ForEachBlock(Packed& packed, size_t level, T&& run) {
    const auto count = [&](s32 length, size_t l) { return (std::max(length >> l, 1) + 3) / 4; };
    s32 pieces = packed.pieces;
    for (size_t l = 0; l <= level; l++) {
        while (pieces > 1 && count(packed.height, l) <= 8 * (pieces / 2)) {
            pieces /= 2;
        }
    }
    const s32 columns = count(packed.width, level), across = (columns * 16 + 63) / 64;
    for (s32 row = 0; row < count(packed.height, level); row++) {
        for (s32 column = 0; column < columns; column++) {
            const size_t x = column * 16;
            const size_t at = packed.levels[level] + (row / (8 * pieces) * across + x / 64) * 512 * pieces + row % (8 * pieces) / 8 * 512 +
                              x % 64 / 32 * 256 + row % 8 / 2 * 64 + x % 32 / 16 * 32 + row % 2 * 16;
            if (at + 16 <= packed.bytes.size()) {
                run(column * 4, row * 4, &packed.bytes[at]);
            }
        }
    }
}

void Unpack565(u32 colour, u8* out) {
    out[0] = static_cast<u8>((colour >> 11) * 255 / 31);
    out[1] = static_cast<u8>((colour >> 5 & 63) * 255 / 63);
    out[2] = static_cast<u8>((colour & 31) * 255 / 31);
}

/** The colours and alphas between the ends of a block of BC3. */
void GetSteps(const u8* data, u8 (*colours)[4], u8* alphas) {
    Unpack565(data[8] | data[9] << 8, colours[0]);
    Unpack565(data[10] | data[11] << 8, colours[1]);
    for (int c = 0; c < 3; c++) {
        colours[2][c] = static_cast<u8>((2 * colours[0][c] + colours[1][c]) / 3);
        colours[3][c] = static_cast<u8>((colours[0][c] + 2 * colours[1][c]) / 3);
    }
    alphas[0] = data[0];
    alphas[1] = data[1];
    for (int i = 0; i < 6; i++) {
        alphas[2 + i] = static_cast<u8>(data[0] > data[1] ? ((6 - i) * data[0] + (1 + i) * data[1]) / 7
                                        : i < 4           ? ((4 - i) * data[0] + (1 + i) * data[1]) / 5
                                                          : (i == 4 ? 0 : 255));
    }
}

void ReadBc3(const u8* data, bc7::Block* block) {
    u8 colours[4][4], alphas[8];
    GetSteps(data, colours, alphas);
    u64 alphaBits = 0;
    for (int i = 0; i < 6; i++) {
        alphaBits |= static_cast<u64>(data[2 + i]) << (8 * i);
    }
    for (int i = 0; i < 16; i++) {
        memcpy(block->pixels[i], colours[data[12 + i / 4] >> (i % 4 * 2) & 3], 3);
        block->pixels[i][3] = alphas[alphaBits >> (3 * i) & 7];
    }
}

/** The block between its darkest and its brightest colour, which is close for the few shades of a small block. */
void WriteBc3(const bc7::Block& block, u8* data) {
    int least = 0, most = 0, low = 255, high = 0;
    const auto light = [&](int i) { return block.pixels[i][0] * 3 + block.pixels[i][1] * 6 + block.pixels[i][2]; };
    for (int i = 1; i < 16; i++) {
        least = light(i) < light(least) ? i : least;
        most = light(i) > light(most) ? i : most;
    }
    for (const auto& pixel : block.pixels) {
        low = std::min<int>(low, pixel[3]);
        high = std::max<int>(high, pixel[3]);
    }
    const auto pack = [&](int i) { return (block.pixels[i][0] * 31 + 127) / 255 << 11 | (block.pixels[i][1] * 63 + 127) / 255 << 5 | (block.pixels[i][2] * 31 + 127) / 255; };
    int first = pack(most), second = pack(least);
    if (first < second) {
        std::swap(first, second);  // (the other order has a colour less in it)
    }
    data[0] = static_cast<u8>(high);
    data[1] = static_cast<u8>(low);
    data[8] = static_cast<u8>(first);
    data[9] = static_cast<u8>(first >> 8);
    data[10] = static_cast<u8>(second);
    data[11] = static_cast<u8>(second >> 8);
    u8 colours[4][4], alphas[8];
    GetSteps(data, colours, alphas);
    u64 alphaBits = 0;
    u32 colourBits = 0;
    for (int i = 0; i < 16; i++) {
        int best = 0, bestAlpha = 0, distance = 1 << 30;
        for (int j = 0; j < 4; j++) {
            int sum = 0;
            for (int c = 0; c < 3; c++) {
                sum += (colours[j][c] - block.pixels[i][c]) * (colours[j][c] - block.pixels[i][c]);
            }
            best = sum < distance ? j : best;
            distance = std::min(distance, sum);
        }
        for (int j = 1; j < 8; j++) {
            bestAlpha = abs(alphas[j] - block.pixels[i][3]) < abs(alphas[bestAlpha] - block.pixels[i][3]) ? j : bestAlpha;
        }
        colourBits |= static_cast<u32>(best) << (2 * i);
        alphaBits |= static_cast<u64>(bestAlpha) << (3 * i);
    }
    for (int i = 0; i < 6; i++) {
        data[2 + i] = static_cast<u8>(alphaBits >> (8 * i));
    }
    for (int i = 0; i < 4; i++) {
        data[12 + i] = static_cast<u8>(colourBits >> (8 * i));
    }
}

bool Unpack(Packed& packed, Picture* picture) {
    if (packed.format != FORMAT_BC3 && packed.format != FORMAT_BC7) {
        return false;
    }
    picture->width = packed.width;
    picture->height = packed.height;
    picture->pixels.assign(static_cast<size_t>(packed.width) * packed.height * 4, 0);
    ForEachBlock(packed, 0, [&](s32 left, s32 top, const u8* data) {
        bc7::Block block = {};
        if (packed.format == FORMAT_BC3) {
            ReadBc3(data, &block);
        } else {
            bc7::Read(data, &block);
        }
        for (int i = 0; i < 16; i++) {
            const s32 x = left + i % 4, y = top + i / 4;
            if (x < packed.width && y < packed.height) {
                memcpy(&picture->pixels[(static_cast<size_t>(y) * packed.width + x) * 4], block.pixels[i], 4);
            }
        }
    });
    return true;
}

/** Half the picture's size; clear pixels don't count for the colour. */
Picture Halve(const Picture& picture, s32 width, s32 height) {
    Picture half;
    half.width = width;
    half.height = height;
    half.pixels.resize(static_cast<size_t>(width) * height * 4);
    for (s32 y = 0; y < height; y++) {
        for (s32 x = 0; x < width; x++) {
            int sum[4] = {};
            for (int i = 0; i < 4; i++) {
                const s32 px = std::min(x * 2 + (i & 1), picture.width - 1), py = std::min(y * 2 + (i >> 1), picture.height - 1);
                const u8* from = &picture.pixels[(static_cast<size_t>(py) * picture.width + px) * 4];
                for (int c = 0; c < 3; c++) {
                    sum[c] += from[c] * from[3];
                }
                sum[3] += from[3];
            }
            u8* to = &half.pixels[(static_cast<size_t>(y) * width + x) * 4];
            for (int c = 0; c < 3; c++) {
                to[c] = sum[3] > 0 ? static_cast<u8>(sum[c] / sum[3]) : 0;
            }
            to[3] = static_cast<u8>(sum[3] / 4);
        }
    }
    return half;
}

void Pack(Picture picture, Packed& packed) {
    for (size_t level = 0; level < packed.levels.size(); level++) {
        const s32 width = std::max(packed.width >> level, 1), height = std::max(packed.height >> level, 1);
        if (level != 0) {
            picture = Halve(picture, width, height);
        }
        ForEachBlock(packed, level, [&](s32 left, s32 top, u8* data) {
            bc7::Block block;
            for (int i = 0; i < 16; i++) {
                const s32 x = std::min(left + i % 4, width - 1), y = std::min(top + i / 4, height - 1);
                memcpy(block.pixels[i], &picture.pixels[(static_cast<size_t>(y) * width + x) * 4], 4);
            }
            if (packed.format == FORMAT_BC3) {
                WriteBc3(block, data);
            } else {
                bc7::Write(block, data);
            }
        });
    }
}

// --- What is on the sheets ---

const u8* GetPixel(const Picture& picture, s32 x, s32 y) {
    x = std::min(std::max(x, 0), picture.width - 1);
    y = std::min(std::max(y, 0), picture.height - 1);
    return &picture.pixels[(static_cast<size_t>(y) * picture.width + x) * 4];
}

/** The figure in the place of Mario's: as high, or as wide as there is room, and on the same ground. */
Picture PutOnSheet(const Picture& mario, const Picture& figure, bool isMirrored) {
    const u8* ground = GetPixel(mario, 2, 2);
    const bool isPaper = ground[3] > 40;
    s32 left = mario.width, right = 0, top = mario.height, bottom = 0;
    for (s32 y = 0; y < mario.height; y++) {
        for (s32 x = 0; x < mario.width; x++) {
            const u8* pixel = GetPixel(mario, x, y);
            const int other = abs(pixel[0] - ground[0]) + abs(pixel[1] - ground[1]) + abs(pixel[2] - ground[2]);
            if (pixel[3] > 40 && (!isPaper || other > 60)) {
                left = std::min(left, x);
                right = std::max(right, x + 1);
                top = std::min(top, y);
                bottom = std::max(bottom, y + 1);
            }
        }
    }
    Picture sheet = mario;
    for (size_t i = 0; i < sheet.pixels.size(); i += 4) {
        memcpy(&sheet.pixels[i], ground, 4);
        sheet.pixels[i + 3] = isPaper ? 255 : 0;
    }
    if (right <= left || figure.width == 0) {
        return sheet;
    }
    const f32 margin = 0.03f * mario.width;
    const f32 scale = std::min(static_cast<f32>(bottom - top) / figure.height, (mario.width - 2.0f * margin) / figure.width);
    const s32 width = static_cast<s32>(figure.width * scale), height = static_cast<s32>(figure.height * scale);
    const s32 x0 = static_cast<s32>(std::min(std::max((left + right - width) * 0.5f, margin), mario.width - margin - width)), y0 = bottom - height;
    // (The figure is drawn bigger than any sheet needs it: each pixel is the average of a few.)
    const f32 step = 1.0f / scale;
    for (s32 y = 0; y < height; y++) {
        for (s32 x = 0; x < width; x++) {
            f32 sum[4] = {}, count = 0.0f;
            const s32 column = isMirrored ? width - 1 - x : x;
            for (f32 v = 0.25f; v < 1.0f; v += 0.5f) {
                for (f32 u = 0.25f; u < 1.0f; u += 0.5f) {
                    const u8* pixel = GetPixel(figure, static_cast<s32>((column + u) * step), static_cast<s32>((y + v) * step));
                    for (int c = 0; c < 3; c++) {
                        sum[c] += static_cast<f32>(pixel[c] * pixel[3]);
                    }
                    sum[3] += pixel[3];
                    count += 1.0f;
                }
            }
            if (sum[3] <= 0.0f || y0 + y < 0 || y0 + y >= mario.height || x0 + x < 0 || x0 + x >= mario.width) {
                continue;
            }
            u8* to = &sheet.pixels[(static_cast<size_t>(y0 + y) * mario.width + x0 + x) * 4];
            const f32 alpha = sum[3] / count / 255.0f;
            for (int c = 0; c < 3; c++) {
                const f32 colour = sum[c] / sum[3];
                to[c] = static_cast<u8>(isPaper ? colour * alpha + to[c] * (1.0f - alpha) : colour);
            }
            to[3] = isPaper ? 255 : static_cast<u8>(alpha * 255.0f);
        }
    }
    return sheet;
}

/**
 * The plane's pictures: `front` is the whole sheet from the front, `mario` the picture to be made as the game has it, whose
 * shape and shadows stay. The sheet has 512 pixels to a side. Its lower edge is folded up at 396, then its corners at the lines
 * that run from there to its edges at 141.
 */
Picture FoldSheet(const Picture& mario, const Picture& front, Fold fold) {
    const s32 End = mario.width - 1;
    const f32 size = mario.width / 512.0f;
    const s32 Bottom = static_cast<s32>(396 * size), Flap = static_cast<s32>(280 * size), Corner = static_cast<s32>(141 * size);
    Picture made = mario;
    // (What the back shows is the front seen through the paper.)
    const auto getBack = [&](s32 x, s32 y) { return GetPixel(front, End - x, y); };
    for (s32 y = 0; y < mario.height; y++) {
        for (s32 x = 0; x < mario.width; x++) {
            u8* to = &made.pixels[(static_cast<size_t>(y) * mario.width + x) * 4];
            const u8* from = GetPixel(front, x, y);
            if (fold == SEEN_THROUGH) {
                from = getBack(x, y);
            } else if (fold == BOTTOM_UP && y >= Flap) {
                from = GetPixel(front, x, 2 * Bottom - y);
            } else if (fold == CORNERS_UP && y >= Corner) {
                from = x < mario.width / 2 ? getBack(End - (y - Corner), x + Corner) : getBack(End - (End + Corner - y), End + Corner - x);
            }
            // The shadow along a fold runs across the whole sheet, so it is there at the edge too, where nothing is drawn.
            const u8* edge = GetPixel(mario, 1, y);
            const u8* ground = GetPixel(mario, 2, 2);
            const f32 light = edge[3] > 200 && ground[0] > 0 ? std::min(static_cast<f32>(edge[0]) / ground[0], 1.0f) : 1.0f;
            for (int c = 0; c < 3; c++) {
                to[c] = static_cast<u8>(from[c] * light);
            }
        }
    }
    return made;
}

// --- The files ---

/** A picture of Mario's that was or is to be changed. */
struct Page {
    std::string name;
    s32 number;     // in its file
    Bytes own;      // the game's, as it was loaded
    Packed packed;  // ours, when it is done
};
struct File {
    int who = 0;  // 0: Mario
    std::vector<Page> pages;
};
std::map<nn::gfx::ResTextureFile*, File> s_Files;  // on the game's own thread only

struct Job {
    nn::gfx::ResTextureFile* file;
    int who;
    std::vector<Page> pages;
    std::map<std::string, Figure> figures;  // by the recipe, with "back" before it from behind
    std::map<std::string, Packed> parts;
    std::atomic<bool> isDone{false};
};
std::vector<std::shared_ptr<Job>> s_Jobs;  // one for a file

std::string GetFigureName(const Sheet& sheet) { return std::string(sheet.isBack ? "back/" : "") + (sheet.recipe != nullptr ? sheet.recipe : ""); }

void Work(const std::shared_ptr<Job>& job) {
    std::map<std::string, Picture> textures, figures;
    for (auto& [name, packed] : job->parts) {
        Unpack(packed, &textures[name]);
    }
    for (const auto& [name, figure] : job->figures) {
        figures[name] = DrawFigure(figure, textures, 720);
    }
    std::map<std::string, Picture> sheets;
    for (Page& page : job->pages) {
        Picture mario;
        const Sheet* sheet = FindSheet(page.name);
        if (sheet == nullptr || !Unpack(page.packed, &mario)) {
            continue;
        }
        const Picture& figure = figures[GetFigureName(*sheet)];
        Picture made;
        if (sheet->fold == FLAT || sheet->fold == DARK) {
            // (Luigi has no back: he is turned round.)
            made = PutOnSheet(mario, figure, sheet->isBack && job->who == 1);
        } else {
            // The whole sheet first. Its picture is among the pages; the golden ones have their own ground.
            const bool isGold = page.name.size() > 5 && page.name.compare(page.name.size() - 5, 5, "_gold") == 0;
            const std::string wholeName = isGold ? "MAR_Plane_F1_gold" : "MAR_Plane_F1";
            for (Page& whole : job->pages) {
                Picture own;
                Packed before = whole.packed;
                before.bytes = whole.own;
                if (whole.name == wholeName && sheets.count(wholeName) == 0 && Unpack(before, &own)) {
                    sheets[wholeName] = PutOnSheet(own, figure, false);
                }
            }
            if (sheets.count(wholeName) == 0) {
                continue;
            }
            made = FoldSheet(mario, sheets[wholeName], sheet->fold);
        }
        if (sheet->fold == DARK) {
            for (size_t i = 0; i < made.pixels.size(); i++) {
                made.pixels[i] = i % 4 == 3 ? made.pixels[i] : static_cast<u8>(made.pixels[i] * 0.3f);
            }
        }
        Pack(std::move(made), page.packed);
    }
    job->isDone = true;
}

/**
 * Makes a texture anew from changed bytes. What draws with it knows it by its place among the descriptors, so it keeps that
 * (as features/wardrobe/live.cpp does).
 */
void PutBytes(nn::gfx::ResTexture* texture, const Bytes& bytes) {
    const TextureParts& parts = GetParts(texture);
    if (pce_IsTextureReplaced(texture) || bytes.size() != texture->GetDataSize()) {
        return;
    }
    memcpy(parts.levels[0], bytes.data(), bytes.size());
    gfx::Manager* manager = gfx::g_Manager;
    std::lock_guard<nn::os::Mutex> lock(manager->m_DescriptorMutex);
    const auto slot = manager->m_TextureViewSlots.find(texture->GetTextureView());
    if (slot == manager->m_TextureViewSlots.end()) {
        return;
    }
    const size_t PoolStart = 0x10;  // the memory of a file's pool begins behind the header of its block
    const ptrdiff_t offset = static_cast<ptrdiff_t>(parts.pool->offset) + (parts.levels[0] - parts.pool->memory) - PoolStart;
    texture->GetTexture()->Finalize(manager->getDevice());
    texture->GetTexture()->Initialize(manager->getDevice(), texture->GetTextureInfo(), parts.pool->pool, offset, texture->GetDataSize());
    manager->m_TexturePool.BeginUpdate();
    manager->m_TexturePool.SetTextureView(slot->second, texture->GetTextureView());
    manager->m_TexturePool.EndUpdate();
}

/** Whether the file still has these pictures: another one can have the same address later. */
bool Has(nn::gfx::ResTextureFile* file, const std::vector<Page>& pages, bool isOurs) {
    for (const Page& page : pages) {
        if (page.number >= file->GetTextureCount()) {
            return false;
        }
        const nn::gfx::ResTexture* texture = file->GetResTexture(page.number);
        const Bytes& bytes = isOurs ? page.packed.bytes : page.own;
        if (page.name != texture->GetName() || bytes.size() != texture->GetDataSize() || memcmp(bytes.data(), GetParts(texture).levels[0], bytes.size()) != 0) {
            return false;
        }
    }
    return true;
}

/** A model's pictures: its own texture file's, or those in its file. */
nn::gfx::ResTextureFile* GetTextures(gfx::models::DefaultObj* obj) {
    if (obj->m_TextureFiles[0] != nullptr) {
        return obj->m_TextureFiles[0];
    }
    const std::string archive = std::string(obj->m_G3dFile->GetName()) + ".bntx";
    const nn::g3d::ResDic* files = obj->m_G3dFile->GetExternalFileDic();
    const s32 index = files != nullptr ? files->FindIndex(archive.c_str()) : -1;
    nn::g3d::ResExternalFile* file = index >= 0 ? obj->m_G3dFile->GetExternalFile(index) : nullptr;
    return file != nullptr ? nn::gfx::ResTextureFile::ResCast(file->pData) : nullptr;
}

/** Puts the pictures of a finished job in, if the file is still the one they were made for. */
void Finish(const std::shared_ptr<Job>& job) {
    bool isThere = false;
    if (wld::fld::player::Player* player = features::GetPlayer()) {
        player->forEachModelLoads([&](wld::chr::ModelCtrl& loads) {
            if (loads.m_Model.get() == nullptr) {
                return;
            }
            for (const auto& unit : loads.m_Model->m_Objs) {
                isThere = isThere || (unit != nullptr && unit->obj != nullptr && GetTextures(unit->obj) == job->file);
            }
        });
    }
    if (isThere && Has(job->file, job->pages, false)) {
        for (const Page& page : job->pages) {
            PutBytes(job->file->GetResTexture(page.number), page.packed.bytes);
        }
        File& file = s_Files[job->file];
        file.who = job->who;
        file.pages = std::move(job->pages);
    }
}

void Look() {
    for (size_t i = 0; i < s_Jobs.size(); i++) {
        if (s_Jobs[i]->isDone) {
            const std::shared_ptr<Job> job = s_Jobs[i];
            s_Jobs.erase(s_Jobs.begin() + static_cast<ptrdiff_t>(i));
            Finish(job);
            return;  // (one a frame, so that no frame takes long)
        }
    }
    static int s_Frame = 0;
    wld::fld::player::Player* player = ++s_Frame % FRAMES_BETWEEN == 0 ? features::GetPlayer() : nullptr;
    if (player == nullptr) {
        return;
    }
    const int who = features::IsReady("play_as") && portPlayAs() <= 3 ? portPlayAs() : 0;
    std::vector<gfx::models::DefaultObj*> objs;
    player->forEachModelLoads([&](wld::chr::ModelCtrl& loads) {
        if (loads.m_Model.get() == nullptr) {
            return;
        }
        for (const auto& unit : loads.m_Model->m_Objs) {
            if (unit != nullptr && unit->obj != nullptr) {
                objs.push_back(unit->obj);
            }
        }
    });
    const auto find = [&](const char* name) {
        const auto found = std::find_if(objs.begin(), objs.end(), [&](gfx::models::DefaultObj* obj) {
            return name != nullptr && strcmp(obj->m_G3dFile->GetName(), name) == 0;
        });
        return found != objs.end() ? *found : nullptr;
    };
    gfx::models::DefaultObj* front = who > 0 ? find(kFronts[who - 1]) : nullptr;
    gfx::models::DefaultObj* back = who > 0 ? find(kBacks[who - 1]) : nullptr;
    for (gfx::models::DefaultObj* obj : objs) {
        const char* name = obj->m_G3dFile->GetName();
        if (std::none_of(std::begin(kFiles), std::end(kFiles), [&](const char* file) { return strcmp(file, name) == 0; })) {
            continue;
        }
        nn::gfx::ResTextureFile* textures = GetTextures(obj);
        if (textures == nullptr) {
            continue;
        }
        if (std::any_of(s_Jobs.begin(), s_Jobs.end(), [&](const std::shared_ptr<Job>& job) { return job->file == textures; })) {
            continue;
        }
        File& file = s_Files[textures];
        if (file.who != 0 && !Has(textures, file.pages, true)) {
            file = File();
        }
        if (file.who == who || (who != 0 && front == nullptr)) {
            continue;
        }
        if (file.who != 0) {
            for (const Page& page : file.pages) {
                PutBytes(textures->GetResTexture(page.number), page.own);
            }
            file = File();
            continue;  // the new ones at the next look
        }
        std::shared_ptr<Job> job(new Job);
        job->file = textures;
        job->who = who;
        for (int i = 0; i < textures->GetTextureCount(); i++) {
            const nn::gfx::ResTexture* texture = textures->GetResTexture(i);
            const Sheet* sheet = FindSheet(texture->GetName());
            if (sheet == nullptr) {
                continue;
            }
            Page page = {texture->GetName(), i, {}, Copy(texture)};
            page.own = page.packed.bytes;
            job->pages.push_back(std::move(page));
            const bool isBack = sheet->isBack && back != nullptr;
            gfx::models::DefaultObj* from = isBack ? back : front;
            // (Luigi has a leap of his own with a hand at his cap, which is Mario's pose there.)
            const bool isLeap = who == 1 && sheet->recipe == JUMP;
            job->figures.emplace(GetFigureName(*sheet), MakeFigure(from, isBack ? kBacks[who - 1] : kFronts[who - 1], isLeap ? nullptr : sheet->recipe,
                                                                   isLeap ? "N_JumpB1" : "N_StopA1"));
            nn::gfx::ResTextureFile* parts = GetTextures(from);
            for (int j = 0; parts != nullptr && j < parts->GetTextureCount(); j++) {
                if (job->parts.count(parts->GetResTexture(j)->GetName()) == 0) {
                    job->parts.emplace(parts->GetResTexture(j)->GetName(), Copy(parts->GetResTexture(j)));
                }
            }
        }
        if (job->pages.empty()) {
            file.who = who;  // nothing to do in it
            continue;
        }
        s_Jobs.push_back(job);
        std::thread(Work, job).detach();
    }
}

features::EachFrame s_EachFrame(Look);

}  // namespace
}  // namespace play_as_anims
}  // namespace pce

f32 pce_GetSheetSize(const char* file) {
    const f32 BOWSERS = 1.8f;  // (he is about 7.5 wide, and Mario's sheet 5)
    return file != nullptr && strncmp(file, "KPA", 3) == 0 && pce::features::IsReady("play_as") && portPlayAs() == PORT_PLAY_AS_BOWSER ? BOWSERS : 1.0f;
}
