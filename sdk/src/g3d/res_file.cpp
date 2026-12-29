// nn::g3d::ResFile: relocation, and the GPU objects of a model file.

#include "binary_file.h"
#include "layout.h"

namespace nn {
namespace g3d {

using namespace layout;

namespace {

typedef nn::gfx::Device Device;

FileRes& GetFile(ResFile* file) { return As<FileRes>(*file); }

/** The files leave the access flags of their buffers at 0. */
void InitializeBuffer(nn::gfx::Buffer* buffer, Device* device, size_t size, int access, nn::gfx::MemoryPool* pool,
                      ptrdiff_t offset) {
    if (buffer->IsInitialized()) {
        return;
    }
    nn::gfx::BufferInfo info;
    info.SetDefault();
    info.SetSize(size);
    info.SetGpuAccessFlags(access);
    buffer->Initialize(device, info, pool, offset, size);
}

template <class Function>
void ForEachModel(FileRes& file, Function function) {
    for (int i = 0; i < file.modelCount; i++) {
        function(As<ModelRes>(file.models[i]));
    }
}

}  // namespace

ResFile* ResFile::ResCast(void* ptr) {
    return pce::g3d::RelocateBinaryFile(ptr, "FRES") ? static_cast<ResFile*>(ptr) : nullptr;
}

void ResFile::Setup(void* devicePtr) {
    FileRes& file = GetFile(this);
    Device* device = static_cast<Device*>(devicePtr);
    // Files that only have animations or embedded files have no memory for the GPU.
    if (file.memoryPool == nullptr || file.poolInfo == nullptr || file.modelCount == 0) {
        return;
    }
    // The pool covers the vertices and indices, inside the file. Its first word is not 0 once it is made.
    if (file.memoryPool->GetNvnMemoryPool() == nullptr) {
        file.memoryPool->Initialize(device, *file.poolInfo);
    }
    ForEachModel(file, [&](ModelRes& model) {
        for (int i = 0; i < model.vertexCount; i++) {
            VertexRes& vertex = model.vertices[i];
            size_t offset = vertex.memoryPoolOffset;
            for (int j = 0; j < vertex.bufferCount; j++) {
                const size_t size = vertex.bufferInfos[j].GetSize();
                vertex.buffers[j] = &vertex.bufferObjects[j];  // null in the file
                InitializeBuffer(vertex.buffers[j], device, size, nn::gfx::GpuAccess_VertexBuffer, file.memoryPool,
                                 static_cast<ptrdiff_t>(offset));
                offset = AlignUp(offset + size, 8);
            }
        }
        for (int i = 0; i < model.shapeCount; i++) {
            ShapeRes& shape = As<ShapeRes>(model.shapes[i]);
            for (int j = 0; j < shape.meshCount; j++) {
                MeshRes& mesh = shape.meshes[j];
                InitializeBuffer(mesh.indexBuffer, device, mesh.bufferInfo->GetSize(), nn::gfx::GpuAccess_IndexBuffer,
                                 file.memoryPool, mesh.memoryPoolOffset);
            }
        }
        for (int i = 0; i < model.materialCount; i++) {
            MaterialRes& material = As<MaterialRes>(model.materials[i]);
            for (int j = 0; j < material.samplerCount; j++) {
                if (material.samplers[j].ToData()->state == 0) {
                    material.samplers[j].Initialize(device, material.samplerInfos[j]);
                }
            }
        }
    });
}

void ResFile::Cleanup(void* devicePtr) {
    FileRes& file = GetFile(this);
    Device* device = static_cast<Device*>(devicePtr);
    if (file.memoryPool == nullptr || file.modelCount == 0) {
        return;
    }
    ForEachModel(file, [&](ModelRes& model) {
        for (int i = 0; i < model.vertexCount; i++) {
            for (int j = 0; j < model.vertices[i].bufferCount; j++) {
                nn::gfx::Buffer* buffer = &model.vertices[i].bufferObjects[j];
                if (buffer->IsInitialized()) {
                    buffer->Finalize(device);
                }
            }
        }
        for (int i = 0; i < model.shapeCount; i++) {
            ShapeRes& shape = As<ShapeRes>(model.shapes[i]);
            for (int j = 0; j < shape.meshCount; j++) {
                if (shape.meshes[j].indexBuffer->IsInitialized()) {
                    shape.meshes[j].indexBuffer->Finalize(device);
                }
            }
        }
        for (int i = 0; i < model.materialCount; i++) {
            MaterialRes& material = As<MaterialRes>(model.materials[i]);
            for (int j = 0; j < material.samplerCount; j++) {
                if (material.samplers[j].ToData()->state != 0) {
                    material.samplers[j].Finalize(device);
                }
            }
        }
    });
    if (file.memoryPool->GetNvnMemoryPool() != nullptr) {
        file.memoryPool->Finalize(device);
        // What Setup looks at.
        memset(static_cast<void*>(file.memoryPool), 0, sizeof(*file.memoryPool));
    }
}

/** The pool went with Cleanup, which has the device; this forgets where it was. */
void ResFile::ReleaseMemoryPool() {}

void ResFile::BindTexture(TextureBindCallback callback, void* pUserData) {
    FileRes& file = GetFile(this);
    auto bind = [&](const BinString* const* names, const nn::gfx::TextureView** views, nn::gfx::DescriptorSlot* slots,
                    int count) {
        for (int i = 0; i < count; i++) {
            const TextureRef texture = callback(names[i]->chars, pUserData);
            // A name that is not found keeps what an earlier call bound: textures can be in several files.
            if (texture.pTextureView != nullptr) {
                views[i] = texture.pTextureView;
                slots[i] = texture.descriptorSlot;
            }
        }
    };
    ForEachModel(file, [&](ModelRes& model) {
        for (int i = 0; i < model.materialCount; i++) {
            MaterialRes& material = As<MaterialRes>(model.materials[i]);
            bind(material.textureNames, material.textures, material.textureSlots, material.textureCount);
        }
    });
    for (int i = 0; i < m_MaterialAnimCount; i++) {
        MaterialAnimRes& anim = As<MaterialAnimRes>(m_pMaterialAnimArray[i]);
        bind(anim.textureNames, anim.textures, anim.textureSlots, anim.textureCount);
    }
}

void ResFile::ReleaseTexture() {
    FileRes& file = GetFile(this);
    auto release = [](const nn::gfx::TextureView** views, nn::gfx::DescriptorSlot* slots, int count) {
        for (int i = 0; i < count; i++) {
            views[i] = nullptr;
            slots[i] = nn::gfx::DescriptorSlot();
        }
    };
    ForEachModel(file, [&](ModelRes& model) {
        for (int i = 0; i < model.materialCount; i++) {
            MaterialRes& material = As<MaterialRes>(model.materials[i]);
            release(material.textures, material.textureSlots, material.textureCount);
        }
    });
    for (int i = 0; i < m_MaterialAnimCount; i++) {
        MaterialAnimRes& anim = As<MaterialAnimRes>(m_pMaterialAnimArray[i]);
        release(anim.textures, anim.textureSlots, anim.textureCount);
    }
}

namespace {

void DrawMesh(const MeshRes& mesh, nn::gfx::CommandBuffer* commandBuffer, int first, int count, int instanceCount,
              int baseInstance) {
    if (count <= 0) {
        return;
    }
    // The submeshes' indices follow each other.
    const SubMeshRes& begin = mesh.subMeshes[first];
    const SubMeshRes& last = mesh.subMeshes[first + count - 1];
    const u32 indexSize = mesh.indexFormat == nn::gfx::IndexFormat_Uint32 ? 4 : 2;
    const int indexCount = static_cast<int>((last.offset - begin.offset) / indexSize + last.indexCount);
    nn::gfx::GpuAddress address;
    mesh.indexBuffer->GetGpuAddress(&address);
    address.ToData()->value += begin.offset;
    commandBuffer->DrawIndexed(static_cast<nn::gfx::PrimitiveTopology>(mesh.topology),
                               static_cast<nn::gfx::IndexFormat>(mesh.indexFormat), address, indexCount,
                               static_cast<int>(mesh.firstVertex), instanceCount, baseInstance);
}

}  // namespace

// The header's ResMesh stops before the last two bytes of padding, hence no As.
void ResMesh::Draw(nn::gfx::CommandBuffer* commandBuffer, int submeshIndex, int submeshCount, int instanceCount) const {
    DrawMesh(*reinterpret_cast<const MeshRes*>(this), commandBuffer, submeshIndex, submeshCount, instanceCount, 0);
}

void ResMesh::Draw(nn::gfx::CommandBuffer* commandBuffer, int submeshIndex, int submeshCount, int instanceCount,
                   int baseInstance) const {
    DrawMesh(*reinterpret_cast<const MeshRes*>(this), commandBuffer, submeshIndex, submeshCount, instanceCount,
             baseInstance);
}

}  // namespace g3d
}  // namespace nn
