# Building Paper Cut Encore

One build plays both versions of the game (1.0.0 and 1.0.1), and has the launcher. No part of the game is needed to build; to play you need the
files of your own copy.

The game code in `game/` is C++, from the decompilation in [LLCOOLT/ttyd-nx](https://github.com/LLCOOLT/ttyd-nx). The Switch platform under it (graphics,
audio, input, storage) is replaced by this project's own (`sdk/`, `host/`), on Vulkan and SDL 3. Every system needs Clang.

    git clone --recurse-submodules https://github.com/LLCOOLT/paper-cut-encore.git && cd paper-cut-encore

## The shader tool

The game's shaders are made on the player's device by a program of its own, which each package carries.
[tools/shaders/README.md](../tools/shaders/README.md) says how it works. It needs a .NET 10 SDK, on any computer.
`package.sh` also needs the C++ build tools of Visual Studio (for their linker), and `native.sh` a `clang` in the path. The first time, both get
Microsoft's compiler package from nuget.org:

    sh tools/shaders/package.sh                    # Windows
    sh tools/shaders/native.sh linux-x64           # the others: linux-x64, linux-arm64, osx-arm64, osx-x64
    sh tools/shaders/native.sh linux-bionic-arm64  # Android
    sh tools/shaders/native.sh ios-arm64 lib       # ios-arm64, iossimulator-arm64

`native.sh` leaves its parts in `local/shaders/native/`, and the builds below link them on the system itself. Without them everything
builds, with a warning, and that program can't make the shaders.

## Windows

Needs Git Bash, Python 3, CMake, Ninja, [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) and the [Vulkan SDK](https://vulkan.lunarg.com/).
`tools/env.sh` holds the paths of these tools. Write your own into `local/env.sh`, which git leaves alone:

    export PCE_MINGW="C:/tools/llvm-mingw" PCE_VULKAN="C:/VulkanSDK"
    export PCE_CMAKE="C:/Program Files/CMake/bin/cmake.exe" PCE_NINJA="C:/tools/ninja.exe"

Without the second line, `PCE_CMAKE` is the CMake of Visual Studio 2022's Build Tools, and `PCE_NINJA` the `ninja` in the path.

SDL is built once, on its own. In Git Bash:

    . tools/env.sh
    "$PCE_CMAKE" -S extern/SDL -B build-sdl3 -G Ninja -DCMAKE_MAKE_PROGRAM="$PCE_NINJA" -DCMAKE_TOOLCHAIN_FILE="$PWD/cmake/mingw-x86_64.cmake" -DCMAKE_BUILD_TYPE=Release -DSDL_SHARED=OFF -DSDL_STATIC=ON
    "$PCE_NINJA" -C build-sdl3 SDL3-static

Then the program:

    . tools/env.sh
    "$PCE_CMAKE" -S . -B build-win -G Ninja -DCMAKE_MAKE_PROGRAM="$PCE_NINJA" -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-x86_64.cmake -DCMAKE_BUILD_TYPE=Dev
    "$PCE_NINJA" -C build-win objects
    python tools/link.py

### Windows on ARM

The same llvm-mingw builds for ARM64, on any PC:

    . tools/env.sh; export PCE_ARCH=aarch64
    "$PCE_CMAKE" -S extern/SDL -B build-winarm-sdl3 -G Ninja -DCMAKE_MAKE_PROGRAM="$PCE_NINJA" -DCMAKE_TOOLCHAIN_FILE="$PWD/cmake/mingw-arm64.cmake" -DCMAKE_BUILD_TYPE=Release -DSDL_SHARED=OFF -DSDL_STATIC=ON
    "$PCE_NINJA" -C build-winarm-sdl3 SDL3-static
    "$PCE_CMAKE" -S . -B build-winarm -G Ninja -DCMAKE_MAKE_PROGRAM="$PCE_NINJA" -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-arm64.cmake -DCMAKE_BUILD_TYPE=Dev
    "$PCE_NINJA" -C build-winarm objects
    python tools/link.py build-winarm

Its shader tool: `sh tools/shaders/package.sh win-arm64`, which needs Visual Studio's ARM64 build tools.

## macOS

Needs Xcode (or its Command Line Tools), CMake, Ninja, and MoltenVK 1.3 or newer (from the Vulkan SDK or Homebrew; `-DPCE_MOLTENVK_LIB=FILE` names another).

    cmake -S . -B build-macos -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/macos.cmake -DCMAKE_BUILD_TYPE=RelWithDebInfo
    ninja -C build-macos

For Macs with an Intel processor add `-DCMAKE_OSX_ARCHITECTURES=x86_64`, in a build folder of its own; the shader tool is `osx-x64`.

## iOS and iPadOS

Needs the same tools as macOS, with Xcode, and MoltenVK 1.3 or newer as a static library for iOS, from the Vulkan SDK or
[its releases](https://github.com/KhronosGroup/MoltenVK/releases).

    cmake -S . -B build-ios -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/ios.cmake -DCMAKE_BUILD_TYPE=RelWithDebInfo
    ninja -C build-ios

If the build says that it found no MoltenVK, name the file: `-DPCE_MOLTENVK_LIB=/path/to/libMoltenVK.a`. The app can't draw without it.

`-DPCE_IOS_PLATFORM=SIMULATOR` builds for the simulator. Without `PCE_IOS_CODESIGN_IDENTITY` and `PCE_IOS_PROVISIONING_PROFILE` the app is
unsigned, as AltStore and SideStore want it.

## Linux

Needs Clang 17 or newer with lld, libc++ and libc++abi as static libraries (`libc++.a` and `libc++abi.a`; on Ubuntu and Debian in
`libc++-dev` and `libc++abi-dev`), CMake, Ninja, Python 3, the Vulkan headers and what SDL 3 asks for (its
[list](https://wiki.libsdl.org/SDL3/README-linux)).

    cmake -S . -B build-linux -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/linux-clang.cmake -DCMAKE_BUILD_TYPE=Dev
    ninja -C build-linux

`-DPCE_ARM_SYSROOT=FOLDER` builds for ARM64 on a PC (`cmake/linux-clang.cmake`); the shader tool is `linux-arm64`.

## Android

Needs JDK 17, Gradle 8.9 or newer (the repository has no wrapper), and the Android SDK with platform 35, NDK 27.2.12479018 and CMake 3.25 or newer.

    cd port/android
    gradle :app:assembleDebug

`-Ppce.jobs=4` limits the compilers that run at once. A release needs your own key: [RELEASING.md](RELEASING.md#android).

## Project layout

| Folder | What it holds |
|---|---|
| `game/` | The game's source, from the decompilation; `game/UPSTREAM` names the commit |
| `sdk/` | Our own versions of the system libraries that the game calls |
| `host/` | The window, graphics, sound and input of the computer it runs on |
| `features/` | Modes and features |
| `extern/core/` | Smaller parts made to be shared with Paper Cut: Archipelago, saves, updates, the story player |
| `extern/paper_cut/` | The settings, launcher and features shared with Paper Cut |
| `port/` | What only one system needs: Android, iOS, macOS, Linux |
| `tests/`, `tools/` | Tests, and the scripts for building and testing |
