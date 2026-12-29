#include "hud.h"
#include "encore/camera.h"
#include "under.h"

#include <math.h>
#include <string.h>

#include <algorithm>
#include <map>

#include "button_glyphs.h"
#include "encore/features.h"
#include "encore/picture_events.h"
#include "font/manager.h"
#include "framework/package.h"
#include "framework/ready.h"
#include "paper_cut/game_pictures.h"
#include "gfx/camera.h"
#include "msg/manager.h"
#include "msg/text_writer.h"
#include "pce/finish.h"
#include "pce/testing.h"
#include "scene/manager.h"
#include "stb/stb_truetype.h"
#include "text_size/text_size.h"
#include "wld/btl/battle.h"
#include "wld/btl/seq/constants.h"
#include "wld/btl/ui/ui.h"
#include "wld/fld/manager.h"
#include "wld/fld/player/manager.h"
#include "wld/fld/player/player.h"
#include "wld/fld/state.h"
#include "wld/gfx_obj.h"
#include "wld/manager.h"

bool pce_LeavesNextPictureOut();  // features/fast_forward
void pce_PaintTouchHud(pce::hud::Canvas& canvas);

namespace pce {
namespace font {
// sdk/src/font/internal.h: the plain font in one of the game's font files, every 32-bit word of it changed by `mask`.
size_t FindOutlineFont(const uint8_t* data, size_t size, size_t* offset, uint32_t* mask);
bool IsFontIntact(const uint8_t* data, size_t size);
}  // namespace font

namespace hud {
namespace {

// The drawing has this part of the 1920 by 1080 places in each direction: enough for clear letters, and quick to send.
const f32 SCALE = 2.0f / 3.0f;
const f32 LINE_HEIGHT = 1.15f;
const f32 PLATE_MARGIN_X = 18.0f, PLATE_MARGIN_Y = 8.0f;
const f32 SCREEN_MARGIN = 24.0f;

// ---------------------------------------------------------------------------------------------------------------------
// The letters
// ---------------------------------------------------------------------------------------------------------------------

/** The game's outline font, in which every letter of the game's language can be drawn at any size. */
class Letters {
public:
    struct Glyph {
        int left, top, width, height;  // from the place on the baseline
        gfx::Bytes coverage;
    };

    bool prepare() {
        if (m_IsReady || m_HasFailed) {
            return m_IsReady;
        }
        const int OUTLINE_FILE = 1;  // of the font manager's files the first with outlines, in every language
        if (::font::g_Manager == nullptr || !::font::g_Manager->m_IsReady || ::font::g_Manager->m_Files[OUTLINE_FILE] == nullptr) {
            return false;
        }
        const ::font::FontFile* file = ::font::g_Manager->m_Files[OUTLINE_FILE];
        size_t offset = 0;
        uint32_t mask = 0;
        const size_t size = file->getData() != nullptr ? font::FindOutlineFont(file->getData(), file->getSize(), &offset, &mask) : 0;
        m_HasFailed = true;
        if (size == 0) {
            fprintf(stderr, "[hud] the game's outline font can't be read\n");
            return false;
        }
        m_Data.assign(file->getData() + offset, file->getData() + offset + size);
        for (size_t i = 0; i < size; i++) {
            m_Data[i] ^= static_cast<uint8_t>(mask >> (24 - 8 * (i & 3)));
        }
        if (!font::IsFontIntact(m_Data.data(), size) || stbtt_InitFont(&m_Info, m_Data.data(), 0) == 0) {
            fprintf(stderr, "[hud] the game's outline font is damaged\n");
            return false;
        }
        int descent, gap;
        stbtt_GetFontVMetrics(&m_Info, &m_Ascent, &descent, &gap);
        m_HasFailed = false;
        m_IsReady = true;
        return true;
    }

    f32 getAdvance(u32 code, u32 next, f32 size) {
        if (!prepare()) {
            return size * 0.5f;
        }
        int advance, bearing;
        const int glyph = stbtt_FindGlyphIndex(&m_Info, static_cast<int>(code));
        stbtt_GetGlyphHMetrics(&m_Info, glyph, &advance, &bearing);
        const int kerning = next != 0 ? stbtt_GetGlyphKernAdvance(&m_Info, glyph, stbtt_FindGlyphIndex(&m_Info, static_cast<int>(next))) : 0;
        return static_cast<f32>(advance + kerning) * getScale(size);
    }

    f32 getAscent(f32 size) { return prepare() ? static_cast<f32>(m_Ascent) * getScale(size) : size; }

    /** The letter at `size` pixels. */
    const Glyph& get(u32 code, int size) {
        const auto key = std::make_pair(code, size);
        const auto known = m_Glyphs.find(key);
        if (known != m_Glyphs.end()) {
            return known->second;
        }
        Glyph& glyph = m_Glyphs[key];
        const f32 scale = getScale(static_cast<f32>(size));
        const int index = stbtt_FindGlyphIndex(&m_Info, static_cast<int>(code));
        int right, bottom;
        stbtt_GetGlyphBitmapBox(&m_Info, index, scale, scale, &glyph.left, &glyph.top, &right, &bottom);
        glyph.width = std::max(right - glyph.left, 0);
        glyph.height = std::max(bottom - glyph.top, 0);
        if (glyph.width > 0 && glyph.height > 0) {
            glyph.coverage.assign(size_t(glyph.width) * glyph.height, 0);
            stbtt_MakeGlyphBitmap(&m_Info, glyph.coverage.data(), glyph.width, glyph.height, glyph.width, scale, scale, index);
        }
        return glyph;
    }

private:
    f32 getScale(f32 size) { return stbtt_ScaleForMappingEmToPixels(&m_Info, size); }

