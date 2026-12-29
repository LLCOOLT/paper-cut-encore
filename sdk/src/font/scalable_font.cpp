// nn::font::ScalableFont and TextureCache: fonts drawn from their outlines into a texture that all share.
//
// The game only registers the characters of one name in advance, so a character is drawn when a text first asks for it.

#include <math.h>
#include <string.h>

#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

#include "internal.h"
#include "nn/gfx/gfx_CommandBuffer.h"
#include "nn/gfx/gfx_Nvn.h"
#include "nn/gfx/gfx_State.h"
#include "stb/stb_truetype.h"

namespace pce {
namespace font {
namespace {

uint32_t ReadBig32(const uint8_t* data) {
    return uint32_t(data[0]) << 24 | uint32_t(data[1]) << 16 | uint32_t(data[2]) << 8 | data[3];
}
uint32_t ReadBig16(const uint8_t* data) { return uint32_t(data[0]) << 8 | data[1]; }

const uint32_t TAG_CFF = 0x4f54544f;  // 'OTTO'
const uint32_t TAG_TRUETYPE = 0x00010000;
const uint32_t TAG_TRUE = 0x74727565;  // 'true'
const uint32_t FONT_TAGS[] = {TAG_CFF, TAG_TRUETYPE, TAG_TRUE};

const size_t DIRECTORY_SIZE = 12;
const size_t DIRECTORY_ENTRY_SIZE = 16;

/** The entry of a table in the font's directory. */
const uint8_t* FindTable(const uint8_t* data, const char* tag) {
    uint32_t count = ReadBig16(data + 4);
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t* entry = data + DIRECTORY_SIZE + i * DIRECTORY_ENTRY_SIZE;
        if (memcmp(entry, tag, 4) == 0) {
            return entry;
        }
    }
    return nullptr;
}

int Round(float value) { return static_cast<int>(floorf(value + 0.5f)); }

}  // namespace

size_t FindOutlineFont(const uint8_t* data, size_t size, size_t* offset, uint32_t* mask) {
    // What the changed files have before the font: a mark and the font's size.
    const size_t prefix = 8;
    if (data == nullptr || size < DIRECTORY_SIZE + prefix) {
        return 0;
    }
    for (uint32_t tag : FONT_TAGS) {
        if (ReadBig32(data) == tag) {
            *offset = 0;
            *mask = 0;
            return size;
        }
    }
    for (uint32_t tag : FONT_TAGS) {
        uint32_t candidate = ReadBig32(data + prefix) ^ tag;
        uint32_t length = ReadBig32(data + 4) ^ candidate;
        // The memory may be a little larger than the file.
        if (length <= size - prefix && size - prefix - length < 0x1000) {
            *offset = prefix;
            *mask = candidate;
            return length;
        }
    }
    return 0;
}

bool IsFontIntact(const uint8_t* data, size_t size) {
    if (size < DIRECTORY_SIZE) {
        return false;
    }
    uint32_t count = ReadBig16(data + 4);
    if (DIRECTORY_SIZE + count * DIRECTORY_ENTRY_SIZE > size) {
        return false;
    }
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t* entry = data + DIRECTORY_SIZE + i * DIRECTORY_ENTRY_SIZE;
        uint32_t offset = ReadBig32(entry + 8);
        uint32_t length = ReadBig32(entry + 12);
        if (offset > size || length > size - offset) {
            return false;
        }
        // The Korean font has wrong sums for these two. "name" is not used, and "head" is looked at below.
        if (memcmp(entry, "name", 4) == 0 || memcmp(entry, "head", 4) == 0) {
            continue;
        }
        const uint8_t* table = data + offset;
        uint32_t sum = 0;
        uint32_t words = length / 4;
        for (uint32_t n = 0; n < words; n++) {
            sum += ReadBig32(table + n * size_t(4));
        }
        if (length % 4 != 0) {
            uint8_t rest[4] = {};
            memcpy(rest, table + words * size_t(4), length % 4);
            sum += ReadBig32(rest);
        }
        if (sum != ReadBig32(entry + 4)) {
            return false;
        }
    }
    const uint8_t* head = FindTable(data, "head");
    const uint8_t* hhea = FindTable(data, "hhea");
    const uint8_t* maxp = FindTable(data, "maxp");
    if (head == nullptr || ReadBig32(head + 12) < 54 || hhea == nullptr || ReadBig32(hhea + 12) < 36 ||
        maxp == nullptr || ReadBig32(maxp + 12) < 6 || FindTable(data, "hmtx") == nullptr ||
        FindTable(data, "cmap") == nullptr) {
        return false;
    }
    const uint8_t* headData = data + ReadBig32(head + 8);
    uint32_t unitsPerEm = ReadBig16(headData + 18);
    uint32_t indexFormat = ReadBig16(headData + 50);
    if (ReadBig32(headData + 12) != 0x5f0f3cf5 || unitsPerEm < 16 || unitsPerEm > 16384 || indexFormat > 1) {
        return false;
    }
    if (const uint8_t* loca = FindTable(data, "loca")) {
        uint32_t glyphCount = ReadBig16(data + ReadBig32(maxp + 8) + 4);
        return ReadBig32(loca + 12) >= (glyphCount + 1) * (indexFormat == 0 ? 2 : 4);
    }
    return FindTable(data, "CFF ") != nullptr;
}

