// The parts of nn::gfx that nn::font calls, on the CPU: textures are memory that the test can read.

#include "fake_gfx.h"

#include <string.h>

#include "nn/gfx/gfx_CommandBuffer.h"
#include "nn/gfx/gfx_Nvn.h"

using nn::gfx::DefaultApi;

namespace fake {

int g_LiveObjects = 0;

namespace {

/** Where a block of a texture lies: the "block linear" layout, in blocks 16 GOBs high (GOB: 64 bytes by 8 rows). */
size_t BlockLinearOffset(int xBytes, int y, int widthBytes) {
    const int gobsHigh = 16;
    int gobsWide = (widthBytes + 63) / 64;
    size_t block = size_t(y / (8 * gobsHigh)) * gobsWide + xBytes / 64;
    size_t offset = block * gobsHigh * 512 + size_t(y / 8 % gobsHigh) * 512;
    int x = xBytes % 64;
    int row = y % 8;
    return offset + ((x % 64) / 32) * 256 + ((row % 8) / 2) * 64 + ((x % 32) / 16) * 32 + (row % 2) * 16 + x % 16;
}

void DecodeBc4(const uint8_t* block, uint8_t out[16]) {
    int a = block[0], b = block[1];
    int values[8] = {a, b};
    for (int i = 2; i < 8; i++) {
        values[i] = a > b ? ((8 - i) * a + (i - 1) * b) / 7 : i < 6 ? ((6 - i) * a + (i - 1) * b) / 5 : i == 6 ? 0 : 255;
    }
    uint64_t bits = 0;
    memcpy(&bits, block + 2, 6);
    for (int i = 0; i < 16; i++) {
        out[i] = static_cast<uint8_t>(values[bits >> (3 * i) & 7]);
    }
}

}  // namespace

const Texture* FromView(const nn::gfx::TextureView& view) {
    return static_cast<const Texture*>(const_cast<nn::gfx::TextureView&>(view).GetUserPtr());
}

void Texture::Decode() {
    if (!layers.empty()) {
        return;
    }
    layers.resize(info.GetArrayLength(), std::vector<uint8_t>(size_t(info.GetWidth()) * info.GetHeight() * 2));
    int width = info.GetWidth();
    int channels = info.GetImageFormat() == 0x1e01 ? 2 : 1;
    size_t layerSize = size_t(width) * info.GetHeight() / 2 * channels;
    for (int layer = 0; layer < info.GetArrayLength(); layer++) {
        for (int by = 0; by < info.GetHeight() / 4; by++) {
            for (int bx = 0; bx < width / 4; bx++) {
                int blockSize = 8 * channels;
                const uint8_t* block =
                    memory + layer * layerSize + BlockLinearOffset(bx * blockSize, by, width / 4 * blockSize);
                for (int channel = 0; channel < channels; channel++) {
                    uint8_t texels[16];
                    DecodeBc4(block + channel * 8, texels);
                    for (int i = 0; i < 16; i++) {
                        size_t at = size_t(by * 4 + i / 4) * width + bx * 4 + i % 4;
                        layers[layer][at * 2 + channel] = texels[i];
                    }
                }
            }
        }
    }
}

}  // namespace fake

using fake::Texture;

extern "C" void pce_missing(const char* what) {
    printf("missing: %s\n", what);
    exit(3);
}

