# Third-party code and tools

**What the MIT licence covers.** The [licence](../LICENSE) covers this project's own work: the port, and the work of the decompilation. It does not license the original code that the decompiled parts stand for. The rights in that stay with its owners:

- `game/` holds C++ written by decompiling the Switch game. The original is Nintendo's and Intelligent Systems'.
- `game/include/nn` and `game/include/nv` declare the part of Nintendo's SDK that the game uses, with NVIDIA's NVN graphics interface. They were written for the decompilation from the game, and no file or library of the SDK is included. The SDK is Nintendo's, NVN is NVIDIA's.
- `features/gc_scripts` and parts of `extern/paper_cut` come from Paper Cut and its decompilation of the GameCube game: headers with that game's structures and names, the names of the Dolphin SDK, and battle scripts and code written against them. The originals are Nintendo's and Intelligent Systems'.

No file of a game is in this repository or in a release.

The comments in `game/` name two documents, [`NAME_PROVENANCE.md`](https://github.com/LLCOOLT/ttyd-nx/blob/main/docs/NAME_PROVENANCE.md) and [`FAKES.md`](https://github.com/LLCOOLT/ttyd-nx/blob/main/docs/FAKES.md). They are the decompilation's own notes, on where its names come from and on code written only to match the original, and are in its repository.

`tools/licences.py` puts the texts of all these licences into `features/paper_cut/licences.txt`. The program shows that file under About on every system, and `tools/release.py` puts it beside the program as `THIRD_PARTY.txt`. `tools/licences.py --check` finds a part without a text, and a compiled folder that no part covers.

| Folder | What it is | Licence |
|---|---|---|
| parts of `game/src`, `features/gc_scripts` and `extern/paper_cut` | Code and headers after [The GameCube decompilation of the game](https://github.com/LLCOOLT/ttyd), which began as a fork of [doldecomp/ttyd](https://github.com/doldecomp/ttyd) by NWPlayer123 | MIT; `docs/licences/ttyd.txt` |
| `game/lib/angelscript` | [AngelScript](https://www.angelcode.com/angelscript/) by Andreas Jönsson, the language of the game's scripts | zlib; at the top of `include/angelscript.h` |
| `extern/SDL` | [SDL](https://www.libsdl.org) 3, for windows, controllers and sound; on Android with Paper Cut's two changes (`port/android/sdl_patches`) | zlib; `LICENSE.txt` |
| `extern/opus` | [Opus](https://opus-codec.org/) 1.5.2, for the game's music | BSD, 3 clauses; `COPYING` |
| `extern/libvpx` | the VP9 decoder of the WebM Project's [libvpx](https://chromium.googlesource.com/webm/libvpx) 1.15.2, those files unchanged, for the game's films; its `README.md` says what is left out | BSD, 3 clauses; `LICENSE`, with the project's grant for patents in `PATENTS` |
| `extern/zstd` | [Zstandard](https://github.com/facebook/zstd), its decoder | BSD, 3 clauses; `LICENSE` |
| `extern/mbedtls` | [Mbed TLS](https://github.com/Mbed-TLS/mbedtls) 3.6.7, its `library` and `include` folders unchanged, for the online rooms | Apache 2.0 or GPL 2.0 or later; `LICENSE` |
| `extern/libjuice` | [libjuice](https://github.com/paullouisageneau/libjuice) 1.7.4, its `src` and `include` folders unchanged, for the direct way between two players of an online room. Its source is at that address. One file is changed: [`extern/libjuice/paper_cut/agent.c`](../extern/libjuice/paper_cut/README.md) is built in place of `src/agent.c` and adds a relay-only mode that never sends a packet from the player's own internet address to another player. The changes are marked in the file and stay under libjuice's licence | MPL 2.0; `LICENSE` |
| `extern/zlib-ng` | [zlib-ng](https://github.com/zlib-ng/zlib-ng), for zip files | zlib; `LICENSE.md` |
| `extern/libs/audio_decoders` | [dr_flac and dr_mp3](https://github.com/mackron/dr_libs) by David Reid, and stb_vorbis of [stb](https://github.com/nothings/stb) by Sean Barrett, for the player's own music (stb_vorbis also for the sound of the opening film) | public domain, or MIT No Attribution (stb_vorbis: MIT); at the end of each file |
| `extern/libs/qrcodegen` | [QR Code generator](https://www.nayuki.io/page/qr-code-generator-library) by Project Nayuki, for a room's code | MIT; `LICENSE` |
| `extern/core/third_party/imgui` | [Dear ImGui](https://github.com/ocornut/imgui) by Omar Cornut, for the launcher and the pages | MIT; `LICENSE.txt` |
| `extern/paper_cut/assets/fonts` | the fonts [Fredoka](https://fonts.google.com/specimen/Fredoka), [Atkinson Hyperlegible](https://www.brailleinstitute.org/freefont/) and [Noto Sans](https://fonts.google.com/noto), also Noto Sans SC, TC and KR for Chinese and Korean | SIL Open Font License 1.1; an `OFL` file for each |
| `extern/paper_cut/assets/hd` | the network realesr-animevideov3 of [Real-ESRGAN](https://github.com/xinntao/Real-ESRGAN) by Xintao Wang, for HD textures, the same file as in Paper Cut | BSD, 3 clauses; `LICENSE-Real-ESRGAN.txt` |
| `extern/paper_cut/assets/controllers` | [SDL_GameControllerDB](https://github.com/mdqinc/SDL_GameControllerDB), the list of known controllers | zlib; `LICENSE` |
| `extern/paper_cut/archipelago` | data and logic of [ArchipelagoTTYD](https://github.com/jamesbrq/ArchipelagoTTYD) by jamesbrq | MIT; `docs/licences/ArchipelagoTTYD.txt` |
| `extern/paper_cut/src/common/online_roots.inc` | Mozilla's root certificates, from [curl's copy](https://curl.se/docs/caextract.html) of the list, to check that the relay is Cloudflare's | MPL 2.0 |
| `extern/paper_cut/settings/hd/hd_core.cpp` | the classic scaler for pixel art, written from the paper "MMPX Style-Preserving Pixel Art Magnification" by Morgan McGuire and Mara Gagiu (Journal of Computer Graphics Techniques, 2021), whose reference code is MIT | MIT; `docs/licences/MMPX.txt` |
| `extern/paper_cut/settings/features/linked_tex.cpp` | CityHash64 of [CityHash](https://github.com/google/cityhash) by Geoff Pike and Jyrki Alakuijala, Google, written again from its published algorithm | MIT; `docs/licences/CityHash.txt` |
| `features/gc_scripts/include/dolphin/gx` | two headers of [Aurora](https://github.com/encounter/aurora), `GXEnum.h` with small changes and `GXStruct.h`, for the names in the GameCube game's scripts | MIT; `docs/licences/Aurora.txt` |
| `extern/simde` | [SIMDe](https://github.com/simd-everywhere/simde), the console processor's vector instructions on a PC | MIT; `COPYING` |
| `extern/stb` | `stb_truetype.h` of [stb](https://github.com/nothings/stb) by Sean Barrett, with one change: a CFF table ends where the font says | MIT or public domain; `LICENSE` |
| `libs/lua` | [Lua](https://www.lua.org) 5.4.8 by Lua.org, PUC-Rio, for mods; `src/lua_port*` are additions, the same as in Paper Cut, partly made from Lua's `lstrlib.c` | MIT; `LICENSE` |
| `libs/rl_achievements` | [Recomp Achievements](https://github.com/elripalda/RecompAchievements) 1.2.0 by Ripalda, unchanged, the same copy as in Paper Cut: it tells RecompLauncher which achievements were earned | Recomp Achievements License 1.0; `LICENSE`. Its section 2 lets any game use it for free, decompilations by name, and an open-source game under the game's own licence |
| `libs/rl_achievements/third_party` | [cJSON](https://github.com/DaveGamble/cJSON), and the runtime of [rcheevos](https://github.com/RetroAchievements/rcheevos) | MIT; a `LICENSE` in each |
| `tools/shaders/translator` | the shader translator of Ryujinx, by the Ryujinx Team and contributors; our changes are marked `PCE` | MIT; `LICENSE.txt`, and `Spv.Generator/LICENSE` |

Names and file layouts from other projects:

| File | What it takes | From |
|---|---|---|
| `extern/paper_cut/settings/features/linked_tex.cpp` | the names of texture packs: Rice Video's, which GLideN64 reads too, with a checksum of the texture and of its palette in them (the code that works it out is our own), and those of Citra and Azahar (`tex1_<w>x<h>_<hash>_<format>`, and the options of `pack.json`) | [GLideN64](https://github.com/gonetz/GLideN64), [Azahar](https://github.com/azahar-emu/azahar) |
| `sdk/src/g3d` | the names of fields in the game's shader archives ([MODELS.md](MODELS.md)) | [BfshaLibrary](https://github.com/KillzXGaming/BfshaLibrary) by KillzXGaming, MIT; `docs/licences/BfshaLibrary.txt` |
| `sdk/src/fs/nup_file.cpp` | the layout of `.nup` files | the written description "NUP - NX Package Format", 1.0-draft, MIT; no program code of it is in here |
| `extern/paper_cut/settings/hd/remake_tex.cpp` | the layouts of BFRES and BNTX files | the community's descriptions of these formats |
| `extern/paper_cut/src/common/pm64*`, `extern/paper_cut/include/port/pm64*`, `features/linked_cartridge` | facts about Paper Mario 64: file formats, places in the ROM, numbers of sounds, songs, moves and animations, times and distances of moves; most song names; the letters and message numbers in `pm64_text_tables.inc` | the [Paper Mario decompilation](https://github.com/pmret/papermario), which has no licence; none of its program code is in here |

What the build tools put into the programs:

| Part | Where from | Licence |
|---|---|---|
| C and C++ libraries of [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) | the compiler's folder | Apache 2.0 with LLVM exceptions, `LICENSE.TXT`; mingw-w64's, `COPYING.MinGW-w64-runtime.txt` and `COPYING.winpthreads.txt` |
| [libadrenotools](https://github.com/bylaws/libadrenotools) with its linkernsbypass, on Android, unchanged | fetched by `CMakeLists.txt` | BSD, 2 clauses; `docs/licences` |
| [MoltenVK](https://github.com/KhronosGroup/MoltenVK), on Mac, iPhone and iPad | the Vulkan SDK or its release | Apache 2.0; `docs/licences/MoltenVK.txt` |
| [.NET](https://github.com/dotnet/runtime)'s runtime, in the shader tool | the package `microsoft.netcore.app.runtime.nativeaot.win-x64` | MIT; `LICENSE.TXT` and `THIRD-PARTY-NOTICES.TXT` in it |

`extern/core` and `extern/paper_cut` are our own, apart from what is listed above and in `extern/core/THIRD_PARTY.md`.
