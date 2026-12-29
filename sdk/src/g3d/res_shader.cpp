// nn::g3d's shader archives (.bfsha): relocation, the program for an option key, and its shader.

#include <mutex>

#include "binary_file.h"
#include "layout.h"
#include "pce/gfx.h"

namespace nn {
namespace g3d {

using namespace layout;

ResShaderFile* ResShaderFile::ResCast(void* ptr) {
    if (!pce::g3d::RelocateBinaryFile(ptr, "FSHA")) {
        return nullptr;
    }
    // Each shading model holds a whole shader file with a relocation table of its own.
    ResShaderFile* file = static_cast<ResShaderFile*>(ptr);
    ResShaderArchive* archive = file->m_pShaderArchive;
    for (int i = 0; i < archive->GetShadingModelCount(); i++) {
        ShadingModelRes& model = As<ShadingModelRes>(*archive->GetShadingModel(i));
        if (model.shaderFile != nullptr && !pce::g3d::RelocateBinaryFile(model.shaderFile, "BNSH")) {
            return nullptr;
        }
    }
    return file;
}

/** The shaders are made one by one as the game picks them (ResShaderProgram::Update); there are over 27000. */
void ResShaderArchive::Setup(nn::gfx::Device*, void*, ptrdiff_t) {}

void ResShaderOption::WriteStaticKey(int* key, int choiceIndex) const {
    const ShaderOptionRes& option = As<const ShaderOptionRes>(*this);
    int& word = key[option.keyIndex];
    word = static_cast<int>((static_cast<u32>(word) & ~option.mask) |
                            ((static_cast<u32>(choiceIndex) << option.shift) & option.mask));
}

int ResShadingModel::FindProgramIndex(const int* key) const {
    const ShadingModelRes& model = As<const ShadingModelRes>(*this);
    const int length = model.staticKeyLength + model.dynamicKeyLength;
    int low = 0;
    int high = model.programCount;
    while (low < high) {
        const int middle = (low + high) / 2;
        const u32* entry = model.keyTable + static_cast<size_t>(middle) * length;
        int word = 0;
        while (word < length && entry[word] == static_cast<u32>(key[word])) {
            word++;
        }
        if (word == length) {
            return middle;
        }
        if (entry[word] < static_cast<u32>(key[word])) {
            low = middle + 1;
        } else {
            high = middle;
        }
    }
    return -1;
}

void ResShaderProgram::Update(nn::gfx::Device*) {
    ShaderVariationRes* variation = As<ShaderProgramRes>(*this).variation;
    // Programs can share a variation, and so its shader.
    void** object = variation->binary->object;
    if (__atomic_load_n(object, __ATOMIC_ACQUIRE) != nullptr) {
        return;
    }
    static std::mutex s_Mutex;
    std::lock_guard<std::mutex> lock(s_Mutex);
    if (*object == nullptr) {
        __atomic_store_n(object, pce::gfx::CreateShaderFromVariation(variation), __ATOMIC_RELEASE);
    }
}

const void* ResShaderProgram::GetShader() const { return *As<const ShaderProgramRes>(*this).variation->binary->object; }

void ResShaderProgram::Load(nn::gfx::CommandBuffer* commandBuffer) const {
    // All graphics stages, also those the program does not have; the game sets the tessellation stages of another
    // program after this, and takes them off again. A compute program leaves the graphics ones alone.
    const int compute = 1 << nn::gfx::ShaderStage_Compute;
    const bool isCompute = As<const ShaderProgramRes>(*this).variation->binary->stages[nn::gfx::ShaderStage_Compute] != nullptr;
    commandBuffer->SetShader(static_cast<const nn::gfx::TShader<nn::gfx::DefaultApi>*>(GetShader()),
                             isCompute ? compute : compute - 1);
}

void ShaderUtility::BindShaderParam(ResMaterial* resMaterial, const ResShadingModel* shadingModel) {
    MaterialRes& material = As<MaterialRes>(*resMaterial);
    const ShadingModelRes& model = As<const ShadingModelRes>(*shadingModel);
    const UniformBlockRes* block = nullptr;
    for (int i = 0; i < model.uniformBlockCount; i++) {
        if (model.uniformBlocks[i].type == UniformBlockType_Material) {
            block = &model.uniformBlocks[i];
            break;
        }
    }
    material.blockSize = block != nullptr ? block->size : 0;
    for (int i = 0; i < material.paramCount; i++) {
        ShaderParamRes& param = material.params[i];
        const int index = block != nullptr ? FindIndex(block->varDic, param.name) : -1;
        param.offset = index >= 0 ? static_cast<s32>(block->vars[index].offset) - 1 : -1;
    }
}

}  // namespace g3d
}  // namespace nn
