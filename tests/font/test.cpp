// Tests nn::font with the owner's font files: test.exe <unpacked fonts> <folder for the pictures>.

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <atomic>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "../../sdk/src/font/internal.h"
#include "fake_gfx.h"
#include "nn/font/font_TagProcessorBase.h"
#include "nn/font/font_TextWriterBase.h"

typedef nn::font::TextWriterBase<uint16_t> Writer;
typedef nn::gfx::TDevice<nn::gfx::DefaultApi> Device;

static int s_Failures = 0;
#define CHECK(condition, ...)                                            \
    do {                                                                 \
        if (!(condition)) {                                              \
            s_Failures++;                                                \
            printf("FAILED line %d: %s: ", __LINE__, #condition);        \
            printf(__VA_ARGS__);                                         \
            printf("\n");                                                \
        }                                                                \
    } while (0)

static Device* s_Device = nullptr;
static std::vector<const fake::Texture*> s_Slots;

static bool RegisterView(nn::gfx::DescriptorSlot* slot, const nn::gfx::TextureView& view, void*) {
    slot->ToData()->value = s_Slots.size();
    s_Slots.push_back(fake::FromView(view));
    return true;
}
static void UnregisterView(nn::gfx::DescriptorSlot* slot, const nn::gfx::TextureView& view, void*) {
    CHECK(s_Slots[slot->GetIndex()] == fake::FromView(view), "slot of another texture");
}

/** A file in memory as aligned as the game's. */
struct File {
    explicit File(const std::string& path) {
        std::ifstream stream(path, std::ios::binary | std::ios::ate);
        size = stream ? static_cast<size_t>(stream.tellg()) : 0;
        data = static_cast<uint8_t*>(_aligned_malloc(size + 1, 0x1000));
        stream.seekg(0);
        stream.read(reinterpret_cast<char*>(data), size);
        if (size == 0) {
            printf("cannot read %s\n", path.c_str());
            exit(2);
        }
    }
    ~File() { _aligned_free(data); }
    File(const File&) = delete;
    uint8_t* data;
    size_t size;
};

struct Bitmap {
    explicit Bitmap(const std::string& path) : file(path) {
        good = font.SetResource(s_Device, file.data, nullptr, 0, 0);
        font.RegisterTextureViewToDescriptorPool(RegisterView, nullptr);
    }
    ~Bitmap() {
        font.UnregisterTextureViewFromDescriptorPool(UnregisterView, nullptr);
        font.RemoveResource(s_Device);
        font.Finalize(s_Device);
    }
    File file;
    nn::font::ResFont font;
    bool good;
};

static std::atomic<int> s_Blocks;
static void* Allocate(size_t size, size_t alignment, void*) {
    s_Blocks++;
    return _aligned_malloc(size, alignment < 16 ? 16 : alignment);
}
static void Free(void* pointer, void*) {
    if (pointer != nullptr) {
        s_Blocks--;
        _aligned_free(pointer);
    }
}

/** As font::ScalableFontFile: the font's members lie behind the class. */
struct Scalable {
    Scalable(uint8_t* data, size_t size) {
        nn::font::TextureCache::InitArg* arg = new nn::font::TextureCache::InitArg;
        arg->SetDefault();
        arg->allocate = Allocate;
        arg->fontData[0] = data;
        arg->fontDataSize[0] = size;
        good = cache.Initialize(s_Device, arg, nullptr, 0, 0);
        delete arg;
        cache.RegisterTextureViewToDescriptorPool(RegisterView, nullptr);
        nn::font::ScalableFont::InitializeArg fontArg;
        fontArg.SetDefault();
        fontArg.textureCache = &cache;
        fontArg.fontSize = 50;
        font = new (memory) nn::font::ScalableFont;
        font->Initialize(fontArg);
    }
    ~Scalable() {
        cache.UnregisterTextureViewFromDescriptorPool(UnregisterView, nullptr);
        cache.Finalize(s_Device, Free, nullptr);
    }
    nn::font::TextureCache cache;
    alignas(8) uint8_t memory[0x38];
    nn::font::ScalableFont* font;
    bool good;
};

/** The list the game's text pane reads. */
struct Entry {
    float w, h, x, y;
    uint8_t color[4], bottom[4];
    float u0, v0, u1, v1;
    const uint8_t* texture;
    uint16_t pad;
    uint8_t sheet, flags;
    uint32_t pad2;
};
static_assert(sizeof(Entry) == 0x38);

struct Buffer {
    explicit Buffer(uint32_t count) {
        nn::font::DispStringBuffer::InitializeArg arg = {};
        arg.charCountMax = count;
        storage.resize(nn::font::DispStringBuffer::GetRequiredMemorySize(arg));
        arg.pDrawBuffer = storage.data();
        new (memory) nn::font::DispStringBuffer;
        get()->Initialize(s_Device, arg);
    }
    nn::font::DispStringBuffer* get() { return reinterpret_cast<nn::font::DispStringBuffer*>(memory); }
    int count() const { return *reinterpret_cast<const int*>(memory + 0x9c); }
    const Entry* entries() const { return *reinterpret_cast<Entry* const*>(memory + 0xa0); }
    alignas(8) uint8_t memory[0xc0];
    std::vector<uint8_t> storage;
};

struct Picture {
    Picture(int w, int h) : width(w), height(h), pixels(size_t(w) * h * 3) {
        for (size_t i = 0; i < pixels.size(); i += 3) {
            pixels[i] = 40, pixels[i + 1] = 70, pixels[i + 2] = 110;
        }
    }
    void Blend(int x, int y, const float rgba[4]) {
        if (x < 0 || y < 0 || x >= width || y >= height) {
            return;
        }
        uint8_t* p = &pixels[(size_t(y) * width + x) * 3];
        for (int c = 0; c < 3; c++) {
            p[c] = static_cast<uint8_t>(p[c] + (rgba[c] * 255.0f - p[c]) * rgba[3] + 0.5f);
        }
    }
    void Line(int y) {
        const float red[4] = {1.0f, 0.3f, 0.3f, 0.6f};
        for (int x = 0; x < width; x++) {
            Blend(x, y, red);
        }
    }
    void Write(const std::string& path) const;
    int width, height;
    std::vector<uint8_t> pixels;
};

void Picture::Write(const std::string& path) const {
    std::vector<uint8_t> raw;
    for (int y = 0; y < height; y++) {
        raw.push_back(0);
        raw.insert(raw.end(), pixels.begin() + size_t(y) * width * 3, pixels.begin() + size_t(y + 1) * width * 3);
    }
    std::vector<uint8_t> z = {0x78, 0x01};
    uint32_t a = 1, b = 0;
    for (uint8_t v : raw) {
        a = (a + v) % 65521;
        b = (b + a) % 65521;
    }
    for (size_t at = 0; at < raw.size(); at += 65535) {
        size_t n = std::min<size_t>(65535, raw.size() - at);
        z.insert(z.end(), {uint8_t(at + n == raw.size()), uint8_t(n), uint8_t(n >> 8), uint8_t(~n), uint8_t(~n >> 8)});
        z.insert(z.end(), raw.begin() + at, raw.begin() + at + n);
    }
    auto put32 = [](std::vector<uint8_t>& out, uint32_t v) {
        out.insert(out.end(), {uint8_t(v >> 24), uint8_t(v >> 16), uint8_t(v >> 8), uint8_t(v)});
    };
    put32(z, b << 16 | a);
    std::vector<uint8_t> out = {0x89, 'P', 'N', 'G', 13, 10, 26, 10};
    auto chunk = [&](const char* tag, const std::vector<uint8_t>& data) {
        put32(out, static_cast<uint32_t>(data.size()));
        size_t start = out.size();
        out.insert(out.end(), tag, tag + 4);
        out.insert(out.end(), data.begin(), data.end());
        uint32_t crc = ~0u;
        for (size_t i = start; i < out.size(); i++) {
            crc ^= out[i];
            for (int k = 0; k < 8; k++) {
                crc = crc >> 1 ^ (crc & 1 ? 0xedb88320 : 0);
            }
        }
        put32(out, ~crc);
    };
    std::vector<uint8_t> head;
    put32(head, width);
    put32(head, height);
    head.insert(head.end(), {8, 2, 0, 0, 0});
    chunk("IHDR", head);
    chunk("IDAT", z);
    chunk("IEND", {});
    std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(out.data()), out.size());
}

