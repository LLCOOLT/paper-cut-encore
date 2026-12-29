// nn::font::ResFont: the fonts in .bffnt files (version 4.1), whose characters are pictures in a texture file (BNTX)
// inside the font file. The layout follows the public descriptions of the format, checked against the files.

#include <string.h>

#include <algorithm>
#include <memory>
#include <utility>
#include <vector>

#include "internal.h"

namespace pce {
namespace font {

struct BitmapFile {
    struct Widths {
        int8_t left;
        uint8_t glyph;
        uint8_t advance;
    };
    struct CharMapping {
        uint32_t code;
        uint16_t glyph;
    };
    struct Kern {
        uint32_t first;
        uint32_t second;
        int16_t amount;
    };
    struct Range {
        uint32_t first;
        uint32_t last;
    };

    const uint8_t* info;  // the information block's contents
    int width, height, ascent, lineFeed;
    uint16_t alternateGlyph;
    int cellWidth, cellHeight, maxCharWidth, baseline;
    int cellsPerRow, cellsPerColumn;
    int sheetCount, sheetWidth, sheetHeight, sheetFormat;
    const uint8_t* textures;
    std::vector<Widths> widths;     // by glyph
    std::vector<CharMapping> map;   // sorted by code
    std::vector<Kern> kerning;      // sorted by both codes
    std::vector<Range> ranges;      // the characters to show; empty: all
};

namespace {

template <class T>
T Read(const uint8_t* data) {
    T value;
    memcpy(&value, data, sizeof(T));
    return value;
}

/** Part of a file, read with checks: a read outside gives 0 and is remembered. */
class Reader {
public:
    Reader(const uint8_t* data, size_t size) : m_Data(data), m_Size(size) {}

