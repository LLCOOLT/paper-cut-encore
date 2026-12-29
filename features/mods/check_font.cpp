// Fonts of mods, looked through before the library that draws them (extern/stb/stb_truetype.h) sees them. That library says of
// itself that it doesn't check offsets. Here everything it would follow is followed first, with the end of the file in sight.
#include "check_font.h"

#include <string.h>

#include <vector>

namespace pce {
namespace mods {
namespace {

const uint32_t CFF = 0x4f54544f, TRUETYPE = 0x00010000, TRUE_TAG = 0x74727565;
const size_t PREFIX = 8;             // what the game's own scrambled fonts have before the font (sdk/src/font/scalable_font.cpp)
const uint32_t STEPS_MAX = 40000000;  // a font of the largest kind takes a tenth of it
const int DEPTH_MAX = 8;             // outlines made of outlines
const uint32_t POINTS_MAX = 60000;   // of one character

class Check {
public:
    explicit Check(std::vector<uint8_t> font) : m_Font(std::move(font)) {}

    const char* run() {
        const uint32_t tag = u32(0), count = u16(4);
        if (tag != CFF && tag != TRUETYPE && tag != TRUE_TAG) {
            return "it is no font of the kind .ttf or .otf";
        }
        for (uint32_t i = 0; i < count && !m_IsBad; i++) {
            const size_t entry = 12 + i * 16;
            need(u32(entry + 8), u32(entry + 12));
        }
        const size_t head = find("head", 54), hhea = find("hhea", 36), maxp = find("maxp", 6), cmap = find("cmap", 4), hmtx = find("hmtx", 4);
        if (m_IsBad || head == 0 || hhea == 0 || maxp == 0 || cmap == 0 || hmtx == 0) {
            return "a part of it is missing, or lies outside the file";
        }
        const uint32_t unit = u16(head + 18), widths = u16(hhea + 34);
        m_Glyphs = u16(maxp + 4);
        if (unit < 16 || unit > 16384 || m_Glyphs == 0 || widths == 0 || widths > m_Glyphs) {
            return "its sizes make no sense";
        }
        need(hmtx, widths * 4 + (m_Glyphs - widths) * 2);
        checkCharacters(cmap);
        if (const size_t kern = find("kern", 0)) {
            if (u16(kern + 2) >= 1 && u16(kern + 8) == 1) {
                need(kern + 18, u16(kern + 10) * 6);
            }
        }
        if (const size_t gpos = find("GPOS", 0)) {
            checkPairs(gpos);
        }
        if (m_IsBad) {
            return "one of its tables leads outside the file";
        }
        const size_t glyf = find("glyf", 0), loca = find("loca", 0);
        if (glyf != 0 && loca != 0) {
            m_Costs.assign(m_Glyphs, UNKNOWN);
            m_Glyf = glyf;
            m_Loca = loca;
            m_IsLong = u16(head + 50) != 0;
            if (u16(head + 50) > 1) {
                return "its sizes make no sense";
            }
            for (uint32_t i = 0; i < m_Glyphs && !m_IsBad; i++) {
                walkOutline(i, 0);
            }
        } else if (find("CFF ", 4) == 0) {
            return "it has no outlines";
        }
        return m_IsBad ? "one of its outlines is damaged" : nullptr;
    }

private:
    static constexpr uint32_t UNKNOWN = 0xffffffff;

    /** Everything is read through these: past the end they give 0 and the font is bad. */
    void need(uint64_t at, uint64_t size) { m_IsBad = m_IsBad || at > m_Font.size() || size > m_Font.size() - at; }
    uint32_t u8(uint64_t at) {
        need(at, 1);
        m_IsBad = m_IsBad || ++m_Steps > STEPS_MAX;
        return m_IsBad ? 0 : m_Font[static_cast<size_t>(at)];
    }
    uint32_t u16(uint64_t at) { return u8(at) << 8 | u8(at + 1); }
    uint32_t u32(uint64_t at) { return u16(at) << 16 | u16(at + 2); }

    /** The first table of the name, as the library takes it; 0: none. */
    size_t find(const char* name, uint32_t smallest) {
        for (uint32_t i = 0; i < u16(4) && !m_IsBad; i++) {
            const size_t entry = 12 + i * 16;
            need(entry, 16);
            if (!m_IsBad && memcmp(&m_Font[entry], name, 4) == 0) {
                m_IsBad = m_IsBad || u32(entry + 12) < smallest;
                return u32(entry + 8);
            }
        }
        return 0;
    }

    void needGlyph(uint32_t glyph) { m_IsBad = m_IsBad || glyph >= m_Glyphs; }