/** What is behind a nn::font::TextureCache, whose memory only holds a pointer to it. */
class GlyphCache {
public:
    typedef nn::gfx::TDevice<nn::gfx::DefaultApi> Device;
    typedef nn::font::TextureCache::InitArg InitArg;

    struct Entry {
        int left = 0;
        int top = 0;  // from the baseline, down
        int width = 0;
        int height = 0;
        int advance = 0;
        int x = 0;
        int y = 0;
        int layer = 0;
        std::vector<uint8_t> pixels;  // until it is in the texture, with a border of one empty pixel
    };

    bool Initialize(Device* device, const InitArg& arg, void* memoryPool, ptrdiff_t offset, size_t size);
    void Finalize(Device* device, void (*free)(void*, void*), void* userData);

    bool HasGlyph(uint32_t face, uint32_t code) const;
    /** The character, drawn and in the texture. Null when the font does not have it or the texture is full. */
    const Entry* Get(uint32_t face, uint32_t size, uint32_t code);
    /** The width of a character without drawing it. */
    int GetAdvance(uint32_t face, uint32_t size, uint32_t code) const;
    int GetKerning(uint32_t face, uint32_t size, uint32_t first, uint32_t second) const;
    Metrics GetMetrics(uint32_t face, uint32_t size) const;

    int Register(const char* text, int length, uint32_t face, uint32_t size);
    void DrawRegistered();
    void Upload();

    nn::gfx::TextureView view;
    TextureObject texture;

    // One layer has room for some 350 characters of the size the game uses.
    static const int WIDTH = 1024;
    static const int HEIGHT = 1024;
    static const int LAYERS = 4;

private:
    struct Face {
        stbtt_fontinfo info = {};
        void* memory = nullptr;
        float unitsPerEm = 1.0f;
        int ascent = 0;
        int descent = 0;  // below the baseline, positive
        int maxAdvance = 0;
    };
    struct Request {
        uint32_t face;
        uint32_t size;
        uint32_t code;
    };

    static uint64_t Key(uint32_t face, uint32_t size, uint32_t code) {
        return uint64_t(face & 0xffff) << 48 | uint64_t(size & 0xffff) << 32 | code;
    }
    bool AddFace(const InitArg& arg, int index);
    int FindOutline(uint32_t face, uint32_t code) const;
    float GetScale(uint32_t face, uint32_t size) const { return static_cast<float>(size) / m_Faces[face].unitsPerEm; }
    Entry* Draw(uint32_t face, uint32_t size, uint32_t code);
    bool Place(Entry* entry);
    void Upload(Entry* entry);

    // Texts are written on several threads.
    std::mutex m_Mutex;
    std::vector<Face> m_Faces;
    std::unordered_map<uint64_t, Entry> m_Entries;  // an entry stays where it is when others are added
    std::vector<Request> m_Requests;
    std::vector<Entry*> m_Waiting;

    // The next free place: rows of characters, from the top.
    int m_X = 0;
    int m_Y = 0;
    int m_RowHeight = 0;
    int m_Layer = 0;

    nn::gfx::Texture m_Texture;
    nn::gfx::TMemoryPool<nn::gfx::DefaultApi> m_Pool;
    void* m_PoolMemory = nullptr;
    bool m_HasTexture = false;
};

