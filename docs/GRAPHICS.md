# Graphics

The game draws through nn::gfx and, in places, straight through NVN, the console's graphics interface. Both are written
here from the game's headers and its use of them, on top of Vulkan 1.3.

| Folder | What is in it |
|---|---|
| `sdk/src/gfx/` | the NVN functions (`nvn.cpp`), nn::gfx as a thin cover of them, the host's functions (`host.cpp`) |
| `sdk/include/pce/gfx.h` | what the host and the other SDK parts call: window, options, screenshots, statistics, shaders |
| `host/src/vulkan/` | the renderer; it knows nothing of nn::gfx |
| `host/src/window.cpp` | the window on Windows |
| `tests/gfx/` | the tests and the texture tool; `py tests/gfx/build.py` builds into `build-gfx/` and runs them |

A command buffer is a list of small records (`commands.h`). It is turned into Vulkan commands when it is submitted, on
the thread that submits it. State belongs to the renderer and not to the list, because on the console it lives in the
GPU: it goes on from one list to the next, into nested ones and out again.

## The points that had a choice

**Memory pools and addresses.** A GPU address is the CPU address of the same byte. The pages of a pool are handed to
Vulkan as they are (`VK_EXT_external_memory_host`) at the first use of a buffer in them, so the game's writes need no
copying. In a pool that the CPU does not see, each buffer gets memory on the graphics card at its first use, filled with
the pool's bytes.

**Textures.** A texture gets its Vulkan image at its first use. Its pixels are read then from the pool, put in order
(`tiling.cpp`), and for ASTC decoded to RGBA8 (`astc.cpp`), on a few threads. Render targets, and everything in the
compressible pool, start cleared instead. From then on the image is the truth: later CPU writes into the pool are not
seen, only those through `nvnTextureWriteTexels` or a copy command. No place in the game that does it otherwise is known. Two textures over the
same memory have separate images and do not see each other.

**Image layouts and barriers.** Every image stays in the layout GENERAL. One global barrier goes before each render pass
and around copies and dispatches. An NVN barrier ends the pass; the next draw starts one that goes on.

**Pipelines.** The key has the shaders, the vertex attributes, the target formats, blending and channel masks, the logic
operation, the polygon mode, depth clamp and conservative raster. The rest is dynamic state. The driver's cache is kept
in `Options::pipelineCacheFile`. Shader scratch memory, fast clears and command memory are accepted and ignored.

**Descriptors.** A slot in the game's pools is a plain index; a handle is the texture's index with the sampler's from
bit 20 on. A draw binds only what its shaders use. Unbound slots get a null descriptor.

**Textures by handle.** Some shaders read a handle from a buffer and reach the texture without a slot. For them there are
two large descriptor sets with the indices of the game's pools (`tables.cpp`): textures, with a binding for each view type,
and samplers. They hold only the textures that the game asked a handle for (`nvnDeviceGetTextureHandle`); the others would
have to be uploaded for nothing. Each submission that can be under way has its own pair, brought up to date when a draw
needs it. A handle that leads nowhere reads zeros. A chip has to allow 165,184 such textures and six sets.

Where it doesn't, and on every Android phone, there are small tables instead: handles are then numbers of our own, counted
from 1, so one ordinary set with 512 places for flat pictures, 512 for cubes and 64 samplers holds all of them. The shaders
are changed for it when they are loaded (`UseSmallTables` in `shader.cpp`). It needs four sets, which every phone allows.
The reason is Qualcomm's driver: it says that it can do the large ones, but a player's phone showed no characters with them.
`PCE_SMALL_TABLES=1` tries the small ones anywhere. Where a chip can do neither, those draws are left out, and the player is
told that characters and objects will be missing (`features/paper_cut/device_guard.cpp`). `PCE_NO_TABLES=1` tries that.

**Which way is up.** Row 0 of a render target is at clip y = -1, which is the bottom of the screen: viewports and scissors
count from the bottom. The game shows it in several places: the full-screen passes have v = 0 at y = -1, the tile lighting
takes `2 * row / height - 1` as y, the position for reading back a pixel under the player has the top of the screen at row
`height`, and the text pane's scissor is `height / 2 + y`. Vulkan's viewport does the same without a change, but calls the
other direction counter-clockwise, so the front face is swapped. The picture is turned over once, when it is presented (and
in `CaptureScreen`). Loaded textures are not touched.