    template <class T>
    T Get(size_t offset) {
        if (!Has(offset, sizeof(T))) {
            m_Failed = true;
            return T();
        }
        return Read<T>(m_Data + offset);
    }
    bool Has(size_t offset, size_t size) const { return offset <= m_Size && size <= m_Size - offset; }
    bool HasFailed() const { return m_Failed; }

private:
    const uint8_t* m_Data;
    size_t m_Size;
    bool m_Failed = false;
};

/** Whether the texture file looks right as far as the graphics layer will read it. */
bool CheckTextures(const uint8_t* data, size_t size, int sheetCount, int width, int height) {
    Reader reader(data, size);
    if (!reader.Has(0, 0x58) || memcmp(data, "BNTX\0\0\0\0", 8) != 0 || reader.Get<uint16_t>(0x0c) != 0xfeff) {
        return false;
    }
    uint32_t relocations = reader.Get<uint32_t>(0x18);
    uint32_t fileSize = reader.Get<uint32_t>(0x1c);
    if (fileSize > size || !reader.Has(relocations, 0x10) || memcmp(data + relocations, "_RLT", 4) != 0 ||
        reader.Get<uint32_t>(0x24) != 1) {
        return false;
    }
    // A file that was set up before holds pointers in place of offsets.
    if (reader.Get<uint16_t>(0x16) & 1) {
        return true;
    }
    uint64_t list = reader.Get<uint64_t>(0x28);
    uint64_t texture = list < size ? reader.Get<uint64_t>(list) : size;
    if (texture >= size || !reader.Has(texture, 0xa0) || memcmp(data + texture, "BRTI", 4) != 0) {
        return false;
    }
    uint64_t mips = reader.Get<uint64_t>(texture + 0x70);
    uint64_t pixels = mips < size ? reader.Get<uint64_t>(mips) : size;
    return !reader.HasFailed() && pixels < size && reader.Has(pixels, reader.Get<uint32_t>(texture + 0x50)) &&
           reader.Get<uint32_t>(texture + 0x24) == static_cast<uint32_t>(width) &&
           reader.Get<uint32_t>(texture + 0x28) == static_cast<uint32_t>(height) &&
           reader.Get<uint32_t>(texture + 0x30) == static_cast<uint32_t>(sheetCount);
}

// The offsets to blocks point behind the block's 8 byte header.
const size_t BLOCK_HEADER = 8;
const uint32_t MAX_BLOCKS = 0x1000;

bool ParseWidths(Reader& reader, uint32_t offset, BitmapFile* file) {
    for (uint32_t i = 0; offset != 0; i++) {
        uint32_t first = reader.Get<uint16_t>(offset);
        uint32_t last = reader.Get<uint16_t>(offset + 2);
        uint32_t next = reader.Get<uint32_t>(offset + 4);
        if (i >= MAX_BLOCKS || last < first || !reader.Has(offset + size_t(8), (last - first + 1) * size_t(3))) {
            return false;
        }
        if (file->widths.size() <= last) {
            file->widths.resize(last + 1);
        }
        for (uint32_t glyph = first; glyph <= last; glyph++) {
            file->widths[glyph] = reader.Get<BitmapFile::Widths>(offset + size_t(8) + (glyph - first) * 3);
        }
        offset = next;
    }
    return !reader.HasFailed();
}

bool ParseCharMap(Reader& reader, uint32_t offset, BitmapFile* file) {
    enum { METHOD_DIRECT, METHOD_TABLE, METHOD_LIST };
    const uint16_t none = 0xffff;
    auto add = [file](uint32_t code, uint32_t glyph) {
        if (glyph < file->widths.size()) {
            file->map.push_back({code, static_cast<uint16_t>(glyph)});
        }
    };
    for (uint32_t i = 0; offset != 0; i++) {
        uint32_t first = reader.Get<uint32_t>(offset);
        uint32_t last = reader.Get<uint32_t>(offset + 4);
        uint32_t method = reader.Get<uint16_t>(offset + 8);
        uint32_t next = reader.Get<uint32_t>(offset + 12);
        size_t data = offset + size_t(16);
        if (i >= MAX_BLOCKS || last < first || reader.HasFailed()) {
            return false;
        }
        if (method == METHOD_DIRECT) {
            uint32_t glyph = reader.Get<uint16_t>(data);
            if (last - first > 0xffff) {
                return false;
            }
            for (uint32_t n = 0; n <= last - first; n++) {
                add(first + n, glyph + n);
            }
        } else if (method == METHOD_TABLE) {
            if (last - first > 0xffff || !reader.Has(data, (last - first + 1) * size_t(2))) {
                return false;
            }
            for (uint32_t n = 0; n <= last - first; n++) {
                uint16_t glyph = reader.Get<uint16_t>(data + n * size_t(2));
                if (glyph != none) {
                    add(first + n, glyph);
                }
            }
        } else if (method == METHOD_LIST) {
            uint32_t count = reader.Get<uint16_t>(data);
            if (!reader.Has(data + 4, count * size_t(8))) {
                return false;
            }
            for (uint32_t n = 0; n < count; n++) {
                uint16_t glyph = reader.Get<uint16_t>(data + 8 + n * size_t(8));
                if (glyph != none) {
                    add(reader.Get<uint32_t>(data + 4 + n * size_t(8)), glyph);
                }
            }
        } else {
            return false;
        }
        offset = next;
    }
    // Stable, so that the first block that has a character decides.
    std::stable_sort(file->map.begin(), file->map.end(),
                     [](const BitmapFile::CharMapping& a, const BitmapFile::CharMapping& b) { return a.code < b.code; });
    return !reader.HasFailed();
}

/** The kerning block is found by its name; nothing points to it. */
bool ParseKerning(Reader& reader, const uint8_t* data, size_t headerSize, uint32_t blockCount, BitmapFile* file) {
    size_t offset = headerSize;
    for (uint32_t i = 0; i < blockCount; i++) {
        uint32_t size = reader.Get<uint32_t>(offset + 4);
        if (reader.HasFailed() || size < BLOCK_HEADER || !reader.Has(offset, size)) {
            return false;
        }
        if (memcmp(data + offset, "KRNG", 4) == 0) {
            size_t block = offset + BLOCK_HEADER;
            uint32_t firstCount = reader.Get<uint32_t>(block);
            if (!reader.Has(block + 4, firstCount * size_t(8))) {
                return false;
            }
            for (uint32_t n = 0; n < firstCount; n++) {
                uint32_t first = reader.Get<uint32_t>(block + 4 + n * size_t(8));
                size_t list = block + reader.Get<uint32_t>(block + 8 + n * size_t(8));
                uint32_t count = reader.Get<uint32_t>(list);
                // The size of all lists together is bounded by the block's when they do not overlap.
                if (reader.HasFailed() || !reader.Has(list + 4, count * size_t(8)) ||
                    file->kerning.size() + count > size / 8) {
                    return false;
                }
                for (uint32_t k = 0; k < count; k++) {
                    file->kerning.push_back({first, reader.Get<uint32_t>(list + 4 + k * size_t(8)),
                                             reader.Get<int16_t>(list + 8 + k * size_t(8))});
                }
            }
            std::sort(file->kerning.begin(), file->kerning.end(),
                      [](const BitmapFile::Kern& a, const BitmapFile::Kern& b) {
                          return a.first != b.first ? a.first < b.first : a.second < b.second;
                      });
            break;
        }
        offset += (size + size_t(3)) & ~size_t(3);
    }
    return !reader.HasFailed();
}

}  // namespace

BitmapFile* ParseBitmapFile(const void* pointer, size_t size) {
    const uint8_t* data = static_cast<const uint8_t*>(pointer);
    if (data == nullptr || size < 0x14 || memcmp(data, "FFNT", 4) != 0 || Read<uint16_t>(data + 4) != 0xfeff ||
        Read<uint32_t>(data + 8) >> 24 != 4) {
        return nullptr;
    }
    size_t fileSize = Read<uint32_t>(data + 0x0c);
    if (fileSize > size) {
        return nullptr;
    }
    Reader reader(data, fileSize);
    size_t headerSize = Read<uint16_t>(data + 6);
    uint32_t blockCount = Read<uint16_t>(data + 0x10);
    if (!reader.Has(headerSize, 0x20) || memcmp(data + headerSize, "FINF", 4) != 0) {
        return nullptr;
    }
    std::unique_ptr<BitmapFile> file(new BitmapFile());
    size_t info = headerSize + BLOCK_HEADER;
    file->info = data + info;
    file->height = reader.Get<uint8_t>(info + 1);
    file->width = reader.Get<uint8_t>(info + 2);
    file->ascent = reader.Get<uint8_t>(info + 3);
    file->lineFeed = reader.Get<uint16_t>(info + 4);
    file->alternateGlyph = reader.Get<uint16_t>(info + 6);

    size_t sheets = reader.Get<uint32_t>(info + 12);
    if (sheets < BLOCK_HEADER || !reader.Has(sheets - BLOCK_HEADER, 0x20) ||
        memcmp(data + sheets - BLOCK_HEADER, "TGLP", 4) != 0) {
        return nullptr;
    }
    file->cellWidth = reader.Get<uint8_t>(sheets);
    file->cellHeight = reader.Get<uint8_t>(sheets + 1);
    file->sheetCount = reader.Get<uint8_t>(sheets + 2);
    file->maxCharWidth = reader.Get<uint8_t>(sheets + 3);
    file->baseline = reader.Get<int16_t>(sheets + 8);
    file->sheetFormat = reader.Get<uint16_t>(sheets + 10);
    file->cellsPerRow = reader.Get<uint16_t>(sheets + 12);
    file->cellsPerColumn = reader.Get<uint16_t>(sheets + 14);
    file->sheetWidth = reader.Get<uint16_t>(sheets + 16);
    file->sheetHeight = reader.Get<uint16_t>(sheets + 18);
    size_t textures = reader.Get<uint32_t>(sheets + 20);
    // The cells, with a line of pixels between them, have to fit in the sheet.
    if (reader.HasFailed() || file->sheetCount == 0 || file->cellsPerRow == 0 || file->cellsPerColumn == 0 ||
        file->cellsPerRow * (file->cellWidth + 1) + 1 > file->sheetWidth + 1 ||
        file->cellsPerColumn * (file->cellHeight + 1) + 1 > file->sheetHeight + 1 || textures >= fileSize ||
        !CheckTextures(data + textures, fileSize - textures, file->sheetCount, file->sheetWidth, file->sheetHeight)) {
        return nullptr;
    }
    file->textures = data + textures;

    if (!ParseWidths(reader, reader.Get<uint32_t>(info + 16), file.get()) || file->widths.empty() ||
        !ParseCharMap(reader, reader.Get<uint32_t>(info + 20), file.get()) ||
        !ParseKerning(reader, data, headerSize, blockCount, file.get())) {
        return nullptr;
    }
    // Glyphs without a place in the sheets cannot be drawn.
    size_t places = size_t(file->cellsPerRow) * file->cellsPerColumn * file->sheetCount;
    if (file->widths.size() > places) {
        file->widths.resize(places);
        file->map.erase(std::remove_if(file->map.begin(), file->map.end(),
                                       [places](const BitmapFile::CharMapping& entry) { return entry.glyph >= places; }),
                        file->map.end());
    }
    if (file->alternateGlyph >= file->widths.size()) {
        file->alternateGlyph = 0;
    }
    return file.release();
}

void DeleteBitmapFile(BitmapFile* file) { delete file; }

namespace {

/** nn::font::ResFont's memory (0x104 bytes). */
struct ResFontData {
    FontHead head;
    BitmapFile* file;                   // 0x10
    nn::gfx::ResTextureFile* textures;  // 0x18
    const void* info;                   // 0x20: ResFontBase::m_pFontInfo
    TextureObject texture;              // 0x28
    void* resource;                     // 0x50
};
static_assert(offsetof(ResFontData, info) == offsetof(nn::font::ResFontBase, m_pFontInfo));
static_assert(sizeof(ResFontData) <= 0x104);

ResFontData& Data(nn::font::Font* font) { return *reinterpret_cast<ResFontData*>(font); }
const ResFontData& Data(const nn::font::Font* font) { return *reinterpret_cast<const ResFontData*>(font); }

// Read by IsBorderEffectEnabled when there is no file.
const uint8_t s_NoInfo[8] = {};

const int NO_GLYPH = -1;

int FindGlyph(const BitmapFile& file, uint32_t code) {
    if (!file.ranges.empty() &&
        std::none_of(file.ranges.begin(), file.ranges.end(),
                     [code](const BitmapFile::Range& range) { return range.first <= code && code <= range.last; })) {
        return NO_GLYPH;
    }
    auto entry = std::lower_bound(file.map.begin(), file.map.end(), code,
                                  [](const BitmapFile::CharMapping& a, uint32_t b) { return a.code < b; });
    return entry != file.map.end() && entry->code == code ? entry->glyph : NO_GLYPH;
}

int FindGlyphOrAlternate(const BitmapFile& file, uint32_t code) {
    int glyph = FindGlyph(file, code);
    return glyph != NO_GLYPH ? glyph : file.alternateGlyph;
}

nn::gfx::ResTexture* FirstTexture(const ResFontData& data) {
    return data.textures != nullptr && data.textures->GetTextureCount() > 0 ? data.textures->GetResTexture(0) : nullptr;
}

}  // namespace

namespace bitmap {

Metrics GetMetrics(const nn::font::Font* font) {
    Metrics metrics;
    if (const BitmapFile* file = Data(font).file) {
        metrics.width = file->width;
        metrics.height = file->height;
        metrics.ascent = file->ascent;
        metrics.lineFeed = file->lineFeed;
        metrics.maxCharWidth = file->maxCharWidth;
        metrics.baseline = file->baseline;
    }
    return metrics;
}

int GetTextureFormat(const nn::font::Font* font) {
    return Data(font).file != nullptr ? Data(font).file->sheetFormat : 0;
}

bool HasGlyph(const nn::font::Font* font, uint32_t code) {
    return Data(font).file != nullptr && FindGlyph(*Data(font).file, code) != NO_GLYPH;
}

bool GetGlyph(const nn::font::Font* font, Glyph* glyph, uint32_t code) {
    const ResFontData& data = Data(font);
    if (data.file == nullptr) {
        SetNoGlyph(glyph);
        return false;
    }
    const BitmapFile& file = *data.file;
    int index = FindGlyphOrAlternate(file, code);
    const BitmapFile::Widths& widths = file.widths[index];
    int perSheet = file.cellsPerRow * file.cellsPerColumn;
    int cell = index % perSheet;
    *glyph = Glyph();
    glyph->pTexture = file.textures;
    glyph->left = widths.left;
    glyph->glyphWidth = widths.glyph;
    glyph->charWidth = widths.advance;
    glyph->widthsPad = widths.glyph;
    glyph->cellWidth = static_cast<uint16_t>(file.cellHeight);
    glyph->cellHeight = static_cast<uint16_t>(file.cellHeight);
    glyph->texWidth = static_cast<uint16_t>(file.sheetWidth);
    glyph->texHeight = static_cast<uint16_t>(file.sheetHeight);
    glyph->cellX = static_cast<uint16_t>(cell % file.cellsPerRow * (file.cellWidth + 1) + 1);
    glyph->cellY = static_cast<uint16_t>(cell / file.cellsPerRow * (file.cellHeight + 1) + 1);
    glyph->texFormat = static_cast<uint16_t>(file.sheetFormat);
    glyph->sheetIndex = static_cast<uint8_t>(index / perSheet);
    glyph->pTextureObject = &data.texture;
    return true;
}

int GetCharWidth(const nn::font::Font* font, uint32_t code) {
    const BitmapFile* file = Data(font).file;
    return file != nullptr ? file->widths[FindGlyphOrAlternate(*file, code)].advance : 0;
}

int GetKerning(const nn::font::Font* font, uint32_t first, uint32_t second) {
    const BitmapFile* file = Data(font).file;
    if (file == nullptr) {
        return 0;
    }
    auto entry = std::lower_bound(file->kerning.begin(), file->kerning.end(), std::make_pair(first, second),
                                  [](const BitmapFile::Kern& a, const std::pair<uint32_t, uint32_t>& b) {
                                      return a.first != b.first ? a.first < b.first : a.second < b.second;
                                  });
    return entry != file->kerning.end() && entry->first == first && entry->second == second ? entry->amount : 0;
}

void SetAlternateChar(nn::font::Font* font, uint32_t code) {
    if (BitmapFile* file = Data(font).file) {
        int glyph = FindGlyph(*file, code);
        if (glyph != NO_GLYPH) {
            file->alternateGlyph = static_cast<uint16_t>(glyph);
        }
    }
}

}  // namespace bitmap
}  // namespace font
}  // namespace pce