bool GlyphCache::AddFace(const InitArg& arg, int index) {
    const uint8_t* data = static_cast<const uint8_t*>(arg.fontData[index]);
    size_t offset;
    uint32_t mask;
    size_t size = FindOutlineFont(data, arg.fontDataSize[index], &offset, &mask);
    if (size == 0) {
        return false;
    }
    // A copy, since the game may use the file's memory for something else, and the changed fonts have to be restored.
    Face face;
    uint8_t* font = static_cast<uint8_t*>(arg.allocate(size, 16, nullptr));
    if (font == nullptr) {
        return false;
    }
    face.memory = font;
    memcpy(font, data + offset, size);
    if (mask != 0) {
        const uint8_t bytes[4] = {uint8_t(mask >> 24), uint8_t(mask >> 16), uint8_t(mask >> 8), uint8_t(mask)};
        for (size_t i = 0; i < size; i++) {
            font[i] ^= bytes[i & 3];
        }
    }
    // stb_truetype trusts the font it is given, so a damaged one has to be found before. Its memory is freed with
    // the others'.
    bool good = IsFontIntact(font, size) && stbtt_InitFont(&face.info, font, 0) != 0;
    if (good) {
        const uint8_t* head = font + ReadBig32(FindTable(font, "head") + 8);
        const uint8_t* hhea = font + ReadBig32(FindTable(font, "hhea") + 8);
        face.unitsPerEm = static_cast<float>(ReadBig16(head + 18));
        face.ascent = static_cast<int16_t>(ReadBig16(hhea + 4));
        face.descent = -static_cast<int16_t>(ReadBig16(hhea + 6));
        face.maxAdvance = ReadBig16(hhea + 10);
    }
    if (!good) {
        face.info = {};
        face.unitsPerEm = 1.0f;
    }
    m_Faces.push_back(face);
    return good;
}

bool GlyphCache::Initialize(Device* device, const InitArg& arg, void* memoryPool, ptrdiff_t offset, size_t size) {
    bool good = false;
    const int maxFaces = static_cast<int>(sizeof(arg.fontData) / sizeof(arg.fontData[0]));
    for (int i = 0; i < maxFaces && arg.fontData[i] != nullptr; i++) {
        good |= AddFace(arg, i);
    }

    nn::gfx::TextureInfo info = {};
    info.SetDefault();
    info.SetImageStorageDimension(nn::gfx::ImageStorageDimension_2d);
    info.SetImageFormat(nn::gfx::ImageFormat_R8_Unorm);
    info.SetGpuAccessFlags(nn::gfx::GpuAccess_Texture);
    info.SetWidth(WIDTH);
    info.SetHeight(HEIGHT);
    info.SetDepth(1);
    info.SetArrayLength(LAYERS);
    info.SetMipCount(1);

    nn::gfx::TMemoryPool<nn::gfx::DefaultApi>* pool =
        static_cast<nn::gfx::TMemoryPool<nn::gfx::DefaultApi>*>(memoryPool);
    if (pool == nullptr) {
        nn::gfx::MemoryPoolInfo poolInfo = {};
        poolInfo.SetDefault();
        poolInfo.SetMemoryPoolProperty(nn::gfx::MemoryPoolProperty_CpuUncached |
                                       nn::gfx::MemoryPoolProperty_GpuCached);
        size_t granularity = m_Pool.GetPoolMemorySizeGranularity(device, poolInfo);
        size_t alignment = m_Pool.GetPoolMemoryAlignment(device, poolInfo);
        alignment = std::max(alignment, nn::gfx::Texture::CalculateMipDataAlignment(device, info));
        size = nn::gfx::Texture::CalculateMipDataSize(device, info);
        size_t poolSize = granularity > 1 ? (size + granularity - 1) / granularity * granularity : size;
        m_PoolMemory = arg.allocate(poolSize, alignment, nullptr);
        if (m_PoolMemory == nullptr) {
            return false;
        }
        memset(m_PoolMemory, 0, poolSize);
        poolInfo.SetPoolMemory(m_PoolMemory, poolSize);
        m_Pool.Initialize(device, poolInfo);
        pool = &m_Pool;
        offset = 0;
    }
    m_Texture.Initialize(device, info, pool, offset, size);

    // The same view as the bitmap fonts' textures have: white, with the picture as alpha, and always an array.
    nn::gfx::TextureViewInfo viewInfo = {};
    viewInfo.SetDefault();
    viewInfo.SetImageDimension(nn::gfx::ImageDimension_2dArray);
    viewInfo.SetImageFormat(nn::gfx::ImageFormat_R8_Unorm);
    const nn::gfx::ChannelMapping one = static_cast<nn::gfx::ChannelMapping>(1);
    const nn::gfx::ChannelMapping red = static_cast<nn::gfx::ChannelMapping>(2);
    viewInfo.SetChannelMapping(one, one, one, red);
    viewInfo.SetTexturePtr(&m_Texture);
    viewInfo.EditSubresourceRange().EditArrayRange().SetArrayLength(LAYERS);
    viewInfo.EditSubresourceRange().EditMipRange().SetMipCount(1);
    view.Initialize(device, viewInfo);
    m_HasTexture = true;
    return good;
}

