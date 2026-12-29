// The textures, meshes and shaders of an entered file.
// Everything but the texture file is read through FileView, which gives zeros for what lies outside of the file.

#include "graphics.h"

#include <math.h>

#include <new>

#include "g3d/binary_file.h"
#include "pce/gfx.h"

namespace nn {
namespace vfx {
namespace detail {

namespace {

const s32 MaxVertices = 0x10000, MaxIndices = 0x40000, MaxMeshes = 0x1000, MaxPrograms = 0x4000, MaxTextures = 0x1000;

/** Part of the file; offsets count from its start. */
class FileView {
public:
    FileView(const u8* base, size_t size) : m_Base(base), m_Size(size) {}
    size_t GetSize() const { return m_Size; }
    bool Has(size_t offset, size_t bytes) const { return offset <= m_Size && bytes <= m_Size - offset; }
    template <typename T>
    T Get(size_t offset) const {
        T value = {};
        if (Has(offset, sizeof(T))) {
            memcpy(&value, m_Base + offset, sizeof(T));
        }
        return value;
    }
    const u8* At(size_t offset, size_t bytes) const { return Has(offset, bytes) ? m_Base + offset : nullptr; }
    FileView From(size_t offset) const {
        return offset < m_Size ? FileView(m_Base + offset, m_Size - offset) : FileView(m_Base, 0);
    }
    /** Whether the length-counted text at `offset` is `text`. */
    bool IsText(size_t offset, const char* text) const {
        const size_t length = strlen(text);
        const u8* at = At(offset, length + 2);
        return at != nullptr && Get<u16>(offset) == length && memcmp(at + 2, text, length) == 0;
    }

private:
    const u8* m_Base;
    size_t m_Size;
};

struct Section {
    size_t at = 0;    // 0: there is none
    size_t data = 0;
    size_t child = 0;
    size_t next = 0;
};

Section ReadSectionAt(const FileView& file, size_t at) {
    Section section;
    if (at == 0 || !file.Has(at, sizeof(SectionHeader))) {
        return section;
    }
    const SectionHeader header = file.Get<SectionHeader>(at);
    const auto follow = [&](u32 offset) { return offset == 0 || offset == ~0u || !file.Has(at + offset, 1) ? 0 : at + offset; };
    section.at = at;
    section.data = follow(header.dataOffset);
    section.child = follow(header.childOffset);
    section.next = follow(header.nextOffset);
    return section;
}

/** The ids of a name table (GTNT, G3NT): entry n belongs to texture or model n. */
template <typename Function>
s32 ForEachName(const FileView& file, const Section& parent, s32 limit, const Function& function) {
    const Section table = ReadSectionAt(file, parent.child);
    s32 count = 0;
    for (size_t at = table.data; at != 0 && count < limit && file.Has(at, 0x10);) {
        function(count++, file.Get<u64>(at), at + 0x10);
        const u32 next = file.Get<u32>(at + 8);
        if (next == 0) {
            break;
        }
        at += next;
    }
    return count;
}

// --- Meshes ---

f32 FromHalf(u16 bits) {
    const f32 sign = bits & 0x8000 ? -1.0f : 1.0f;
    const s32 exponent = bits >> 10 & 31, fraction = bits & 1023;
    if (exponent == 31) {
        return 0.0f;  // no mesh has an infinity
    }
    return sign * (exponent == 0 ? ldexpf(static_cast<f32>(fraction), -24) : ldexpf(static_cast<f32>(fraction + 1024), exponent - 25));
}

/** Channels, bytes and kind of number of nn::gfx's attribute formats, as far as the files use them. */
Vec4 ReadAttribute(const FileView& file, size_t at, u32 format) {
    f32 v[4] = {0, 0, 0, 1};
    switch (format) {
    case 0x1805:  // three floats
        for (int i = 0; i < 3; i++) {
            v[i] = file.Get<f32>(at + i * 4);
        }
        break;
    case 0x1505:  // four halves
        for (int i = 0; i < 4; i++) {
            v[i] = FromHalf(file.Get<u16>(at + i * 2));
        }
        break;
    case 0x1205:  // two halves
        for (int i = 0; i < 2; i++) {
            v[i] = FromHalf(file.Get<u16>(at + i * 2));
        }
        break;
    case 0x1201:  // two 16-bit fractions
        for (int i = 0; i < 2; i++) {
            v[i] = file.Get<u16>(at + i * 2) / 65535.0f;
        }
        break;
    case 0x1202:  // the same with a sign
        for (int i = 0; i < 2; i++) {
            v[i] = std::max(file.Get<s16>(at + i * 2) / 32767.0f, -1.0f);
        }
        break;
    case 0x901:  // two bytes
        for (int i = 0; i < 2; i++) {
            v[i] = file.Get<u8>(at + i) / 255.0f;
        }
        break;
    case 0xb01:  // four bytes
        for (int i = 0; i < 4; i++) {
            v[i] = file.Get<u8>(at + i) / 255.0f;
        }
        break;
    case 0xb02:  // the same with a sign
        for (int i = 0; i < 4; i++) {
            v[i] = std::max(file.Get<s8>(at + i) / 127.0f, -1.0f);
        }
        break;
    case 0xe02: {  // three times 10 bits with a sign
        const u32 bits = file.Get<u32>(at);
        for (int i = 0; i < 3; i++) {
            const s32 value = static_cast<s32>(bits << (22 - i * 10)) >> 22;
            v[i] = std::max(value / 511.0f, -1.0f);
        }
        v[3] = 0.0f;
        break;
    }
    default:
        break;
    }
    for (f32& value : v) {
        value = value == value && fabsf(value) < 1.0e8f ? value : 0.0f;
    }
    return {v[0], v[1], v[2], v[3]};
}

void SetDefaults(MeshVertex* vertex) {
    vertex->position = {0, 0, 0, 1};
    vertex->normal = {0, 0, 1, 0};
    vertex->color = {1, 1, 1, 1};
    vertex->texCoord = {0, 0, 0, 0};
}

/** Indices that lead nowhere become the first vertex. */
void SetIndex(Mesh* mesh, s32 i, u32 index) { mesh->indices[i] = index < static_cast<u32>(mesh->vertexCount) ? index : 0; }

/** Model `index` of the FRES file in `file`; `order` says which vertex attribute is what. */
bool ReadModel(Heap* heap, const FileView& file, s32 index, const u8* order, Mesh* mesh) {
    const size_t model = file.Get<u64>(0x28) + index * 0x78;
    const size_t vertex = file.Get<u64>(model + 0x20), shape = file.Get<u64>(model + 0x28);
    const size_t part = file.Get<u64>(shape + 0x18), pool = file.Get<u64>(file.Get<u64>(0xb0) + 8);
    if (index >= file.Get<u16>(0xdc) || !file.Has(vertex, 0x58) || !file.Has(part, 0x38)) {
        return false;
    }
    const u32 vertexCount = file.Get<u32>(vertex + 0x50), indexCount = file.Get<u32>(part + 0x2c);
    const u32 format = file.Get<u32>(part + 0x28);
    const u8 attributeCount = file.Get<u8>(vertex + 0x4c), bufferCount = std::min<u8>(file.Get<u8>(vertex + 0x4d), 16);
    if (vertexCount == 0 || vertexCount > MaxVertices || indexCount > MaxIndices ||
        !AllocateMesh(heap, mesh, vertexCount, indexCount)) {
        return false;
    }
    // The buffers follow each other in the pool, each on a multiple of 8.
    size_t starts[16] = {}, strides[16] = {};
    size_t at = pool + file.Get<u32>(vertex + 0x48);
    for (int i = 0; i < bufferCount; i++) {
        strides[i] = std::min<u32>(file.Get<u32>(file.Get<u64>(vertex + 0x38) + i * 16), 0x1000);
        starts[i] = at;
        at += (strides[i] * vertexCount + 7) & ~size_t(7);
    }
    struct Source {
        bool exists;
        size_t start, stride;
        u32 format;
    } sources[6];
    for (int i = 0; i < 6; i++) {
        const size_t attribute = file.Get<u64>(vertex + 8) + order[i] * 0x10;
        const u16 buffer = file.Get<u16>(attribute + 14);
        sources[i].exists = order[i] < attributeCount && buffer < bufferCount;
        if (sources[i].exists) {
            sources[i].start = starts[buffer] + file.Get<u16>(attribute + 12);
            sources[i].stride = strides[buffer];
            sources[i].format = file.Get<u32>(attribute + 8);
        }
    }
    for (u32 i = 0; i < vertexCount; i++) {
        MeshVertex* out = &mesh->vertices[i];
        const auto read = [&](int source) {
            return ReadAttribute(file, sources[source].start + sources[source].stride * i, sources[source].format);
        };
        SetDefaults(out);
        // Position, normal, tangent (no shader takes it), colour, two sets of texture coordinates.
        if (sources[0].exists) {
            out->position = read(0);
        }
        if (sources[1].exists) {
            out->normal = read(1);
        }
        if (sources[3].exists) {
            out->color = read(3);
        }
        for (int set = 0; set < 2; set++) {
            if (sources[4 + set].exists) {
                const Vec4 uv = read(4 + set);
                (set ? out->texCoord.z : out->texCoord.x) = uv.x;
                (set ? out->texCoord.w : out->texCoord.y) = uv.y;
            }
        }
    }
    const size_t indices = pool + file.Get<u32>(part + 0x20);
    for (u32 i = 0; i < indexCount; i++) {
        SetIndex(mesh, i, format == 2 ? file.Get<u32>(indices + i * 4)
                          : format == 1 ? file.Get<u16>(indices + i * 2) : file.Get<u8>(indices + i));
    }
    return true;
}

/** A PRIM section: counts and widths of the parts, the number of indices, then where each part lies. */
bool ReadPrimitive(Heap* heap, const FileView& file, size_t at, Mesh* mesh) {
    s32 counts[5], offsets[5];
    for (int i = 0; i < 5; i++) {
        counts[i] = file.Get<s32>(at + 8 + i * 8);
    }
    const s32 indexCount = file.Get<s32>(at + 0x38);
    for (int i = 0; i < 5; i++) {
        offsets[i] = file.Get<s32>(at + 0x3c + i * 4);
    }
    const s32 vertexCount = counts[0];
    if (vertexCount <= 0 || vertexCount > MaxVertices || indexCount < 0 || indexCount > MaxIndices ||
        !AllocateMesh(heap, mesh, vertexCount, indexCount)) {
        return false;
    }
    const auto read = [&](int part, s32 i, Vec4* out) {
        // The square has 4 normals, but its count says 3 (as many as they are wide).
        if (counts[part] > 0 && (i < counts[part] || vertexCount == 4) && offsets[part] >= 0) {
            *out = file.Get<Vec4>(at + offsets[part] + i * 16);
            for (f32* value : {&out->x, &out->y, &out->z, &out->w}) {
                *value = *value == *value && fabsf(*value) < 1.0e8f ? *value : 0.0f;
            }
        }
    };
    for (s32 i = 0; i < vertexCount; i++) {
        MeshVertex* out = &mesh->vertices[i];
        SetDefaults(out);
        read(0, i, &out->position);
        read(1, i, &out->normal);
        read(3, i, &out->color);
        read(4, i, &out->texCoord);
    }
    const s32 indices = file.Get<s32>(at + 0x50);
    for (s32 i = 0; i < indexCount; i++) {
        SetIndex(mesh, i, indices >= 0 ? file.Get<u32>(at + indices + size_t(i) * 4) : 0);
    }
    return true;
}

// --- Shaders ---

/** The vertex attributes a program can ask for, and where they come from. */
struct AttributeName {
    const char* name;
    s32 buffer;  // 0: the mesh, 1: the particles
    u32 offset;
};
#define MESH(field) 0, offsetof(MeshVertex, field)
#define STRIPE(field) 0, offsetof(StripeVertex, field)
#define PARTICLE(field) 1, offsetof(ParticleVertex, field)
const AttributeName AttributeNames[] = {
    {"sysPosAttr", MESH(position)},
    {"sysNormalAttr", MESH(normal)},
    {"sysVertexColor0Attr", MESH(color)},
    {"sysTexCoordAttr", MESH(texCoord)},
    {"sysEmitterPluginAttr0", STRIPE(position)},
    {"sysEmitterPluginAttr1", STRIPE(direction)},
    {"sysEmitterPluginAttr2", STRIPE(outer)},
    {"sysEmitterPluginAttr3", STRIPE(texCoord)},
    {"sysEmitterPluginAttr4", STRIPE(axis)},
    {"sysLocalPosAttr", PARTICLE(position)},
    {"sysLocalVecAttr", PARTICLE(velocity)},
    {"sysLocalDiffAttr", PARTICLE(difference)},
    {"sysScaleAttr", PARTICLE(scale)},
    {"sysRandomAttr", PARTICLE(random)},
    {"sysInitRotateAttr", PARTICLE(rotation)},
    {"sysColor0Attr", PARTICLE(color)},
    {"sysEmtMat0Attr", PARTICLE(matrix[0])},
    {"sysEmtMat1Attr", PARTICLE(matrix[1])},
    {"sysEmtMat2Attr", PARTICLE(matrix[2])},
};
#undef MESH
#undef PARTICLE
#undef STRIPE

/** What a stage's reflection lists: pairs of a name and a slot. `kind`: 0 inputs, 2 textures, 3 uniform blocks. */
template <typename Function>
void ForEachBinding(const FileView& file, size_t stage, int kind, const Function& function) {
    static const u32 FirstSlot[] = {0, 0x28, 0x2c, 0x30};  // where the kind's slots begin in the stage's slot list
    const size_t names = file.Get<u64>(stage + kind * 8);
    if (stage == 0 || names == 0) {
        return;
    }
    const s32 count = std::min(file.Get<s32>(names + 4), 64);
    const size_t first = kind == 0 ? 0 : file.Get<u32>(stage + FirstSlot[kind]);
    for (s32 i = 0; i < count; i++) {
        const size_t name = file.Get<u64>(names + 8 + (i + 1) * 16 + 8);
        function(name, file.Get<u32>(file.Get<u32>(stage + 0x38) + (first + i) * 4));
    }
}

/** Program `index` of the shader container. The offsets stay as they are; the shader gets pointers of its own. */
void ReadProgram(Heap* heap, nn::gfx::Device* device, const FileView& file, s32 index, DrawProgram* out) {
    const size_t binary = file.Get<u64>(file.Get<u64>(0x80) + size_t(index) * 0x40 + 0x10);
    const size_t reflection = file.Get<u64>(binary + 0x78);
    if (binary == 0 || reflection == 0) {
        return;
    }
    pce::gfx::ShaderCode stages[pce::gfx::SHADER_STAGE_COUNT];
    for (int i = 0; i < pce::gfx::SHADER_STAGE_COUNT; i++) {
        const size_t code = file.Get<u64>(binary + 8 + i * 8);
        if (code == 0) {
            continue;
        }
        stages[i].controlSize = file.Get<u32>(code + 0x1c);
        stages[i].codeSize = file.Get<u32>(code + 0x18);
        stages[i].control = file.At(file.Get<u64>(code + 8), stages[i].controlSize);
        stages[i].code = file.At(file.Get<u64>(code + 0x10), stages[i].codeSize);
        if (stages[i].code == nullptr || stages[i].control == nullptr || stages[i].codeSize == 0) {
            return;
        }
    }
    const int StageOf[2] = {nn::gfx::ShaderStage_Vertex, nn::gfx::ShaderStage_Pixel};
    if (stages[StageOf[0]].code == nullptr || stages[StageOf[1]].code == nullptr) {
        return;
    }
    for (int i = 0; i < 2; i++) {
        const size_t stage = file.Get<u64>(reflection + StageOf[i] * 8);
        ForEachBinding(file, stage, 3, [&](size_t, u32 slot) { out->blocks[i] |= slot < 32 ? 1u << slot : 0; });
        ForEachBinding(file, stage, 2, [&](size_t, u32 slot) { out->textures[i] |= slot < 32 ? 1u << slot : 0; });
    }

    nn::gfx::VertexAttributeStateInfo attributes[16];
    int count = 0;
    bool isKnown = true;
    ForEachBinding(file, file.Get<u64>(reflection), 0, [&](size_t name, u32 slot) {
        for (const AttributeName& known : AttributeNames) {
            if (file.IsText(name, known.name) && slot < 16 && count < 16) {
                attributes[count].SetDefault();
                attributes[count].SetShaderSlot(slot);
                attributes[count].SetBufferIndex(known.buffer);
                attributes[count].SetOffset(known.offset);
                attributes[count].SetFormat(nn::gfx::AttributeFormat_32_32_32_32_Float);
                count++;
                out->isForStripes = out->isForStripes || strncmp(known.name, "sysEmitterPlugin", 16) == 0;
                return;
            }
        }
        isKnown = isKnown && file.IsText(name, "gl_VertexID");
    });
    if (!isKnown) {
        return;
    }
    nn::gfx::VertexBufferStateInfo buffers[2];
    buffers[0].SetDefault();
    buffers[0].SetStride(out->isForStripes ? sizeof(StripeVertex) : sizeof(MeshVertex));
    buffers[1].SetDefault();
    buffers[1].SetStride(sizeof(ParticleVertex));
    const u32 perInstance = 1;
    memcpy(reinterpret_cast<u8*>(&buffers[1]) + 4, &perInstance, sizeof(perInstance));  // its divisor has no setter
    nn::gfx::VertexStateInfo info;
    info.SetDefault();
    info.SetVertexAttributeStateInfoArray(attributes, count);
    info.SetVertexBufferStateInfoArray(buffers, 2);
    const size_t bytes = nn::gfx::VertexState::GetRequiredMemorySize(info);
    out->vertexStateMemory = Allocate<u8>(heap, bytes);
    if (out->vertexStateMemory == nullptr) {
        return;
    }
    out->vertexState.SetMemory(out->vertexStateMemory, bytes);
    out->vertexState.Initialize(device, info, nullptr);
    out->shader = pce::gfx::CreateShader(stages);
}

// --- Textures ---

/** Whether a texture is of the only kind the game's files have, a picture in one layer that can only be read. */
bool IsPlainPicture(const FileView& file, size_t at) {
    static const u32 Formats[] = {0x201, 0x901, 0xb06, 0x1a06, 0x1c06, 0x1d01, 0x1e01, 0x1e02, 0x2001, 0x2006};
    const u32 width = file.Get<u32>(at + 0x24), height = file.Get<u32>(at + 0x28);
    const u32 levels = file.Get<u16>(at + 0x16), channels = file.Get<u32>(at + 0x58);
    bool isKnown = false;
    for (u32 format : Formats) {
        isKnown = isKnown || format == file.Get<u32>(at + 0x1c);
    }
    if (!isKnown || width == 0 || height == 0 || width > 8192 || height > 8192 || levels == 0 || levels > 14 ||
        std::max(width, height) >> (levels - 1) == 0) {
        return false;
    }
    for (int i = 0; i < 4; i++) {
        if ((channels >> i * 8 & 0xff) > 5) {
            return false;
        }
    }
    return file.Get<u32>(at + 0x10) == 0x0209 && file.Get<u16>(at + 0x14) == 0 && file.Get<u32>(at + 0x18) == 1 &&
           file.Get<u32>(at + 0x20) == nn::gfx::GpuAccess_Texture && file.Get<u32>(at + 0x2c) == 1 &&
           file.Get<u32>(at + 0x30) == 1 && file.Get<u32>(at + 0x34) <= 5 && file.Get<u8>(at + 0x5c) == 1;
}

/** The texture file, when everything Initialize goes through lies inside of it. */
nn::gfx::ResTextureFile* OpenTextures(const FileView& file, u8* memory, nn::gfx::Device* device) {
    if (!file.Has(0, 0x60) || file.Get<u32>(0x1c) > file.GetSize()) {
        return nullptr;
    }
    nn::gfx::ResTextureFile* textures = nn::gfx::ResTextureFile::ResCast(memory);
    if (textures == nullptr) {
        return nullptr;
    }
    const auto isInside = [&](const void* pointer, size_t bytes) {
        const uintptr_t at = reinterpret_cast<uintptr_t>(pointer), start = reinterpret_cast<uintptr_t>(memory);
        return at >= start && file.Has(at - start, bytes);
    };
    // The dictionary, and at its start the number of textures.
    if (!isInside(file.Get<const void*>(0x38), 0x20) || !isInside(file.Get<const void*>(0x30), 0x10)) {
        return nullptr;
    }
    const s32 count = textures->GetTextureCount();
    if (count <= 0 || count > MaxTextures) {
        return nullptr;
    }
    // The block of all pixels, behind a header with its size at 8, and what Initialize reads of it.
    const u8* block = file.Get<const u8*>(0x30);
    const size_t blockAt = static_cast<size_t>(block - memory), blockBytes = file.Get<u64>(blockAt + 8);
    if (blockBytes <= 0x10 || !file.Has(blockAt, blockBytes) ||
        file.Get<const u8*>(0x40) != memory + 0x58) {
        return nullptr;
    }
    const u8* pixels = block + 0x10;
    const size_t pixelBytes = blockBytes - 0x10;
    const nn::gfx::ResTexture* const* list = file.Get<const nn::gfx::ResTexture* const*>(0x28);
    if (!isInside(list, count * sizeof(void*))) {
        return nullptr;
    }
    const size_t TextureBytes = 0x2a8;
    const u8* end = reinterpret_cast<const u8*>(list + count);  // of what was looked at so far
    for (s32 i = 0; i < count; i++) {
        if (!isInside(list[i], sizeof(nn::gfx::ResTexture))) {
            return nullptr;
        }
        const uintptr_t texture = reinterpret_cast<uintptr_t>(list[i]);
        const size_t at = texture - reinterpret_cast<uintptr_t>(memory);
        // Its pool's description is in the header, and what Initialize makes lies right behind it, so that no two overlap.
        const u8* own = memory + at;
        const u8* const* mips = reinterpret_cast<const u8* const*>(own + 0x2a0);
        if (texture % 8 != 0 || own < end || !file.Has(at, TextureBytes) || file.Get<const u8*>(at + 0x68) != memory + 0x20 ||
            file.Get<const void*>(at + 0x70) != mips || file.Get<const u8*>(at + 0x80) != own + 0xa0 ||
            file.Get<const u8*>(at + 0x88) != own + 0x1a0 || !IsPlainPicture(file, at)) {
            return nullptr;
        }
        end = own + TextureBytes;
        const size_t bytes = nn::gfx::Texture::CalculateMipDataSize(device, list[i]->GetTextureInfo());
        if (*mips < pixels || static_cast<size_t>(*mips - pixels) > pixelBytes ||
            bytes > pixelBytes - static_cast<size_t>(*mips - pixels)) {
            return nullptr;
        }
    }
    return end <= block ? textures : nullptr;
}

const Section FindFirst(const ResourceFile& resource, const FileView& file, const char* tag) {
    return ReadSectionAt(file, resource.FindSection(MakeTag(tag[0], tag[1], tag[2], tag[3])));
}

void ReadMeshes(Heap* heap, const ResourceFile& resource, const FileView& file, ResourceGraphics* graphics) {
    const Section own = FindFirst(resource, file, "PRMA"), models = FindFirst(resource, file, "G3PR");
    s32 count = 0;
    for (Section s = ReadSectionAt(file, own.child); s.at != 0 && count < MaxMeshes; s = ReadSectionAt(file, s.next)) {
        count++;
    }
    const s32 ownCount = count;
    count += ForEachName(file, models, MaxMeshes, [](s32, u64, size_t) {});
    graphics->meshes = count > 0 ? Allocate<Mesh>(heap, count) : nullptr;
    if (graphics->meshes == nullptr) {
        return;
    }
    s32 seen = 0;
    for (Section s = ReadSectionAt(file, own.child); s.at != 0 && seen < ownCount; s = ReadSectionAt(file, s.next), seen++) {
        Mesh* mesh = &graphics->meshes[graphics->meshCount];
        mesh->id = file.Get<u64>(s.data);
        if (s.data != 0 && ReadPrimitive(heap, file, s.data, mesh)) {
            graphics->meshCount++;
        }
    }
    const FileView container = file.From(models.data);
    if (models.data == 0 || container.Get<u32>(0) != MakeTag('F', 'R', 'E', 'S')) {
        return;
    }
    ForEachName(file, models, count - ownCount, [&](s32 index, u64 id, size_t entry) {
        u8 order[6];
        for (int i = 0; i < 6; i++) {
            order[i] = file.Get<u8>(entry + i);
        }
        Mesh* mesh = &graphics->meshes[graphics->meshCount];
        mesh->id = id;
        graphics->meshCount += ReadModel(heap, container, index, order, mesh);
    });
}

const Mesh* FindMesh(const ResourceGraphics& graphics, u64 id) {
    for (s32 i = 0; i < graphics.meshCount && id != 0 && id != ~0ull; i++) {
        if (graphics.meshes[i].id == id) {
            return &graphics.meshes[i];
        }
    }
    return nullptr;
}

}  // namespace

void InitializePool(nn::gfx::MemoryPool* pool, nn::gfx::Device* device, void* memory, size_t size) {
    new (pool) nn::gfx::MemoryPool();
    nn::gfx::MemoryPoolInfo info;
    info.SetDefault();
    info.SetMemoryPoolProperty(nn::gfx::MemoryPoolProperty_CpuCached | nn::gfx::MemoryPoolProperty_GpuCached);
    info.SetPoolMemory(memory, size);
    pool->Initialize(device, info);
}

size_t GetMeshBytes(s32 vertexCount, s32 indexCount) {
    const size_t bytes = vertexCount * sizeof(MeshVertex) + indexCount * sizeof(u32);
    return (bytes + GpuPage - 1) / GpuPage * GpuPage;
}

bool AllocateMesh(Heap* heap, Mesh* mesh, s32 vertexCount, s32 indexCount) {
    u8* memory = Allocate<u8>(heap, GetMeshBytes(vertexCount, indexCount), GpuPage);
    if (memory == nullptr) {
        return false;
    }
    mesh->vertices = reinterpret_cast<MeshVertex*>(memory);
    mesh->indices = reinterpret_cast<u32*>(mesh->vertices + vertexCount);
    mesh->vertexCount = vertexCount;
    mesh->indexCount = indexCount;
    return true;
}

ResourceGraphics* CreateGraphics(Heap* heap, nn::gfx::Device* device, ResourceFile* resource) {
    void* memory = Allocate<ResourceGraphics>(heap, 1);
    if (memory == nullptr) {
        return nullptr;
    }
    ResourceGraphics* graphics = new (memory) ResourceGraphics();
    graphics->device = device;
    const FileView file(resource->GetBinary(), resource->GetSize());
    const s32 emitterCount = resource->GetEmitterCount();
    ReadMeshes(heap, *resource, file, graphics);
    for (s32 i = 0; i < emitterCount; i++) {
        // The mesh whose vertices are the starting points of the particles; this needs no device.
        EmitterFile& emitter = resource->GetEmitters()[i];
        Mesh* mesh = const_cast<Mesh*>(FindMesh(*graphics, emitter.data->shapePrimitiveId));
        if (emitter.data->shapeType != ShapeType_Primitive || mesh == nullptr) {
            continue;
        }
        if (mesh->points == nullptr) {
            mesh->points = Allocate<Vec3>(heap, mesh->vertexCount);
            for (s32 v = 0; v < mesh->vertexCount && mesh->points != nullptr; v++) {
                mesh->points[v] = ToVec3(mesh->vertices[v].position);
            }
        }
        emitter.shapePoints = mesh->points;
        emitter.shapePointCount = mesh->points != nullptr ? mesh->vertexCount : 0;
    }
    if (device == nullptr) {
        return graphics;
    }

    // The whole block is one pool; its size is a multiple of a page.
    const size_t dataBytes = std::max<size_t>((emitterCount * EmitterDataStride + GpuPage - 1) / GpuPage * GpuPage, GpuPage);
    InitializePool(&graphics->dataPool, device, resource->GetEmitterData(), dataBytes);
    graphics->hasDataPool = true;
    if (graphics->meshCount > 0) {
        graphics->meshPools = Allocate<nn::gfx::MemoryPool>(heap, graphics->meshCount);
        for (s32 i = 0; i < graphics->meshCount && graphics->meshPools != nullptr; i++) {
            const Mesh& mesh = graphics->meshes[i];
            InitializePool(&graphics->meshPools[i], device, mesh.vertices, GetMeshBytes(mesh.vertexCount, mesh.indexCount));
        }
    }

    const Section textures = FindFirst(*resource, file, "GRTF");
    if (textures.data != 0) {
        const FileView view = file.From(textures.data);
        u8* start = const_cast<u8*>(resource->GetBinary()) + textures.data;  // the texture library builds its objects in it
        if (nn::gfx::ResTextureFile* textureFile = OpenTextures(view, start, device)) {
            const s32 count = textureFile->GetTextureCount();
            graphics->textureSlots = Allocate<nn::gfx::DescriptorSlot>(heap, count);
            graphics->textureIds = Allocate<u64>(heap, count);
            if (graphics->textureSlots != nullptr && graphics->textureIds != nullptr) {
                for (s32 i = 0; i < count; i++) {
                    new (&graphics->textureSlots[i]) nn::gfx::DescriptorSlot();
                }
                ForEachName(file, textures, count, [&](s32 i, u64 id, size_t) { graphics->textureIds[i] = id; });
                textureFile->Initialize(device);
                graphics->textureFile = textureFile;
                graphics->textureCount = count;
            }
        }
    }

    const Section shaders = FindFirst(*resource, file, "GRSN");
    if (shaders.data != 0) {
        const FileView container = file.From(shaders.data);
        const s32 count = container.Get<s32>(0x7c);
        if (container.Get<u32>(0) == MakeTag('B', 'N', 'S', 'H') && count > 0 && count <= MaxPrograms &&
            container.Has(container.Get<u64>(0x80), size_t(count) * 0x40)) {
            graphics->programs = Allocate<DrawProgram>(heap, count);
            graphics->programCount = graphics->programs != nullptr ? count : 0;
            for (s32 i = 0; i < graphics->programCount; i++) {
                ReadProgram(heap, device, container, i, new (&graphics->programs[i]) DrawProgram());
            }
        }
    }

    graphics->emitters = Allocate<EmitterGraphics>(heap, emitterCount);
    for (s32 i = 0; i < emitterCount && graphics->emitters != nullptr; i++) {
        EmitterFile& emitter = resource->GetEmitters()[i];
        const EmitterData& data = *emitter.data;
        EmitterGraphics* out = &graphics->emitters[i];
        if (data.drawProgram >= 0 && data.drawProgram < graphics->programCount) {
            out->program = &graphics->programs[data.drawProgram];
        }
        out->mesh = graphics->meshPools != nullptr ? FindMesh(*graphics, data.primitiveId) : nullptr;
        for (int k = 0; k < 3; k++) {
            out->textures[k].sampler = -1;
            for (s32 t = 0; t < graphics->textureCount; t++) {
                if (graphics->textureIds[t] == data.textures[k].id && data.textures[k].id != 0) {
                    out->textures[k].texture = &graphics->textureSlots[t];
                    break;
                }
            }
        }
        emitter.graphics = out;
    }
    return graphics;
}

void DestroyGraphics(Heap* heap, ResourceGraphics* graphics) {
    nn::gfx::Device* device = graphics->device;
    if (graphics->textureFile != nullptr) {
        graphics->textureFile->Finalize(device);
    }
    for (s32 i = 0; i < graphics->programCount; i++) {
        DrawProgram& program = graphics->programs[i];
        if (program.vertexStateMemory != nullptr) {
            program.vertexState.Finalize(device);
            heap->Free(program.vertexStateMemory);
        }
        pce::gfx::DestroyShader(program.shader);
    }
    if (graphics->hasDataPool) {
        graphics->dataPool.Finalize(device);
    }
    for (s32 i = 0; i < graphics->meshCount; i++) {
        if (graphics->meshPools != nullptr) {
            graphics->meshPools[i].Finalize(device);
        }
        heap->Free(graphics->meshes[i].vertices);
        if (graphics->meshes[i].points != nullptr) {
            heap->Free(graphics->meshes[i].points);
        }
    }
    void* blocks[] = {graphics->emitters, graphics->programs, graphics->textureIds, graphics->textureSlots,
                      graphics->meshPools, graphics->meshes, graphics};
    for (void* block : blocks) {
        if (block != nullptr) {
            heap->Free(block);
        }
    }
}

}  // namespace detail

void Resource::RegisterTextureViewToDescriptorPool(RegisterTextureViewSlot callback, void* userData) {
    detail::ResourceGraphics* graphics = static_cast<detail::ResourceFile*>(this)->GetGraphics();
    for (s32 i = 0; graphics != nullptr && callback != nullptr && i < graphics->textureCount; i++) {
        callback(&graphics->textureSlots[i], *graphics->textureFile->GetResTexture(i)->GetTextureView(), userData);
    }
}

void Resource::UnregisterTextureViewFromDescriptorPool(UnregisterTextureViewSlot callback, void* userData) {
    detail::ResourceGraphics* graphics = static_cast<detail::ResourceFile*>(this)->GetGraphics();
    for (s32 i = 0; graphics != nullptr && callback != nullptr && i < graphics->textureCount; i++) {
        if (graphics->textureSlots[i].IsValid()) {
            callback(&graphics->textureSlots[i], *graphics->textureFile->GetResTexture(i)->GetTextureView(), userData);
            graphics->textureSlots[i] = nn::gfx::DescriptorSlot();
        }
    }
}

}  // namespace vfx
}  // namespace nn
