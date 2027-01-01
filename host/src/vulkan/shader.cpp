#include "shader.h"

#include <string.h>

#include <algorithm>

#include "pce/gfx.h"
#include "renderer.h"

namespace pce {
namespace vk {

VkShaderStageFlagBits StageFlag(int stage) {
    const VkShaderStageFlagBits flags[STAGE_COUNT] = {
        VK_SHADER_STAGE_VERTEX_BIT,   VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT, VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT,
        VK_SHADER_STAGE_GEOMETRY_BIT, VK_SHADER_STAGE_FRAGMENT_BIT,             VK_SHADER_STAGE_COMPUTE_BIT};
    return flags[stage];
}

uint64_t ShaderProgram::Code::Hash() const {
    if (code == nullptr) {
        return 0;
    }
    uint64_t h = m_Hash.load(std::memory_order_relaxed);
    if (h == 0) {
        h = gfx::HashShaderCode(code, codeSize);
        m_Hash.store(h, std::memory_order_relaxed);
    }
    return h;
}

// The sets and strides of tools/shaders (Mapping in tools/shaders/tool/Translation.cs).
static const int UNIFORM_SET = 0, STORAGE_SET = 1, TEXTURE_SET = 2, IMAGE_SET = 3, TEXTURE_TABLE_SET = 4, SAMPLER_TABLE_SET = 5;
static const uint32_t STRIDES[4] = {16, 16, 32, 8};

namespace {

/** The parts of a SPIR-V module that say what it binds. */
struct Reflection {
    struct Type {
        uint32_t op = 0;
        uint32_t words[8] = {};
        uint32_t count = 0;
    };
    struct Variable {
        uint32_t id, type, storage;
    };
    std::vector<Type> types;  // by id
    std::vector<uint32_t> set, binding, location;
    std::vector<bool> isBuiltIn, isReadOnly;
    std::vector<bool> isBufferBlock;  // structs that are storage buffers in the way of SPIR-V 1.0
    std::vector<Variable> variables;