void GlyphCache::Finalize(Device* device, void (*free)(void*, void*), void* userData) {
    if (m_HasTexture) {
        view.Finalize(device);
        m_Texture.Finalize(device);
        m_HasTexture = false;
    }
    if (m_PoolMemory != nullptr) {
        m_Pool.Finalize(device);
        free(m_PoolMemory, userData);
        m_PoolMemory = nullptr;
    }
    for (Face& face : m_Faces) {
        free(face.memory, userData);
    }
    m_Faces.clear();
}

int GlyphCache::FindOutline(uint32_t face, uint32_t code) const {
    // Control codes have outlines in some fonts. The private characters are the button pictures of the bitmap font
    // that the game pairs with this one; the Korean font has others in their place.
    bool isPrivate = code >= 0xe000 && code < 0xf900;
    if (face >= m_Faces.size() || m_Faces[face].info.data == nullptr || code < ' ' || isPrivate) {
        return 0;
    }
    return stbtt_FindGlyphIndex(&m_Faces[face].info, static_cast<int>(code));
}

bool GlyphCache::HasGlyph(uint32_t face, uint32_t code) const { return FindOutline(face, code) != 0; }

int GlyphCache::GetAdvance(uint32_t face, uint32_t size, uint32_t code) const {
    int outline = FindOutline(face, code);
    if (outline == 0) {
        return 0;
    }
    int advance;
    int bearing;
    stbtt_GetGlyphHMetrics(&m_Faces[face].info, outline, &advance, &bearing);
    return Round(static_cast<float>(advance) * GetScale(face, size));
}

int GlyphCache::GetKerning(uint32_t face, uint32_t size, uint32_t first, uint32_t second) const {
    int left = FindOutline(face, first);
    int right = FindOutline(face, second);
    if (left == 0 || right == 0) {
        return 0;
    }
    return Round(static_cast<float>(stbtt_GetGlyphKernAdvance(&m_Faces[face].info, left, right)) *
                 GetScale(face, size));
}

Metrics GlyphCache::GetMetrics(uint32_t face, uint32_t size) const {
    Metrics metrics;
    if (face < m_Faces.size()) {
        // The size is that of the em square: the game's bitmap fonts, which it made from the same outlines, have the
        // same widths at 50, the size it asks for. The line gap is left out, since two of the fonts give a whole em.
        const Face& data = m_Faces[face];
        float scale = GetScale(face, size);
        metrics.ascent = Round(static_cast<float>(data.ascent) * scale);
        metrics.height = metrics.ascent + Round(static_cast<float>(data.descent) * scale);
        metrics.width = static_cast<int>(size);
        metrics.lineFeed = metrics.height;
        metrics.maxCharWidth = Round(static_cast<float>(data.maxAdvance) * scale);
        metrics.baseline = metrics.ascent;
    }
    return metrics;
}