/** Draws the entries as the text pane does, with the y axis up as in the game when `up`. */
static void Draw(Picture& picture, const Buffer& buffer, float originX, float originY, bool up) {
    for (int i = 0; i < buffer.count(); i++) {
        const Entry& e = buffer.entries()[i];
        if (e.w == 0.0f || e.h == 0.0f || e.texture == nullptr) {
            continue;
        }
        const nn::gfx::DescriptorSlot& slot = *reinterpret_cast<const nn::gfx::DescriptorSlot*>(e.texture + 0x20);
        CHECK(slot.IsValid(), "no slot");
        fake::Texture* texture = const_cast<fake::Texture*>(s_Slots[slot.GetIndex()]);
        texture->Decode();
        CHECK(texture->dimension == nn::gfx::ImageDimension_2dArray, "not an array");
        int tw = texture->info.GetWidth(), th = texture->info.GetHeight();
        float x0 = originX + e.x, x1 = x0 + e.w;
        float y0 = up ? originY - e.y : originY + e.y;
        float y1 = up ? originY - (e.y + e.h) : originY + e.y + e.h;
        for (int py = static_cast<int>(floorf(std::min(y0, y1))); py <= std::max(y0, y1); py++) {
            for (int px = static_cast<int>(floorf(std::min(x0, x1))); px <= std::max(x0, x1); px++) {
                float s = (px + 0.5f - x0) / (x1 - x0), t = (py + 0.5f - y0) / (y1 - y0);
                if (s < 0 || t < 0 || s >= 1 || t >= 1) {
                    continue;
                }
                float u = (e.u0 + (e.u1 - e.u0) * s) * tw - 0.5f, v = (e.v0 + (e.v1 - e.v0) * t) * th - 0.5f;
                int iu = static_cast<int>(floorf(u)), iv = static_cast<int>(floorf(v));
                float channel[2] = {};
                for (int k = 0; k < 4; k++) {
                    int cu = std::clamp(iu + (k & 1), 0, tw - 1), cv = std::clamp(iv + (k >> 1), 0, th - 1);
                    float weight = (k & 1 ? u - iu : 1 - (u - iu)) * (k >> 1 ? v - iv : 1 - (v - iv));
                    for (int c = 0; c < 2; c++) {
                        channel[c] += weight * texture->layers[e.sheet][(size_t(cv) * tw + cu) * 2 + c] / 255.0f;
                    }
                }
                float rgba[4];
                for (int c = 0; c < 4; c++) {
                    int from = texture->mapping[c];
                    float value = from == 0 ? 0.0f : from == 1 ? 1.0f : channel[from == 2 ? 0 : 1];
                    rgba[c] = value * e.color[c] / 255.0f;
                }
                picture.Blend(px, py, rgba);
            }
        }
    }
}

