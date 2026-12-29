# Shader translation

The game's shaders are compiled for the console's graphics chip. This tool reads them out of the player's own archives
and turns every one into SPIR-V as Vulkan 1.1 takes it (the program that draws with it needs Vulkan 1.3). No game data belongs in this folder: all output goes to `local/shaders/`,
which git ignores.

| Path | What it is |
|---|---|
| `census.py` | unpacks the archives and counts the programs by searching for their headers |
| `tool/` | our tool: reads the archives, decides the bindings, runs and checks the translation |
| `translator/` | the shader translator of Ryujinx, MIT licence (`LICENSE.txt`); our changes are marked `PCE` |
| `report.py` | joins the census with the results; every program has to be found again |

## Use

`DOTNET` is the `dotnet` of a .NET 10 SDK. From the top of the repository, in a POSIX shell:

    py -I tools/shaders/census.py <folder of the unpacked game> local/shaders
    sh tools/shaders/build.sh
    sh tools/shaders/tool.sh run local/shaders/raw local/shaders/out     # again until nothing is left
    sh tools/shaders/tool.sh index local/shaders/raw local/shaders/out
    py -I tools/shaders/report.py local/shaders local/shaders/out

`run` stops after `seconds=100` and goes on where it was. **Delete the output folder after a change to the translator or
the tool**, because the keys come from the shaders and not from the tool. `validator=<folder>` says where
`SPIRV-Tools-shared.dll` of the Vulkan SDK is. `describe` prints one shader as GLSL, `names` lists the vertex inputs,
`bench` measures.

| Output | Content |
|---|---|
| `modules.bin` | the SPIR-V modules, one after the other |
| `units.tsv` | a line for each different translation: key, stage, status, size before, size after, offset in `modules.bin`, times, capabilities, resources, messages |
| `index.tsv` | how the renderer finds a module: stage number, hash of the code, hash of the pixel shader's code, key |
| `programs/*.tsv` | which program uses which key |

## On the player's device

Every package carries this tool, and the program runs it at its first start (`host/src/prepare.cpp`): it reads the archives of the
player's copy and writes the three files into the data folder, with a mark of the version that made them. No .NET is needed there,
because the tool is compiled ahead of time:

| System | Made by | How the program uses it |
|---|---|---|
| Windows | `package.sh` | `shader-tool.exe` beside it |
| Linux, Mac | `native.sh RID`, then `link.sh` in the build | the program `shader-tool` beside it |
| Android | `native.sh linux-bionic-arm64` | `libshader-tool.so`, started as a program |
| iPhone, iPad | `native.sh ios-arm64 lib` | `ShaderTool.framework`, called inside the app, because an app there can't start programs |

`native.sh` works on any computer with a .NET 10 SDK: it only leaves objects and libraries in `local/shaders/native/RID`, which are
linked where the system's own linker is. For an iPhone build, that folder has to be on the Mac.

## Coverage

Two counts agree for every container: a search for headers in the raw bytes, and the archive's own structure.

| | Programs | Vertex | Pixel | Compute | Domain | Translated and valid |
|---|---|---|---|---|---|---|
| 28 shader archives (`.bfsha`) | 27,403 | 24,931 | 24,931 | 2,468 | 4 | all |
| 30 effect files (`.ptcl`) | 6,265 | 5,195 | 5,195 | 1,070 | 0 | all |

That is 63,794 stages, of which 10,738 are different. There are no hull or geometry shaders. `report.py` prints the table for
each archive.

"Valid" means that SPIRV-Tools accepts the module for Vulkan 1.1 and that the translator had nothing to complain about. **It
does not mean that the picture is right**; only drawing shows that.

Earlier runs in the decompilation project covered little of `base`, `base_ex` and `tessellation` because they were limited to
two variations or to one shading model, and because that tool had no domain stage. Nothing had failed.

## Bindings

`Mapping` in `tool/Translation.cs` has the numbers. They do not depend on the program. "Slot" is the slot the game uses.

| Set | Content | Binding |
|---|---|---|
| 0 | uniform buffers | stage × 16 + slot |
| 1 | storage buffers | stage × 16 + slot |
| 2 | textures with their samplers | stage × 32 + slot |
| 3 | storage images | stage × 8 + slot |
| 4 | texture tables, 0x8100 entries each | 0: 2D, 1: cube, 2: 2D array, 3: 3D, 4: cube array |
| 5 | sampler table, 0x200 entries | 0 |

The stage counts as 0 for vertex and compute, 1 for pixel, 2 for domain, 3 for hull, 4 for geometry.

