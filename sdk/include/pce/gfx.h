#pragma once
// What the host tells the graphics layer, and what it can ask it. The game itself only uses nn::gfx and NVN
// (game/include/nn/gfx). Nothing here needs a Vulkan or a Windows header.

#include <new>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include <functional>
#include <string>
#include <vector>

struct NVNtexture;

namespace pce {
namespace gfx {

/** The best graphics card there is when none can draw the game. */
struct Card {
    std::string name;      // empty: none was found
    uint32_t vendor = 0;   // as the PCI bus has them
    uint32_t device = 0;
    uint32_t version = 0;  // of Vulkan, in Vulkan's own packing; 0: it has no Vulkan
    bool isStandIn = false;  // a program that draws in the card's place
    std::string missing;   // parts of Vulkan 1.3 that the driver should have and hasn't, with ", " between
    std::string refused;   // the driver has all of it, but gave no device this time: what it said
};

/** Set these before the game starts; the device is made by nn::gfx::Device::Initialize. */
struct Options {
    /** Vulkan's validation layer, when it is installed. Its errors are counted in Statistics. */
    bool validation = false;
    /** The file the driver's compiled pipelines are kept in between runs; empty: they are not kept. */
    std::string pipelineCacheFile;
    /** Waits so that a picture is shown for as many 60ths of a second as the game asks. */
    bool pacesFrames = true;
    /** Follow the display's vertical sync. The pacing above does not depend on it. */
    bool verticalSync = false;
    /** False: nothing is drawn or computed, for tests that only need the game itself. Uploads and copies go on. */
    bool draws = true;
    /** Called when no graphics card can draw the game, on the thread that starts it, which ends the program afterwards. */
    void (*onNoCard)(const Card& best) = nullptr;
};
void SetOptions(const Options& options);
const Options& GetOptions();

/**
 * The window the pictures go to: a HWND on Windows (null: none, nothing is shown). It can be set before or after
 * the device is made. Call WindowResized when its size changes.
 */
void SetWindow(void* nativeWindow);
void WindowResized();

/**
 * Opens the host's own window (host/src/window.cpp) with a picture area of this size, on a thread of its own, and
 * calls SetWindow. When the player closes it, the game is asked to end (pce::RequestExit) and the process ends once it
 * has saved; closing it again ends the process at once. Alt+Enter: full screen. False: no window could be made.
 */
bool OpenWindow(const std::string& title, int width, int height);
/** Takes the window away without ending the game. Call Shutdown first if the graphics layer has drawn into it. */
void CloseWindow();
/** Lets go of the window, so that it can be closed and another one given (SetWindow) while the game goes on. */
void LeaveWindow();

struct Statistics {
    uint64_t frames;             // pictures presented
    uint64_t validationErrors;   // messages of the validation layer with the severity "error"
    uint64_t skippedDraws;       // draws and dispatches left out since the start: no shader, no target...
    // The last frame.
    uint32_t draws;
    uint32_t dispatches;
    uint32_t renderPasses;
    uint32_t pipelinesBuilt;
    uint32_t texturesUploaded;
    float recordMilliseconds;    // turning the game's commands into Vulkan's
    float waitMilliseconds;      // waiting for the card: long while `record` is short means that the card is the slow part
    uint64_t textureMemory;      // bytes held by images
    bool hasTextureTables;       // without them, whatever reads its textures by handle is left out: characters, many objects
};
Statistics GetStatistics();

/** The card and its driver as the log names them: "NAME, Vulkan 1.3, driver ...". From any thread, at any time; "" before the start. */
const char* GetCardText();

/** Says in the log how much was asked for and how much there is, and throws std::bad_alloc. */
[[noreturn]] void ThrowNoMemory(size_t bytes);

/** Memory of the system's: `new` is the game's, whose heaps have no room to spare. Without any left it throws std::bad_alloc. */
template <typename T>
struct SystemAllocator {
    typedef T value_type;
    SystemAllocator() {}
    template <typename U>
    SystemAllocator(const SystemAllocator<U>&) {}
    T* allocate(size_t count) {
        void* memory = malloc(count * sizeof(T));
        if (memory == nullptr) {
            ThrowNoMemory(count * sizeof(T));
        }
        return static_cast<T*>(memory);
    }
    void deallocate(T* memory, size_t) { free(memory); }
    template <typename U>
    bool operator==(const SystemAllocator<U>&) const { return true; }
    template <typename U>
    bool operator!=(const SystemAllocator<U>&) const { return false; }
};
typedef std::vector<uint8_t, SystemAllocator<uint8_t>> Bytes;

/** A picture in memory: 8-bit RGBA, no padding. */
struct Picture {
    int width = 0;
    int height = 0;
    Bytes pixels;
};
/** The picture presented last, rows from the top. False when there is none yet. */
bool CaptureScreen(Picture* out);
/**
 * One mip level and layer of a texture, converted to 8 bits, from row 0 on: what the game drew itself is upside down
 * then (docs/GRAPHICS.md). Waits for the GPU. False for formats it cannot convert.
 */
bool CaptureTexture(const NVNtexture* texture, int level, int layer, Picture* out);
/** Writes `picture` as a PNG file (uncompressed). */
bool WritePng(const std::string& path, const Picture& picture);
/** CaptureScreen into a PNG file. Any thread. False: nothing was presented yet, or the file cannot be written. */
bool SaveScreenshot(const std::string& path);

/** Waits for the GPU and frees everything. Only for a clean end of a program. */
void Shutdown();

// --- For the other parts of the SDK layer (nn::g3d, nn::vfx, nn::font), which build shaders from their own files. ---

/** The six stages, in the order of nn::gfx::ShaderStage and of the tables in shader containers (BNSH). */
enum { SHADER_STAGE_COUNT = 6 };

/** One stage's compiled code as it is in the file. */
struct ShaderCode {
    const void* code = nullptr;  // null: the program has no such stage
    size_t codeSize = 0;
    const void* control = nullptr;
    size_t controlSize = 0;
};

/** A stage to translate. The other stages of its pipeline are there because the translation can depend on them. */
struct ShaderRequest {
    int stage;
    ShaderCode stages[SHADER_STAGE_COUNT];
};
/**
 * Where the SPIR-V comes from, with the bindings of tools/shaders/README.md. Called at the first draw that needs a
 * stage, on the thread that submits; the answer is kept. Returning false leaves out the draws that need it.
 */
typedef std::function<bool(const ShaderRequest& request, std::vector<uint32_t>* spirv)> ShaderSource;
void SetShaderSource(ShaderSource source);
/**
 * Takes the SPIR-V from the output of tools/shaders: `folder` has modules.bin, units.tsv, and index.tsv, which says for
 * each program's stage which module it is. False when a file is missing. docs/GRAPHICS.md has the index's format.
 */
bool UseShaderFolder(const std::string& folder);
/** The hash of a stage's code that index.tsv names it by. */
uint64_t HashShaderCode(const void* code, size_t size);

/**
 * Makes the shader object that nn::gfx::CommandBuffer::SetShader takes (cast the result to const TShader*). The
 * code must stay in memory as long as the object. The translation is only looked up when something is drawn.
 */
void* CreateShader(const ShaderCode (&stages)[SHADER_STAGE_COUNT]);
/**
 * The same for a variation of a shader container (BNSH, 0x40 bytes, its binary program at 0x10), relocated: every
 * offset in it already is a pointer. This is what the pointer at 0x20 of a nn::g3d::ResShaderProgram leads to.
 */
void* CreateShaderFromVariation(const void* variation);
void DestroyShader(void* shader);

}  // namespace gfx
}  // namespace pce
