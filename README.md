<p align="center"><img src="docs/images/banner@2x.png" alt="Paper Cut Encore" width="640"></p>

# Paper Cut Encore

Paper Cut Encore is a reverse-engineered reimplementation of the platform that the decompilation of the Switch version of Paper Mario: The Thousand-Year Door runs on. It builds that decompiled game code ([LLCOOLT/ttyd-nx](https://github.com/LLCOOLT/ttyd-nx)) for Windows, macOS, Linux, iOS and Android, with the graphics, audio, input and storage provided by a platform layer written for this project. It is not an emulator.

It is the companion to [Paper Cut](https://github.com/LLCOOLT/paper-cut), which does the same for the GameCube version.

[Join the Paper Cut Discord](https://discord.gg/qkSQuRPzcQ)

> [!IMPORTANT]
> This repository does **not** contain or provide any copyrighted game assets or any console keys. You are required to provide a supported copy of the game you own. Paper Cut Encore reads it on your device and never downloads game content.

> [!WARNING]
> Paper Cut Encore is in development. Expect bugs, and keep copies of your saves.

## Supported versions

| Release | Version |
|---|---|
| Nintendo Switch | 1.0.0 and 1.0.1 |

The game's files (its RomFS) have to be extracted into a folder, or lie in one plain RomFS image (`romfs.bin`) or in a `.nup` file made from your own copy. The game and its update can also be two separate folders. Paper Cut Encore asks for no console keys, and opens and decrypts no game packages. The one key in the source is the one this game uses for its own save files, so that saves can move between a Switch and Paper Cut Encore ([more](docs/SAVE_FILES.md#the-key-of-the-save-files)).

## Getting started

1. Download Paper Cut Encore for your platform from [Releases](https://github.com/LLCOOLT/paper-cut-encore/releases). [docs/INSTALL.md](docs/INSTALL.md) says how to install it.
2. Start it and add your game's folder to the launcher's library.
3. Pick it and play. The first start prepares the game's shaders, once.

Settings are in the launcher and in the game's Start menu. Controllers, keyboard and mouse, and touch all work. Saves and settings are in the `data` folder beside the program on Windows (`%LOCALAPPDATA%\Paper Cut Encore` when that folder can't be written), `~/Library/Application Support/PaperCut/PaperCutEncore` on macOS and `~/.local/share/PaperCut/PaperCutEncore` on Linux ([portable mode](docs/SAVE_FILES.md#portable-mode) keeps them beside the program there too; started from RecompLauncher, they are in the game's data folder there).

## What's new

Each version's changes, fixes and known issues are listed in its release notes on the [Releases](https://github.com/LLCOOLT/paper-cut-encore/releases) page. The newest is at the top.

## Features

Not all of these are finished or fully tested yet; online play is experimental and has only been tried with games on one computer.

- Any screen shape, from 4:3 to ultrawide, and any resolution
- High refresh rates, with smooth in-between frames over the game's 30 Hz logic
- Texture upscaling and display filters, such as CRT and paper grain
- Controllers, keyboard and mouse, and touch, all rebindable
- Co-op for up to four players, at home or online
- Accessibility options: captions for sound cues, colour-blind filters, larger text, menus read aloud and an action-command cue
- Mods: texture packs, music packs, text packs and Lua scripts
- Practice tools: a speedrun timer with LiveSplit support, save states and replays
- Extra modes, a randomizer and Archipelago
- Guests, music and places from the other Paper Mario games, from your own copies of them

## Platforms

| Platform | Notes |
|---|---|
| Windows | x86-64, played and tested the most; ARM64 untested on a device |
| macOS | Apple silicon, hardly tested; Intel untested on a device |
| Linux | x86-64, hardly tested; ARM64 untested on a device (tar.gz, AppImage, Flatpak; glibc 2.35+); Steam Deck untested |
| iOS and iPadOS | sideloaded; iPhone hardly tested; iPad untested |
| Android | arm64, tested in an emulator, untested on a device; x86_64 for Chromebooks, untested |

A graphics chip with Vulkan 1.3 is needed (Metal on Apple's devices). Many older phones and graphics cards don't have it.

## Building

See [docs/BUILDING.md](docs/BUILDING.md).

## Documentation

[Saves](docs/SAVE_FILES.md), [playing together](docs/PLAYERS.md), [online play](docs/ONLINE.md), [the built-in randomizer](docs/RANDOMIZER.md), [languages and translations](docs/TRANSLATIONS.md), [platforms](docs/PLATFORMS.md), [Steam Deck and controllers](docs/STEAM_DECK.md), [updates](docs/UPDATES.md), [modding](docs/MODDING.md), [Lua modding](docs/LUA_MODDING.md), [language packs](docs/LANGUAGE_PACKS.md), [testing](docs/TESTING.md), [features and modes](docs/FEATURES.md) and [the project's layout](docs/BUILDING.md#project-layout).

## Reporting problems

Open an [issue](https://github.com/LLCOOLT/paper-cut-encore/issues/new/choose) with your platform, the Paper Cut Encore version and your game's version. For help and discussion, join the [Discord](https://discord.gg/qkSQuRPzcQ).

## Contributing

Contributions must be your own work. Do not submit code or data taken from leaked or proprietary sources, or any game assets: see [CONTRIBUTING.md](CONTRIBUTING.md).

## Credits

- **The decompilation:** [LLCOOLT/ttyd-nx](https://github.com/LLCOOLT/ttyd-nx).
- **The platform layer** uses [SDL](https://www.libsdl.org/), [Dear ImGui](https://github.com/ocornut/imgui), [AngelScript](https://www.angelcode.com/angelscript/) and the shader translator of Ryujinx, by the Ryujinx Team and contributors.
- **The launcher's typeface:** [Fredoka](https://github.com/google/fonts/tree/main/ofl/fredoka), SIL Open Font License.
- **The settings page** follows the one in Dusklight, the Twilight Princess project on Aurora.

Paper Cut Encore is licensed under MIT; see [LICENSE](LICENSE). Third-party licences are listed in [docs/THIRD_PARTY.md](docs/THIRD_PARTY.md).

Paper Mario and The Thousand-Year Door are trademarks of Nintendo. Paper Cut Encore is an unofficial fan project and is not affiliated with, endorsed or sponsored by Nintendo. Please support the official releases.