- **Compute has two extras.** Uniform buffers from slot 5 on are read as storage buffers, at set 1, binding 16 + slot, so
  they need storage usage as well (1,070 programs, all in effects). Set 2, binding 32 + slot, is the storage image of that
  slot as a texture, to ask its size (14 programs).
- **Tables.** Some shaders read a texture's handle from a buffer. The low 20 bits are the texture's index in the game's
  descriptor pool, the bits above are the sampler's. All bindings of set 4 use the same index. Entry 0 must always be valid,
  because a shader may read it and throw the result away. 7,317 programs use the tables, mostly `change_layer` and `forward`.
- **Compiler constants** are written into the module. **Push constants** are not used.
- **Base vertex and base instance** come from Vulkan's own draw parameters.

**Vertex inputs.** The location is the slot in the archive's reflection. Inputs named `i_Index*` (bones) are unsigned
integers, all others are floats. The code does not state the type, so this rests on the names.

**Depth.** Clip space goes from 0 to 1 in the game, as in Vulkan. Nothing is converted.

**Up and down.** Row 0 of a render target is at clip y = -1, which is what a Vulkan viewport with a positive height does.
So: viewport and scissor as the game gives them, the front face swapped (the game's counter-clockwise is Vulkan's clockwise),
and one vertical flip when the picture goes to the window. Loaded textures stay as they are. Two shaders show it: the copy
filter reads v = 0 where it writes y = -1, and the tile lighting computes y = 2 × row / height - 1. No code was found in the game that
sets the console's window origin. That the console's default is the lower left corner is taken as known, not measured.

**Integer textures.** The lighting's tile grid is the only one found (R32_UINT). The `tile_primitive` pixel shader writes it
as an unsigned integer and compute shaders fetch it from slot 26. The archive does not say so; `SetFormats` in
`tool/Program.cs` does.

## What a translation depends on

Everything is known before the game runs, so all modules can be made once and kept:

- the code, and for compute shaders the sizes of the work group and its memory, from the archive;
- for a vertex shader, which inputs its pixel shader reads;
- the integer inputs and targets above.

No two stages with the same code need different modules, so the hashes in `index.tsv` are enough. `index` checks this and fails
otherwise.

Blending, depth, culling, topology and target formats (integer ones aside) do not matter. These are assumed: no blending with two sources, no alpha
test, no forced early depth test (no pixel shader writes a buffer or an image), and 2D for a texture whose size is asked but
which nothing else gives the type of (at most 393 programs; the names fit).

**Tessellation is not finished.** The game has domain shaders only. Vulkan needs a hull shader that passes the patch on, and
the vertex shader has to be translated once more for what the domain shader reads. The winding in the module is right for
Vulkan's default domain origin.

## What a device must support

| Need | Programs | Remark |
|---|---|---|
| texture tables with an index that varies between pixels | 7,317 | descriptor indexing; large tables are the main worry on phones |
| subgroup shuffle and ballot | 1,680 | tile lighting; translated for subgroups of 32, as on NVIDIA. Other sizes need work |
| storage images written without a format | 2,468 | `shaderStorageImageWriteWithoutFormat` |
| storage buffers read in pixel shaders | 8,605 | never written there |
| draw parameters | 1,102 | mostly `grass` |
| 17 textures in one pixel shader | 46 | `change_layer`; Metal allows 16 samplers unless argument buffers are used |
| tessellation | 4 | |
| gather with several offsets | 2 | `posteft` |
| geometry shaders, 64-bit types | 0 | |

Memory shared in a work group was at most 15,376 bytes in the shaders looked at; Vulkan guarantees 16,384.

## Time and size

Measured on a busy PC at low priority.

| | |
|---|---|
| one translation | median 8.5 ms, 95% below 232 ms, longest 1.5 s (4 threads) |
| everything, 4 threads | 104 s, 901 MB of memory at most |
| everything with validation | about 155 s |
| the 27 archives the game loads at start | 8,382 modules, 193 s of work, 617 MB |
| all modules | 730 MB; quick compression makes that about 43% |

The game loads its 27 shader archives once, at the start, so "one map" needs those plus its effect files. The modules are
far larger than the 65 MB they come from. The translator's merging of expressions is off, because it broke calls of the
subgroup functions; how much that adds was not measured.

## Shipping it

Compiled ahead of time (.NET native AOT) for Windows, the tool is one 3.7 MB program that needs no .NET. It built without
warnings, made byte for byte the same modules for a sample of 1,653, and took about half the time on nine archives.
`host/src/prepare.cpp` runs it once, before the first start, with `validator=none`: the players' devices don't check again what
`report.py` has checked. The other systems have it as the table above says.
