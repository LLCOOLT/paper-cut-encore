# Changes to the game's source made here

Each one is a candidate for the decompilation, or belongs only here. Refreshing `game/` has to keep them.

| File | Change | For the decompilation? |
|---|---|---|
| `game/src/fs/manager.cpp` | Two explicit instantiations of libc++ 13's own functions are inside `#if MATCHING` | Yes |
| nine files with an empty `asm` for ARM only | Inside `#if MATCHING` | Yes |
| `as/proxy`, `nn/diag/diag_Abort.h`, `nn/gfx/gfx_Nvn.h`, `gfx/models/ext_obj.cpp` | `long` became `int64_t`, `size_t` or `uintptr_t`: it has 32 bits on Windows | Yes, the same types there |
| `pouch/pouch.cpp`, `pouch/switch.cpp`, `save/data/pouch.cpp`, `collision/mesh/mesh_data.cpp`, `wld/fld/col/manager.cpp`, `wld/fld/player/player.cpp` | Explicit instantiations of libc++ 13 internals are inside `#if MATCHING` | Yes |
| `lib/angelscript/include/as_proxy.h` | `long` became `int64_t` | Yes |
| every `begin().base()` and `end().base()` | `data()` and `data() + size()` | Only if it still matches |
| `global/c_b_shape_data.cpp`, `script/muj_20.cpp`, `gfx/models/default_obj.cpp` | Copies of libc++ 13 functions only when matching; portable builtins | Yes |
| `math/math.cpp` | Includes `pce/bessel.h` when built here | No |
| `lib/angelscript/source/as_callfunc_x64_mingw.cpp` | A safe caller for native functions under `#if ENCORE` | No, Windows only |
| `pouch/gsw_event.cpp`, `snd/gogo_s.cpp`, `util/handle.h` | Second copies of functions only when matching: Windows links just one | Yes |
| `save/data/archive.h` | Declares the version of `JsonReader::load` for text | Only if it still matches |
| `nn/diag/diag_Abort.h` | Includes `stdint.h` | Yes |
| `src/encore/` (new) and 19 files that refer to it | The global variables the decompilation only declares; names that are one object in the original are references to it | Partly: worth offering upstream |
| `snd/data/data.h`, `snd/evt/script.cpp` | The tables of voice, sequence and vibration states and the script reader's text buffer have the original's sizes (0x6000, 0x2800, 0x400 entries; 0x2000 characters): they were too small, which matching code cannot show. `tools/data/sizes.py` finds such tables | Yes |
| `main_loop.cpp`, `as/context.cpp` | A call to the port after each frame; the script engine's messages are printed | No |
| `lib/angelscript/source/as_callfunc_x64_mingw.cpp` | Objects returned to a script go through an aligned place | No, PC only |
| `wld/fld/mobj/manager.h`, `wld/btl/data/unit_data.h`, `wld/btl/data/blend_mm.h`, `wld/btl/data/data.cpp` | `wld::fld::mobj::g_Manager` is `wld::chr::g_Manager`, `g_DropDataRes` is `g_HeartParamDataRes`, `g_BlendMMDataRes` is `s_BlendMMDataRes`: one object each in the original (`tools/data/aliases.py`) | Yes |
| `wld/btl/seq_phase.cpp` | `GetFirstAttackWeapon` reads a table of its own for the hammer (`g_MarioWeaponFirstHammer`, at 0xecc230 in the original: first-strike weapons for the ultra and super hammer, the normal hammer last), not `g_MarioWeaponHammer`: matching code cannot show which table an instruction means | Yes |
