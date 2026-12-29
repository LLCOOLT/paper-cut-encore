// fs::ResFile: a model archive (.bfres). Its setup registers the archive with the graphics code and
// loads the ELF modules among its external files, by name.

#include <string.h>

#include "fs/elf_file.h"
#include "fs/gfx_file.h"
#include "gfx/anim/anim_set.h"
#include "gfx/manager.h"
#include "gfx/util/texture.h"
#include "mem/manager.h"
#include "nn/g3d/g3d_ResFile.h"
#if ENCORE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "encore/models.h"
#include "gfx/models/default_obj.h"
#include "gfx/scene_obj.h"
#endif

namespace fs {

#if ENCORE
namespace {

/** For tests: names every model that is still in a scene and made of the file at `data`. */
void TellUsers(const char* name, const void* data, size_t size) {
    const char* const begin = static_cast<const char*>(data);
    for (const auto& entry : gfx::g_Manager->m_Renderer->m_Entries) {
        const auto* const scene = dynamic_cast<const gfx::SceneObj*>(entry.m_Obj.get());
        if (scene == nullptr) {
            continue;
        }
        for (const gfx::ModelObj* model : scene->m_Models) {
            const auto* const obj = dynamic_cast<const gfx::models::DefaultObj*>(model);
            const char* const res = obj != nullptr ? reinterpret_cast<const char*>(obj->m_G3dModel.GetResource()) : nullptr;
            if (res >= begin && res < begin + size) {
                fprintf(stderr, "[spoil] STILL USED: file %s by model %s in %s, hidden %d\n", name, obj->m_Name, scene->m_Name,
                        static_cast<int>(obj->isHidden()));
            }
        }
    }
}

}  // namespace
#endif

/** A model file called `name` that has not been read. */
ResFile::ResFile(Manager* manager, const char* name, nn::MemoryResource* memory)
    : GfxFile(manager, name, memory), m_Blocks(nullptr), m_AnimTable(nullptr) {}

/** Gives what the graphics library made for the file back. */
ResFile::~ResFile() {
    if (getData() != nullptr) {
        if (isFlag(FLAG_REGISTERED)) {
            gfx::util::FinalizeResFileTextures(nn::g3d::ResFile::ResCast(getData()));
            nn::g3d::ResFile::ResCast(getData())->ReleaseTexture();
            nn::g3d::ResFile::ResCast(getData())->Cleanup(gfx::g_Manager->getDevice());
            nn::g3d::ResFile::ResCast(getData())->ReleaseMemoryPool();
            offFlag(FLAG_REGISTERED);
            for (std::map<std::string, void*>::iterator it = m_EmbeddedFiles.begin(); it != m_EmbeddedFiles.end();
                 ++it) {
                if (it->second != nullptr) {
                    mem::g_Manager->GetAllocator(0)->Free(it->second);
                }
            }
            m_EmbeddedFiles.clear();
        }
        if (auto* blocks = m_Blocks) {
            if (blocks->m_Blocks != nullptr) {
                for (s32 i = 0; i < blocks->m_Count; i++) {
                    if (blocks->m_Blocks[i] != nullptr) {
                        mem::g_Manager->GetAllocator(0)->Free(blocks->m_Blocks[i]);
                    }
                }
            }
            if (blocks->m_Blocks != nullptr) {
                mem::g_Manager->GetAllocator(0)->Free(blocks->m_Blocks);
            }
            mem::g_Manager->GetAllocator(0)->Free(blocks);
        }
        if (m_AnimTable != nullptr) {
            delete m_AnimTable;
        }
    }
#if ENCORE
    // For tests: whoever still uses the file afterwards stops the program, as it can on a phone.
    static const bool s_Spoils = getenv("PCE_SPOIL_MODELS") != nullptr;
    if (s_Spoils && getData() != nullptr) {
        fprintf(stderr, "[spoil] file %s\n", getName());
        TellUsers(getName(), getData(), getSize());
        memset(const_cast<void*>(static_cast<const void*>(getData())), 0x5A, getSize());
    }
#endif
}

/** Prepares the models and textures for the GPU, and loads the data modules (ELF) embedded in the file. */
void ResFile::_setupTask() {
    if (getData() != nullptr && !isFlag(FLAG_DISCARD)) {
        if (!isFlag(FLAG_REGISTERED)) {
#if ENCORE
            pce_ChangeModel(getData());
#endif
            nn::g3d::ResFile::ResCast(getData())->Setup(gfx::g_Manager->getDevice());
            gfx::util::InitializeResFileTextures(nn::g3d::ResFile::ResCast(getData()));
            onFlag(FLAG_REGISTERED);
        }
        u16 count = nn::g3d::ResFile::ResCast(getData())->GetExternalFileCount();
        for (s32 i = 0; i < count; i++) {
            nn::g3d::ResExternalFile* ext = nn::g3d::ResFile::ResCast(getData())->GetExternalFile(i);
            const u8* magic = static_cast<const u8*>(ext->pData);
            if (magic[0] == 0x7f && magic[1] == 'E' && magic[2] == 'L' && magic[3] == 'F') {
                const char* text = nn::g3d::ResFile::ResCast(getData())->GetExternalFileName(i);
                u8* image = static_cast<u8*>(ext->pData);
                Elf* elf = new Elf();
                elf->load(image);
                m_EmbeddedFiles[std::string(text)] = elf;
            }
        }
        if (m_AnimTable == nullptr) {
            m_AnimTable = new gfx::AnimTable(this, nullptr);
        }
        if (m_Blocks == nullptr) {
            BlockTable* table = new BlockTable;
            table->m_File = this;
            table->m_Count = 0;
            table->m_Blocks = nullptr;
            table->m_Count = nn::g3d::ResFile::ResCast(getData())->GetModelCount();
            if (table->m_Count != 0) {
                table->m_Blocks = new void*[table->m_Count];
                for (s32 i = 0; i < table->m_Count; i++) {
                    table->m_Blocks[i] = nullptr;
                }
            }
            m_Blocks = table;
        }
    }
    onFlag(FLAG_READY);
}

}  // namespace fs