**The screen.** Depth goes from 0 to 1.
The scan buffers are ordinary textures; presenting copies the crop rectangle into the window with its shape kept. The
pace is kept by a clock (60ths of a second), not by the display. The swap chain has no sRGB curve: the game's last pass is taken to
write finished values.

**What the player can change.** `pce/finish.h` puts a filter and a drawing over the finished picture, by a compute shader
(`shaders/finish.glsl`). `pce/display.h` has the rest: how textures are read, when a picture is shown, high dynamic range (a
second shader, `shaders/hdr.glsl`, and another kind of swap chain) and another shape than 16:9. For that the game goes on
drawing pictures of 16:9, its cameras see more in them (`features/wide_picture`), and presenting stretches them. After a
change to a shader run `shaders/build.sh`.

**Pictures between the game's** (`SetPictureRate`). The game draws 30 a second; the renderer can run a frame's commands again with the
numbers that move part of the way from the frame before. [FRAME_INTERPOLATION.md](FRAME_INTERPOLATION.md) has all of it.

**The window** (`pce/window.h`). Its place and settings are in `window.txt` in the save folder, because it opens before the
options are read; `features/window` hands them over. Behind the picture `shaders/bars.glsl` can put a blurred copy of it.

**Sync and queries.** A fence is the number of a submission. Semaphores do nothing, there is one queue. Sample counts are
written into the game's memory once the GPU is done with the submission. The timestamp half of a report is 0.

**Shaders.** The game's compiled code is translated ahead of time by `tools/shaders`. The renderer asks a `ShaderSource`
(`pce/gfx.h`) for SPIR-V when a draw first needs a stage. The bindings are those of `Mapping` in
`tools/shaders/tool/Translation.cs`. Without a translation the draw is left out, logged once and counted.
`UseShaderFolder` reads the tool's `units.tsv` and `modules.bin`, and `index.tsv`, one line for each stage of each program:

    stage number (nn::gfx::ShaderStage) <tab> hash of the code <tab> hash of the pixel shader's code <tab> key in units.tsv

The hashes are those of `HashShaderCode` over the stage's code as the container has it (its code size), 16 hex digits. The
third column is 0 except for vertex shaders that have a pixel shader.

**Checks with the game's shaders.** `tests/gfx/tool_shaders.cpp` draws every n-th program of the shader files with nothing
bound, or a font's sheet through the "copy" and "final" passes into a PNG.

**Validation.** `Options::validation` turns on Vulkan's validation layer; its errors are logged and counted. The tests run
with it and fail at the first one. `PCE_VK_SYNC_VALIDATION=1` also checks the barriers.

## Where the game looks inside

The game reads or changes some fields of nn::gfx's objects, so these stay where the console has them: the NVN command
buffer (0xb0) and user pointer (0xd8) of a command buffer; the NVN pool at the start of a memory pool; the texture (8) and
view (0x10) of target views; the NVN buffer (8); the sampler (8); the NVN state at the start of rasterizer and
depth-stencil states, with the depth clip flag at 0x2d; the target states, colour state and channel mask (0, 8, 0xc) of a
blend state; the viewport, depth range and scissor of a viewport state; the NVN queue (0x10). Texture files keep their
objects in memory that no constructor has touched: `Initialize` must not rely on what was there.

`nvnPrivate0` is 0. Anything else makes the game write the console's bits into depth states by itself.

## Not written yet

These are logged once, and what needs them is left out:

- Tessellation. The game has domain shaders only; Vulkan also needs a hull shader that passes the patch on with the levels
  the game sets.
- Copies between buffers and ASTC textures, and between formats of different kinds.
- More than one viewport. None was seen in the game.

## For other systems

Windows and a Vulkan 1.3 driver are what this was tried on. MoltenVK and older Android drivers would need: a copy of the
written parts of the pools where host memory cannot be imported; render pass objects in place of dynamic rendering; more
in the pipeline key in place of dynamic state; and a stand-in for null descriptors, conservative raster and logic
operations. ASTC could stay compressed on phones.