    bool m_IsReady = false, m_HasFailed = false;
    stbtt_fontinfo m_Info = {};
    int m_Ascent = 0;
    gfx::Bytes m_Data;
    std::map<std::pair<u32, int>, Glyph> m_Glyphs;
};

Letters& GetLetters() {
    static Letters s_Letters;
    return s_Letters;
}

// ---------------------------------------------------------------------------------------------------------------------
// The buttons in a text: {A}, {STICK}.. as pictures, in the look of the player's controller or as keys
// ---------------------------------------------------------------------------------------------------------------------

const char* const BUTTONS[] = {"{A}", "{B}", "{X}", "{Y}", "{Z}", "{L}", "{R}", "{START}", "{MINUS}", "{STICK}", "{CSTICK}", "{DPAD}"};
const u32 BUTTON_COUNT = 12, BUTTON_CODE = 0xf7c0;  // their letters: codes that no text has
const f32 BUTTON_HEIGHT = 1.12f, BUTTON_GAP = 0.06f;  // of the text's size

bool IsButton(u32 code) { return code >= BUTTON_CODE && code < BUTTON_CODE + BUTTON_COUNT; }

struct ButtonLook {
    GlyphSpec spec;
    std::string label;
    f32 width = 1.0f;  // in heights
};

const ButtonLook& GetButton(u32 index) {
    static ButtonLook s_Looks[BUTTON_COUNT];
    static int s_Style = -1;
    static u32 s_Age = 0;
    GlyphStyle style = GlyphStyle::Switch;
    buttonPromptsStyle(&style);
    if (s_Style != static_cast<int>(style) || s_Age++ > 4096) {  // (another binding shows a little later)
        s_Style = static_cast<int>(style);
        s_Age = 0;
        GlyphSpec specs[8];
        std::string labels[8];
        buttonPromptsPlan(style, specs, labels);
        const GlyphFace REST[] = {GlyphFace::Back, GlyphFace::LeftStick, GlyphFace::RightStick, GlyphFace::DPad};
        for (u32 i = 0; i < BUTTON_COUNT; i++) {
            ButtonLook& look = s_Looks[i];
            look = ButtonLook();
            if (i < 8) {
                look.spec = specs[i];
                look.label = labels[i];
            } else {
                look.spec.style = style == GlyphStyle::Keyboard ? GlyphStyle::Switch : style;  // (keys have no sticks)
                look.spec.face = REST[i - 8];
            }
            const GlyphFace face = look.spec.face;
            const bool isLong = face == GlyphFace::LeftShoulder || face == GlyphFace::RightShoulder || face == GlyphFace::LeftTrigger ||
                                face == GlyphFace::RightTrigger;
            look.width = look.label.size() > 1 ? 0.3f + 0.5f * static_cast<f32>(look.label.size()) : isLong ? 1.5f : 1.0f;
        }
        for (ButtonLook& look : s_Looks) {
            look.spec.label = look.label.empty() ? nullptr : look.label.c_str();
        }
    }
    return s_Looks[index];
}

/** The console's own picture of a button, as the game's texts show it; 0: this controller's button isn't one of the console's. */
char32_t GetGamePicture(const GlyphSpec& spec) {
    const bool isSwitch = spec.style == GlyphStyle::Switch;
    if (spec.style == GlyphStyle::Keyboard || spec.style == GlyphStyle::GameCube) {
        return 0;
    }
    switch (spec.face) {
    case GlyphFace::LeftStick: return 0xe101;
    case GlyphFace::RightStick: return 0xe102;
    case GlyphFace::DPad: return 0xe0ea;
    default: break;
    }
    if (spec.style == GlyphStyle::PlayStation) {
        return 0;
    }
    switch (spec.face) {  // (the letters of the others lie the other way round)
    case GlyphFace::South: return isSwitch ? 0xe0e1 : 0xe0e0;
    case GlyphFace::East: return isSwitch ? 0xe0e0 : 0xe0e1;
    case GlyphFace::West: return isSwitch ? 0xe0e3 : 0xe0e2;
    case GlyphFace::North: return isSwitch ? 0xe0e2 : 0xe0e3;
    case GlyphFace::LeftShoulder: return isSwitch ? 0xe0e4 : 0;
    case GlyphFace::RightShoulder: return isSwitch ? 0xe0e5 : 0;
    case GlyphFace::LeftTrigger: return isSwitch ? 0xe0e6 : 0;
    case GlyphFace::RightTrigger: return isSwitch ? 0xe0e7 : 0;
    case GlyphFace::Start: return isSwitch ? 0xe0ef : 0;
    case GlyphFace::Back: return isSwitch ? 0xe0f0 : 0;
    default: return 0;
    }
}

/** A button's picture from the game's font, once for each. */
struct ButtonPicture {
    std::vector<uint8_t> coverage;
    int width = 0, height = 0;
};
const ButtonPicture* GetButtonPicture(const GlyphSpec& spec) {
    static std::map<char32_t, ButtonPicture> s_Pictures;
    const char32_t code = GetGamePicture(spec);
    if (code == 0) {
        return nullptr;
    }
    const auto known = s_Pictures.find(code);
    if (known != s_Pictures.end()) {
        return &known->second;
    }
    ButtonPicture picture;
    if (!paper_cut::GetButtonCoverage(code, &picture.coverage, &picture.width, &picture.height)) {
        return nullptr;
    }
    return &(s_Pictures[code] = std::move(picture));
}

/** How wide a button is in heights. */
f32 GetButtonWidth(const ButtonLook& look) {
    const ButtonPicture* const picture = GetButtonPicture(look.spec);
    return picture != nullptr ? static_cast<f32>(picture->width) / static_cast<f32>(picture->height) : look.width;
}

/** The text with a letter of BUTTON_CODE for each button's name. */
std::u16string WithButtons(const std::u16string& text) {
    if (text.find(u'{') == std::u16string::npos) {
        return text;
    }
    std::u16string out = text;
    for (u32 i = 0; i < BUTTON_COUNT; i++) {
        const std::u16string name(BUTTONS[i], BUTTONS[i] + strlen(BUTTONS[i]));
        for (size_t at = 0; (at = out.find(name, at)) != std::u16string::npos; at++) {
            out.replace(at, name.size(), 1, static_cast<char16_t>(BUTTON_CODE + i));
        }
    }
    return out;
}

/** The character at `*at`, which goes on to the next one; 0 at the end. */
u32 ReadCode(const std::u16string& text, size_t* at) {
    if (*at >= text.size()) {
        return 0;
    }
    const u32 first = text[(*at)++];
    if (first >= 0xd800 && first < 0xdc00 && *at < text.size()) {
        const u32 second = text[(*at)++];
        return 0x10000 + ((first - 0xd800) << 10) + (second - 0xdc00);
    }
    return first;
}

/** From the letter `code` to the next. */
f32 GetAdvance(u32 code, u32 next, f32 size) {
    return IsButton(code) ? size * (GetButtonWidth(GetButton(code - BUTTON_CODE)) * BUTTON_HEIGHT + 2.0f * BUTTON_GAP)
                          : GetLetters().getAdvance(code, IsButton(next) ? 0 : next, size);
}

f32 MeasureLine(const std::u16string& line, f32 size) {
    f32 width = 0.0f;
    size_t at = 0;
    for (u32 code = ReadCode(line, &at); code != 0;) {
        const u32 next = ReadCode(line, &at);
        width += GetAdvance(code, next, size);
        code = next;
    }
    return width;
}

/** The lines of a text, broken where they get too long. */
std::vector<std::u16string> BreakLines(const std::u16string& written, const TextStyle& style) {
    const std::u16string text = WithButtons(written);
    std::vector<std::u16string> lines;
    size_t begin = 0;
    while (begin <= text.size()) {
        const size_t end = std::min(text.find(u'\n', begin), text.size());
        const std::u16string line = text.substr(begin, end - begin);
        begin = end + 1;
        if (style.maxWidth <= 0.0f || MeasureLine(line, style.size) <= style.maxWidth) {
            lines.push_back(line);
            continue;
        }
        std::u16string current;
        for (size_t at = 0; at < line.size();) {
            const size_t space = std::min(line.find(u' ', at), line.size());
            const std::u16string word = line.substr(at, space - at);
            const std::u16string longer = current.empty() ? word : current + u" " + word;
            if (!current.empty() && MeasureLine(longer, style.size) > style.maxWidth) {
                lines.push_back(current);
                current = word;
            } else {
                current = longer;
            }
            at = space + 1;
        }
        lines.push_back(current);
    }
    return lines;
}

// ---------------------------------------------------------------------------------------------------------------------
// The pixels
// ---------------------------------------------------------------------------------------------------------------------

/** Puts a colour on a pixel, `coverage` 0 to 1. What is in the picture is multiplied with its alpha. */
inline void Blend(gfx::Picture& picture, int x, int y, Color color, f32 coverage) {
    if (x < 0 || y < 0 || x >= picture.width || y >= picture.height || coverage <= 0.0f) {
        return;
    }
    uint8_t* pixel = &picture.pixels[(size_t(y) * picture.width + x) * 4];
    const f32 alpha = static_cast<f32>(color & 0xff) / 255.0f * std::min(coverage, 1.0f);
    const f32 channels[4] = {static_cast<f32>(color >> 24), static_cast<f32>(color >> 16 & 0xff), static_cast<f32>(color >> 8 & 0xff), 255.0f};
    for (int i = 0; i < 4; i++) {
        pixel[i] = static_cast<uint8_t>(std::min(channels[i] * alpha + pixel[i] * (1.0f - alpha) + 0.5f, 255.0f));
    }
}

/** Fills everything within `distance(x, y) < 0`, and a border inside its edge. All in pixels. */
template <class Distance>
void Fill(gfx::Picture& picture, f32 left, f32 top, f32 right, f32 bottom, Color fill, Color border, f32 borderWidth, Distance distance) {
    const int x0 = std::max(static_cast<int>(left) - 1, 0), x1 = std::min(static_cast<int>(right) + 2, picture.width);
    const int y0 = std::max(static_cast<int>(top) - 1, 0), y1 = std::min(static_cast<int>(bottom) + 2, picture.height);
    for (int y = y0; y < y1; y++) {
        for (int x = x0; x < x1; x++) {
            const f32 d = distance(x + 0.5f, y + 0.5f);
            if (d >= 0.5f) {
                continue;
            }
            const f32 inside = std::min(0.5f - d, 1.0f);
            if ((border & 0xff) == 0) {
                Blend(picture, x, y, fill, inside);
                continue;
            }
            const f32 inner = std::min(std::max(0.5f - (d + borderWidth), 0.0f), 1.0f);  // 0 on the border
            Blend(picture, x, y, fill, std::min(inside, inner));
            Blend(picture, x, y, border, inside - std::min(inside, inner));
        }
    }
}

f32 GetSegmentDistance(f32 x, f32 y, Point a, Point b) {
    const f32 dx = b.x - a.x, dy = b.y - a.y;
    const f32 length = dx * dx + dy * dy;
    const f32 t = length > 0.0f ? std::min(std::max(((x - a.x) * dx + (y - a.y) * dy) / length, 0.0f), 1.0f) : 0.0f;
    return hypotf(x - a.x - t * dx, y - a.y - t * dy);
}

struct PolyEdge {
    f32 ax, ay, dx, dy, invLenSq, invDy;
    bool horiz;
};

/** How far a place is from the edge of a polygon; negative inside. Only one sqrt per pixel. */
f32 GetPolygonDistance(f32 x, f32 y, const PolyEdge* edges, size_t count) {
    f32 minDistSq = 1e18f;
    bool isInside = false;
    for (size_t i = 0; i < count; i++) {
        const PolyEdge& e = edges[i];
        const f32 px = x - e.ax, py = y - e.ay;
        f32 t = (px * e.dx + py * e.dy) * e.invLenSq;
        t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
        const f32 ex = px - t * e.dx, ey = py - t * e.dy;
        const f32 distSq = ex * ex + ey * ey;
        if (distSq < minDistSq) {
            minDistSq = distSq;
        }
        if (!e.horiz) {
            const f32 by = e.ay + e.dy;
            if ((e.ay > y) != (by > y) && x < (by - y) * (-e.dx) * e.invDy + e.ax + e.dx) {
                isInside = !isInside;
            }
        }
    }
    const f32 d = sqrtf(minDistSq);
    return isInside ? -d : d;
}

/** A button's picture in the place of a letter; `x` is where the letter begins. */
void DrawButton(gfx::Picture& picture, const ButtonLook& look, f32 x, f32 baseline, f32 size, Color color) {
    const int height = std::max(static_cast<int>(size * BUTTON_HEIGHT * SCALE + 0.5f), 6);
    const int width = static_cast<int>(height * GetButtonWidth(look) + 0.5f);
    const int left = static_cast<int>((x + size * BUTTON_GAP) * SCALE + 0.5f);
    const int top = static_cast<int>((baseline - size * 0.36f) * SCALE - height * 0.5f + 0.5f);  // round the capitals' middle
    if (const ButtonPicture* const known = GetButtonPicture(look.spec)) {
        // In the text's colour, as the game's texts have them. Each pixel is the middle of what lies under it.
        const f32 stepX = static_cast<f32>(known->width) / width, stepY = static_cast<f32>(known->height) / height;
        for (int row = 0; row < height; row++) {
            for (int column = 0; column < width; column++) {
                const int x0 = static_cast<int>(column * stepX), x1 = std::min(std::max(static_cast<int>((column + 1) * stepX), x0 + 1), known->width);
                const int y0 = static_cast<int>(row * stepY), y1 = std::min(std::max(static_cast<int>((row + 1) * stepY), y0 + 1), known->height);
                int sum = 0, count = 0;
                for (int v = y0; v < y1; v++) {
                    for (int u = x0; u < x1; u++, count++) {
                        sum += known->coverage[size_t(v) * known->width + u];
                    }
                }
                Blend(picture, left + column, top + row, color, count > 0 ? static_cast<f32>(sum) / (255.0f * count) : 0.0f);
            }
        }
        return;
    }
    const f32 opacity = static_cast<f32>(color & 0xff) / 255.0f;
    const std::vector<uint8_t> image = drawButtonGlyph(look.spec, width, height);
    for (int row = 0; row < height; row++) {
        for (int column = 0; column < width; column++) {
            const uint8_t* const p = &image[(size_t(row) * width + column) * 4];
            Blend(picture, left + column, top + row, u32(p[0]) << 24 | u32(p[1]) << 16 | u32(p[2]) << 8 | 0xff, p[3] / 255.0f * opacity);
        }
    }
}

/** `isShape`: only what the outline goes round, without the pictures. */
void DrawGlyphs(gfx::Picture& picture, const std::u16string& line, f32 x, f32 baseline, f32 size, Color color, bool isShape = false) {
    size_t at = 0;
    for (u32 code = ReadCode(line, &at); code != 0;) {
        const u32 next = ReadCode(line, &at);
        if (IsButton(code)) {
            if (!isShape) {
                DrawButton(picture, GetButton(code - BUTTON_CODE), x, baseline, size, color);
            }
            x += GetAdvance(code, next, size);
            code = next;
            continue;
        }
        const Letters::Glyph& glyph = GetLetters().get(code, static_cast<int>(size * SCALE + 0.5f));
        const int left = static_cast<int>(x * SCALE + 0.5f) + glyph.left, top = static_cast<int>(baseline * SCALE + 0.5f) + glyph.top;
        for (int row = 0; row < glyph.height; row++) {
            for (int column = 0; column < glyph.width; column++) {
                if (const uint8_t coverage = glyph.coverage[size_t(row) * glyph.width + column]) {
                    Blend(picture, left + column, top + row, color, coverage / 255.0f);
                }
            }
        }
        x += GetAdvance(code, next, size);
        code = next;
    }
}

void DrawText(gfx::Picture& picture, f32 x, f32 y, const std::u16string& text, const TextStyle& style) {
    if (!GetLetters().prepare()) {
        return;
    }
    f32 baseline = y + GetLetters().getAscent(style.size);
    for (const std::u16string& line : BreakLines(text, style)) {
        const f32 width = style.align != ALIGN_LEFT ? MeasureLine(line, style.size) : 0.0f;
        const f32 left = style.align == ALIGN_CENTER ? x - width * 0.5f : style.align == ALIGN_RIGHT ? x - width : x;
        if ((style.outline & 0xff) != 0) {
            const f32 reach = std::max(style.size * 0.07f, 1.0f / SCALE);
            for (int i = 0; i < 8; i++) {
                const f32 angle = static_cast<f32>(M_PI) * i / 4.0f;
                DrawGlyphs(picture, line, left + reach * cosf(angle), baseline + reach * sinf(angle), style.size, style.outline, true);
            }
        }
        DrawGlyphs(picture, line, left, baseline, style.size, style.color);
        baseline += style.size * LINE_HEIGHT;
    }
}

u64 HashBytes(const u8* data, size_t size) {
    u64 hash = 14695981039346656037ull;
    for (size_t i = 0; i < size; i++) {
        hash ^= data[i];
        hash *= 1099511628211ull;
    }
    return hash;
}

inline void SampleNearest(const u8* rgba, int w, int h, f32 sx, f32 sy, f32 out[4]) {
    const int ix = std::min(std::max(static_cast<int>(floorf(sx)), 0), w - 1);
    const int iy = std::min(std::max(static_cast<int>(floorf(sy)), 0), h - 1);
    const u8* p = rgba + (size_t(iy) * w + ix) * 4;
    out[0] = p[0];
    out[1] = p[1];
    out[2] = p[2];
    out[3] = p[3] / 255.0f;
}

inline void SampleBilinear(const u8* rgba, int w, int h, f32 sx, f32 sy, f32 out[4]) {
    const f32 fx = std::min(std::max(sx - 0.5f, 0.0f), static_cast<f32>(w - 1));
    const f32 fy = std::min(std::max(sy - 0.5f, 0.0f), static_cast<f32>(h - 1));
    const int x0 = static_cast<int>(floorf(fx)), y0 = static_cast<int>(floorf(fy));
    const int x1 = std::min(x0 + 1, w - 1), y1 = std::min(y0 + 1, h - 1);
    const f32 tx = fx - x0, ty = fy - y0;
    const u8* p00 = rgba + (size_t(y0) * w + x0) * 4;
    const u8* p10 = rgba + (size_t(y0) * w + x1) * 4;
    const u8* p01 = rgba + (size_t(y1) * w + x0) * 4;
    const u8* p11 = rgba + (size_t(y1) * w + x1) * 4;
    const f32 w00 = (1.0f - tx) * (1.0f - ty);
    const f32 w10 = tx * (1.0f - ty);
    const f32 w01 = (1.0f - tx) * ty;
    const f32 w11 = tx * ty;
    const f32 a00 = p00[3] / 255.0f, a10 = p10[3] / 255.0f, a01 = p01[3] / 255.0f, a11 = p11[3] / 255.0f;
    const f32 a = a00 * w00 + a10 * w10 + a01 * w01 + a11 * w11;
    out[3] = a;
    if (a > 1e-4f) {
        for (int c = 0; c < 3; c++) {
            const f32 premul = p00[c] * a00 * w00 + p10[c] * a10 * w10 + p01[c] * a01 * w01 + p11[c] * a11 * w11;
            out[c] = std::min(premul / a, 255.0f);
        }
    } else {
        out[0] = out[1] = out[2] = 0.0f;
    }
}

void DrawImage(gfx::Picture& picture, const f32 v[4], int srcW, int srcH, const std::vector<u8>& rgba, const ImageStyle& style) {
    if (srcW <= 0 || srcH <= 0 || v[2] <= 0.0f || v[3] <= 0.0f || rgba.size() < size_t(srcW) * size_t(srcH) * 4) {
        return;
    }
    const f32 tintR = static_cast<f32>(style.tint >> 24 & 0xff) / 255.0f;
    const f32 tintG = static_cast<f32>(style.tint >> 16 & 0xff) / 255.0f;
    const f32 tintB = static_cast<f32>(style.tint >> 8 & 0xff) / 255.0f;
    const f32 tintA = static_cast<f32>(style.tint & 0xff) / 255.0f;
    if (tintA <= 0.0f) {
        return;
    }
    const int x0 = std::max(static_cast<int>(floorf(v[0])), 0);
    const int y0 = std::max(static_cast<int>(floorf(v[1])), 0);
    const int x1 = std::min(static_cast<int>(ceilf(v[0] + v[2])), picture.width);
    const int y1 = std::min(static_cast<int>(ceilf(v[1] + v[3])), picture.height);
    const f32 invW = static_cast<f32>(srcW) / v[2];
    const f32 invH = static_cast<f32>(srcH) / v[3];
    for (int y = y0; y < y1; y++) {
        const f32 sy = (y + 0.5f - v[1]) * invH;
        if (sy < 0.0f || sy >= static_cast<f32>(srcH)) {
            continue;
        }
        for (int x = x0; x < x1; x++) {
            f32 sx = (x + 0.5f - v[0]) * invW;
            if (sx < 0.0f || sx >= static_cast<f32>(srcW)) {
                continue;
            }
            if (style.flipX) {
                sx = static_cast<f32>(srcW) - sx;
            }
            f32 sample[4];
            if (style.smooth) {
                SampleBilinear(rgba.data(), srcW, srcH, sx, sy, sample);
            } else {
                SampleNearest(rgba.data(), srcW, srcH, sx, sy, sample);
            }
            const f32 alpha = std::min(sample[3] * tintA, 1.0f);
            if (alpha <= 0.0f) {
                continue;
            }
            uint8_t* pixel = &picture.pixels[(size_t(y) * picture.width + x) * 4];
            const f32 channels[4] = {sample[0] * tintR, sample[1] * tintG, sample[2] * tintB, 255.0f};
            for (int i = 0; i < 4; i++) {
                pixel[i] = static_cast<uint8_t>(std::min(channels[i] * alpha + pixel[i] * (1.0f - alpha) + 0.5f, 255.0f));
            }
        }
    }
}

/** A window as it lies on the picture, without its opacity: from `left`, `top` beside its place on. */
struct PaintedWindow {
    const u8* file;
    Color tint;
    f32 place[4];  // the first two within a pixel
    int left, top, width, height;
    std::vector<u32> colors;
    std::vector<f32> coverage;
    u32 lastUse;
};

/**
 * Paints the game's window: its corners keep their form, the paper between them is stretched, and its shadow lies round it. A low
 * window has smaller corners.
 */
void PaintWindow(PaintedWindow* painted, const hd::Image& window) {
    using namespace paper_cut;
    const f32* const v = painted->place;
    const f32 paperRight = static_cast<f32>(window.w - WINDOW_MARGIN), paperBottom = static_cast<f32>(window.h - WINDOW_MARGIN_BELOW);
    const f32 scale = std::min({SCALE, v[2] / (2.8f * WINDOW_CORNER), v[3] / (2.8f * WINDOW_CORNER)});  // of the file's pixels
    const f32 corner = WINDOW_CORNER * scale;
    // From a place in the window, 0 at the paper's edge, to the file's pixel.
    const auto map = [&](f32 at, f32 size, f32 first, f32 last) {
        if (at < corner) {
            return first + at / scale;
        }
        if (at > size - corner) {
            return last + (at - size) / scale;
        }
        return first + WINDOW_CORNER + (at - corner) / std::max(size - 2.0f * corner, 0.001f) * (last - first - 2.0f * WINDOW_CORNER);
    };
    const f32 tints[3] = {static_cast<f32>(painted->tint >> 24) / 255.0f, static_cast<f32>(painted->tint >> 16 & 0xff) / 255.0f,
                          static_cast<f32>(painted->tint >> 8 & 0xff) / 255.0f};
    const f32 shadow = WINDOW_MARGIN * scale;
    painted->left = static_cast<int>(floorf(v[0] - shadow));
    painted->top = static_cast<int>(floorf(v[1] - shadow));
    painted->width = static_cast<int>(v[0] + v[2] + shadow) + 1 - painted->left;
    painted->height = static_cast<int>(v[1] + v[3] + shadow) + 1 - painted->top;
    painted->colors.assign(size_t(painted->width) * painted->height, 0);
    painted->coverage.assign(size_t(painted->width) * painted->height, 0.0f);
    const int FINE = 3;  // looks at the rim within a pixel, which is thinner than one
    for (int row = 0; row < painted->height; row++) {
        const int y = painted->top + row;
        const bool isRimRow = y < v[1] + corner || y > v[1] + v[3] - corner;
        for (int column = 0; column < painted->width; column++) {
            const int x = painted->left + column;
            const bool isRim = isRimRow || x < v[0] + corner || x > v[0] + v[2] - corner;
            const int looks = isRim ? FINE : 1;
            f32 sum[4] = {};
            for (int j = 0; j < looks; j++) {
                for (int i = 0; i < looks; i++) {
                    const f32 sx = map(x + (i + 0.5f) / looks - v[0], v[2], WINDOW_MARGIN, paperRight);
                    const f32 sy = map(y + (j + 0.5f) / looks - v[1], v[3], WINDOW_MARGIN, paperBottom);
                    if (sx < 0.0f || sy < 0.0f || sx >= window.w || sy >= window.h) {
                        continue;
                    }
                    f32 sample[4];
                    SampleBilinear(window.px.data(), window.w, window.h, sx, sy, sample);
                    for (int c = 0; c < 3; c++) {
                        sum[c] += sample[c] * sample[3];
                    }
                    sum[3] += sample[3];
                }
            }
            if (sum[3] <= 0.0f) {
                continue;
            }
            u32 color = 0;
            for (int c = 0; c < 3; c++) {
                color = color << 8 | static_cast<u32>(std::min(sum[c] / sum[3] * tints[c] + 0.5f, 255.0f));
            }
            const size_t at = size_t(row) * painted->width + column;
            painted->colors[at] = color << 8 | 0xff;
            painted->coverage[at] = sum[3] / static_cast<f32>(looks * looks);
        }
    }
}

/**
 * The game's window over a place. The whole drawing is made anew whenever anything in it moves, such as the sign over a walking
 * player, so each window is painted once and kept for the next times; it stands on a quarter of a pixel, so that a moving one is
 * found again too.
 */
void DrawWindow(gfx::Picture& picture, const f32 v[4], Color tint, const hd::Image& window) {
    if (v[2] <= 0.0f || v[3] <= 0.0f) {
        return;
    }
    const f32 x = floorf(v[0] * 4.0f + 0.5f) / 4.0f, y = floorf(v[1] * 4.0f + 0.5f) / 4.0f;
    const f32 place[4] = {x - floorf(x), y - floorf(y), v[2], v[3]};
    const u8* const file = window.px.data();
    static thread_local std::vector<PaintedWindow> s_Painted;
    static thread_local u32 s_Uses = 0;
    PaintedWindow* painted = nullptr;
    size_t pixels = 0;
    for (PaintedWindow& one : s_Painted) {
        pixels += one.colors.size();
        if (one.file == file && one.tint >> 8 == tint >> 8 && memcmp(one.place, place, sizeof(place)) == 0) {
            painted = &one;
        }
    }
    if (painted == nullptr) {
        const size_t MOST_WINDOWS = 128, MOST_PIXELS = 3000000;
        while (!s_Painted.empty() && (s_Painted.size() >= MOST_WINDOWS || pixels > MOST_PIXELS)) {
            const auto oldest = std::min_element(s_Painted.begin(), s_Painted.end(), [](const PaintedWindow& a, const PaintedWindow& b) { return a.lastUse < b.lastUse; });
            pixels -= oldest->colors.size();
            s_Painted.erase(oldest);
        }
        s_Painted.emplace_back();
        painted = &s_Painted.back();
        painted->file = file;
        painted->tint = tint;
        memcpy(painted->place, place, sizeof(place));
        PaintWindow(painted, window);
    }
    painted->lastUse = ++s_Uses;
    const f32 opacity = static_cast<f32>(tint & 0xff) / 255.0f;
    const int left = static_cast<int>(floorf(x)) + painted->left, top = static_cast<int>(floorf(y)) + painted->top;
    const int x0 = std::max(left, 0), x1 = std::min(left + painted->width, picture.width);
    const int y0 = std::max(top, 0), y1 = std::min(top + painted->height, picture.height);
    for (int row = y0; row < y1; row++) {
        const size_t line = size_t(row - top) * painted->width;
        for (int column = x0; column < x1; column++) {
            const size_t at = line + (column - left);
            Blend(picture, column, row, painted->colors[at], painted->coverage[at] * opacity);
        }
    }
}

f32 GetLight(Color color) {
    return 0.299f * static_cast<f32>(color >> 24) + 0.587f * static_cast<f32>(color >> 16 & 0xff) + 0.114f * static_cast<f32>(color >> 8 & 0xff);
}
int GetColourfulness(Color color) {
    const int r = static_cast<int>(color >> 24), g = static_cast<int>(color >> 16 & 0xff), b = static_cast<int>(color >> 8 & 0xff);
    return std::max({r, g, b}) - std::min({r, g, b});
}

const Color WINDOW_INK = 0x28282bff;  // the letters of the game's own explanations

/** The colour of a letter on the window's paper: a light one gets as dark as it takes to be read, and keeps its hue. */
Color GetInk(Color color) {
    const f32 light = GetLight(color);
    if (GetColourfulness(color) < 40) {
        return light > 110.0f ? (WINDOW_INK & ~0xffu) | (color & 0xff) : color;
    }
    if (light <= 100.0f) {
        return color;
    }
    u32 ink = 0;
    for (int shift = 24; shift >= 8; shift -= 8) {
        const f32 strong = light + (static_cast<f32>(color >> shift & 0xff) - light) * 1.5f;
        ink = ink << 8 | static_cast<u32>(std::min(std::max(strong * 88.0f / light, 0.0f), 255.0f));
    }
    return ink << 8 | (color & 0xff);
}

/** The window's tint for a plate or box that was asked for in this colour: none for light grey and cream. */
Color GetTint(Color fill) {
    // What was made to let the picture through a little is the game's window, which doesn't; only what fades is faint.
    const u32 alpha = static_cast<u32>(std::min(static_cast<f32>(fill & 0xff) / 184.0f, 1.0f) * 255.0f + 0.5f);
    const bool isPaper = GetLight(fill) > 205.0f && GetColourfulness(fill) < 48;
    if (isPaper) {
        return 0xffffff00u | alpha;
    }
    if (GetLight(fill) <= 130.0f) {
        return (fill & ~0xffu) | alpha;
    }
    u32 tint = 0;  // half of a light colour: coloured paper, on which dark letters are read
    for (int shift = 24; shift >= 8; shift -= 8) {
        tint = tint << 8 | (0xff + (fill >> shift & 0xff)) / 2;
    }
    return tint << 8 | alpha;
}

std::vector<std::function<void(Canvas&)>>& GetPainters() {
    static std::vector<std::function<void(Canvas&)>> s_Painters;
    return s_Painters;
}
std::vector<std::function<void(Canvas&)>>& GetUnderPainters() {
    static std::vector<std::function<void(Canvas&)>> s_Painters;
    return s_Painters;
}
std::vector<std::function<void()>>& GetUpdaters() {
    static std::vector<std::function<void()>> s_Updaters;
    return s_Updaters;
}

bool ToScreen(::gfx::Camera* camera, const math::Vec3& world, Point* screen) {
    math::Vec3 place;
    if (camera == nullptr || !camera->calcScreenPos(&place, world)) {
        return false;
    }
    pce_SplitScreenPos(camera, world, &place);
    screen->x = (place.get_x() * 0.5f + 0.5f) * WIDTH;
    screen->y = (0.5f - place.get_y() * 0.5f) * HEIGHT;
    return true;
}

}  // namespace

// ---------------------------------------------------------------------------------------------------------------------
// What the painters say
// ---------------------------------------------------------------------------------------------------------------------

Point Canvas::Measure(const std::u16string& text, const TextStyle& style) {
    Point size = {0.0f, 0.0f};
    for (const std::u16string& line : BreakLines(text, style)) {
        size.x = std::max(size.x, MeasureLine(line, style.size));
        size.y += style.size * LINE_HEIGHT;
    }
    return size;
}

void Canvas::text(f32 x, f32 y, const std::u16string& text, const TextStyle& style) {
    Command command = {KIND_TEXT, {x, y, 0.0f, 0.0f}};
    command.text = text;
    command.style = style;
    m_Commands.push_back(command);
}

void Canvas::window(f32 x, f32 y, f32 width, f32 height, Color tint) {
    m_Commands.push_back({KIND_WINDOW, {x, y, width, height}, 14.0f, 0.0f, tint, 0});
}

void Canvas::box(f32 x, f32 y, f32 width, f32 height, f32 radius, Color fill, Color border, f32 borderWidth) {
    if (!m_IsPlain && radius >= 10.0f && width >= 150.0f && height >= 50.0f && (fill & 0xff) != 0) {
        if ((fill & 0xff) < 0xa0 && GetLight(fill) < 16.0f) {
            return;  // the shadow under a window: the game's has its own
        }
        window(x, y, width, height, GetTint(fill));
        return;
    }
    m_Commands.push_back({KIND_BOX, {x, y, width, height}, radius, borderWidth, fill, border});
}

void Canvas::line(Point from, Point to, f32 width, Color color) {
    m_Commands.push_back({KIND_LINE, {from.x, from.y, to.x, to.y}, width * 0.5f, 0.0f, color, 0});
}

void Canvas::polygon(const std::vector<Point>& points, Color fill, Color border, f32 borderWidth) {
    if (points.size() >= 3) {
        m_Commands.push_back({KIND_POLYGON, {}, 0.0f, borderWidth, fill, border, points});
    }
}

void Canvas::star(f32 x, f32 y, f32 radius, Color fill, Color border) {
    std::vector<Point> points;
    for (int i = 0; i < 10; i++) {
        const f32 angle = static_cast<f32>(M_PI) * i / 5.0f;
        const f32 reach = i % 2 == 0 ? radius : radius * 0.5f;
        points.push_back({x + reach * sinf(angle), y - reach * cosf(angle)});
    }
    polygon(points, fill, border);
}

void Canvas::shield(f32 x, f32 y, f32 radius, Color fill, Color border) {
    static const Point SHAPE[] = {{0.0f, -1.0f}, {0.8f, -0.75f}, {0.8f, 0.1f}, {0.5f, 0.65f}, {0.0f, 1.0f},
                                  {-0.5f, 0.65f}, {-0.8f, 0.1f}, {-0.8f, -0.75f}};
    std::vector<Point> points;
    for (const Point& point : SHAPE) {
        points.push_back({x + radius * point.x, y + radius * point.y});
    }
    polygon(points, fill, border);
}

void Canvas::image(f32 x, f32 y, f32 width, f32 height, int srcWidth, int srcHeight,
                   std::shared_ptr<const std::vector<u8>> rgba, const ImageStyle& style) {
    if (!rgba || srcWidth <= 0 || srcHeight <= 0 || width <= 0.0f || height <= 0.0f ||
        rgba->size() < size_t(srcWidth) * size_t(srcHeight) * 4) {
        return;
    }
    Command command;
    command.kind = KIND_IMAGE;
    command.values[0] = x;
    command.values[1] = y;
    command.values[2] = width;
    command.values[3] = height;
    command.srcWidth = srcWidth;
    command.srcHeight = srcHeight;
    command.imageStyle = style;
    command.imageData = std::move(rgba);
    m_Commands.push_back(std::move(command));
}

void Canvas::icon(f32 x, f32 y, f32 size, const char* name, Color tint) {
    int width = 0, height = 0;
    const auto picture = paper_cut::GetIconByName(name, static_cast<int>(size), &width, &height);
    if (picture == nullptr) {
        return;
    }
    const f32 scale = size / static_cast<f32>(std::max(width, height));
    ImageStyle style;
    style.cacheId = reinterpret_cast<uintptr_t>(picture.get());  // (they are kept, so its place is its number)
    style.tint = tint;
    image(x - width * scale * 0.5f, y - height * scale * 0.5f, width * scale, height * scale, width, height, picture, style);
}

void Canvas::picture(f32 x, f32 y, f32 width, f32 height, const std::string& name, Color tint) {
    int w = 0, h = 0;
    const auto pixels = paper_cut::GetIconByName(name.c_str(), static_cast<int>(std::min(width, height)), &w, &h);
    if (pixels == nullptr) {
        return;
    }
    ImageStyle style;
    style.cacheId = reinterpret_cast<uintptr_t>(pixels.get());
    style.tint = tint;
    image(x, y, width, height, w, h, pixels, style);
}

void Canvas::gauge(f32 x, f32 y, f32 width, f32 height, f32 share) {
    // Its frame is 84 by 24 in the file, with a shadow of 8 around it; its ends keep their form.
    const std::string file = "battle/Gauge_EnemyHP/";
    const f32 scale = height / 24.0f, edge = 8.0f * scale, end = 20.0f * scale;
    const f32 inside = 3.0f * scale, room = width - 2.0f * inside;
    picture(x + inside, y + inside, room, height - 2.0f * inside, file + "EnemyHP_Gauge_Back@12,12,76,16");
    if (share > 0.0f) {
        picture(x + inside, y + inside, std::max(room * std::min(share, 1.0f), 2.0f), height - 2.0f * inside, file + "EnemyHP_Meter@2,2,74,16");
    }
    picture(x - edge, y - edge, end, 40.0f * scale, file + "EnemyHP_Gauge@0,0,20,40");
    picture(x - edge + end, y - edge, width + 2.0f * (edge - end), 40.0f * scale, file + "EnemyHP_Gauge@20,0,60,40");
    picture(x + width + edge - end, y - edge, end, 40.0f * scale, file + "EnemyHP_Gauge@80,0,20,40");
}

/** Paper Cut's "Large text" (features/text_size). Only plates follow it: they grow with their text, other places may not. */
static void Enlarge(TextStyle* style) {
    const f32 scale = pce::text_scale::GetNoteScale();
    style->size *= scale;
    style->maxWidth *= scale;
}

Canvas::Area Canvas::plate(f32 x, f32 y, const std::u16string& text, TextStyle style, Color fill) {
    Enlarge(&style);
    const f32 widest = WIDTH - 2.0f * (SCREEN_MARGIN + PLATE_MARGIN_X);
    style.maxWidth = style.maxWidth > 0.0f ? std::min(style.maxWidth, widest) : widest;
    const Point size = Measure(text, style);
    const f32 width = size.x + 2.0f * PLATE_MARGIN_X, height = size.y + 2.0f * PLATE_MARGIN_Y;
    f32 left = style.align == ALIGN_CENTER ? x - width * 0.5f : style.align == ALIGN_RIGHT ? x - width : x;
    left = std::max(std::min(left, WIDTH - SCREEN_MARGIN - width), SCREEN_MARGIN);
    y = std::max(std::min(y, HEIGHT - SCREEN_MARGIN - height), SCREEN_MARGIN);
    const Color tint = GetLight(fill) > 130.0f ? GetTint(fill) : 0xffffff00 | (GetTint(fill) & 0xff);
    window(left, y, width, height, tint);
    style.align = ALIGN_LEFT;
    style.color = GetInk(style.color);
    style.outline = 0;
    this->text(left + PLATE_MARGIN_X, y + PLATE_MARGIN_Y, text, style);
    return {left, y, left + width, y + height};
}

void Canvas::notice(const std::u16string& text) {
    TextStyle style;
    style.align = ALIGN_CENTER;
    style.size = 34.0f;
    TextStyle shown = style;
    Enlarge(&shown);
    const f32 height = Measure(text, shown).y + 2.0f * PLATE_MARGIN_Y;
    m_NoticeBottom = plate(WIDTH * 0.5f, m_NoticeBottom - height, text, style).top - 10.0f;
}

Painter::Painter(std::function<void(Canvas&)> paint, const char* file) {
    if (features::IsReadyFile(file)) {
        GetPainters().push_back([paint = std::move(paint), file](Canvas& canvas) {
            const long long began = pce_ProcessBegins();
            paint(canvas);
            pce_ProcessEnds(file, began);
        });
    }
}
UnderPainter::UnderPainter(std::function<void(Canvas&)> paint, const char* file) {
    if (features::IsReadyFile(file)) {
        GetUnderPainters().push_back([paint = std::move(paint), file](Canvas& canvas) {
            const long long began = pce_ProcessBegins();
            paint(canvas);
            pce_ProcessEnds(file, began);
        });
    }
}
Updater::Updater(std::function<void()> update, const char* file) {
    if (features::IsReadyFile(file)) {
        GetUpdaters().push_back([update = std::move(update), file]() {
            const long long began = pce_ProcessBegins();
            update();
            pce_ProcessEnds(file, began);
        });
    }
}

std::string Canvas::describe() const {
    std::string now;
    describe(&now);
    return now;
}

void Canvas::describe(std::string* out) const {
    out->clear();
    const auto add = [out](const void* data, size_t size) { out->append(static_cast<const char*>(data), size); };
    for (const Canvas::Command& c : m_Commands) {
        const f32 numbers[] = {c.values[0], c.values[1], c.values[2], c.values[3], c.radius, c.borderWidth, c.style.size,
                               c.style.maxWidth, static_cast<f32>(c.kind), static_cast<f32>(c.style.align)};
        const u32 colors[] = {c.fill, c.border, c.style.color, c.style.outline, static_cast<u32>(c.points.size()),
                              static_cast<u32>(c.text.size())};
        add(numbers, sizeof(numbers));
        add(colors, sizeof(colors));
        add(c.points.data(), c.points.size() * sizeof(Point));
        add(c.text.data(), c.text.size() * sizeof(char16_t));
        if (c.text.find(u'{') != std::u16string::npos) {  // drawn anew for another controller
            GlyphStyle style = GlyphStyle::Switch;
            buttonPromptsStyle(&style);
            add(&style, sizeof(style));
        }
        if (c.kind == KIND_IMAGE && c.imageData) {
            const int dims[2] = {c.srcWidth, c.srcHeight};
            const u32 imgMeta[3] = {c.imageStyle.tint, static_cast<u32>(c.imageStyle.smooth ? 1 : 0),
                                    static_cast<u32>(c.imageStyle.flipX ? 1 : 0)};
            add(dims, sizeof(dims));
            add(imgMeta, sizeof(imgMeta));
            if (c.imageStyle.cacheId != 0) {
                const u64 ptrKey[2] = {c.imageStyle.cacheId, reinterpret_cast<uintptr_t>(c.imageData.get())};
                add(ptrKey, sizeof(ptrKey));
            } else {
                const u64 digest = HashBytes(c.imageData->data(), c.imageData->size());
                add(&digest, sizeof(digest));
            }
        }
    }
}

std::vector<std::u16string> Canvas::getTexts() const {
    std::vector<std::u16string> texts;
    for (const Command& c : m_Commands) {
        if (c.kind == KIND_TEXT) {
            texts.push_back(c.text);
        }
    }
    return texts;
}

bool Canvas::draw(gfx::Picture* target, f32 width, f32 height) const {
    gfx::Picture& picture = *target;
    picture.width = static_cast<int>(width * SCALE);
    picture.height = static_cast<int>(height * SCALE);
    picture.pixels.assign(size_t(4) * picture.width * picture.height, 0);
    for (const Canvas::Command& c : m_Commands) {
        const f32 v[4] = {c.values[0] * SCALE, c.values[1] * SCALE, c.values[2] * SCALE, c.values[3] * SCALE};
        const f32 radius = c.radius * SCALE, borderWidth = c.borderWidth * SCALE;
        switch (c.kind) {
        case Canvas::KIND_TEXT: DrawText(picture, c.values[0], c.values[1], c.text, c.style); break;
        case Canvas::KIND_BOX: {
            const f32 halfX = v[2] * 0.5f, halfY = v[3] * 0.5f, corner = std::min(radius, std::min(halfX, halfY));
            const f32 cx = v[0] + halfX, cy = v[1] + halfY, hx = halfX - corner, hy = halfY - corner;
            Fill(picture, v[0], v[1], v[0] + v[2], v[1] + v[3], c.fill, c.border, borderWidth, [&](f32 x, f32 y) {
                const f32 dx = fabsf(x - cx) - hx, dy = fabsf(y - cy) - hy;
                return (dx > 0.0f && dy > 0.0f ? sqrtf(dx * dx + dy * dy) : std::max(dx, dy)) - corner;
            });
            break;
        }
        case Canvas::KIND_WINDOW:
            if (const hd::Image* const window = paper_cut::GetWindowPicture()) {
                DrawWindow(picture, v, c.fill, *window);
            }  // (the text alone stands there in the program's first moments)
            break;
        case Canvas::KIND_LINE:
            Fill(picture, std::min(v[0], v[2]) - radius, std::min(v[1], v[3]) - radius, std::max(v[0], v[2]) + radius,
                 std::max(v[1], v[3]) + radius, c.fill, 0, 0.0f,
                 [&](f32 x, f32 y) { return GetSegmentDistance(x, y, {v[0], v[1]}, {v[2], v[3]}) - radius; });
            break;
        case Canvas::KIND_POLYGON: {
            const size_t n = c.points.size();
            if (n < 3) {
                break;
            }
            std::vector<PolyEdge> edges;
            edges.reserve(n);
            Point low = {1e9f, 1e9f}, high = {-1e9f, -1e9f};
            for (size_t i = 0, j = n - 1; i < n; j = i++) {
                const Point a = {c.points[i].x * SCALE, c.points[i].y * SCALE};
                const Point b = {c.points[j].x * SCALE, c.points[j].y * SCALE};
                low = {std::min(low.x, a.x), std::min(low.y, a.y)};
                high = {std::max(high.x, a.x), std::max(high.y, a.y)};
                const f32 dx = b.x - a.x, dy = b.y - a.y;
                const f32 lenSq = dx * dx + dy * dy;
                const bool horiz = (a.y == b.y);
                edges.push_back({a.x, a.y, dx, dy, lenSq > 0.0f ? 1.0f / lenSq : 0.0f, horiz ? 0.0f : 1.0f / dy, horiz});
            }
            Fill(picture, low.x, low.y, high.x, high.y, c.fill, c.border, borderWidth,
                 [&](f32 x, f32 y) { return GetPolygonDistance(x, y, edges.data(), edges.size()); });
            break;
        }
        case Canvas::KIND_IMAGE:
            if (c.imageData) {
                DrawImage(picture, v, c.srcWidth, c.srcHeight, *c.imageData, c.imageStyle);
            }
            break;
        }
    }
    return true;
}

/** For the tests: says each text that wasn't there the last time. */
void Canvas::tellTexts() const {
    static std::vector<std::u16string> s_Texts;
    std::vector<std::u16string> texts;
    for (const Canvas::Command& c : m_Commands) {
        if (c.kind == Canvas::KIND_TEXT) {
            texts.push_back(c.text);
            if (std::find(s_Texts.begin(), s_Texts.end(), c.text) == s_Texts.end()) {
                testing::Say("hud", c.text);
            }
        }
    }
    s_Texts = texts;
}

/** One frame: asks the painters, and draws what they say when it is not what shows already. */
void Update() {
    for (const std::function<void()>& update : GetUpdaters()) {
        update();
    }
    Canvas canvas;
    for (const std::function<void(Canvas&)>& paint : GetUnderPainters()) {
        paint(canvas);
    }
    for (const std::function<void(Canvas&)>& paint : GetPainters()) {
        paint(canvas);
    }
    canvas.setPlain(true);
    pce_PaintTouchHud(canvas);
    if (pce_LeavesNextPictureOut()) {
        return;  // (drawing takes far longer than the frame itself, and nobody would see it)
    }
    static std::string s_Shown;
    static std::string s_Now;
    static bool s_HadLetters = false;
    static bool s_HadPictures = false;
    const bool hasLetters = GetLetters().prepare(), hasPictures = paper_cut::GetWindowPicture() != nullptr && GetButtonPicture({GlyphStyle::Switch, GlyphFace::East}) != nullptr;
    canvas.describe(&s_Now);
    if (s_Now == s_Shown && hasLetters == s_HadLetters && hasPictures == s_HadPictures) {
        return;
    }
    gfx::Picture picture;
    try {
        if (!s_Now.empty() && !canvas.draw(&picture, WIDTH, HEIGHT)) {
            return;
        }
    } catch (const std::bad_alloc&) {
        return;  // (what shows already stays, and the next frame tries again)
    }
    s_Shown.swap(s_Now);
    s_HadLetters = hasLetters;
    s_HadPictures = hasPictures;
    if (testing::IsOn() && hasLetters) {
        canvas.tellTexts();
    }
    gfx::SetDrawing(std::move(picture));
}

// ---------------------------------------------------------------------------------------------------------------------
// Texts, places, and where the game is
// ---------------------------------------------------------------------------------------------------------------------

std::u16string GetText(const char* label, const std::vector<std::u16string>& values) {
    const std::u16string* found = features::FindText(label);
    std::u16string text = found != nullptr ? *found : std::u16string();
    for (size_t i = 0; i < values.size(); i++) {
        const std::u16string place = {u'{', static_cast<char16_t>(u'0' + i), u'}'};
        for (size_t at = 0; (at = text.find(place, at)) != std::u16string::npos; at += values[i].size()) {
            text.replace(at, place.size(), values[i]);
        }
    }
    return text;
}

std::u16string ToText(s32 number) {
    const std::string digits = std::to_string(number);
    return std::u16string(digits.begin(), digits.end());
}

std::u16string GetGameText(const char* label) {
    if (msg::g_Manager == nullptr || label == nullptr || *label == '\0') {
        return std::u16string();
    }
    char16_t text[1024] = {};
    msg::g_Manager->copyLabelText(msg::AsU16(text), sizeof(text) - sizeof(char16_t), label, true, false, false);
    // A line's end is a space between two words; Japanese and Chinese have none.
    std::u16string result;
    for (const char16_t* c = text; *c != u'\0'; c++) {
        if (*c != u'\n') {
            result += *c;
        } else if (!result.empty() && result.back() != u' ' && result.back() < 0x2e80 && c[1] != u'\0' && c[1] != u'\n') {
            result += u' ';
        }
    }
    return result == u" " ? std::u16string() : result;
}

bool Project(const math::Vec3& world, Point* screen) {
    return ::g_Wld != nullptr && ::g_Wld->m_GfxObj != nullptr && ToScreen(::g_Wld->m_GfxObj->getCamera3d(), world, screen);
}

bool ProjectBattle(const math::Vec3& place, Point* screen) {
    return ::g_Wld != nullptr && ::g_Wld->m_GfxObj != nullptr &&
           ToScreen(::g_Wld->m_GfxObj->m_Scenes[1].m_Camera3d, place * wld::btl::ui::g_DispScale, screen);
}

bool IsInGame() {
    const scene::Manager* manager = scene::g_Manager;
    return manager != nullptr && manager->m_CurrentEntry != nullptr && wld::fld::g_Manager != nullptr &&
           strcmp(*reinterpret_cast<const char* const*>(manager->m_CurrentEntry), "D_GamePlay") == 0;
}

bool IsFieldFree() {
    const wld::fld::StateManager* states = IsInGame() ? wld::fld::g_Manager->m_StateManager : nullptr;
    if (states == nullptr || states->m_Current == nullptr || states->m_Current->m_Id != wld::fld::STATE_FIELD_MAIN ||
        wld::fld::g_Manager->isBattle() || wld::fld::player::g_Manager == nullptr) {
        return false;
    }
    for (wld::chr::Chr& chr : wld::fld::player::g_Manager->m_ChrList) {
        return static_cast<wld::fld::player::Player&>(chr).isFree();
    }
    return false;
}

bool IsInBattle() {
    const wld::btl::BattleWork* battle = wld::btl::g_BattleWork;
    return IsInGame() && battle != nullptr && battle->m_Active && battle->m_SeqStage != wld::btl::BATTLE_STAGE_INIT;
}

}  // namespace hud
}  // namespace pce

/** Called by the main loop after each frame (game/src/encore/watch.cpp). */
void pce_HudFrame() { pce::hud::Update(); }