GlyphCache::Entry* GlyphCache::Draw(uint32_t face, uint32_t size, uint32_t code) {
    auto known = m_Entries.find(Key(face, size, code));
    if (known != m_Entries.end()) {
        return &known->second;
    }
    int outline = FindOutline(face, code);
    if (outline == 0) {
        return nullptr;
    }
    Entry& entry = m_Entries[Key(face, size, code)];
    const stbtt_fontinfo& info = m_Faces[face].info;
    float scale = GetScale(face, size);
    entry.advance = GetAdvance(face, size, code);
    int x0, y0, x1, y1;
    stbtt_GetGlyphBitmapBox(&info, outline, scale, scale, &x0, &y0, &x1, &y1);
    entry.left = x0;
    entry.top = y0;
    entry.width = x1 - x0;
    entry.height = y1 - y0;
    if (entry.width <= 0 || entry.height <= 0 || entry.width + 2 > WIDTH || entry.height + 2 > HEIGHT) {
        entry.width = entry.height = 0;
        return &entry;
    }
    if (!Place(&entry)) {
        m_Entries.erase(Key(face, size, code));
        return nullptr;
    }
    int stride = entry.width + 2;
    entry.pixels.assign(size_t(stride) * (entry.height + 2), 0);
    stbtt_MakeGlyphBitmap(&info, entry.pixels.data() + stride + 1, entry.width, entry.height, stride, scale, scale,
                          outline);
    m_Waiting.push_back(&entry);
    return &entry;
}

/** Finds room for the character and its border. */
bool GlyphCache::Place(Entry* entry) {
    int width = entry->width + 2;
    int height = entry->height + 2;
    int x = m_X, y = m_Y, row = m_RowHeight, layer = m_Layer;
    if (x + width > WIDTH) {
        x = 0;
        y += row;
        row = 0;
    }
    if (y + height > HEIGHT) {
        x = y = row = 0;
        layer++;
    }
    if (layer >= LAYERS) {
        return false;
    }
    entry->x = x + 1;
    entry->y = y + 1;
    entry->layer = layer;
    m_X = x + width;
    m_Y = y;
    m_RowHeight = std::max(row, height);
    m_Layer = layer;
    return true;
}

void GlyphCache::Upload(Entry* entry) {
    // Upside down, as the sheets of the bitmap fonts: the writer treats both alike.
    int stride = entry->width + 2;
    int rows = entry->height + 2;
    std::vector<uint8_t> flipped;
    flipped.reserve(entry->pixels.size());
    for (int row = rows - 1; row >= 0; row--) {
        flipped.insert(flipped.end(), entry->pixels.begin() + row * stride, entry->pixels.begin() + (row + 1) * stride);
    }
    // Only places nothing was drawn from yet are written, so the GPU may be using the texture meanwhile.
    NVNcopyRegion region = {entry->x - 1, HEIGHT - (entry->y - 1) - rows, entry->layer, stride, rows, 1};
    const NVNtexture* texture = m_Texture.ToData()->pNvnTexture;
    nvnTextureWriteTexels(texture, nullptr, &region, flipped.data());
    nvnTextureFlushTexels(texture, nullptr, &region);
    std::vector<uint8_t>().swap(entry->pixels);
}

const GlyphCache::Entry* GlyphCache::Get(uint32_t face, uint32_t size, uint32_t code) {
    std::lock_guard<std::mutex> lock(m_Mutex);
    Entry* entry = Draw(face, size, code);
    for (Entry* waiting : m_Waiting) {
        Upload(waiting);
    }
    m_Waiting.clear();
    return entry;
}

int GlyphCache::Register(const char* text, int length, uint32_t face, uint32_t size) {
    if (text == nullptr) {
        return 0;
    }
    std::lock_guard<std::mutex> lock(m_Mutex);
    const char* end = length < 0 ? text + strlen(text) : text + length;
    nn::font::CharStrmReader reader = MakeUtf8Reader();
    reader.Set(text);
    int count = 0;
    while (reader.GetCurrentPos() < end) {
        uint32_t code = reader.Next();
        if (code == 0) {
            break;
        }
        if (m_Entries.count(Key(face, size, code)) == 0 && FindOutline(face, code) != 0) {
            m_Requests.push_back({face, size, code});
            count++;
        }
    }
    return count;
}

void GlyphCache::DrawRegistered() {
    std::lock_guard<std::mutex> lock(m_Mutex);
    for (const Request& request : m_Requests) {
        Draw(request.face, request.size, request.code);
    }
    m_Requests.clear();
}

void GlyphCache::Upload() {
    std::lock_guard<std::mutex> lock(m_Mutex);
    for (Entry* entry : m_Waiting) {
        Upload(entry);
    }
    m_Waiting.clear();
}

