// The game's own window frame, letters, button pictures and icons for Paper Cut's code (game_pictures.h).
//
// The files are read a second time, beside the game's own loading: what the game holds in its memory is changed in place
// for its renderer. That happens on a thread of its own, once the game's files can be read, and until it is done there
// is no picture: Paper Cut's code then draws plain shapes.
#include "game_pictures.h"

#include "button_prompts/button_pictures.h"
#include "controllers_item_wheel.h"

#include <string.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "font/font_file.h"
#include "font/manager.h"
#include "fs/manager.h"
#include "hd/remake_font.h"
#include "hd/remake_tex.h"
#include "hd/remake_ui.h"
#include "hud/hud.h"
#include "imgui_layer.h"
#include "new_items/own_icons.h"
#include "nn/fs/fs_File.h"
#include "linked_face_icon.h"
#include "other_letters.h"
#include "port/ui_kit.h"
#include "stb/stb_truetype.h"
#include "wld/fld/data/item_data.h"
#include "wld/fld/data/ui_data.h"
#include "wld/fld/item/data.h"
#include "zstd/zstd.h"

namespace pce {
namespace font {
// sdk/src/font/internal.h: the plain font in one of the game's font files, every 32-bit word of it changed by `mask`.
size_t FindOutlineFont(const uint8_t* data, size_t size, size_t* offset, uint32_t* mask);
bool IsFontIntact(const uint8_t* data, size_t size);
}  // namespace font

namespace paper_cut {
namespace {

// ---------------------------------------------------------------------------------------------------------------------
// The files
// ---------------------------------------------------------------------------------------------------------------------

bool ReadGameFile(const char* path, std::vector<uint8_t>* bytes) {
    nn::fs::FileHandle file;
    if (nn::fs::OpenFile(&file, path, nn::fs::OpenMode_Read).IsFailure()) {
        return false;
    }
    s64 size = 0;
    std::vector<uint8_t> packed;
    bool isGood = nn::fs::GetFileSize(&size, file).IsSuccess() && size > 0;
    if (isGood) {
        packed.resize(size);
        isGood = nn::fs::ReadFile(file, 0, packed.data(), packed.size()).IsSuccess();
    }
    nn::fs::CloseFile(file);
    if (!isGood) {
        return false;
    }
    const unsigned long long whole = ZSTD_getFrameContentSize(packed.data(), packed.size());
    if (whole == 0 || whole > 64 * 1024 * 1024) {  // also the numbers that stand for an error
        return false;
    }
    bytes->resize(whole);
    return ZSTD_decompress(bytes->data(), whole, packed.data(), packed.size()) == whole;
}

/** What the thread has read. It writes a part, then says so; from then on only the main thread uses that part. */
struct Files {
    hd::Image window, frame;          // the window as it is in the file, and as nine equal parts
    rtex::Font buttons;               // the pictures of the buttons, a font of the console's
    std::vector<uint8_t> iconBytes;   // the menus' icons
    std::vector<rtex::Bntx> icons;
    hd::Image hand;                   // the menus' cursor
    std::atomic<bool> hasFrame = false, hasButtons = false, hasIcons = false, hasHand = false;
};

Files& GetFiles() {
    static Files* const s_Files = new Files;  // (never freed: the thread may still be at work when the program ends)
    return *s_Files;
}

/** The texture of this name in one of the game's files. */
bool FindTexture(const std::vector<uint8_t>& bytes, const char* name, hd::Image* image) {
    for (const size_t at : rtex::findBntx(bytes.data(), bytes.size())) {
        rtex::Bntx set;
        std::string error;
        if (!rtex::parseBntx(bytes.data() + at, bytes.size() - at, set, error)) {
            continue;
        }
        for (const rtex::Texture& texture : set.textures) {
            if (texture.name == name) {
                return rtex::decodeTexture(set, texture, *image, error);
            }
        }
    }
    return false;
}

/**
 * The window of the menu's explanations as nine equal parts, as Paper Cut's code stretches them: its corners into the
 * outer parts, its paper into the middle one. Paper Cut's own fitting does it, which wants the shape to fit it to: here a
 * plain square with a little room for the shadow.
 */
hd::Image MakeFrame(const hd::Image& window) {
    const int SIZE = 72, ROOM = 2;
    hd::Image shape;
    shape.resize(SIZE, SIZE);
    for (int y = ROOM; y < SIZE - ROOM; y++) {
        for (int x = ROOM; x < SIZE - ROOM; x++) {
            memset(shape.at(x, y), 255, 4);
        }
    }
    hd::Image frame = rtex::fitNine(shape, window, 2);
    // The last of the shadow would end in a straight line round the window, as there is no room for all of it.
    for (size_t i = 0; i + 3 < frame.px.size(); i += 4) {
        uint8_t* const pixel = &frame.px[i];
        if (std::max({pixel[0], pixel[1], pixel[2]}) < 60) {
            pixel[3] = static_cast<uint8_t>(std::max(pixel[3] - 40, 0));
        }
    }
    return frame;
}

void ReadFiles() {
    Files& files = GetFiles();
    std::vector<uint8_t> bytes;
    if (ReadGameFile("contents:/ui/cmn/Wdw_Explain.bfres.zst", &bytes) && FindTexture(bytes, "Wdw_Base", &files.window)) {
        files.frame = MakeFrame(files.window);
        files.hasFrame = true;
    } else {
        fprintf(stderr, "[paper cut] the game's window frame can't be read\n");
    }
    if (ReadGameFile("contents:/ui/cmn/Cursor_Finger1.bfres.zst", &bytes) && FindTexture(bytes, "Cursor_Finger1", &files.hand)) {
        files.hasHand = true;
    } else {
        fprintf(stderr, "[paper cut] the menus' hand can't be read\n");
    }
    std::string error;
    if (ReadGameFile("contents:/font/nintendo_ext_003.bffnt.zst", &bytes) && rtex::parseFont(std::move(bytes), files.buttons, error)) {
        files.hasButtons = true;
    } else {
        fprintf(stderr, "[paper cut] the pictures of the buttons can't be read\n");
    }
    if (ReadGameFile("contents:/ui/icon/icon.bntx.zst", &files.iconBytes)) {
        for (const size_t at : rtex::findBntx(files.iconBytes.data(), files.iconBytes.size())) {
            rtex::Bntx set;
            if (rtex::parseBntx(files.iconBytes.data() + at, files.iconBytes.size() - at, set, error)) {
                files.icons.push_back(std::move(set));
            }
        }
        files.hasIcons = true;
    } else {
        fprintf(stderr, "[paper cut] the game's icons can't be read\n");
    }
}

/** Has the files read, once they can be. */
void Prepare() {
    static bool s_HasStarted = false;
    if (!s_HasStarted && ::fs::g_Manager != nullptr) {
        s_HasStarted = true;
        std::thread(ReadFiles).detach();
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// The letters
// ---------------------------------------------------------------------------------------------------------------------

// Paper Cut's line is 24 units high, its capitals stand on a line 20 units down and are 16 high.
const float BASELINE = 20.0f, CAPITALS = 16.0f, MIDDLE = 12.0f;
const float PIXELS = 64.0f / 24.0f;  // of a letter's picture for each unit: about what a large text has on the screen

/** Pictures side by side on a few textures, with room between them for the smaller copies. */
class Sheets {
public:
    /** Puts `coverage` on a sheet as white with that alpha; the letter gets the sheet and its place there. */
    bool add(const std::vector<uint8_t>& coverage, int width, int height, gamelook::Glyph* letter) {
        const int ROOM = 4;
        if (width + ROOM > SIZE || height + ROOM > SIZE) {
            return false;
        }
        if (m_X + width + ROOM > SIZE) {
            m_X = 0;
            m_Y += m_RowHeight;
            m_RowHeight = 0;
        }
        if (!m_Sheet || m_Y + height + ROOM > SIZE) {
            m_Sheet = AddTexture(SIZE, SIZE, std::vector<uint8_t>(size_t(SIZE) * SIZE * 4).data());
            m_X = m_Y = m_RowHeight = 0;
        }
        std::vector<uint8_t> pixels(coverage.size() * 4, 255);
        for (size_t i = 0; i < coverage.size(); i++) {
            pixels[i * 4 + 3] = coverage[i];
        }
        if (!FillTexture(m_Sheet, m_X, m_Y, width, height, pixels.data())) {
            return false;
        }
        letter->tex = m_Sheet;
        letter->uv0 = ImVec2(static_cast<float>(m_X) / SIZE, static_cast<float>(m_Y) / SIZE);
        letter->uv1 = ImVec2(static_cast<float>(m_X + width) / SIZE, static_cast<float>(m_Y + height) / SIZE);
        m_X += width + ROOM;
        m_RowHeight = std::max(m_RowHeight, height + ROOM);
        return true;
    }

private:
    static const int SIZE = 1024;
    ImTextureID m_Sheet{};
    int m_X = 0, m_Y = 0, m_RowHeight = 0;
};

Sheets& GetSheets() {
    static Sheets s_Sheets;
    return s_Sheets;
}

/** The outlines that the game has open in every language. */
const ::font::FontFile* GetOwnOutlines() {
    const int OUTLINE_FILE = 1;  // of the font manager's files the first with outlines, in every language
    return ::font::g_Manager != nullptr && ::font::g_Manager->m_IsReady ? ::font::g_Manager->m_Files[OUTLINE_FILE] : nullptr;
}

/** One of the game's outline fonts, as the hud's own letters take it (hud/hud.cpp). */
class Letters {
public:
    explicit Letters(const ::font::FontFile* file) : m_File(file) {}

    bool prepare() {
        if (m_IsReady || m_HasFailed) {
            return m_IsReady;
        }
        const ::font::FontFile* const file = m_File;
        size_t offset = 0;
        uint32_t mask = 0;
        const size_t size = file->getData() != nullptr ? font::FindOutlineFont(file->getData(), file->getSize(), &offset, &mask) : 0;
        m_HasFailed = true;
        if (size == 0) {
            fprintf(stderr, "[paper cut] the game's outline font can't be read\n");
            return false;
        }
        m_Data.assign(file->getData() + offset, file->getData() + offset + size);
        for (size_t i = 0; i < size; i++) {
            m_Data[i] ^= static_cast<uint8_t>(mask >> (24 - 8 * (i & 3)));
        }
        int left, bottom, right, top;
        if (!font::IsFontIntact(m_Data.data(), size) || stbtt_InitFont(&m_Info, m_Data.data(), 0) == 0 ||
            stbtt_GetCodepointBox(&m_Info, 'H', &left, &bottom, &right, &top) == 0 || top <= 0) {
            fprintf(stderr, "[paper cut] the game's outline font is damaged\n");
            return false;
        }
        m_Scale = CAPITALS * PIXELS / static_cast<float>(top);
        m_HasFailed = false;
        m_IsReady = true;
        return true;
    }

    /** Null: the font hasn't the letter. */
    const gamelook::Glyph* get(uint32_t code) {
        if (!prepare()) {
            return nullptr;
        }
        const auto known = m_Letters.find(code);
        if (known != m_Letters.end()) {
            return known->second.isThere ? &known->second.glyph : nullptr;
        }
        Letter& letter = m_Letters[code];
        const int index = stbtt_FindGlyphIndex(&m_Info, static_cast<int>(code));
        // (from e000 on are pictures of everyone's own: Paper Cut's are in its own font)
        if (index == 0 || (code >= 0xe000 && code <= 0xf8ff)) {
            return nullptr;
        }
        letter.isThere = true;
        int advance, bearing, left, top, right, bottom;
        stbtt_GetGlyphHMetrics(&m_Info, index, &advance, &bearing);
        letter.glyph.advance = static_cast<float>(advance) * m_Scale / PIXELS;
        stbtt_GetGlyphBitmapBox(&m_Info, index, m_Scale, m_Scale, &left, &top, &right, &bottom);
        if (right > left && bottom > top) {
            // (a pixel more on each side, so that the edge stays soft)
            const int width = right - left + 2, height = bottom - top + 2;
            std::vector<uint8_t> coverage(static_cast<size_t>(width) * height);
            stbtt_MakeGlyphBitmap(&m_Info, &coverage[static_cast<size_t>(width) + 1], right - left, bottom - top, width, m_Scale, m_Scale, index);
            if (GetSheets().add(coverage, width, height, &letter.glyph)) {
                letter.glyph.x0 = static_cast<float>(left - 1) / PIXELS;
                letter.glyph.x1 = static_cast<float>(right + 1) / PIXELS;
                if (IsSpreadLetter(code)) {
                    const float gap = 0.8f;
                    letter.glyph.x1 += gap - letter.glyph.x0;
                    letter.glyph.x0 = gap;
                    letter.glyph.advance = letter.glyph.x1 + gap;
                }
                letter.glyph.y0 = BASELINE + static_cast<float>(top - 1) / PIXELS;
                letter.glyph.y1 = BASELINE + static_cast<float>(bottom + 1) / PIXELS;
            }
        }
        return &letter.glyph;
    }

private:
    struct Letter {
        bool isThere = false;
        gamelook::Glyph glyph;
    };
    const ::font::FontFile* const m_File;
    bool m_IsReady = false, m_HasFailed = false;
    std::vector<uint8_t> m_Data;
    stbtt_fontinfo m_Info = {};
    float m_Scale = 1.0f;  // pixels for each of the font's units
    std::unordered_map<uint32_t, Letter> m_Letters;
};

/** The letters of a font of the game; null before it is there. */
Letters* GetLetters(const ::font::FontFile* file) {
    static std::map<const ::font::FontFile*, std::unique_ptr<Letters>> s_Letters;
    if (file == nullptr) {
        return nullptr;
    }
    std::unique_ptr<Letters>& letters = s_Letters[file];
    if (letters == nullptr) {
        letters = std::make_unique<Letters>(file);
    }
    return letters.get();
}

// ---------------------------------------------------------------------------------------------------------------------
// The buttons
// ---------------------------------------------------------------------------------------------------------------------

/** The GameCube's buttons with the characters of those that do the same here (port.cpp), as an outline and filled. */
const struct {
    int button;
    const char* name;
    char32_t outline, filled;
} BUTTONS[] = {
    {0x100, "A", 0xe0a0, 0xe0e0},   {0x200, "B", 0xe0a1, 0xe0e1},    {0x400, "X", 0xe0a2, 0xe0e2},     {0x800, "Y", 0xe0a3, 0xe0e3},
    {0x40, "L", 0xe0a4, 0xe0e4},    {0x20, "R", 0xe0a5, 0xe0e5},     {0x10, "Z", 0xe0a6, 0xe0e6},      {0x1000, "START", 0xe0b3, 0xe0ef},
    {0x8, "UP", 0xe0af, 0xe0eb},    {0x4, "DOWN", 0xe0b0, 0xe0ec},   {0x1, "LEFT", 0xe0b1, 0xe0ed},    {0x2, "RIGHT", 0xe0b2, 0xe0ee},
    {0x10000, "STICK", 0xe0c1, 0xe101}, {0x20000, nullptr, 0xe0c1, 0xe101}, {0x40000, nullptr, 0xe0c1, 0xe101}, {0x80000, nullptr, 0xe0c1, 0xe101},
    {0, "CSTICK", 0xe0c2, 0xe102},  {0, "DPAD", 0xe0d0, 0xe0ea},
};
const int BUTTON_COUNT = sizeof(BUTTONS) / sizeof(BUTTONS[0]);

/** The picture of a button, how much of each pixel it covers; false when it can't be had. */
bool GetButtonPicture(char32_t code, std::vector<uint8_t>* coverage, int* width, int* height) {
    Files& files = GetFiles();
    rtex::FontLine line;
    if (!files.hasButtons || !rtex::drawLine(files.buttons, std::u32string(1, code), line) || line.w <= 0 || line.h <= 0) {
        return false;
    }
    *width = line.w;
    *height = line.h;
    coverage->resize(line.cover.size());
    std::transform(line.cover.begin(), line.cover.end(), coverage->begin(), [](float covered) { return static_cast<uint8_t>(covered * 255.0f + 0.5f); });
    return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// The icons
// ---------------------------------------------------------------------------------------------------------------------

const char* GetIconName(int id) {
    static const char* const HUD[] = {"ICON_ID_STATUS_MARIO_FACE", "ICON_ID_COMMON_HP_ITEM", "ICON_ID_COMMON_FP_ITEM", "ICON_ID_COMMON_FP_ITEM"};
    static const char* const PARTNERS[] = {nullptr,
                                           "ICON_ID_BATTLE_KURIBO",
                                           "ICON_ID_BATTLE_KAME",
                                           "ICON_ID_BATTLE_BOMB",
                                           "ICON_ID_BATTLE_YOSHI",
                                           "ICON_ID_BATTLE_CLOUD",
                                           "ICON_ID_BATTLE_VIVIAN",
                                           "ICON_ID_BATTLE_CHUCHU"};
    if (id >= ICON_HUD && id < ICON_HUD + 4) {
        return HUD[id - ICON_HUD];
    }
    if (id >= ICON_ITEMS && id < ICON_ITEMS_END) {
        return GetItemIconName(id);
    }
    return id > ICON_PARTNERS && id <= ICON_PARTNERS + 7 ? PARTNERS[id - ICON_PARTNERS] : nullptr;
}

/** The picture of one of the game's icons ("ICON_ID_.."). */
bool FindIcon(const char* name, hd::Image* image) {
    if (const std::vector<u8>* const own = pce::new_items::GetIconPixels(name)) {
        image->resize(pce::new_items::ICON_SIZE, pce::new_items::ICON_SIZE);
        std::copy(own->begin(), own->end(), image->px.begin());
        return true;
    }
    // The list of the icons' textures is there with the world.
    const char* const texture = name != nullptr && GetFiles().hasIcons && hud::IsInGame() ? wld::fld::data::GetIconFile(name) : nullptr;
    if (texture == nullptr) {
        return false;
    }
    for (const rtex::Bntx& set : GetFiles().icons) {
        for (const rtex::Texture& one : set.textures) {
            std::string error;
            if (one.name == texture) {
                return rtex::decodeTexture(set, one, *image, error);
            }
        }
    }
    return false;
}

bool GetIconPicture(int id, hd::Image* image) {
    if (id >= ICON_BUTTONS && id < ICON_BUTTONS + BUTTON_COUNT * 2) {
        // Dark, for the light window it is drawn on; the filled one is the held one.
        const auto& button = BUTTONS[(id - ICON_BUTTONS) / 2];
        std::vector<uint8_t> coverage;
        int width, height;
        if (!GetButtonPicture((id - ICON_BUTTONS) % 2 != 0 ? button.filled : button.outline, &coverage, &width, &height)) {
            return false;
        }
        image->resize(width, height);
        for (size_t i = 0; i < coverage.size(); i++) {
            memset(&image->px[i * 4], 0x30, 3);
            image->px[i * 4 + 3] = coverage[i];
        }
        return true;
    }
    if (id >= ICON_FRIENDS && id < ICON_HAND) {
        std::vector<uint8_t> face;
        if (!linked::ReadFace(id - ICON_FRIENDS, &face)) {
            return false;
        }
        image->resize(linked::FACE_SIZE, linked::FACE_SIZE);
        std::copy(face.begin(), face.end(), image->px.begin());
        return true;
    }
    if (id == ICON_HAND) {
        if (GetFiles().hasHand) {
            *image = GetFiles().hand;
        }
        return GetFiles().hasHand;
    }
    return FindIcon(GetIconName(id), image);
}

/**
 * One of the icons' larger files, 28 MB: read on a thread, and kept until some seconds after the last picture was asked of it. Null: not
 * yet, or there is none, which `isMissing` tells.
 */
std::shared_ptr<const std::vector<uint8_t>> GetIconFile(const std::string& path, bool* isMissing) {
    struct Read {
        std::string path;
        std::shared_ptr<const std::vector<uint8_t>> bytes;
        std::atomic<bool> isDone = false;
        std::chrono::steady_clock::time_point used;
    };
    static std::shared_ptr<Read> s_Read;
    const auto now = std::chrono::steady_clock::now();
    if (s_Read != nullptr && s_Read->isDone && (s_Read->path != path || s_Read->bytes == nullptr) && now - s_Read->used > std::chrono::seconds(1)) {
        s_Read = nullptr;
    }
    if (s_Read == nullptr) {
        s_Read = std::make_shared<Read>();
        s_Read->path = path;
        s_Read->used = now;
        std::thread([read = s_Read] {
            auto bytes = std::make_shared<std::vector<uint8_t>>();
            if (ReadGameFile(read->path.c_str(), bytes.get())) {
                read->bytes = std::move(bytes);
            }
            read->isDone = true;
        }).detach();
    }
    if (s_Read->path != path || !s_Read->isDone) {
        return nullptr;
    }
    *isMissing = s_Read->bytes == nullptr;
    s_Read->used = now;
    return s_Read->bytes;
}

/** Half as large in both ways, each pixel the mean of four. */
hd::Image Halve(const hd::Image& from) {
    hd::Image to;
    to.resize(from.w / 2, from.h / 2);
    for (int y = 0; y < to.h; y++) {
        for (int x = 0; x < to.w; x++) {
            unsigned sum[4] = {};
            for (int i = 0; i < 4; i++) {
                const uint8_t* const pixel = &from.px[(static_cast<size_t>(2 * y + i / 2) * from.w + 2 * x + i % 2) * 4];
                for (int c = 0; c < 3; c++) {
                    sum[c] += pixel[c] * pixel[3];
                }
                sum[3] += pixel[3];
            }
            uint8_t* const pixel = &to.px[(static_cast<size_t>(y) * to.w + x) * 4];
            for (int c = 0; c < 3; c++) {
                pixel[c] = sum[3] != 0 ? static_cast<uint8_t>(sum[c] / sum[3]) : 0;
            }
            pixel[3] = static_cast<uint8_t>(sum[3] / 4);
        }
    }
    return to;
}

}  // namespace

std::shared_ptr<const std::vector<uint8_t>> GetIconByName(const char* name, int size, int* width, int* height) {
    struct Kept {
        std::shared_ptr<const std::vector<uint8_t>> pixels;
        int width, height;
    };
    static std::map<std::pair<std::string, int>, Kept> s_Kept;
    int steps = 16;  // (in powers of two: what grows as it comes nearer isn't read anew for each size)
    while (steps < size) {
        steps *= 2;
    }
    size = steps;
    const auto kept = s_Kept.find({name, size});
    if (kept != s_Kept.end()) {
        *width = kept->second.width;
        *height = kept->second.height;
        return kept->second.pixels;
    }
    Prepare();
    const std::string plain(name, strcspn(name, "@#"));
    hd::Image image;
    if (const size_t slash = plain.rfind('/'); slash != std::string::npos) {
        std::vector<uint8_t> bytes;
        if (::fs::g_Manager == nullptr) {
            return nullptr;
        }
        const std::string folder = plain[0] == '/' ? "contents:" : "contents:/ui/";
        if (plain.compare(0, 5, "icon/") == 0) {
            bool isMissing = false;
            const auto file = GetIconFile(folder + plain.substr(0, slash) + ".bntx.zst", &isMissing);
            if (file == nullptr && !isMissing) {
                return nullptr;
            }
            if (file == nullptr || !FindTexture(*file, plain.c_str() + slash + 1, &image)) {
                fprintf(stderr, "[paper cut] the game has no picture \"%s\"\n", plain.c_str());
                s_Kept[{name, size}] = {nullptr, 0, 0};
                return nullptr;
            }
        } else if (!ReadGameFile((folder + plain.substr(0, slash) + ".bfres.zst").c_str(), &bytes) ||
            !FindTexture(bytes, plain.c_str() + slash + 1, &image)) {
            fprintf(stderr, "[paper cut] the game has no picture \"%s\"\n", plain.c_str());
            s_Kept[{name, size}] = {nullptr, 0, 0};
            return nullptr;
        }
    } else {
        const bool isItem = plain.compare(0, 5, "ITEM_") == 0;
        const wld::fld::item::ItemData* const item = isItem && hud::IsInGame() ? wld::fld::data::GetItemData(plain.c_str()) : nullptr;
        const char* const icon = isItem ? item != nullptr ? item->icon : nullptr : plain.c_str();
        if (!GetFiles().hasIcons || !FindIcon(icon, &image)) {
            return nullptr;
        }
    }
    if (const char* const part = strchr(name, '@')) {
        int x = 0, y = 0, w = 0, h = 0;
        if (sscanf(part, "@%d,%d,%d,%d", &x, &y, &w, &h) == 4 && x >= 0 && y >= 0 && w > 0 && h > 0 && x + w <= image.w && y + h <= image.h) {
            hd::Image cut;
            cut.resize(w, h);
            for (int row = 0; row < h; row++) {
                memcpy(cut.at(0, row), image.at(x, y + row), static_cast<size_t>(w) * 4);
            }
            image = cut;
        }
    }
    if (const char* const mark = strchr(name, '#')) {
        const unsigned color = static_cast<unsigned>(strtoul(mark + 1, nullptr, 16));
        for (size_t i = 0; i + 3 < image.px.size(); i += 4) {
            uint8_t* const pixel = &image.px[i];
            const int most = std::max({pixel[0], pixel[1], pixel[2]}), least = std::min({pixel[0], pixel[1], pixel[2]});
            const float share = std::min(static_cast<float>(most - least) / 110.0f, 1.0f);  // of colour: none in the white rim
            for (int c = 0; c < 3; c++) {
                const float wanted = static_cast<float>(color >> (16 - 8 * c) & 0xff) * static_cast<float>(most) / 230.0f;
                pixel[c] = static_cast<uint8_t>(std::min(static_cast<float>(pixel[c]) * (1.0f - share) + wanted * share, 255.0f));
            }
        }
    }
    while (std::min(image.w, image.h) >= 2 * std::max(size, 1)) {
        image = Halve(image);
    }
    *width = image.w;
    *height = image.h;
    auto pixels = std::make_shared<const std::vector<uint8_t>>(image.px.begin(), image.px.end());
    s_Kept[{name, size}] = {pixels, image.w, image.h};
    return pixels;
}

bool ReadPictures(const char* file, const std::vector<std::string>& names, std::vector<hd::Image>* images) {
    std::vector<uint8_t> bytes;
    if (::fs::g_Manager == nullptr || !ReadGameFile(((file[0] == '/' ? "contents:" : "contents:/ui/") + std::string(file) + ".bfres.zst").c_str(), &bytes)) {
        return false;
    }
    images->assign(names.size(), {});
    for (size_t i = 0; i < names.size(); i++) {
        if (!FindTexture(bytes, names[i].c_str(), &(*images)[i])) {
            return false;
        }
    }
    return true;
}

bool GetLayoutPlaces(const char* layout, std::map<std::string, hud::Point>* places) {
    std::vector<uint8_t> bytes;
    if (::fs::g_Manager == nullptr || !ReadGameFile((std::string("contents:/ui/") + layout + ".bfres.zst").c_str(), &bytes)) {
        return false;
    }
    // The skeleton of the file's first model: its bones follow each other, 96 bytes each (name, number, parent, place).
    const auto read = [&bytes](size_t at, void* out, size_t size) {
        if (at > bytes.size() || size > bytes.size() - at) {
            return false;
        }
        memcpy(out, bytes.data() + at, size);
        return true;
    };
    static const char MARK[4] = {'F', 'S', 'K', 'L'};
    const auto skeleton = std::search(bytes.begin(), bytes.end(), MARK, MARK + 4);
    uint64_t bones = 0;
    if (skeleton == bytes.end() || !read(static_cast<size_t>(skeleton - bytes.begin()) + 16, &bones, sizeof(bones))) {
        return false;
    }
    std::vector<hud::Point> all;
    for (size_t at = bones;; at += 96) {
        uint64_t name = 0;
        uint16_t number = 0, length = 0;
        int16_t parent = 0;
        float place[2];
        if (!read(at, &name, 8) || !read(at + 0x28, &number, 2) || !read(at + 0x2a, &parent, 2) || !read(at + 0x54, place, 8) || number != all.size() ||
            parent >= static_cast<int>(all.size()) || !read(name, &length, 2) || length == 0 || length > 64 || name + 2 + length > bytes.size()) {
            break;
        }
        const hud::Point from = parent >= 0 ? all[parent] : hud::Point{0.0f, 0.0f};
        all.push_back({from.x + place[0], from.y + place[1]});
        (*places)[std::string(reinterpret_cast<const char*>(bytes.data()) + name + 2, length)] = all.back();
    }
    return !all.empty();
}

bool ReadIcon(int id, hd::Image* image) { return GetIconPicture(id, image); }

const hd::Image* GetWindowPicture() {
    Prepare();
    return GetFiles().hasFrame ? &GetFiles().window : nullptr;
}

bool GetButtonCoverage(char32_t code, std::vector<uint8_t>* coverage, int* width, int* height) {
    Prepare();
    return GetButtonPicture(code, coverage, width, height);
}

int GetButtonIcon(int button, bool isHeld) {
    for (int i = 0; i < BUTTON_COUNT && button != 0; i++) {
        if (BUTTONS[i].button == button) {
            return ICON_BUTTONS + i * 2 + (isHeld ? 1 : 0);
        }
    }
    return -1;
}

bool GetButtonLetter(const char* name, size_t length, gamelook::Glyph* letter) {
    static std::map<std::string, gamelook::Glyph> s_Known;
    Prepare();
    for (const auto& button : BUTTONS) {
        if (button.name == nullptr || strlen(button.name) != length || strncmp(button.name, name, length) != 0) {
            continue;
        }
        // The controller that is played with has pictures of its own, here as in the game's texts.
        button_prompts::Look look;
        const bool isOther = button_prompts::FindLook(button.filled, &look);
        const char32_t code = isOther && look.code != 0 ? look.code : button.filled;
        const std::string key = isOther && look.code == 0 ? look.name : std::to_string(static_cast<uint32_t>(code));
        const auto known = s_Known.find(key);
        if (known != s_Known.end()) {
            *letter = known->second;
            return true;
        }
        std::vector<uint8_t> coverage;
        int width, height = 64;
        if (isOther && look.code == 0) {
            coverage = button_prompts::DrawLook(look, height, &width);
        } else if (!GetButtonPicture(code, &coverage, &width, &height)) {
            return false;
        }
        if (!GetSheets().add(coverage, width, height, letter)) {
            return false;
        }
        const float unit = 21.0f / static_cast<float>(height);  // a little higher than the capitals, around their middle
        letter->x0 = 0.5f;
        letter->x1 = 0.5f + static_cast<float>(width) * unit;
        letter->y0 = MIDDLE - 10.5f;
        letter->y1 = MIDDLE + 10.5f;
        letter->advance = letter->x1 + 0.5f;
        s_Known[key] = *letter;
        return true;
    }
    return false;
}

}  // namespace paper_cut
}  // namespace pce

namespace gamelook {

bool gameFont() {
    pce::paper_cut::Prepare();
    pce::paper_cut::Letters* const letters = pce::paper_cut::GetLetters(pce::paper_cut::GetOwnOutlines());
    return letters != nullptr && letters->prepare();
}

bool gameGlyph(uint32_t code, Glyph* glyph) {
    // The menus' language may have letters that the font of the game's language hasn't.
    for (const ::font::FontFile* const file : {pce::paper_cut::GetOwnOutlines(), pce::paper_cut::GetOtherOutlines()}) {
        pce::paper_cut::Letters* const letters = pce::paper_cut::GetLetters(file);
        const Glyph* const known = letters != nullptr ? letters->get(code) : nullptr;
        if (known != nullptr) {
            *glyph = *known;
            return true;
        }
    }
    return false;
}

float letterSpace() { return 0.0f; }  // (the letters' own widths have it)
float letterMiddle() { return pce::paper_cut::MIDDLE; }

ImTextureID gameFrame() {
    static ImTextureID s_Frame{};
    pce::paper_cut::Prepare();
    if (!s_Frame && pce::paper_cut::GetFiles().hasFrame) {
        const hd::Image& frame = pce::paper_cut::GetFiles().frame;
        s_Frame = pce::paper_cut::AddTexture(frame.w, frame.h, frame.px.data());
    }
    return s_Frame;
}

ImTextureID gameIcon(int id, int* width, int* height) {
    struct Icon {
        ImTextureID texture;
        int width, height;
    };
    static std::unordered_map<int, Icon> s_Icons;
    pce::paper_cut::Prepare();
    auto known = s_Icons.find(id);
    if (known == s_Icons.end()) {
        hd::Image image;
        if (!pce::paper_cut::GetIconPicture(id, &image)) {
            return ImTextureID{};
        }
        known = s_Icons.emplace(id, Icon{pce::paper_cut::AddTexture(image.w, image.h, image.px.data()), image.w, image.h}).first;
    }
    *width = known->second.width;
    *height = known->second.height;
    return known->second.texture;
}

}  // namespace gamelook