static const uint16_t* U(const char16_t* text) { return reinterpret_cast<const uint16_t*>(text); }
static int Length(const char16_t* text) { return static_cast<int>(std::char_traits<char16_t>::length(text)); }

static void Print(Picture& picture, const nn::font::Font* font, const char16_t* text, float x, float y, float scale,
                  uint32_t drawFlag = 0, float lineSpace = 0.0f) {
    Buffer buffer(1000);
    Writer writer;
    writer.SetFont(font);
    writer.SetFontSize(scale);
    writer.SetScale(scale, -scale);  // as the game: y goes up
    writer.SetLineSpace(-lineSpace);
    writer.SetDrawFlag(drawFlag);
    writer.SetDispStringBuffer(buffer.get());
    writer.SetCursor(0.0f, 0.0f);
    writer.StartPrint();
    writer.Print(U(text), Length(text));
    writer.EndPrint();
    Draw(picture, buffer, x, y, true);
}

static void TestBitmap(const std::string& folder, const std::string& out) {
    std::vector<std::string> names;
    for (auto& entry : std::filesystem::directory_iterator(folder)) {
        if (entry.path().extension() == ".bffnt") {
            names.push_back(entry.path().filename().string());
        }
    }
    CHECK(names.size() == 18, "%zu files", names.size());
    Picture picture(1700, static_cast<int>(names.size()) * 120);
    int row = 0;
    for (const std::string& name : names) {
        Bitmap bitmap(folder + "/" + name);
        CHECK(bitmap.good, "%s", name.c_str());
        if (!bitmap.good) {
            continue;
        }
        const nn::font::Font& font = bitmap.font;
        int count = 0, kerned = 0, empty = 0;
        for (uint32_t code = 0; code < 0x10000; code++) {
            nn::font::Glyph glyph;
            bool has = font.HasGlyph(code);
            bool got = font.GetGlyph(&glyph, code);
            CHECK(got && glyph.charWidth == font.GetCharWidth(code), "%s U+%04X", name.c_str(), code);
            CHECK(glyph.cellX + glyph.glyphWidth <= glyph.texWidth && glyph.cellY + glyph.cellHeight <= glyph.texHeight &&
                      glyph.cellWidth <= glyph.texHeight,
                  "%s U+%04X outside the sheet", name.c_str(), code);
            count += has;
            empty += has && glyph.glyphWidth == 0;
            kerned += has && font.GetKerning('A', code) != 0;
        }
        printf("%-30s height %3d ascent %3d baseline %3d feed %3d, %5d characters (%d empty), %d kern with A, format %x\n",
               name.c_str(), font.GetHeight(), font.GetAscent(), font.GetBaselinePos(), font.GetLineFeed(), count, empty,
               kerned, font.GetTextureFormat());
        CHECK(count > 40, "%s", name.c_str());

        if (font.HasGlyph('T')) {
            // The lines between the cells are empty, and the cells are not: the places of the characters are right.
            nn::font::Glyph glyph;
            font.GetGlyph(&glyph, 'T');
            fake::Texture* texture = const_cast<fake::Texture*>(s_Slots.back());
            texture->Decode();
            const std::vector<uint8_t>& sheet = texture->layers[glyph.sheetIndex];
            int channel = texture->mapping[3] - 2;
            int gap = 0, inside = 0, lastRow = -1;
            for (int y = 0; y < glyph.cellHeight + 2; y++) {
                for (int x = 0; x < glyph.glyphWidth; x++) {
                    int row = glyph.texHeight - 1 - (glyph.cellY - 1 + y);
                    int alpha = sheet[(size_t(row) * glyph.texWidth + glyph.cellX + x) * 2 + channel];
                    bool isGap = y == 0 || y == glyph.cellHeight + 1;
                    (isGap ? gap : inside) += alpha;
                    if (!isGap && alpha > 128) {
                        lastRow = y;
                    }
                }
            }
            CHECK(gap < 16 * glyph.glyphWidth && inside > 0, "%s: %d between the cells, %d in them", name.c_str(), gap, inside);
            printf("  the T ends %d rows below the top of its cell\n", lastRow);
        }
        Print(picture, &font, u"AVAToad 0123, Mario! \u30de\u30ea\u30aa \u3042\u6f22\u5b57 \uac00\ub098 \ue000\ue001\ue0e0\ue0e4",
              10, static_cast<float>(row * 120 + 10), 0.8f);
        row++;
    }
    picture.Write(out + "/bitmap.png");

    // Widths as the files have them, and ranges and alternate characters.
    Bitmap popjoy(folder + "/FOT-PopJoy_Std.bffnt");
    CHECK(popjoy.font.GetCharWidth('A') == 37 && popjoy.font.GetCharWidth(' ') == 19, "PopJoy widths");
    CHECK(!popjoy.font.HasGlyph(0x25a1) || !popjoy.font.HasGlyph(0x4e00), "PopJoy has too much");
    popjoy.font.SetAlternateChar('A');
    CHECK(popjoy.font.GetCharWidth(0x4e00) == 37, "alternate character");
    uint32_t first[] = {'a', '0'}, last[] = {'z', '9'};
    popjoy.font.SetCharacterCodeRange(2, first, last);
    CHECK(popjoy.font.HasGlyph('b') && popjoy.font.HasGlyph('7') && !popjoy.font.HasGlyph('B'), "ranges");
}