namespace nn {
namespace util {
size_t BinaryBlockHeader::GetBlockSize() const {
    uint64_t size;
    memcpy(&size, reserved + 8, 8);
    return size;
}
}  // namespace util

namespace gfx {

void TextureInfo::SetDefault() { memset(this, 0, sizeof(*this)); }
void TextureViewInfo::SetDefault() { memset(this, 0, sizeof(*this)); }
void MemoryPoolInfo::SetDefault() { memset(this, 0, sizeof(*this)); }

// The pool's first word is its memory.
template <class T> TMemoryPool<T>::TMemoryPool() { memset(m_Storage, 0, sizeof(m_Storage)); }
template <class T> TMemoryPool<T>::~TMemoryPool() {}
template <class T> size_t TMemoryPool<T>::GetPoolMemoryAlignment(TDevice<T>*, const MemoryPoolInfo&) { return 0x1000; }
template <class T> size_t TMemoryPool<T>::GetPoolMemorySizeGranularity(TDevice<T>*, const MemoryPoolInfo&) { return 0x1000; }
template <class T> void TMemoryPool<T>::Initialize(TDevice<T>*, const MemoryPoolInfo& info) {
    memcpy(m_Storage, reinterpret_cast<const uint8_t*>(&info) + 8, 8);
    fake::g_LiveObjects++;
}
template <class T> void TMemoryPool<T>::Finalize(TDevice<T>*) { fake::g_LiveObjects--; }

template <class T> TTexture<T>::TTexture() { memset(m_Storage, 0, sizeof(m_Storage)); }
template <class T> TTexture<T>::~TTexture() {}
template <class T> size_t TTexture<T>::CalculateMipDataAlignment(TDevice<T>*, const TextureInfo&) { return 0x200; }
template <class T> size_t TTexture<T>::CalculateMipDataSize(TDevice<T>*, const TextureInfo& info) {
    return size_t(info.GetWidth()) * info.GetHeight() * info.GetArrayLength();
}
template <class T> void TTexture<T>::Finalize(TDevice<T>*) {
    delete reinterpret_cast<fake::Texture*>(ToData()->pNvnTexture);
    fake::g_LiveObjects--;
}
template <class T> TTextureView<T>::TTextureView() { memset(m_Storage, 0, sizeof(m_Storage)); }
template <class T> TTextureView<T>::~TTextureView() {}
template <class T> void TTextureView<T>::Finalize(TDevice<T>*) { fake::g_LiveObjects--; }

namespace detail {
template <class T>
void TextureImpl<T>::Initialize(DeviceImpl<T>*, const TextureInfo& info, MemoryPoolImpl<T>* pool,
                                         ptrdiff_t offset, size_t) {
    fake::Texture* texture = new fake::Texture;
    texture->info = info;
    texture->memory = *reinterpret_cast<uint8_t* const*>(pool) + offset;
    if (info.GetImageFormat() == ImageFormat_R8_Unorm) {
        texture->layers.resize(info.GetArrayLength(), std::vector<uint8_t>(size_t(info.GetWidth()) * info.GetHeight() * 2));
    }
    reinterpret_cast<TTexture<DefaultApi>*>(this)->ToData()->pNvnTexture = reinterpret_cast<NVNtexture*>(texture);
    fake::g_LiveObjects++;
}
template <class T>
void TextureViewImpl<T>::Initialize(DeviceImpl<T>*, const TextureViewInfo& info) {
    const TTexture<DefaultApi>* source;
    memcpy(&source, reinterpret_cast<const uint8_t*>(&info) + 0x30, 8);
    fake::Texture* texture = reinterpret_cast<fake::Texture*>(source->ToData()->pNvnTexture);
    memcpy(texture->mapping, reinterpret_cast<const uint8_t*>(&info) + 8, 4);
    texture->dimension = *reinterpret_cast<const uint8_t*>(&info);
    reinterpret_cast<TTextureView<DefaultApi>*>(this)->ToData()->pUserPtr = texture;
    fake::g_LiveObjects++;
}
}  // namespace detail

template class TMemoryPool<DefaultApi>;
// Not the whole class, since one of its functions names a member that is not there.
template TTexture<DefaultApi>::TTexture();
template TTexture<DefaultApi>::~TTexture();
template size_t TTexture<DefaultApi>::CalculateMipDataAlignment(Device*, const TextureInfo&);
template size_t TTexture<DefaultApi>::CalculateMipDataSize(Device*, const TextureInfo&);
template void TTexture<DefaultApi>::Finalize(Device*);
template class TTextureView<DefaultApi>;
template class detail::TextureImpl<DefaultApi>;
template class detail::TextureViewImpl<DefaultApi>;

ResTextureFile* ResTextureFile::ResCast(void* pointer) {
    uint8_t* file = static_cast<uint8_t*>(pointer);
    uint16_t& flags = *reinterpret_cast<uint16_t*>(file + 0x16);
    if (!(flags & 1)) {
        flags |= 1;
        const uint8_t* table = file + *reinterpret_cast<uint32_t*>(file + 0x18);
        int sections = *reinterpret_cast<const int32_t*>(table + 8);
        const uint8_t* entries = table + 0x10 + sections * 0x18;
        for (int s = 0; s < sections; s++) {
            const int32_t* section = reinterpret_cast<const int32_t*>(table + 0x10 + s * 0x18 + 0x10);
            for (int e = section[0]; e < section[0] + section[1]; e++) {
                const uint8_t* entry = entries + e * 8;
                uint32_t position = *reinterpret_cast<const uint32_t*>(entry);
                int structs = *reinterpret_cast<const uint16_t*>(entry + 4);
                for (int n = 0; n < structs; n++, position += (entry[6] + entry[7]) * 8) {
                    for (int k = 0; k < entry[6]; k++) {
                        uint64_t& value = *reinterpret_cast<uint64_t*>(file + position + k * 8);
                        value = value != 0 ? value + reinterpret_cast<uint64_t>(file) : 0;
                    }
                }
            }
        }
    }
    return reinterpret_cast<ResTextureFile*>(file);
}

}  // namespace gfx
}  // namespace nn

static void WriteTexels(const NVNtexture* pointer, const NVNtextureView*, const NVNcopyRegion* region, const void* data) {
    Texture* texture = reinterpret_cast<Texture*>(const_cast<NVNtexture*>(pointer));
    const uint8_t* source = static_cast<const uint8_t*>(data);
    if (region->xoffset < 0 || region->yoffset < 0 || region->zoffset < 0 || region->zoffset >= texture->info.GetArrayLength() ||
        region->xoffset + region->width > texture->info.GetWidth() ||
        region->yoffset + region->height > texture->info.GetHeight()) {
        printf("write outside the texture\n");
        exit(4);
    }
    for (int y = 0; y < region->height; y++) {
        for (int x = 0; x < region->width; x++) {
            size_t at = size_t(region->yoffset + y) * texture->info.GetWidth() + region->xoffset + x;
            texture->layers[region->zoffset][at * 2] = source[y * region->width + x];
        }
    }
    texture->writes++;
}
void (*pfnc_nvnTextureWriteTexels)(const NVNtexture*, const NVNtextureView*, const NVNcopyRegion*, const void*) = WriteTexels;
void (*pfnc_nvnTextureFlushTexels)(const NVNtexture*, const NVNtextureView*, const NVNcopyRegion*) =
    [](const NVNtexture*, const NVNtextureView*, const NVNcopyRegion*) {};