namespace {

GlyphCache*& Cache(nn::font::TextureCache* cache) { return *reinterpret_cast<GlyphCache**>(cache->pad_0000); }

/**
 * nn::font::ScalableFont's memory. The game's header gives the class 8 bytes and declares the rest as members of
 * font::ScalableFontFile that follow it, which reads some of them.
 */
struct ScalableFontData {
    FontHead head;
    nn::font::TextureCache* cache;  // 0x10
    uint32_t face;                  // 0x18
    uint32_t reserved1c[2];
    int32_t baseline;               // 0x24: written by the game only
    uint32_t alternateChar;         // 0x28
    uint32_t hasAlternateChar;      // 0x2c
    bool noPlot;                    // 0x30
    uint8_t reserved31;
    uint16_t size;                  // 0x32: the header calls it a lock group; it is passed back to the cache
    uint32_t reserved34;
};
static_assert(sizeof(ScalableFontData) == 0x38);

constexpr size_t MemberOffset(size_t member) { return member - offsetof(::font::ScalableFontFile, m_Font); }
static_assert(MemberOffset(offsetof(::font::ScalableFontFile, m_GlyphCache)) == offsetof(ScalableFontData, cache));
static_assert(MemberOffset(offsetof(::font::ScalableFontFile, m_FontFace)) == offsetof(ScalableFontData, face));
static_assert(MemberOffset(offsetof(::font::ScalableFontFile, m_NoPlot)) == offsetof(ScalableFontData, noPlot));
static_assert(MemberOffset(offsetof(::font::ScalableFontFile, m_LockGroup)) == offsetof(ScalableFontData, size));
static_assert(MemberOffset(offsetof(::font::ScalableFontFile, m_Text)) == sizeof(ScalableFontData));

const ScalableFontData& Data(const nn::font::Font* font) { return *reinterpret_cast<const ScalableFontData*>(font); }
ScalableFontData& Data(nn::font::Font* font) { return *reinterpret_cast<ScalableFontData*>(font); }

GlyphCache* CacheOf(const ScalableFontData& data) { return data.cache != nullptr ? Cache(data.cache) : nullptr; }

/** The character to show for `code`. */
uint32_t Resolve(const ScalableFontData& data, uint32_t code) {
    GlyphCache* cache = CacheOf(data);
    return data.hasAlternateChar && cache != nullptr && !cache->HasGlyph(data.face, code) ? data.alternateChar : code;
}

}  // namespace

namespace scalable {

Metrics GetMetrics(const nn::font::Font* font) {
    const ScalableFontData& data = Data(font);
    GlyphCache* cache = CacheOf(data);
    return cache != nullptr ? cache->GetMetrics(data.face, data.size) : Metrics();
}

bool HasGlyph(const nn::font::Font* font, uint32_t code) {
    const ScalableFontData& data = Data(font);
    GlyphCache* cache = CacheOf(data);
    return cache != nullptr && cache->HasGlyph(data.face, code);
}

bool GetGlyph(const nn::font::Font* font, Glyph* glyph, uint32_t code) {
    const ScalableFontData& data = Data(font);
    GlyphCache* cache = CacheOf(data);
    const GlyphCache::Entry* entry =
        cache != nullptr ? cache->Get(data.face, data.size, Resolve(data, code)) : nullptr;
    if (entry == nullptr) {
        SetNoGlyph(glyph);
        return false;
    }
    *glyph = Glyph();
    glyph->left = static_cast<int16_t>(entry->left);
    glyph->glyphWidth = static_cast<uint16_t>(entry->width);
    glyph->charWidth = static_cast<uint16_t>(entry->advance);
    glyph->widthsPad = static_cast<uint16_t>(entry->width);
    glyph->cellWidth = static_cast<uint16_t>(entry->height);
    glyph->cellHeight = static_cast<uint16_t>(entry->height);
    glyph->texWidth = GlyphCache::WIDTH;
    glyph->texHeight = GlyphCache::HEIGHT;
    glyph->cellX = static_cast<uint16_t>(entry->x);
    glyph->cellY = static_cast<uint16_t>(entry->y);
    glyph->sheetIndex = static_cast<uint8_t>(entry->layer);
    glyph->pTextureObject = &cache->texture;
    // The writer goes up by the font's baseline and this.
    glyph->baselinePos = static_cast<int16_t>(-entry->top - cache->GetMetrics(data.face, data.size).baseline);
    return true;
}

int GetCharWidth(const nn::font::Font* font, uint32_t code) {
    const ScalableFontData& data = Data(font);
    GlyphCache* cache = CacheOf(data);
    return cache != nullptr ? cache->GetAdvance(data.face, data.size, Resolve(data, code)) : 0;
}

int GetKerning(const nn::font::Font* font, uint32_t first, uint32_t second) {
    const ScalableFontData& data = Data(font);
    GlyphCache* cache = CacheOf(data);
    return cache != nullptr ? cache->GetKerning(data.face, data.size, first, second) : 0;
}

void SetAlternateChar(nn::font::Font* font, uint32_t code) {
    Data(font).alternateChar = code;
    Data(font).hasAlternateChar = 1;
}

}  // namespace scalable
}  // namespace font
}  // namespace pce