static void TestScalable(const std::string& folder, const std::string& out) {
    struct Sample {
        const char* scalable;
        const char* bitmap;
    } samples[] = {{"YoshiFont_EN.bfotf", "FOT-PopJoy_Std.bffnt"},
                   {"YoshiFont_JP.bfotf", "FOT-SuraCapiePro_B.bffnt"},
                   {"YoshiFont_KR.bfttf", "AsiaKDREAM6-R.bffnt"},
                   {"YoshiFont_TW.bfttf", "DFPNYuanXBold-B5.bffnt"},
                   {"YoshiFont_CN.bfttf", "DFYuanW7-A.bffnt"}};
    Picture picture(1700, 5 * 160);
    int row = 0;
    for (const Sample& sample : samples) {
        File file(folder + "/" + sample.scalable);
        Scalable scalable(file.data, file.size);
        CHECK(scalable.good, "%s", sample.scalable);
        Bitmap bitmap(folder + "/" + sample.bitmap);
        const nn::font::Font& font = *scalable.font;
        // The game's bitmap font was made from the same outlines, so the two have to agree.
        int common = 0, off = 0, worst = 0;
        long boxOff = 0;
        for (uint32_t code = 0x21; code < 0x10000; code++) {
            if (bitmap.font.HasGlyph(code) && font.HasGlyph(code)) {
                int difference = abs(font.GetCharWidth(code) - bitmap.font.GetCharWidth(code));
                common++;
                off += difference > 1;
                worst = std::max(worst, difference);
                if (common <= 200) {
                    nn::font::Glyph a, b;
                    font.GetGlyph(&a, code);
                    bitmap.font.GetGlyph(&b, code);
                    boxOff += abs(a.glyphWidth - b.glyphWidth) > 3;
                }
            }
        }
        printf("%-20s height %d ascent %d feed %d; %d characters in common with %s, %d widths off by more than 1 (at most %d), "
               "%ld of 200 pictures off by more than 3\n",
               sample.scalable, font.GetHeight(), font.GetAscent(), font.GetLineFeed(), common, sample.bitmap, off, worst,
               boxOff);
        // The bitmap fonts have the narrow forms of some symbols and wide digits.
        CHECK(common > 150 && off * 100 <= common * 6, "%s", sample.scalable);
        CHECK(!font.HasGlyph(0xe000) && !font.HasGlyph(0xe0c0) && !font.HasGlyph('\n'), "%s", sample.scalable);
        const char16_t* text = u"AVAToad 0123, gjpqy! \u30de\u30ea\u30aa \u3042\u6f22\u5b57 \uac00\ub098";
        // Both on one baseline.
        picture.Line(row * 160 + 60);
        picture.Line(row * 160 + 135);
        Print(picture, &font, text, 10, static_cast<float>(row * 160 + 60), 1.0f, 0x300);
        Print(picture, &bitmap.font, text, 10, static_cast<float>(row * 160 + 135), 1.0f, 0x300);
        row++;
    }
    picture.Write(out + "/scalable.png");

    // Registering in advance, as for the name the player gives.
    File file(folder + "/YoshiFont_EN.bfotf");
    Scalable scalable(file.data, file.size);
    const fake::Texture* texture = s_Slots.back();
    CHECK(scalable.cache.RegisterGlyphsWithLength("Y\xc3\xb6shi\xe3\x83\x9e", -1, 0, 50, 0, false) == 6, "count");
    scalable.cache.UpdateTextureCache();
    CHECK(texture->writes == 0, "written too early");
    scalable.cache.CompleteTextureCache();
    CHECK(texture->writes == 6, "%d writes", texture->writes);
    CHECK(scalable.cache.RegisterGlyphsWithLength("Y\xc3\xb6shi", -1, 0, 50, 0, false) == 0, "registered twice");
    nn::font::Glyph glyph;
    CHECK(scalable.font->GetGlyph(&glyph, 0xf6) && texture->writes == 6, "drawn twice");
    CHECK(!scalable.font->GetGlyph(&glyph, 0xe000) && glyph.cellWidth > glyph.texHeight, "not left out");

    // Several threads, up to a full texture.
    std::vector<std::thread> threads;
    std::atomic<int> full(0);
    for (int t = 0; t < 4; t++) {
        threads.emplace_back([&, t] {
            for (uint32_t code = 0x20 + t % 2; code < 0xffff; code += 2) {
                nn::font::Glyph g;
                if (scalable.font->HasGlyph(code) && !scalable.font->GetGlyph(&g, code)) {
                    full++;
                }
            }
        });
    }
    for (std::thread& thread : threads) {
        thread.join();
    }
    printf("full texture: %d characters drawn, %d refused\n", texture->writes, full.load());
    CHECK(texture->writes > 1000 && full > 0, "full texture");
    CHECK(scalable.font->GetGlyph(&glyph, 'Y'), "lost a character");
}

