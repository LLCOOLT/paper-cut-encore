#include "recipes.h"

#include <math.h>
#include <string.h>

#include <algorithm>

// (cmake/paper_cut.cmake makes them from Paper Cut's files)
extern "C" {
extern const unsigned char portLuigiPack[], portPeachPack[], portPeachRPack[], portBowserPack[], portBowserRPack[],
    portFriendsPack[];
extern const unsigned int portLuigiPack_size, portPeachPack_size, portPeachRPack_size, portBowserPack_size, portBowserRPack_size,
    portFriendsPack_size;
}

namespace pce {
namespace play_as_anims {
namespace {

const u32 ValuesPerPart = 24;  // of which 0 to 2 are the place, 3 to 5 the size and 6 to 8 half the turn
const f32 Unit = 1.0f / 16.0f;

/** Big-endian numbers, 0 where the data ends. */
class Reader {
public:
    Reader(const u8* data, u32 size) : m_Data(data), m_Size(size) {}
    bool holds(u32 at, u32 size) const { return at <= m_Size && size <= m_Size - at; }
    u32 getU32(u32 at) const {
        return holds(at, 4) ? static_cast<u32>(m_Data[at]) << 24 | m_Data[at + 1] << 16 | m_Data[at + 2] << 8 | m_Data[at + 3] : 0;
    }
    f32 getF32(u32 at) const {
        const u32 bits = getU32(at);
        f32 value;
        memcpy(&value, &bits, sizeof(value));
        return value;
    }
    u8 getU8(u32 at) const { return holds(at, 1) ? m_Data[at] : 0; }
    s8 getS8(u32 at) const { return static_cast<s8>(getU8(at)); }
    const u8* m_Data;
    u32 m_Size;
};

f32 GetSlope(s8 degrees) { return tanf(degrees * 3.14159265f / 180.0f); }
/** An angle that far up stands for a jump at the key. */
bool IsSteep(s8 degrees) { return degrees <= -89 || degrees >= 89; }

}  // namespace

Recipe::Recipe(const u8* data, u32 size) : m_Start(0.0f), m_Length(0), m_Loops(false), m_IsValid(false) {
    const Reader in(data, size);
    if (!in.holds(0, 68)) {
        return;
    }
    // The counts of the sections (loops, keys, points, normals, pictures, visibilities, values, ..) and where they are.
    const u32 keyCount = in.getU32(8), pointCount = in.getU32(12), pictureCount = in.getU32(20), shownCount = in.getU32(24), valueCount = in.getU32(28);
    const u32 loopAt = in.getU32(36), keyAt = in.getU32(40), pointAt = in.getU32(44), pictureAt = in.getU32(52), shownAt = in.getU32(56), valueAt = in.getU32(60);
    if (keyCount == 0 || keyCount > 4096 || !in.holds(loopAt, 12) || !in.holds(keyAt, keyCount * 0x2c)) {
        return;
    }
    m_Loops = in.getU32(loopAt) != 0;
    m_Start = in.getF32(loopAt + 4);
    m_Length = static_cast<s32>(in.getF32(loopAt + 8) - m_Start + 0.5f);
    if (m_Length < 0 || m_Length > 4096) {
        return;
    }
    for (u32 i = 0; i < keyCount; i++) {
        const u32 at = keyAt + i * 0x2c;
        Key key;
        key.time = in.getF32(at);
        const u32 firstPicture = in.getU32(at + 20), pictures = in.getU32(at + 24);
        const u32 firstShown = in.getU32(at + 28), shown = in.getU32(at + 32);
        const u32 firstValue = in.getU32(at + 36), values = in.getU32(at + 40);
        if (firstPicture + pictures > pictureCount || firstShown + shown > shownCount || firstValue + values > valueCount) {
            return;
        }
        // Each entry says how far its target is behind the one before.
        u32 index = 0;
        const u32 firstPoint = in.getU32(at + 4), points = in.getU32(at + 8);
        if (firstPoint + points > pointCount) {
            return;
        }
        for (u32 j = firstPoint; j < firstPoint + points; j++) {
            const u32 point = pointAt + j * 4;
            index += in.getU8(point);
            key.shifts.push_back({static_cast<u16>(index), in.getS8(point + 1) * Unit, in.getS8(point + 2) * Unit});
        }
        index = 0;
        for (u32 j = firstPicture; j < firstPicture + pictures; j++) {
            index += in.getU8(pictureAt + j * 12);
            key.pictures.push_back({static_cast<u16>(index), in.getS8(pictureAt + j * 12 + 1)});
        }
        index = 0;
        for (u32 j = firstShown; j < firstShown + shown; j++) {
            index += in.getU8(shownAt + j * 2);
            key.shown.push_back({static_cast<u16>(index), in.getS8(shownAt + j * 2 + 1)});
        }
        index = 0;
        for (u32 j = firstValue; j < firstValue + values; j++) {
            const u32 value = valueAt + j * 4;
            index += in.getU8(value);
            const s8 begin = in.getS8(value + 2), end = in.getS8(value + 3);
            key.values.push_back({static_cast<u16>(index), in.getS8(value + 1) * Unit, IsSteep(begin) ? 0.0f : GetSlope(begin),
                                  IsSteep(end) ? 0.0f : GetSlope(end), IsSteep(end)});
        }
        m_Keys.push_back(std::move(key));
    }
    m_IsValid = true;
}

void Recipe::evaluate(f32 frame, Moment* out) const {
    for (Change& part : out->parts) {
        part = {0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f};
    }
    out->pictures.assign(out->pictures.size(), 0);
    out->shown.assign(out->shown.size(), 0);
    out->points.clear();
    const auto shift = [&](const Key& key, f32 part) {
        for (const Shift& moved : key.shifts) {
            out->points.resize(std::max<size_t>(out->points.size(), moved.point * 2 + 2), 0.0f);
            out->points[moved.point * 2] += moved.x * part;
            out->points[moved.point * 2 + 1] += moved.y * part;
        }
    };
    auto add = [&](u32 index, f32 value) {
        const u32 part = index / ValuesPerPart;
        if (part >= out->parts.size()) {
            return;
        }
        Change& change = out->parts[part];
        switch (index % ValuesPerPart) {
        case 0: change.x += value; break;
        case 1: change.y += value; break;
        case 2: change.z += value; break;
        case 3: change.sx += value; break;
        case 4: change.sy += value; break;
        case 8: change.turn += value * 2.0f; break;
        default: break;
        }
    };
    const f32 time = m_Start + frame;
    size_t next = 0;
    for (; next < m_Keys.size() && (next == 0 || m_Keys[next].time <= time); next++) {
        const Key& key = m_Keys[next];
        shift(key, 1.0f);
        for (const Value& value : key.values) {
            add(value.index, value.change);
        }
        for (const Step& step : key.pictures) {
            if (step.index < out->pictures.size()) {
                out->pictures[step.index] += step.change;
            }
        }
        for (const Step& step : key.shown) {
            if (step.index < out->shown.size()) {
                out->shown[step.index] += step.change;
            }
        }
    }
    if (next >= m_Keys.size()) {
        return;
    }
    // On the way to the next key each value follows the curve of its two slopes.
    const f32 length = m_Keys[next].time - m_Keys[next - 1].time;
    const f32 t = length > 0.0f ? (time - m_Keys[next - 1].time) / length : 0.0f;
    if (t <= 0.0f) {
        return;
    }
    shift(m_Keys[next], t);
    const f32 t2 = t * t, t3 = t2 * t;
    for (const Value& value : m_Keys[next].values) {
        if (!value.isStep) {
            add(value.index, (3.0f * t2 - 2.0f * t3) * value.change + (t3 - 2.0f * t2 + t) * length * value.slopeBegin +
                                 (t3 - t2) * length * value.slopeEnd);
        }
    }
}

Pack::Pack(const u8* data, u32 size) {
    const Reader in(data, size);
    if (size < 0xe8 || memcmp(data, "LUPK", 4) != 0) {
        return;
    }
    const u32 count = in.getU32(0xe0), table = in.getU32(0xe4);
    for (u32 i = 0; i < count && in.holds(table + i * 0x48, 0x48); i++) {
        const char* name = reinterpret_cast<const char*>(data + table + i * 0x48);
        const u32 at = in.getU32(table + i * 0x48 + 60), length = in.getU32(table + i * 0x48 + 64);
        if (!in.holds(at, length)) {
            continue;
        }
        Recipe recipe(data + at, length);
        if (recipe.isValid()) {
            m_Recipes.emplace(std::string(name, strnlen(name, 60)), std::move(recipe));
        }
    }
}

const Recipe* Pack::find(const std::string& name) const {
    const auto found = m_Recipes.find(name);
    return found != m_Recipes.end() ? &found->second : nullptr;
}

/** The packs of Luigi's partners: a list of files, each with its name, where it begins and how long it is. */
const Pack& GetFriendPack(const char* name) {
    static const std::map<std::string, Pack> s_Packs = [] {
        std::map<std::string, Pack> packs;
        const Reader in(portFriendsPack, portFriendsPack_size);
        const u32 count = in.getU32(8);
        for (u32 i = 0; i < count && in.holds(12 + i * 40, 40); i++) {
            const char* file = reinterpret_cast<const char*>(portFriendsPack + 12 + i * 40);
            const u32 at = in.getU32(12 + i * 40 + 32), size = in.getU32(12 + i * 40 + 36);
            if (in.holds(at, size)) {
                packs.emplace(std::string(file, strnlen(file, 32)), Pack(portFriendsPack + at, size));
            }
        }
        return packs;
    }();
    static const Pack s_None(nullptr, 0);
    const auto found = s_Packs.find(name);
    return found != s_Packs.end() ? found->second : s_None;
}

const Pack& GetPack(const char* name) {
    if (strncmp(name, "c_", 2) == 0) {
        return GetFriendPack(name);
    }
    static const Pack s_Luigi(portLuigiPack, portLuigiPack_size);
    static const Pack s_Peach(portPeachPack, portPeachPack_size);
    static const Pack s_PeachBack(portPeachRPack, portPeachRPack_size);
    static const Pack s_Bowser(portBowserPack, portBowserPack_size);
    static const Pack s_BowserBack(portBowserRPack, portBowserRPack_size);
    return strcmp(name, "luigi") == 0      ? s_Luigi
           : strcmp(name, "peach") == 0    ? s_Peach
           : strcmp(name, "peach_r") == 0  ? s_PeachBack
           : strcmp(name, "bowser") == 0   ? s_Bowser
                                           : s_BowserBack;
}

}  // namespace play_as_anims
}  // namespace pce
