// Reading effect files. Every offset and count is checked against the file; emitters are copied, and the values the
// calculation uses are brought into a sensible range once, here.

#include "resource.h"

#include <float.h>

namespace nn {
namespace vfx {
namespace detail {

namespace {

const u32 TagSetList = MakeTag('E', 'S', 'T', 'A');
const u32 TagSet = MakeTag('E', 'S', 'E', 'T');
const u32 TagEmitter = MakeTag('E', 'M', 'T', 'R');
const int MaxDepth = 4;  // children of children do not occur; more than this is a damaged file
const size_t AttributeAlignment = 16;
// The game reads and binds an emitter's parameters by its own structures, which may be longer than the attribute.
const size_t MinParameterSize = 0x100;

/** The section at `offset`, or false when it leaves the file. */
bool ReadSection(const u8* file, size_t size, size_t offset, SectionHeader* out) {
    if (offset > size || size - offset < sizeof(SectionHeader)) {
        return false;
    }
    memcpy(out, file + offset, sizeof(SectionHeader));
    return true;
}

/** The place `relative` leads to from `section`; 0 when there is none. Only forwards, so that no walk is endless. */
size_t Follow(size_t section, u32 relative, size_t size) {
    if (relative == NoOffset || relative < sizeof(SectionHeader) || relative >= size - section) {
        return 0;
    }
    return section + relative;
}

bool IsFinite(f32 value) { return fabsf(value) <= FLT_MAX; }

/** Sets values that are no numbers to 0. */
void CleanFloats(void* values, size_t bytes) {
    u8* at = static_cast<u8*>(values);
    for (size_t i = 0; i + 4 <= bytes; i += 4) {
        f32 value;
        memcpy(&value, at + i, 4);
        if (!IsFinite(value)) {
            memset(at + i, 0, 4);
        }
    }
}

const f32 MaxValue = 1.0e8f;

void ClampAll(f32* values, int count, f32 limit = MaxValue) {
    for (int i = 0; i < count; i++) {
        values[i] = IsFinite(values[i]) ? Clamp(values[i], -limit, limit) : 0.0f;
    }
}

/** Brings the values the library calculates with into range and fills in the shader's words. */
void Prepare(EmitterData* data) {
    data->name[NameSize - 1] = '\0';
    for (s32* count : {&data->color0KeyCount, &data->alpha0KeyCount, &data->color1KeyCount, &data->alpha1KeyCount,
                       &data->scaleKeyCount, &data->parameterKeyCount}) {
        *count = Clamp(*count, 0, MaxKeys);
    }
    ClampAll(data->gravityDirection, 5);
    ClampAll(&data->colorScale, 1);
    ClampAll(&data->color0Keys[0].x, (0x740 - 0x3c0) / 4);
    ClampAll(data->translation, 21);
    ClampAll(&data->color0[0], 8);
    ClampAll(&data->inheritedVelocityRatio, 2);
    data->startFrame = Clamp(data->startFrame, 0, 1000000);
    data->startPercent = Clamp(data->startPercent, 0, 1000);
    data->duration = Clamp(data->duration, 0, 1000000);
    ClampAll(&data->rate, 1, 10000.0f);
    data->rateRandom = Clamp(data->rateRandom, 0, 100);
    data->interval = Clamp(data->interval, 0, 1000000);
    data->intervalRandom = Clamp(data->intervalRandom, 0, 1000000);
    ClampAll(&data->positionRandom, 1);
    ClampAll(&data->distanceUnit, 3);
    ClampAll(&data->sweepLongitude, 13);
    data->circlePoints = Clamp(data->circlePoints, 0, 1000);
    data->linePoints = Clamp(data->linePoints, 0, 1000);
    data->life = Clamp(data->life, 0, 1000000);
    data->lifeRandom = Clamp(data->lifeRandom, 0, 100);
    ClampAll(&data->dynamicsRandom, 1);
    ClampAll(&data->omniVelocity, 12);
    ClampAll(data->scale, 6);
    data->fadeOutFrames = Clamp(data->fadeOutFrames, 0, 1000000);
    data->fadeInFrames = Clamp(data->fadeInFrames, 0, 1000000);
    data->calcType = data->calcType <= CalcType_StreamOut ? data->calcType : 0;

    for (int i = 0; i < 5; i++) {
        const bool loops = data->loops[i] != 0 && data->loopFrames[i] > 0;
        data->loopLength[i] = loops ? static_cast<f32>(Clamp(data->loopFrames[i], 1, 1000000)) : 0.0f;
        data->loopRandom[i] = data->randomLoopStart[i] ? 1.0f : 0.0f;
    }

    // The shaders for fixed values read the first key, and the file has the value elsewhere (docs/EFFECTS.md).
    ClampAll(data->fixedColor0, 8);
    const auto setFixed = [](u8 type, const Key& value, Key* keys, s32* count) {
        if (type == KeyType_Fixed) {
            keys[0] = value;
            *count = 1;
        }
    };
    const f32 *c0 = data->fixedColor0, *c1 = data->fixedColor1;
    const f32 a0 = data->fixedAlpha0, a1 = data->fixedAlpha1;
    setFixed(data->color0Type, {c0[0], c0[1], c0[2], 0.0f}, data->color0Keys, &data->color0KeyCount);
    setFixed(data->color1Type, {c1[0], c1[1], c1[2], 0.0f}, data->color1Keys, &data->color1KeyCount);
    setFixed(data->alpha0Type, {a0, a0, a0, 0.0f}, data->alpha0Keys, &data->alpha0KeyCount);
    setFixed(data->alpha1Type, {a1, a1, a1, 0.0f}, data->alpha1Keys, &data->alpha1KeyCount);

    // The shaders read all of these keys and divide by the time between them: the unused ones go on after the last.
    for (s32 i = std::max(data->parameterKeyCount, 1); i < MaxKeys; i++) {
        data->parameterKeys[i] = data->parameterKeys[i - 1];
        data->parameterKeys[i].time = std::max(data->parameterKeys[i - 1].time, 1.0f) + 1.0f;
    }

    // The bits the shaders test (docs/EFFECTS.md, "The flag words").
    u32 flags = 0;
    if (data->fluctuatesAlpha || data->fluctuatesScale) {
        flags |= (data->fluctuationWave & 0x08 ? 1 : 0) | (data->fluctuationWave & 0x10 ? 2 : 0) |
                 (data->fluctuationWave & 0x20 ? 4 : 0);
    }
    for (int i = 0; i < 3; i++) {
        const EmitterData::Pattern& pattern = data->patterns[i];
        if (pattern.type >= 1 && pattern.type <= 4) {
            flags |= 0x10u << (i * 4 + pattern.type - 1);
        }
        data->coordinates[i].repeat[0] = pattern.repeat & 1 ? 2.0f : 1.0f;
        data->coordinates[i].repeat[1] = pattern.repeat & 2 ? 2.0f : 1.0f;
        flags |= pattern.flipsU ? 0x80000u << (i * 2) : 0;
        flags |= pattern.flipsV ? 0x100000u << (i * 2) : 0;
        flags |= pattern.randomStart ? 0x2000000u << i : 0;
        flags |= data->flipsRotation[i] ? 0x10000u << i : 0;
    }
    flags |= data->offsetType == 2 ? 0x20000000u : data->offsetType == 1 ? 0x40000000u : 0;
    data->flags = flags;
    data->flags2 = data->followType == FollowType_All ? 0x200 : data->followType == FollowType_Position ? 0x400 : 0x800;
}

}  // namespace

Vec3 InterpolateKeys(const Key* keys, s32 count, f32 time) {
    if (count <= 0) {
        return {0, 0, 0};
    }
    if (!(time > keys[0].time)) {
        return {keys[0].x, keys[0].y, keys[0].z};
    }
    for (s32 i = 1; i < count; i++) {
        if (time < keys[i].time) {
            const Key &a = keys[i - 1], &b = keys[i];
            const f32 span = b.time - a.time;
            const f32 t = span > 0.0f ? (time - a.time) / span : 1.0f;
            return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
        }
    }
    const Key& last = keys[count - 1];
    return {last.x, last.y, last.z};
}

Vec3 Curve::Get(f32 frame) const {
    const f32 length = count > 0 ? keys[count - 1].time : 0.0f;
    if (loops && length > 0.0f) {
        frame = fmodf(frame, length);
    }
    return InterpolateKeys(keys, count, frame);
}

struct ResourceFile::Counts {
    s32 emitters = 0;
    size_t attributeBytes = 0;
    // Lists of a damaged file can run into each other; no more sections are read than have room in it.
    size_t sectionsLeft = 0;
};

struct ResourceFile::Fill {
    s32 emitters = 0;
    size_t attributeBytes = 0, attributeCapacity = 0;
};

ResourceFile::ResourceFile(nn::gfx::Device* device)
    : m_Binary(nullptr), m_Size(0), m_Sets(nullptr), m_SetCount(0), m_Emitters(nullptr), m_EmitterCount(0),
      m_Data(nullptr), m_Attributes(nullptr), m_Graphics(nullptr), m_Device(device) {
    memset(pad_00, 0, sizeof(pad_00));
    m_IsSetup = false;
}

namespace {

/** The bytes of an attribute's data, and how much room its copy takes. */
size_t GetAttributeData(const u8* file, size_t size, size_t at, const SectionHeader& header, size_t* offset) {
    *offset = Follow(at, header.dataOffset, size);
    if (*offset == 0) {
        return 0;
    }
    // The size field counts the header too.
    return std::min<size_t>(header.size > header.dataOffset ? header.size - header.dataOffset : 0, size - *offset);
}

size_t GetCopySize(size_t bytes) {
    return (std::max(bytes, MinParameterSize) + AttributeAlignment - 1) / AttributeAlignment * AttributeAlignment;
}

}  // namespace

void ResourceFile::Visit(size_t at, int depth, Counts* counts) const {
    SectionHeader header;
    while (at != 0 && counts->sectionsLeft != 0 && ReadSection(m_Binary, m_Size, at, &header)) {
        counts->sectionsLeft--;
        if (header.tag == TagEmitter) {
            counts->emitters++;
            SectionHeader attribute;
            for (size_t a = Follow(at, header.attributeOffset, m_Size);
                 a != 0 && counts->sectionsLeft != 0 && ReadSection(m_Binary, m_Size, a, &attribute);
                 a = Follow(a, attribute.nextOffset, m_Size)) {
                counts->sectionsLeft--;
                size_t offset;
                counts->attributeBytes += GetCopySize(GetAttributeData(m_Binary, m_Size, a, attribute, &offset));
            }
            if (header.childCount != 0 && depth < MaxDepth) {
                Visit(Follow(at, header.childOffset, m_Size), depth + 1, counts);
            }
        }
        at = Follow(at, header.nextOffset, m_Size);
    }
}

void ResourceFile::ReadAttributes(size_t section, EmitterFile* out, Fill* fill) {
    SectionHeader emitter, header;
    if (!ReadSection(m_Binary, m_Size, section, &emitter)) {
        return;
    }
    for (size_t at = Follow(section, emitter.attributeOffset, m_Size); at != 0 && ReadSection(m_Binary, m_Size, at, &header);
         at = Follow(at, header.nextOffset, m_Size)) {
        size_t offset;
        const size_t bytes = GetAttributeData(m_Binary, m_Size, at, header, &offset);
        const size_t room = GetCopySize(bytes);
        if (bytes == 0 || room > fill->attributeCapacity - fill->attributeBytes) {
            continue;
        }
        u8* copy = m_Attributes + fill->attributeBytes;
        fill->attributeBytes += room;
        memcpy(copy, m_Binary + offset, bytes);

        const u32 tag = header.tag;
        if (tag == MakeTag('C', 'S', 'D', 'P')) {
            out->m_pCustomShaderParam = copy;
            out->customShaderParamSize = room;
            continue;
        }
        if (tag == MakeTag('C', 'A', 'D', 'P')) {
            out->m_pCustomActionParam = copy;
            continue;
        }
        CleanFloats(copy, bytes);
        if ((tag & 0xffff) == ('E' | 'P' << 8)) {
            out->stripe = copy;
            out->stripeSize = room;
            continue;
        }
        const struct {
            u32 tag;
            Curve* curve;
        } curves[] = {
            {MakeTag('E', 'A', 'E', 'S'), &out->curves.scale},
            {MakeTag('E', 'A', 'E', 'R'), &out->curves.rotation},
            {MakeTag('E', 'A', 'E', 'T'), &out->curves.translation},
            {MakeTag('E', 'A', 'C', '0'), &out->curves.color0},
            {MakeTag('E', 'A', 'A', '0'), &out->curves.alpha0},
            {MakeTag('E', 'A', 'C', '1'), &out->curves.color1},
            {MakeTag('E', 'A', 'A', '1'), &out->curves.alpha1},
            {MakeTag('E', 'A', 'T', 'R'), &out->curves.rate},
            {MakeTag('E', 'A', 'P', 'L'), &out->curves.life},
            {MakeTag('E', 'A', 'O', 'V'), &out->curves.omniVelocity},
            {MakeTag('E', 'A', 'D', 'V'), &out->curves.directionalVelocity},
            {MakeTag('E', 'A', 'G', 'V'), &out->curves.gravity},
            {MakeTag('E', 'A', 'S', 'S'), &out->curves.particleScale},
            {MakeTag('E', 'A', 'S', 'L'), &out->curves.shapeScale},
        };
        for (const auto& entry : curves) {
            // Enabled, loops, two bytes; the number of keys; a zero; the keys.
            if (entry.tag == tag && bytes >= 12 && copy[0] != 0) {
                u32 count;
                memcpy(&count, copy + 4, 4);
                // The keys have to be aligned like floats, which they are at 12.
                entry.curve->keys = reinterpret_cast<const Key*>(copy + 12);
                entry.curve->count = static_cast<s32>(std::min<size_t>(count, (bytes - 12) / sizeof(Key)));
                entry.curve->loops = copy[1] != 0;
                ClampAll(reinterpret_cast<f32*>(copy + 12), entry.curve->count * 4);
            }
        }
        const auto field = [&](const auto*& member, u32 fieldTag) {
            typedef typename std::remove_reference<decltype(*member)>::type Data;
            static_assert(sizeof(Data) <= MinParameterSize || sizeof(Data) == sizeof(SpinFieldData), "field size");
            if (tag == fieldTag && room >= sizeof(Data)) {
                member = reinterpret_cast<const Data*>(copy);
            }
        };
        field(out->fields.random, MakeTag('F', 'R', 'N', 'D'));
        field(out->fields.kick, MakeTag('F', 'R', 'N', '1'));
        field(out->fields.magnet, MakeTag('F', 'M', 'A', 'G'));
        field(out->fields.spin, MakeTag('F', 'S', 'P', 'N'));
        field(out->fields.converge, MakeTag('F', 'C', 'O', 'V'));
        field(out->fields.push, MakeTag('F', 'P', 'A', 'D'));
        field(out->fields.collision, MakeTag('F', 'C', 'O', 'L'));
        field(out->fields.curl, MakeTag('F', 'C', 'L', 'N'));
    }
}

void ResourceFile::ReadEmitters(size_t at, s32 count, EmitterFile* out, int depth, Fill* fill) {
    SectionHeader header;
    for (s32 i = 0; i < count && at != 0 && ReadSection(m_Binary, m_Size, at, &header);) {
        if (header.tag == TagEmitter) {
            EmitterFile* emitter = &out[i++];
            emitter->data = reinterpret_cast<EmitterData*>(reinterpret_cast<u8*>(m_Data) +
                                                           static_cast<size_t>(emitter - m_Emitters) * EmitterDataStride);
            emitter->m_pResEmitter = reinterpret_cast<ResEmitter*>(emitter->data);
            const size_t offset = Follow(at, header.dataOffset, m_Size);
            if (offset != 0) {
                memcpy(emitter->data, m_Binary + offset, std::min(sizeof(EmitterData), m_Size - offset));
            }
            Prepare(emitter->data);
            ReadAttributes(at, emitter, fill);
            if (header.childCount != 0 && depth < MaxDepth) {
                // Children stand in a row behind everything read so far.
                const size_t first = Follow(at, header.childOffset, m_Size);
                s32 children = 0;
                SectionHeader child;
                for (size_t c = first; c != 0 && ReadSection(m_Binary, m_Size, c, &child);
                     c = Follow(c, child.nextOffset, m_Size)) {
                    children += child.tag == TagEmitter;
                }
                children = std::min(children, m_EmitterCount - fill->emitters);
                emitter->children = m_Emitters + fill->emitters;
                emitter->childCount = children;
                fill->emitters += children;
                ReadEmitters(first, children, emitter->children, depth + 1, fill);
            }
        }
        at = Follow(at, header.nextOffset, m_Size);
    }
}

size_t ResourceFile::FindSection(u32 tag) const {
    SectionHeader header;
    u16 first = 0;
    if (m_Size >= 0x20) {
        memcpy(&first, m_Binary + 0x16, 2);
    }
    for (size_t at = first; at != 0 && ReadSection(m_Binary, m_Size, at, &header);
         at = Follow(at, header.nextOffset, m_Size)) {
        if (header.tag == tag) {
            return at;
        }
    }
    return 0;
}

bool ResourceFile::Setup(Heap* heap, const void* binary) {
    m_IsSetup = true;
    m_Binary = static_cast<const u8*>(binary);
    m_Size = 0;
    if (binary == nullptr || memcmp(binary, "VFXB    ", 8) != 0) {
        return false;
    }
    u32 size;
    memcpy(&size, m_Binary + 0x1c, 4);
    m_Size = size;
    if (m_Size < 0x40) {
        m_Size = 0;
        return false;
    }

    // Count first, then allocate, then fill.
    Counts counts;
    counts.sectionsLeft = m_Size / sizeof(SectionHeader);
    s32 setCount = 0;
    SectionHeader list, set;
    const size_t listAt = FindSection(TagSetList);
    if (listAt == 0 || !ReadSection(m_Binary, m_Size, listAt, &list)) {
        return false;
    }
    const size_t firstSet = list.childCount ? Follow(listAt, list.childOffset, m_Size) : 0;
    for (size_t at = firstSet; at != 0 && ReadSection(m_Binary, m_Size, at, &set); at = Follow(at, set.nextOffset, m_Size)) {
        if (set.tag == TagSet) {
            setCount++;
            if (set.childCount) {
                Visit(Follow(at, set.childOffset, m_Size), 0, &counts);
            }
        }
    }
    if (counts.sectionsLeft == 0) {
        return false;
    }
    m_Sets = Allocate<EmitterSetFile>(heap, setCount);
    m_Emitters = Allocate<EmitterFile>(heap, counts.emitters);
    const size_t dataBytes = (counts.emitters * EmitterDataStride + PoolAlignment - 1) / PoolAlignment * PoolAlignment;
    m_Data = reinterpret_cast<EmitterData*>(Allocate<u8>(heap, std::max(dataBytes, PoolAlignment), PoolAlignment));
    m_Attributes = Allocate<u8>(heap, counts.attributeBytes, AttributeAlignment);
    if (m_Sets == nullptr || m_Emitters == nullptr || m_Data == nullptr || m_Attributes == nullptr) {
        Clear(heap);
        m_IsSetup = true;
        return false;
    }
    m_EmitterCount = counts.emitters;
    for (s32 i = 0; i < m_EmitterCount; i++) {
        new (&m_Emitters[i]) EmitterFile();
    }

    Fill fill;
    fill.attributeCapacity = counts.attributeBytes;
    for (size_t at = firstSet; at != 0 && m_SetCount < setCount && ReadSection(m_Binary, m_Size, at, &set);
         at = Follow(at, set.nextOffset, m_Size)) {
        if (set.tag != TagSet) {
            continue;
        }
        EmitterSetFile* out = &m_Sets[m_SetCount++];
        const size_t data = Follow(at, set.dataOffset, m_Size);
        if (data != 0) {
            memcpy(&out->data, m_Binary + data, std::min(sizeof(out->data), m_Size - data));
        }
        memcpy(out->name, reinterpret_cast<const u8*>(&out->data) + 0x10, NameSize);
        out->name[NameSize - 1] = '\0';
        out->m_pResEmitterSet = &out->data;
        out->emitters = m_Emitters + fill.emitters;
        const s32 before = fill.emitters;
        s32 count = 0;
        SectionHeader child;
        const size_t first = set.childCount ? Follow(at, set.childOffset, m_Size) : 0;
        for (size_t c = first; c != 0 && ReadSection(m_Binary, m_Size, c, &child); c = Follow(c, child.nextOffset, m_Size)) {
            count += child.tag == TagEmitter;
        }
        count = std::min(count, m_EmitterCount - fill.emitters);
        fill.emitters += count;
        out->m_EmitterCount = count;
        ReadEmitters(first, count, out->emitters, 0, &fill);
        out->totalCount = fill.emitters - before;
    }
    // Emitters a damaged file made unreachable still need data to point at.
    for (s32 i = 0; i < m_EmitterCount; i++) {
        if (m_Emitters[i].data == nullptr) {
            m_Emitters[i].data = m_Data;
            m_Emitters[i].m_pResEmitter = reinterpret_cast<ResEmitter*>(m_Data);
        }
    }
    m_Graphics = CreateGraphics(heap, m_Device, this);
    return true;
}

void ResourceFile::Clear(Heap* heap) {
    if (m_Graphics != nullptr) {
        DestroyGraphics(heap, m_Graphics);
    }
    void* blocks[] = {m_Attributes, m_Data, m_Emitters, m_Sets};
    for (void* block : blocks) {
        if (block != nullptr) {
            heap->Free(block);
        }
    }
    nn::gfx::Device* device = m_Device;
    new (this) ResourceFile(device);
}

s32 ResourceFile::FindSet(const char* name) const {
    for (s32 i = 0; name != nullptr && i < m_SetCount; i++) {
        if (strcmp(m_Sets[i].name, name) == 0) {
            return i;
        }
    }
    return -1;
}

}  // namespace detail
}  // namespace vfx
}  // namespace nn
