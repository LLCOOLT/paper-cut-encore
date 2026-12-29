// pce/gfx.h: what the host asks of the graphics layer, and the shader objects of the other SDK parts.

#include "pce/gfx.h"
#include "pce/test_faults.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <atomic>
#include <new>

#include "nvn.h"

namespace pce {
namespace gfx {

static vk::Renderer& Get() { return vk::Renderer::Get(); }

void SetOptions(const Options& options) { Get().options = options; }
const Options& GetOptions() { return Get().options; }
void SetWindow(void* window) {
    Get().window = window;
    Get().windowResized = true;
}
void LeaveWindow() { Get().LeaveWindow(); }
void WindowResized() { Get().windowResized = true; }
Statistics GetStatistics() { return Get().GetStatistics(); }
static std::atomic<bool> s_TestNoMemory{false};
void SetTestNoMemory(bool isNone) { s_TestNoMemory = isNone; }

/** What takes a picture, or false when there is no memory for it: the game goes on without that picture. */
template <typename Function>
static bool TryPicture(const char* what, Function function) {
    try {
        if (s_TestNoMemory) {
            throw std::bad_alloc();
        }
        return function();
    } catch (const std::bad_alloc&) {
        fprintf(stderr, "[gfx] no memory for %s: it is left out\n", what);
        return false;
    }
}

bool CaptureScreen(Picture* out) {
    const bool isTaken = TryPicture("a picture of the screen", [out] { return Get().CapturePresented(out); });
    if (!isTaken) {
        *out = Picture();
    }
    return isTaken;
}
bool SaveScreenshot(const std::string& path) {
    Picture picture;
    if (!CaptureScreen(&picture)) {
        return false;
    }
    // A screen has no transparency; what the game leaves there would tint the picture in a viewer.
    for (size_t i = 3; i < picture.pixels.size(); i += 4) {
        picture.pixels[i] = 255;
    }
    return WritePng(path, picture);
}
bool CaptureTexture(const NVNtexture* texture, int level, int layer, Picture* out) {
    return TryPicture("a picture of a texture", [&] { return Get().Capture(texture->texture, level, layer, out); });
}
void Shutdown() { Get().Shutdown(); }
void SetShaderSource(ShaderSource source) { Get().shaderSource = std::move(source); }

void* CreateShader(const ShaderCode (&stages)[SHADER_STAGE_COUNT]) {
    static_assert(static_cast<int>(SHADER_STAGE_COUNT) == static_cast<int>(vk::STAGE_COUNT), "the same stages");
    vk::ShaderProgram* program = new vk::ShaderProgram;
    for (int i = 0; i < SHADER_STAGE_COUNT; i++) {
        program->stages[i].code = static_cast<const uint8_t*>(stages[i].code);
        program->stages[i].codeSize = stages[i].codeSize;
        program->stages[i].control = static_cast<const uint8_t*>(stages[i].control);
        program->stages[i].controlSize = stages[i].controlSize;
    }
    return program;
}

void* CreateShaderFromVariation(const void* variation) {
    struct Code {
        uint64_t reserved;
        const void* control;
        const void* code;
        uint32_t codeSize;
        uint32_t controlSize;
    };
    struct Program {
        uint64_t reserved;
        const Code* stages[SHADER_STAGE_COUNT];
    };
    const Program* program = nullptr;
    memcpy(&program, static_cast<const uint8_t*>(variation) + 0x10, sizeof(program));
    ShaderCode stages[SHADER_STAGE_COUNT];
    for (int i = 0; i < SHADER_STAGE_COUNT && program != nullptr; i++) {
        if (const Code* code = program->stages[i]) {
            stages[i].code = code->code;
            stages[i].codeSize = code->codeSize;
            stages[i].control = code->control;
            stages[i].controlSize = code->controlSize;
        }
    }
    return CreateShader(stages);
}

void DestroyShader(void* shader) {
    if (shader != nullptr) {
        static_cast<vk::ShaderProgram*>(shader)->Release();
    }
}

// --- PNG ---

static uint32_t Crc(const uint8_t* data, size_t size, uint32_t crc) {
    for (size_t i = 0; i < size; i++) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; bit++) {
            crc = (crc & 1) != 0 ? crc >> 1 ^ 0xedb88320u : crc >> 1;
        }
    }
    return crc;
}
static void PutBig(Bytes* to, uint32_t value) {
    for (int shift = 24; shift >= 0; shift -= 8) {
        to->push_back(static_cast<uint8_t>(value >> shift));
    }
}

static bool WriteWholePng(const std::string& path, const Picture& picture) {
    if (picture.width <= 0 || picture.height <= 0) {
        return false;
    }
    const size_t rowBytes = size_t(picture.width) * 4;
    Bytes rows;
    rows.reserve((rowBytes + 1) * picture.height);
    for (int y = 0; y < picture.height; y++) {
        rows.push_back(0);  // no filter
        const uint8_t* row = &picture.pixels[y * rowBytes];
        rows.insert(rows.end(), row, row + rowBytes);
    }
    // A zlib stream of stored blocks: larger files, no compressor.
    Bytes data = {0x78, 0x01};
    uint32_t a = 1, b = 0;
    for (uint8_t byte : rows) {
        a = (a + byte) % 65521;
        b = (b + a) % 65521;
    }
    for (size_t at = 0; at < rows.size(); at += 0xffff) {
        const size_t size = std::min<size_t>(rows.size() - at, 0xffff);
        data.push_back(at + size == rows.size());
        const uint8_t header[4] = {static_cast<uint8_t>(size), static_cast<uint8_t>(size >> 8), static_cast<uint8_t>(~size),
                                   static_cast<uint8_t>(~size >> 8)};
        data.insert(data.end(), header, header + 4);
        data.insert(data.end(), rows.begin() + at, rows.begin() + at + size);
    }
    PutBig(&data, b << 16 | a);

    Bytes header;
    PutBig(&header, picture.width);
    PutBig(&header, picture.height);
    const uint8_t kind[5] = {8, 6, 0, 0, 0};  // 8 bits, RGBA
    header.insert(header.end(), kind, kind + 5);
    Bytes file = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
    auto chunk = [&file](const char* name, const Bytes& content) {
        PutBig(&file, static_cast<uint32_t>(content.size()));
        const size_t start = file.size();
        file.insert(file.end(), name, name + 4);
        file.insert(file.end(), content.begin(), content.end());
        PutBig(&file, ~Crc(&file[start], file.size() - start, ~0u));
    };
    chunk("IHDR", header);
    chunk("IDAT", data);
    chunk("IEND", {});
    FILE* out = fopen(path.c_str(), "wb");
    if (out == nullptr) {
        return false;
    }
    const bool written = fwrite(file.data(), 1, file.size(), out) == file.size();
    const bool isWhole = fclose(out) == 0 && written;
    if (!isWhole) {
        remove(path.c_str());  // (the disk is full: half a picture is none)
    }
    return isWhole;
}

bool WritePng(const std::string& path, const Picture& picture) {
    return TryPicture("a picture's file", [&] { return WriteWholePng(path, picture); });
}

}  // namespace gfx
}  // namespace pce