/** Counts the calls, and takes a tag of one unit after 0x0e. */
struct Processor : nn::font::TagProcessorBase<uint16_t> {
    Operation Process(uint32_t code, nn::font::PrintContext<uint16_t>* context) override {
        if (code == 0x0e) {
            context->writer->SetScale(2.0f, 2.0f);
            context->str++;
            tags++;
            return Operation_NoCharSpace;
        }
        return TagProcessorBase::Process(code, context);
    }
    Operation CalculateRect(nn::font::Rectangle* rect, nn::font::PrintContext<uint16_t>* context, uint32_t code) override {
        if (code == 0x0e) {
            context->writer->SetScale(2.0f, 2.0f);
            context->str++;
            return Operation_NoCharSpace;
        }
        return TagProcessorBase::CalculateRect(rect, context, code);
    }
    void BeginPrint(nn::font::PrintContext<uint16_t>*) override { begins++; }
    void EndPrint(nn::font::PrintContext<uint16_t>*) override { ends++; }
    using TagProcessorBase::BeginPrint;
    using TagProcessorBase::EndPrint;
    int tags = 0, begins = 0, ends = 0;
};

static void TestWriter(const std::string& folder, const std::string& out) {
    Bitmap icons(folder + "/nintendo_ext_003.bffnt");
    Bitmap popjoy(folder + "/FOT-PopJoy_Std.bffnt");
    File file(folder + "/YoshiFont_EN.bfotf");
    Scalable scalable(file.data, file.size);
    // As font::Manager pairs them.
    nn::font::PairFont message, name;
    CHECK(message.GetHeight() == 0 && !message.HasGlyph('A'), "empty pair");
    message.SetFont(&icons.font, &popjoy.font);
    message.SetAlternateChar(0x25a1);
    name.SetFont(&message, scalable.font);
    CHECK(message.GetHeight() == 65 && message.GetLineFeed() == 65 && message.GetAscent() == 54, "message metrics");
    CHECK(name.GetHeight() == 65 && name.GetLineFeed() == 65 && name.GetAscent() == 54, "name metrics");
    CHECK(message.HasGlyph('A') && message.HasGlyph(0xe000) && !message.HasGlyph(0x3042), "message characters");
    CHECK(name.Slot21Direct(0x3042) && !name.Slot21Direct(0xd800), "name characters");
    CHECK(message.GetCharWidth(0x3042) == icons.font.GetCharWidth(0x25a1), "white square");

    Buffer buffer(16);
    Writer writer;
    writer.SetFont(&message);
    writer.SetDispStringBuffer(buffer.get());
    const char16_t* two = u"AB\nC";
    writer.SetCursor(5.0f, 7.0f);
    writer.StartPrint();
    float width = writer.Print(U(two), 4);
    CHECK(buffer.count() == 3, "%d", buffer.count());
    const Entry* e = buffer.entries();
    int ab = popjoy.font.GetCharWidth('A') + popjoy.font.GetCharWidth('B') + popjoy.font.GetKerning('A', 'B');
    // Only the last line is counted: the cursor is back at the start before the writer looks at it. The code that does
    // this is the game's.
    CHECK(width == popjoy.font.GetCharWidth('C'), "%f", width);
    nn::font::Glyph a, c;
    popjoy.font.GetGlyph(&a, 'A');
    popjoy.font.GetGlyph(&c, 'C');
    CHECK(e[0].x == 5.0f + a.left && e[2].x == 5.0f + c.left && e[2].y == e[0].y + 65.0f, "line feed");
    CHECK(e[0].y == 7.0f + 54 - popjoy.font.GetBaselinePos(), "%f", e[0].y);
    nn::font::Rectangle rect;
    writer.CalcStringRect(&rect, U(two), 4);
    CHECK(rect.GetWidth() == ab && rect.GetHeight() == 130.0f, "%f %f", rect.GetWidth(), rect.GetHeight());
    // The buffer does not overflow.
    writer.StartPrint();
    writer.Print(U(u"AAAAAAAAAAAAAAAAAAAAAAAAAAAA"), 28);
    CHECK(buffer.count() == 16, "%d", buffer.count());

    // Tabs stop at multiples of four widths of the font.
    writer.StartPrint();
    writer.SetCursor(0.0f, 0.0f);
    writer.Print(U(u"A\tA"), 3);
    CHECK(buffer.count() == 2 && buffer.entries()[1].x - buffer.entries()[0].x == 4 * 56, "tab %f", buffer.entries()[1].x);

    Processor processor;
    writer.SetTagProcessor(&processor);
    writer.SetCursor(0.0f, 0.0f);
    writer.StartPrint();
    width = writer.Print(U(u"A\x0ezA"), 4);
    CHECK(buffer.count() == 2 && processor.tags == 1 && processor.begins == 1 && processor.ends == 1, "tags");
    CHECK(width == 37 * 3 && buffer.entries()[1].h == 2 * buffer.entries()[0].h, "%f", width);
    CHECK(writer.CalcStringWidth(U(u"A\x0ezA"), 4) == 37 * 3, "tag width");
    writer.ResetTagProcessor();

    // The pictures lie on the baseline: the lowest row of an A is about the same in both fonts.
    Picture picture(1700, 620);
    picture.Line(75);
    Print(picture, &name, u"Mario \u3042\u30de\u30ea\u30aa \u0416\u6f22 + \ue0e0\ue0e4 \u2665", 20, 75, 1.0f, 0x300);
    Print(picture, &message, u"First line\nThe second one, longer\nThird", 20, 130, 1.0f);
    picture.Line(280);
    Print(picture, &message, u"First line\nThe second one, longer\nThird", 1300, 280, 1.0f, 0x111);
    Print(picture, &message, u"Style of the messages:\n0.84 with 15 between lines\nThird", 20, 380, 0.84f, 0, 15.0f);
    Print(picture, &message, u"Right\naligned lines", 1650, 420, 1.0f, 0x22);
    picture.Write(out + "/writer.png");

    nn::font::TextWriterBase<char> bytes;
    bytes.SetFont(&name);
    CHECK(bytes.CalcStringWidth("A\xe3\x81\x82", 4) == 37 + scalable.font->GetCharWidth(0x3042), "UTF-8");
    CHECK(bytes.CalcStringWidth("A\xe3", 2) > 37, "cut UTF-8");
}