    bool Read(const std::vector<uint32_t>& code) {
        if (code.size() < 5 || code[0] != 0x07230203 || code[3] > (1u << 22)) {
            return false;
        }
        const uint32_t bound = code[3];
        types.resize(bound);
        set.assign(bound, ~0u);
        binding.assign(bound, ~0u);
        location.assign(bound, ~0u);
        isBuiltIn.assign(bound, false);
        isReadOnly.assign(bound, false);
        isBufferBlock.assign(bound, false);
        for (size_t at = 5; at < code.size();) {
            const uint32_t op = code[at] & 0xffff, words = code[at] >> 16;
            if (words == 0 || at + words > code.size()) {
                return false;
            }
            const uint32_t* w = &code[at];
            if (op == 71 && w[1] < bound) {  // OpDecorate
                switch (w[2]) {
                case 34: set[w[1]] = w[3]; break;
                case 33: binding[w[1]] = w[3]; break;
                case 30: location[w[1]] = w[3]; break;
                case 3: isBufferBlock[w[1]] = true; break;
                case 11: isBuiltIn[w[1]] = true; break;
                case 24: isReadOnly[w[1]] = true; break;
                }
            } else if (op >= 19 && op <= 32 && w[1] < bound) {  // the types
                Type& type = types[w[1]];
                type.op = op;
                type.count = words - 2;  // of a struct: its members
                memcpy(type.words, w + 2, std::min(words - 2, 8u) * 4);
            } else if (op == 43 && w[2] < bound) {  // OpConstant, for the lengths of arrays
                types[w[2]].op = op;
                types[w[2]].words[0] = w[3];
            } else if (op == 59 && w[2] < bound) {  // OpVariable
                variables.push_back({w[2], w[1], w[3]});
            }
            at += words;
        }
        return true;
    }
};

/**
 * Takes the clip and cull distances off the end of the gl_PerVertex blocks when the code does not touch them: the
 * translator always declares 8 and 1 of them, which is more than graphics cards allow together.
 */
void DropUnusedDistances(std::vector<uint32_t>& code, const Reflection& reflection) {
    enum { MEMBER_NAME = 6, TYPE_ARRAY = 28, TYPE_STRUCT = 30, TYPE_POINTER = 32, CONSTANT = 43, ACCESS_CHAIN = 65,
           IN_BOUNDS_ACCESS_CHAIN = 66, MEMBER_DECORATE = 72 };
    enum { BUILT_IN = 11, CLIP_DISTANCE = 3, CULL_DISTANCE = 4 };
    const std::vector<Reflection::Type>& types = reflection.types;
    // For each struct, how many of its members stay.
    std::unordered_map<uint32_t, uint32_t> kept;
    std::unordered_map<uint32_t, uint32_t> distances;  // bits of the members that are distances
    auto each = [&](auto use) {
        for (size_t at = 5; at < code.size(); at += code[at] >> 16) {
            use(code[at] & 0xffff, code[at] >> 16, &code[at]);
        }
    };
    each([&](uint32_t op, uint32_t words, const uint32_t* w) {
        if (op == MEMBER_DECORATE && words == 5 && w[3] == BUILT_IN && (w[4] == CLIP_DISTANCE || w[4] == CULL_DISTANCE) && w[2] < 32) {
            distances[w[1]] |= 1u << w[2];
        }
    });
    if (distances.empty()) {
        return;
    }
    std::unordered_map<uint32_t, uint32_t> variables;  // the struct a variable is of, or is an array of
    std::unordered_map<uint32_t, bool> isArray;
    for (const Reflection::Variable& variable : reflection.variables) {
        uint32_t type = types[variable.type].words[1];
        const bool array = types[type].op == TYPE_ARRAY;
        type = array ? types[type].words[0] : type;
        if (distances.count(type) != 0) {
            variables[variable.id] = type;
            isArray[variable.id] = array;
        }
    }
    each([&](uint32_t op, uint32_t words, const uint32_t* w) {
        if ((op != ACCESS_CHAIN && op != IN_BOUNDS_ACCESS_CHAIN) || variables.count(w[3]) == 0) {
            return;
        }
        const uint32_t index = 4 + isArray[w[3]];
        uint32_t& bits = distances[variables[w[3]]];
        if (index < words && types[w[index]].op == CONSTANT) {
            bits &= ~(1u << (types[w[index]].words[0] & 31));
        } else {
            bits = 0;
        }
    });
    for (const auto& entry : distances) {
        uint32_t count = types[entry.first].count;
        while (count > 1 && (entry.second >> (count - 1) & 1) != 0) {
            count--;
        }
        kept[entry.first] = count;
    }
    std::vector<uint32_t> out(code.begin(), code.begin() + 5);
    each([&](uint32_t op, uint32_t words, const uint32_t* w) {
        auto entry = op == MEMBER_NAME || op == MEMBER_DECORATE || op == TYPE_STRUCT ? kept.find(w[1]) : kept.end();
        if (entry != kept.end() && op != TYPE_STRUCT && w[2] >= entry->second) {
            return;
        }
        const size_t start = out.size();
        const uint32_t length = entry != kept.end() && op == TYPE_STRUCT ? 2 + entry->second : words;
        out.insert(out.end(), w, w + length);
        out[start] = length << 16 | op;
    });
    code.swap(out);
}

/**
 * Puts a shader's tables for textures by handle (sets 4 and 5) into set SMALL_TABLE_SET with the lengths given: the length
 * of the arrays, and the highest index, which the translator holds each index to. False when that is not to be found.
 */
bool UseSmallTables(std::vector<uint32_t>& code, uint32_t textures, uint32_t samplers, bool keepsNonUniform) {
    enum { EXTENSION_INSTRUCTION = 12, CAPABILITY = 17, TYPE_ARRAY = 28, TYPE_POINTER = 32, CONSTANT = 43, VARIABLE = 59, LOAD = 61, STORE = 62,
           ACCESS_CHAIN = 65, IN_BOUNDS_ACCESS_CHAIN = 66, DECORATE = 71, BITCAST = 124 };
    enum { BINDING = 33, DESCRIPTOR_SET = 34, NON_UNIFORM = 5300, UNSIGNED_MIN = 38, DYNAMIC_INDEXING = 29, SHADER_NON_UNIFORM = 5301,
           SAMPLED_IMAGE_NON_UNIFORM = 5307 };
    if (code.size() < 5 || code[0] != 0x07230203) {
        return false;
    }
    auto each = [&](auto use) {
        for (size_t at = 5; at < code.size() && code[at] >> 16 != 0 && at + (code[at] >> 16) <= code.size(); at += code[at] >> 16) {
            use(code[at] & 0xffff, code[at] >> 16, &code[at]);
        }
    };
    std::unordered_map<uint32_t, bool> isSampler;  // the tables, by variable
    each([&](uint32_t op, uint32_t words, const uint32_t* w) {
        if (op == DECORATE && words == 4 && w[2] == DESCRIPTOR_SET && w[3] >= 4) {
            isSampler[w[1]] = w[3] == 5;
        }
    });
    if (isSampler.empty()) {
        return true;
    }
    struct Constant {
        uint32_t type, value;
    };
    std::unordered_map<uint32_t, Constant> constants;
    std::unordered_map<uint32_t, uint32_t> pointers, sources;    // what a pointer's type points to; what a value is a copy of
    std::unordered_map<uint32_t, std::vector<uint32_t>> stores;  // the values that are put into a variable
    std::unordered_map<uint32_t, uint32_t> minima;               // results of UMin with a constant: that constant
    std::unordered_map<uint32_t, bool> arrays;                   // types of the tables: whether of samplers
    std::vector<std::pair<uint32_t, bool>> indices;
    bool fits = true;
    each([&](uint32_t op, uint32_t words, const uint32_t* w) {
        switch (op) {
        case CONSTANT: constants[w[2]] = {w[1], w[3]}; break;
        case TYPE_POINTER: pointers[w[1]] = w[3]; break;
        case VARIABLE:
            if (isSampler.count(w[2]) != 0) {
                arrays[pointers[w[1]]] = isSampler[w[2]];
            }
            break;
        case LOAD:
        case BITCAST: sources[w[2]] = w[3]; break;
        case STORE: stores[w[1]].push_back(w[2]); break;
        case EXTENSION_INSTRUCTION:
            if (words == 7 && w[4] == UNSIGNED_MIN && constants.count(w[6]) != 0) {
                minima[w[2]] = w[6];
            }
            break;
        case ACCESS_CHAIN:
        case IN_BOUNDS_ACCESS_CHAIN:
            if (isSampler.count(w[3]) != 0) {
                indices.push_back({w[4], isSampler[w[3]]});
            }
            break;
        case DECORATE:
            fits = fits && !(words == 4 && w[2] == BINDING && isSampler.count(w[1]) != 0 && w[3] > 1);
            break;
        }
    });
    // Each index back to the UMin that it comes from.
    std::unordered_map<uint32_t, bool> held;
    for (const auto& index : indices) {
        uint32_t id = index.first;
        for (int step = 0; step < 16 && minima.count(id) == 0; step++) {
            const auto stored = stores.find(id);
            if (stored != stores.end() && stored->second.size() == 1) {
                id = stored->second[0];
            } else if (sources.count(id) != 0) {
                id = sources[id];
            } else {
                break;
            }
        }
        const auto known = held.find(id);
        fits = fits && minima.count(id) != 0 && (known == held.end() || known->second == index.second);
        held[id] = index.second;
    }
    if (!fits) {
        return false;
    }
    // The new numbers: lengths and highest indices, as constants of the type that the old ones have, right after it.
    std::unordered_map<uint64_t, uint32_t> made;  // by type and value
    uint32_t bound = code[3];
    auto number = [&](uint32_t old, uint32_t value) {
        uint32_t& id = made[static_cast<uint64_t>(constants[old].type) << 32 | value];
        id = id != 0 ? id : bound++;
        return id;
    };
    std::unordered_map<uint32_t, uint32_t> lengths, highest;
    each([&](uint32_t op, uint32_t, const uint32_t* w) {
        if (op == TYPE_ARRAY && arrays.count(w[1]) != 0) {
            lengths[w[1]] = number(w[3], arrays[w[1]] ? samplers : textures);
        }
    });
    for (const auto& entry : held) {
        highest[entry.first] = number(minima[entry.first], (entry.second ? samplers : textures) - 1);
    }
    std::vector<uint32_t> out(code.begin(), code.begin() + 5);
    out[3] = bound;
    bool hasDynamic = false;
    each([&](uint32_t op, uint32_t words, const uint32_t* w) {
        if (op == CAPABILITY) {
            hasDynamic = hasDynamic || w[1] == DYNAMIC_INDEXING;
            if (!keepsNonUniform && (w[1] == SHADER_NON_UNIFORM || w[1] == SAMPLED_IMAGE_NON_UNIFORM)) {
                return;
            }
        } else if (!hasDynamic) {
            out.insert(out.end(), {2u << 16 | CAPABILITY, DYNAMIC_INDEXING});
            hasDynamic = true;
        }
        if (op == DECORATE && !keepsNonUniform && w[2] == NON_UNIFORM) {
            return;
        }
        const size_t start = out.size();
        out.insert(out.end(), w, w + words);
        if (op == DECORATE && words == 4 && isSampler.count(w[1]) != 0) {
            if (w[2] == DESCRIPTOR_SET) {
                out[start + 3] = SMALL_TABLE_SET;
            } else if (w[2] == BINDING) {
                out[start + 3] = isSampler[w[1]] ? SMALL_SAMPLERS_BINDING : SMALL_TEXTURES_BINDING + w[3];
            }
        } else if (op == TYPE_ARRAY && lengths.count(w[1]) != 0) {
            out[start + 3] = lengths[w[1]];
        } else if (op == EXTENSION_INSTRUCTION && words == 7 && highest.count(w[2]) != 0) {
            out[start + 6] = highest[w[2]];
        } else if (op == 21) {  // OpTypeInt
            for (const auto& constant : made) {
                if (constant.first >> 32 == w[1]) {
                    out.insert(out.end(), {4u << 16 | CONSTANT, w[1], constant.second, static_cast<uint32_t>(constant.first)});
                }
            }
        }
    });
    code.swap(out);
    return true;
}

VkImageViewType ViewTypeOf(const Reflection::Type& image) {
    // Sampled type, dimension, depth, arrayed, multisampled, sampled, format.
    const bool arrayed = image.words[3] != 0;
    switch (image.words[1]) {
    case 0: return arrayed ? VK_IMAGE_VIEW_TYPE_1D_ARRAY : VK_IMAGE_VIEW_TYPE_1D;
    case 2: return VK_IMAGE_VIEW_TYPE_3D;
    case 3: return arrayed ? VK_IMAGE_VIEW_TYPE_CUBE_ARRAY : VK_IMAGE_VIEW_TYPE_CUBE;
    default: return arrayed ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D;
    }
}

}  // namespace

std::unique_ptr<ShaderModule> ShaderLibrary::Make(int stage, std::vector<uint32_t> spirv) {
    const Device& device = Renderer::Get().device;
    if (device.hasSmallTables && !UseSmallTables(spirv, device.smallTextures, device.smallSamplers, device.hasNonUniformTextures)) {
        Log("A shader's textures by handle can't be put into the small tables");
        return nullptr;
    }
    Reflection reflection;
    if (!reflection.Read(spirv)) {
        return nullptr;
    }
    DropUnusedDistances(spirv, reflection);
    std::unique_ptr<ShaderModule> module(new ShaderModule());
    module->id = m_NextId++;
    module->stage = stage;
    enum { UNIFORM_CONSTANT = 0, INPUT = 1, UNIFORM = 2, OUTPUT = 3, STORAGE_BUFFER = 12 };
    enum { TYPE_INT = 21, TYPE_VECTOR = 23, TYPE_IMAGE = 25, TYPE_SAMPLER = 26, TYPE_SAMPLED_IMAGE = 27, TYPE_ARRAY = 28, TYPE_RUNTIME_ARRAY = 29, TYPE_POINTER = 32 };
    for (const Reflection::Variable& variable : reflection.variables) {
        if (variable.storage == INPUT || variable.storage == OUTPUT) {
            uint32_t location = reflection.location[variable.id];
            if (location < 32) {
                (variable.storage == INPUT ? module->inputs : module->outputs) |= 1u << location;
                const Reflection::Type* type = &reflection.types[variable.type];
                while (type->op == TYPE_POINTER || type->op == TYPE_VECTOR) {
                    type = &reflection.types[type->words[type->op == TYPE_POINTER ? 1 : 0]];
                }
                if (variable.storage == INPUT && type->op == TYPE_INT) {
                    module->integerInputs |= 1u << location;
                }
            }
            continue;
        }
        if (reflection.binding[variable.id] == ~0u ||
            (variable.storage != UNIFORM_CONSTANT && variable.storage != UNIFORM && variable.storage != STORAGE_BUFFER)) {
            continue;
        }
        ShaderBinding b = {};
        b.set = static_cast<uint8_t>(reflection.set[variable.id]);
        b.binding = reflection.binding[variable.id];
        b.stage = static_cast<uint8_t>(stage);
        b.count = 1;
        b.isWritten = !reflection.isReadOnly[variable.id];
        const Reflection::Type* type = &reflection.types[variable.type];
        if (type->op == TYPE_POINTER) {
            type = &reflection.types[type->words[1]];
        }
        if (type->op == TYPE_ARRAY) {
            b.count = reflection.types[type->words[1]].words[0];
            type = &reflection.types[type->words[0]];
        } else if (type->op == TYPE_RUNTIME_ARRAY) {
            b.count = 0;
            type = &reflection.types[type->words[0]];
        }
        const bool isBufferBlock = reflection.isBufferBlock[type - reflection.types.data()];
        if (variable.storage == UNIFORM && !isBufferBlock) {
            b.type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        } else if (variable.storage == STORAGE_BUFFER || isBufferBlock) {
            b.type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        } else if (type->op == TYPE_SAMPLED_IMAGE) {
            b.type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            b.viewType = ViewTypeOf(reflection.types[type->words[0]]);
        } else if (type->op == TYPE_SAMPLER) {
            b.type = VK_DESCRIPTOR_TYPE_SAMPLER;
        } else if (type->op == TYPE_IMAGE) {
            b.type = type->words[5] == 2 ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
            b.viewType = ViewTypeOf(*type);
        }
        switch (b.set) {
        case UNIFORM_SET: b.kind = BindingKind::Uniform; break;
        case STORAGE_SET: b.kind = BindingKind::Storage; break;
        case TEXTURE_SET: b.kind = BindingKind::Texture; break;
        case IMAGE_SET: b.kind = BindingKind::Image; break;
        case TEXTURE_TABLE_SET: b.kind = BindingKind::TextureTable; break;
        case SAMPLER_TABLE_SET: b.kind = BindingKind::SamplerTable; break;
        default: return nullptr;
        }
        if (b.set == SMALL_TABLE_SET && b.binding >= SMALL_TEXTURES_BINDING) {
            b.kind = b.binding == SMALL_SAMPLERS_BINDING ? BindingKind::SamplerTable : BindingKind::TextureTable;
        }
        b.slot = b.set < 4 ? static_cast<uint8_t>(b.binding % STRIDES[b.set]) : 0;
        if (stage == STAGE_COMPUTE && b.binding >= STRIDES[b.set & 3]) {
            // Compute programs reach some slots in two ways: a storage image also as a texture (its size), and
            // uniform buffers from slot 5 on as storage.
            if (b.set == TEXTURE_SET) {
                b.kind = BindingKind::ImageAsTexture;
            } else if (b.set == STORAGE_SET) {
                b.kind = BindingKind::UniformAsStorage;
            }
        }
        module->bindings.push_back(b);
    }
    VkShaderModuleCreateInfo info = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    info.codeSize = spirv.size() * 4;
    info.pCode = spirv.data();
    if (vkCreateShaderModule(Renderer::Get().device.device, &info, nullptr, &module->module) != VK_SUCCESS) {
        return nullptr;
    }
    return module;
}

const ShaderModule* ShaderLibrary::Find(const ShaderProgram::Code* const (&stages)[STAGE_COUNT], int stage) {
    const ShaderProgram::Code& code = *stages[stage];
    // What a vertex or domain shader has to write depends on the pixel shader.
    const ShaderProgram::Code* next = stage != STAGE_PIXEL && stage != STAGE_COMPUTE ? stages[STAGE_PIXEL] : nullptr;
    const uint64_t key = (code.Hash() + stage) * 0x9e3779b97f4a7c15ull ^ (next != nullptr ? next->Hash() : 0);
    auto it = m_Modules.find(key);
    if (it != m_Modules.end()) {
        return it->second.get();
    }
    std::unique_ptr<ShaderModule> module;
    gfx::ShaderRequest request;
    request.stage = stage;
    for (int i = 0; i < STAGE_COUNT; i++) {
        if (stages[i] != nullptr) {
            const ShaderProgram::Code& c = *stages[i];
            request.stages[i].code = c.code;
            request.stages[i].codeSize = c.codeSize;
            request.stages[i].control = c.control;
            request.stages[i].controlSize = c.controlSize;
        }
    }
    std::vector<uint32_t> spirv;
    Renderer& renderer = Renderer::Get();
    if (!renderer.shaderSource || !renderer.shaderSource(request, &spirv)) {
        Log("No translation of the %s shader with hash %016llx",
            stage == STAGE_VERTEX ? "vertex" : stage == STAGE_PIXEL ? "pixel" : stage == STAGE_COMPUTE ? "compute" : "tessellation or geometry",
            static_cast<unsigned long long>(code.Hash()));
    } else if (!(module = Make(stage, std::move(spirv)))) {
        Log("The translation of shader %016llx cannot be used", static_cast<unsigned long long>(code.Hash()));
    }
    if (module != nullptr) {
        module->code = code.Hash();
    }
    return (m_Modules[key] = std::move(module)).get();
}

void ShaderLibrary::Destroy() {
    Device& device = Renderer::Get().device;
    for (auto& entry : m_Modules) {
        if (entry.second) {
            vkDestroyShaderModule(device.device, entry.second->module, nullptr);
        }
    }
    m_Modules.clear();
}

}  // namespace vk
}  // namespace pce