    void checkCharacters(size_t cmap) {
        for (uint32_t i = 0; i < u16(cmap + 2) && !m_IsBad; i++) {
            const size_t map = cmap + u32(cmap + 4 + i * 8 + 4);
            const uint32_t platform = u16(cmap + 4 + i * 8), format = u16(map);
            if (platform != 0 && platform != 3) {
                continue;  // (never used)
            }
            if (format == 0) {
                const uint32_t length = u16(map + 2);
                need(map, length);
                for (uint32_t c = 6; c < length && !m_IsBad; c++) {
                    needGlyph(u8(map + c));
                }
            } else if (format == 6) {
                const uint32_t count = u16(map + 8);
                for (uint32_t c = 0; c < count && !m_IsBad; c++) {
                    needGlyph(u16(map + 10 + c * 2));
                }
            } else if (format == 4) {
                checkSegments(map);
            } else if (format == 12 || format == 13) {
                const uint32_t groups = u32(map + 12);
                need(map + 16, static_cast<uint64_t>(groups) * 12);
                for (uint32_t g = 0; g < groups && !m_IsBad; g++) {
                    const uint32_t first = u32(map + 16 + g * 12), last = u32(map + 20 + g * 12), glyph = u32(map + 24 + g * 12);
                    m_IsBad = m_IsBad || first > last || last > 0x10ffff || glyph >= m_Glyphs || (format == 12 && last - first >= m_Glyphs - glyph);
                }
            }
        }
    }

    void checkSegments(size_t map) {
        const uint32_t count = u16(map + 6) / 2, range = u16(map + 8) / 2, selector = u16(map + 10), shift = u16(map + 12) / 2;
        // The library trusts these three for its search, so they have to be what the count makes them.
        uint32_t power = 1, log = 0;
        while (power * 2 <= count) {
            power *= 2;
            log++;
        }
        m_IsBad = m_IsBad || count == 0 || range != power || selector != log || shift != count - power;
        need(map + 14, count * 8 + 2);
        for (uint32_t i = 0; i < count && !m_IsBad; i++) {
            const uint32_t last = u16(map + 14 + i * 2), first = u16(map + 16 + count * 2 + i * 2), delta = u16(map + 16 + count * 4 + i * 2);
            const size_t place = map + 16 + count * 6 + i * 2;
            const uint32_t offset = u16(place);
            // (the closing segment of some fonts has an offset that leads nowhere, for a character that isn't one)
            for (uint32_t c = first; c <= last && c != 0xffff && !m_IsBad; c++) {
                uint32_t glyph = c;
                if (offset != 0) {
                    glyph = u16(place + offset + (c - first) * 2);
                    if (glyph == 0) {
                        continue;
                    }
                }
                needGlyph((glyph + delta) & 0xffff);
            }
        }
    }

    /** The largest number in a list of characters that a kerning table covers, plus one. */
    uint32_t countCovered(size_t at) {
        const uint32_t format = u16(at), count = u16(at + 2);
        if (format == 1) {
            need(at + 4, count * 2);
            return count;
        }
        uint32_t covered = 0;
        for (uint32_t i = 0; format == 2 && i < count && !m_IsBad; i++) {
            const uint32_t first = u16(at + 4 + i * 6), last = u16(at + 6 + i * 6), start = u16(at + 8 + i * 6);
            m_IsBad = m_IsBad || first > last;
            covered = covered > start + last - first + 1 ? covered : start + last - first + 1;
        }
        return covered;
    }

    void checkClasses(size_t at) {
        const uint32_t format = u16(at);
        if (format == 1) {
            need(at + 6, u16(at + 4) * 2);
        } else if (format == 2) {
            need(at + 4, u16(at + 2) * 6);
        }
    }

    void checkPairs(size_t gpos) {
        if (u16(gpos) != 1 || u16(gpos + 2) > 1) {
            return;
        }
        const size_t list = gpos + u16(gpos + 8);
        for (uint32_t i = 0; i < u16(list) && !m_IsBad; i++) {
            const size_t lookup = list + u16(list + 2 + i * 2);
            const uint32_t type = u16(lookup);
            for (uint32_t s = 0; (type == 2 || type == 9) && s < u16(lookup + 4) && !m_IsBad; s++) {
                uint64_t table = lookup + u16(lookup + 6 + s * 2);
                if (type == 9) {
                    if (u16(table) != 1 || u16(table + 2) != 2) {
                        continue;
                    }
                    table += u32(table + 4);
                }
                need(table, 10);
                if (!m_IsBad) {
                    checkPairTable(static_cast<size_t>(table));
                }
            }
        }
    }

    void checkPairTable(size_t table) {
        const uint32_t format = u16(table), covered = countCovered(table + u16(table + 2)), kind = u16(table + 4);
        if ((kind != 4 && kind != 68) || u16(table + 6) != 0) {
            return;
        }
        const uint32_t size = kind == 68 ? 4 : 2;
        if (format == 1) {
            const uint32_t sets = u16(table + 8);
            m_IsBad = m_IsBad || covered > sets;
            for (uint32_t i = 0; i < sets && !m_IsBad; i++) {
                const size_t pairs = table + u16(table + 10 + i * 2);
                need(pairs + 2, u16(pairs) * (2 + size));
            }
        } else if (format == 2) {
            checkClasses(table + u16(table + 8));
            checkClasses(table + u16(table + 10));
            need(table + 16, static_cast<uint64_t>(size) * u16(table + 12) * u16(table + 14));
        }
    }