static void TestDamaged(const std::string& folder) {
    std::mt19937 random(1);
    int accepted = 0, refused = 0;
    File file(folder + "/FOT-SuraCapiePro_B.bffnt");
    std::vector<uint8_t> original(file.data, file.data + file.size);
    for (int i = 0; i < 1500; i++) {
        memcpy(file.data, original.data(), file.size);
        // The parts with a structure: the start, the head of the texture file and everything behind the pixels.
        for (int n = 0; n < 1 + i % 8; n++) {
            size_t area = random() % 3;
            size_t at = area == 0 ? random() % 0x54 : area == 1 ? 0x1000 + random() % 0x600 : 1052776 + random() % (file.size - 1052776);
            file.data[at] = static_cast<uint8_t>(random());
        }
        // No more than the memory there is.
        pce::font::BitmapFile* parsed = pce::font::ParseBitmapFile(file.data, i % 5 == 0 ? random() % file.size : file.size);
        (parsed != nullptr ? accepted : refused)++;
        pce::font::DeleteBitmapFile(parsed);
    }
    printf("damaged bitmap fonts: %d refused, %d read\n", refused, accepted);

    // A font that was read despite damage has to stay inside its tables.
    int used = 0;
    for (int i = 0; i < 60; i++) {
        memcpy(file.data, original.data(), file.size);
        size_t at = 1052776 + random() % (file.size - 1052776);
        file.data[at] = static_cast<uint8_t>(random());
        nn::font::ResFont font;
        if (font.SetResource(s_Device, file.data, nullptr, 0, 0)) {
            used++;
            for (uint32_t code = 0; code < 0x10000; code += 7) {
                nn::font::Glyph glyph;
                font.GetGlyph(&glyph, code);
                font.GetKerning(code, code ^ 1);
                CHECK(glyph.sheetIndex < 2 && glyph.cellX + glyph.glyphWidth <= 1024 + 255, "outside");
            }
            font.RemoveResource(s_Device);
        }
        font.Finalize(s_Device);
    }
    CHECK(used > 0, "none used");

    nn::font::ResFont none;
    uint8_t junk[64] = "FFNT";
    CHECK(!none.SetResource(s_Device, junk, nullptr, 0, 0), "junk");
    CHECK(none.GetHeight() == 0 && !none.IsBorderEffectEnabled() && !none.HasGlyph('A'), "junk");
    Buffer buffer(4);
    Writer writer;
    writer.SetFont(&none);
    writer.SetDispStringBuffer(buffer.get());
    writer.StartPrint();
    writer.Print(U(u"AB"), 2);
    CHECK(buffer.count() == 0, "junk drew");

    File outline(folder + "/YoshiFont_KR.bfttf");
    std::vector<uint8_t> good(outline.data, outline.data + outline.size);
    int bad = 0;
    for (int i = 0; i < 20; i++) {
        memcpy(outline.data, good.data(), good.size());
        size_t size = good.size();
        if (i % 4 == 0) {
            size = random() % size;
        } else {
            outline.data[i < 10 ? random() % 0x100 : random() % size] ^= 1 + random() % 255;
        }
        Scalable scalable(outline.data, size);
        bad += !scalable.good;
        nn::font::Glyph glyph;
        scalable.font->GetGlyph(&glyph, 'A');
        scalable.font->GetHeight();
    }
    printf("damaged outline fonts: %d of 20 refused\n", bad);
    CHECK(bad >= 18, "%d", bad);
}

int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 3) {
        return 2;
    }
    s_Device = reinterpret_cast<Device*>(&s_Device);
    TestBitmap(argv[1], argv[2]);
    TestScalable(argv[1], argv[2]);
    TestWriter(argv[1], argv[2]);
    TestDamaged(argv[1]);
    CHECK(fake::g_LiveObjects == 0, "%d objects left", fake::g_LiveObjects);
    CHECK(s_Blocks == 0, "%d blocks left", s_Blocks.load());
    printf(s_Failures == 0 ? "all passed\n" : "%d FAILED\n", s_Failures);
    return s_Failures != 0;
}