namespace nn {
namespace font {

using namespace pce::font;

void TextureCache::InitArg::SetDefault() { memset(this, 0, sizeof(*this)); }

TextureCache::TextureCache() { Cache(this) = nullptr; }
TextureCache::~TextureCache() { delete Cache(this); }

bool TextureCache::Initialize(gfx::TDevice<gfx::DefaultApi>* device, const InitArg* arg, void* memoryPool,
                              ptrdiff_t offset, size_t size) {
    if (Cache(this) != nullptr || arg->allocate == nullptr) {
        return false;
    }
    Cache(this) = new GlyphCache();
    return Cache(this)->Initialize(device, *arg, memoryPool, offset, size);
}

void TextureCache::Finalize(gfx::TDevice<gfx::DefaultApi>* device, void (*free)(void* ptr, void* userData),
                            void* userData) {
    if (GlyphCache* cache = Cache(this)) {
        cache->Finalize(device, free, userData);
        delete cache;
        Cache(this) = nullptr;
    }
}

void TextureCache::RegisterTextureViewToDescriptorPool(RegisterTextureViewSlot callback, void* userData) {
    if (GlyphCache* cache = Cache(this)) {
        callback(&cache->texture.slot, cache->view, userData);
    }
}

void TextureCache::UnregisterTextureViewFromDescriptorPool(UnregisterTextureViewSlot callback, void* userData) {
    GlyphCache* cache = Cache(this);
    if (cache != nullptr && cache->texture.slot.IsValid()) {
        callback(&cache->texture.slot, cache->view, userData);
        cache->texture.slot = gfx::DescriptorSlot();
    }
}

// The header's names for the last parameters are guesses: the fourth is where ScalableFont keeps its size.
s32 TextureCache::RegisterGlyphsWithLength(const char* text, s32 length, u32 fontFace, u16 fontSize, u32, bool noPlot) {
    GlyphCache* cache = Cache(this);
    return cache != nullptr && !noPlot ? cache->Register(text, length, fontFace, fontSize) : 0;
}

void TextureCache::UpdateTextureCache() {
    if (GlyphCache* cache = Cache(this)) {
        cache->DrawRegistered();
    }
}

void TextureCache::CompleteTextureCache() {
    if (GlyphCache* cache = Cache(this)) {
        cache->Upload();
    }
}

void ScalableFont::InitializeArg::SetDefault() {
    textureCache = nullptr;
    fontSize = 40;
    memset(pad_0c, 0, sizeof(pad_0c));
}

// The constructor runs before anything else is known, so it only fills the memory the header gives the class and
// what follows up to the text of font::ScalableFontFile.
ScalableFont::ScalableFont() {
    ScalableFontData& data = Data(this);
    data.head.kerning = 1;
    data.head.kind = KIND_SCALABLE;
    data.cache = nullptr;
    data.face = 0;
    data.baseline = 0;
    data.alternateChar = 0;
    data.hasAlternateChar = 0;
    data.noPlot = false;
    data.size = 0;
}

ScalableFont::~ScalableFont() {}

void ScalableFont::Initialize(const InitializeArg& arg) {
    Data(this).cache = arg.textureCache;
    Data(this).size = static_cast<uint16_t>(arg.fontSize);
}

}  // namespace font
}  // namespace nn
