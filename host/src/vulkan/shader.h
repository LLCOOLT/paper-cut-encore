#pragma once
// Shader programs: the game's compiled code, its translation to SPIR-V (made elsewhere; see SetShaderSource in
// pce/gfx.h) and what the translation binds.

#include <atomic>
#include <memory>
#include <unordered_map>
#include <vector>

#include "device.h"
#include "ref.h"

namespace pce {
namespace vk {

// The stages in the order of nn::gfx::ShaderStage.
enum Stage { STAGE_VERTEX, STAGE_HULL, STAGE_DOMAIN, STAGE_GEOMETRY, STAGE_PIXEL, STAGE_COMPUTE, STAGE_COUNT };

VkShaderStageFlagBits StageFlag(int stage);

/** A program of the game as its file has it. */
class ShaderProgram : public RefCounted {
public:
    struct Code {
        const uint8_t* code = nullptr;
        size_t codeSize = 0;
        const uint8_t* control = nullptr;
        size_t controlSize = 0;
        /** A hash of the code (0: no code), worked out at the first call. */
        uint64_t Hash() const;

    private:
        mutable std::atomic<uint64_t> m_Hash{0};
    };
    Code stages[STAGE_COUNT];
};

enum class BindingKind : uint8_t { Uniform, Storage, Texture, Image, TextureTable, SamplerTable, UniformAsStorage, ImageAsTexture };

/** One resource that a module uses, and the game's slot it stands for. */
struct ShaderBinding {
    uint8_t set;
    uint8_t stage;
    BindingKind kind;
    uint8_t slot;
    uint32_t binding;
    uint32_t count;
    VkDescriptorType type;
    VkImageViewType viewType;  // of textures and images
    bool isWritten;
};

/** Where the small tables go (tables.cpp): after the places of the images in their set. */
static const int SMALL_TABLE_SET = 3;
static const uint32_t SMALL_TEXTURES_BINDING = 40, SMALL_SAMPLERS_BINDING = 42;  // 40: flat pictures, 41: cubes

struct ShaderModule {
    uint64_t id;  // different for each module
    uint64_t code = 0;  // the hash of the game's own code, for the log
    int stage;
    VkShaderModule module;
    std::vector<ShaderBinding> bindings;
    uint32_t inputs;   // locations that are read
    uint32_t outputs;  // locations that are written
    uint32_t integerInputs;  // of the inputs, those that are unsigned or signed integers
};

/** The modules of the stages of a draw. */
class ShaderLibrary {
public:
    /**
     * The module for `stage` of a pipeline whose stages have the code `stages`; null when there is no translation
     * (it is logged once).
     */
    const ShaderModule* Find(const ShaderProgram::Code* const (&stages)[STAGE_COUNT], int stage);
    /** A module from SPIR-V. Null when it cannot be read. */
    std::unique_ptr<ShaderModule> Make(int stage, std::vector<uint32_t> spirv);
    void Destroy();

private:
    std::unordered_map<uint64_t, std::unique_ptr<ShaderModule>> m_Modules;
    uint64_t m_NextId = 1;
};

}  // namespace vk
}  // namespace pce
