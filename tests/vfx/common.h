#pragma once
// What the tests of the effect library share: a heap that watches itself, and the effect files.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <map>
#include <string>
#include <vector>

#include "nn/vfx/vfx_Emitter.h"
#include "nn/vfx/vfx_Heap.h"
#include "nn/vfx/vfx_System.h"

// windows.h cannot follow SIMDe's arm_neon.h.
extern "C" __declspec(dllimport) void* __stdcall VirtualAlloc(void* address, size_t size, unsigned long type, unsigned long protect);
extern "C" __declspec(dllimport) int __stdcall VirtualFree(void* address, size_t size, unsigned long type);

extern int g_Failures;
#define CHECK(condition, ...)                               \
    do {                                                    \
        if (!(condition)) {                                 \
            g_Failures++;                                   \
            printf("  FAILED %s:%d: ", __FILE__, __LINE__); \
            printf(__VA_ARGS__);                            \
            printf("\n");                                   \
        }                                                   \
    } while (0)

/** Fills new memory with `fill`, checks the bytes behind each block, and can run out. */
class TestHeap : public nn::vfx::Heap {
public:
    explicit TestHeap(int fill = 0xcd) : m_Fill(fill) {}
    void* Alloc(size_t size, size_t alignment) override {
        if (failsAfter >= 0 && allocations >= failsAfter) {
            return nullptr;
        }
        allocations++;
        alignment = alignment < 16 ? 16 : alignment;
        unsigned char* block = static_cast<unsigned char*>(_aligned_malloc(size + 16, alignment));
        memset(block, m_Fill, size);
        memset(block + size, 0xa5, 16);
        blocks[block] = size;
        used += size;
        most = used > most ? used : most;
        return block;
    }
    void Free(void* ptr) override {
        if (ptr == nullptr) {
            return;
        }
        auto it = blocks.find(ptr);
        CHECK(it != blocks.end(), "freed a block that is not one");
        if (it == blocks.end()) {
            return;
        }
        for (int i = 0; i < 16; i++) {
            if (static_cast<unsigned char*>(ptr)[it->second + i] != 0xa5) {
                CHECK(false, "written behind a block of %zu bytes", it->second);
                break;
            }
        }
        memset(ptr, 0xdd, it->second);
        used -= it->second;
        blocks.erase(it);
        _aligned_free(ptr);
    }

    std::map<void*, size_t> blocks;
    size_t used = 0, most = 0;
    int allocations = 0, failsAfter = -1;

private:
    int m_Fill;
};

/** A file whose last byte is the last one of its pages: reading on ends the program. */
class GuardedFile {
public:
    explicit GuardedFile(const std::vector<unsigned char>& bytes) {
        const size_t pages = (bytes.size() + 4095) / 4096;
        m_Base = static_cast<unsigned char*>(VirtualAlloc(nullptr, (pages + 1) * 4096, 0x2000 /* reserve */, 1 /* no access */));
        VirtualAlloc(m_Base, pages * 4096, 0x1000 /* commit */, 4 /* read, write */);
        data = m_Base + pages * 4096 - bytes.size();
        memcpy(data, bytes.data(), bytes.size());
    }
    ~GuardedFile() { VirtualFree(m_Base, 0, 0x8000 /* release */); }
    unsigned char* data;

private:
    unsigned char* m_Base;
};

inline const std::vector<std::string>& GetFileNames() {
    static const std::vector<std::string> names = {
        "CMN", "EMY", "MAR", "NPC", "aaa", "aji", "bom", "dmo", "dou", "eki", "end", "gon", "gor", "gra", "hei", "hom",
        "jin", "kpa", "las", "moo", "mri", "muj", "nok", "pik", "rsh", "sys", "tik", "tou", "usu", "win", "yuu"};
    return names;
}

inline std::vector<unsigned char> ReadEffectFile(const std::string& name) {
    std::vector<unsigned char> bytes;
    const std::string path = "local/shaders/raw/" + name + ".ptcl.bin";
    if (FILE* file = fopen(path.c_str(), "rb")) {
        fseek(file, 0, SEEK_END);
        bytes.resize(ftell(file));
        fseek(file, 0, SEEK_SET);
        if (fread(bytes.data(), 1, bytes.size(), file) != bytes.size()) {
            bytes.clear();
        }
        fclose(file);
    }
    return bytes;
}

inline nn::vfx::Config MakeConfig(nn::vfx::Heap* heap, nn::gfx::Device* device = nullptr) {
    nn::vfx::Config config;  // as eft::Manager sets it
    config.SetGfxDevice(device);
    config.SetEffectHeap(heap);
    config.SetEffectDynamicHeap(heap);
    config.SetEmitterCount(0x400);
    config.SetEmitterSetCount(0x200);
    config.SetResourceCount(0x40);
    config.SetGpuBufferSize(0x400000);
    return config;
}