    /** The points of a character, with those of the others it is made of. */
    uint32_t walkOutline(uint32_t glyph, int depth) {
        if (glyph >= m_Glyphs || m_IsBad) {
            return 0;  // (the library draws nothing for it)
        }
        if (m_Costs[glyph] != UNKNOWN) {
            return m_Costs[glyph];
        }
        if (depth > DEPTH_MAX) {
            m_IsBad = true;  // (also one that is made of itself)
            return 0;
        }
        const uint32_t start = m_IsLong ? u32(m_Loca + glyph * 4ull) : u16(m_Loca + glyph * 2ull) * 2;
        const uint32_t end = m_IsLong ? u32(m_Loca + glyph * 4ull + 4) : u16(m_Loca + glyph * 2ull + 2) * 2;
        uint32_t points = 0;
        if (start != end) {
            const uint64_t at = static_cast<uint64_t>(m_Glyf) + start;
            need(at, 10);
            const int outlines = static_cast<int16_t>(u16(at));
            points = outlines > 0 ? walkPoints(at + 10, static_cast<uint32_t>(outlines)) : outlines < 0 ? walkParts(at + 10, depth) : 0;
        }
        m_IsBad = m_IsBad || points > POINTS_MAX;
        m_Costs[glyph] = points;
        return points;
    }

    uint32_t walkPoints(uint64_t at, uint32_t outlines) {
        int before = -1;
        for (uint32_t i = 0; i < outlines && !m_IsBad; i++) {
            const int last = static_cast<int>(u16(at + i * 2));
            m_IsBad = m_IsBad || last <= before;
            before = last;
        }
        const uint32_t count = static_cast<uint32_t>(before + 1);
        at += outlines * 2;
        at += 2 + u16(at);
        uint64_t size = 0;
        for (uint32_t i = 0; i < count && !m_IsBad;) {
            const uint32_t flags = u8(at++);
            const uint32_t times = 1 + ((flags & 8) != 0 ? u8(at++) : 0);
            const uint32_t taken = times < count - i ? times : count - i;
            size += static_cast<uint64_t>(taken) * (((flags & 2) != 0 ? 1 : (flags & 16) != 0 ? 0 : 2) + ((flags & 4) != 0 ? 1 : (flags & 32) != 0 ? 0 : 2));
            i += taken;
        }
        need(at, size);
        return count;
    }

    uint32_t walkParts(uint64_t at, int depth) {
        uint32_t points = 0;
        for (bool isMore = true; isMore && !m_IsBad;) {
            const uint32_t flags = u16(at), glyph = u16(at + 2);
            at += 4;
            // (two points that shall meet: the library goes on without reading them, and would take them for the next part)
            m_IsBad = m_IsBad || (flags & 2) == 0;
            at += (flags & 1) != 0 ? 4 : 2;
            at += (flags & 8) != 0 ? 2 : (flags & 0x40) != 0 ? 4 : (flags & 0x80) != 0 ? 8 : 0;
            need(at, 0);
            points += walkOutline(glyph, depth + 1) + 1;
            m_IsBad = m_IsBad || points > POINTS_MAX;
            isMore = (flags & 0x20) != 0;
        }
        return points;
    }

    std::vector<uint8_t> m_Font;
    std::vector<uint32_t> m_Costs;
    size_t m_Glyf = 0, m_Loca = 0;
    uint32_t m_Glyphs = 0, m_Steps = 0;
    bool m_IsLong = false, m_IsBad = false;
};

}  // namespace

bool IsFontSound(const uint8_t* data, size_t size, std::string* why) {
    std::vector<uint8_t> font(data, data + size);
    const auto read = [&font](size_t at) { return static_cast<uint32_t>(font[at]) << 24 | font[at + 1] << 16 | font[at + 2] << 8 | font[at + 3]; };
    if (size >= PREFIX + 12 && read(0) != CFF && read(0) != TRUETYPE && read(0) != TRUE_TAG) {
        // As the font library finds the game's own: every word is changed by the same number, which the first one gives away.
        for (const uint32_t tag : {CFF, TRUETYPE, TRUE_TAG}) {
            const uint32_t mask = read(PREFIX) ^ tag, length = read(4) ^ mask;
            if (length <= size - PREFIX && size - PREFIX - length < 0x1000) {
                font.erase(font.begin(), font.begin() + PREFIX);
                font.resize(length);
                for (size_t i = 0; i < font.size(); i++) {
                    font[i] ^= static_cast<uint8_t>(mask >> (24 - i % 4 * 8));
                }
                break;
            }
        }
    }
    const char* const problem = Check(std::move(font)).run();
    if (problem != nullptr) {
        *why = problem;
    }
    return problem == nullptr;
}

}  // namespace mods
}  // namespace pce
