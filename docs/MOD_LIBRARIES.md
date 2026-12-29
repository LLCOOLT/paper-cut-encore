# Mods in C or C++

A library can do what a script can't, and it can do anything a program can: also to your files. So it only runs after you
turned on libraries for mods, which are off at first, and only from people you trust. If Lua is enough, use that (LUA_MODDING.md).

    mods/NAME/mod.json
    mods/NAME/lib/windows-x64/NAME.dll     one folder for each system: windows-x64, windows-arm64, linux-x64, linux-arm64, macos

It is written against one header, `features/code_mods/papercut_mod_api.h`, which explains each function, and which is Paper Cut's:
only numbers and texts go to and fro, so nothing of the game's own classes is needed.

## Building one

`examples/mods/hello-library` is a whole one. With CMake and a C compiler, in that folder:

    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release

The library is then in `lib/SYSTEM`, and the folder without `build` and `src` is the mod. For one of your own, copy the folder,
change the names and the id in `mod.json`, and say where the header is: `-DAPI_FOLDER=.../features/code_mods`.

## What differs from Paper Cut

- The events `messageLookup`, `shop` and `formation` are never called, and the functions for Paper Mario 64's enemies and for
  things in rooms refuse. Texts are changed with `core->setText`.
- `advanced` finds the functions of this game that `features/code_mods/hooks.cpp` lists, under Paper Cut's names.
- `frame` is called twice in each of the game's 30 frames in a second, since mods are promised 60.
- The number of an item, a flag or a word is good until the program ends: ask for it by name each time.
- A library starts and ends with the program. The Mods page offers a new start after a change.