namespace nn {
namespace font {

using namespace pce::font;

// Both have a version of their own in the game's headers. The virtual functions would come back here.
int ResFontBase::GetLineFeed() const { return bitmap::GetMetrics(this).lineFeed; }
int ResFontBase::GetBaselinePos() const { return bitmap::GetMetrics(this).baseline; }

void ResFontBase::RegisterTextureViewToDescriptorPool(RegisterTextureViewSlot callback, void* userData) {
    ResFontData& data = Data(this);
    if (gfx::ResTexture* texture = FirstTexture(data)) {
        callback(&data.texture.slot, *texture->GetTextureView(), userData);
    }
}

void ResFontBase::UnregisterTextureViewFromDescriptorPool(UnregisterTextureViewSlot callback, void* userData) {
    ResFontData& data = Data(this);
    if (data.texture.slot.IsValid()) {
        callback(&data.texture.slot, *FirstTexture(data)->GetTextureView(), userData);
        data.texture.slot = gfx::DescriptorSlot();
    }
}

ResFont::ResFont() {
    memset(pad_008, 0, sizeof(pad_008));
    memset(pad_028, 0, sizeof(pad_028));
    ResFontData& data = Data(this);
    data.head.kerning = 1;
    data.head.kind = KIND_BITMAP;
    data.info = s_NoInfo;
    data.texture.slot = gfx::DescriptorSlot();
}

ResFont::~ResFont() { delete Data(this).file; }

bool ResFont::SetResource(gfx::TDevice<gfx::DefaultApi>* device, void* resource, gfx::TMemoryPool<gfx::DefaultApi>*,
                          ptrdiff_t, size_t) {
    ResFontData& data = Data(this);
    if (data.file != nullptr || resource == nullptr) {
        return false;
    }
    // The size of the memory is not given; the file's header has the file's.
    data.file = ParseBitmapFile(resource, Read<uint32_t>(static_cast<uint8_t*>(resource) + 0x0c));
    if (data.file == nullptr) {
        return false;
    }
    data.info = data.file->info;
    data.resource = resource;
    // The texture file makes its own memory pool; the game never passes one.
    data.textures = gfx::ResTextureFile::ResCast(const_cast<uint8_t*>(data.file->textures));
    data.textures->Initialize(device);
    return true;
}

void* ResFont::RemoveResource(gfx::TDevice<gfx::DefaultApi>* device) {
    ResFontData& data = Data(this);
    void* resource = data.resource;
    if (data.textures != nullptr) {
        data.textures->Finalize(device);
    }
    delete data.file;
    data.file = nullptr;
    data.textures = nullptr;
    data.info = s_NoInfo;
    data.resource = nullptr;
    return resource;
}

void ResFont::Finalize(gfx::TDevice<gfx::DefaultApi>* device) { RemoveResource(device); }

void ResFont::SetCharacterCodeRange(s32 count, void* first, void* last) const {
    if (BitmapFile* file = Data(this).file) {
        file->ranges.clear();
        for (s32 i = 0; i < count; i++) {
            file->ranges.push_back({static_cast<const u32*>(first)[i], static_cast<const u32*>(last)[i]});
        }
    }
}

}  // namespace font
}  // namespace nn
