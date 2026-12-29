# The parts shared with Paper Cut

A folder of Paper Cut Encore, made so that Paper Cut can use the same files. Nothing here belongs to one engine: a game's
engine implements a small interface and builds these files with its own. Encore's `CMakeLists.txt` does that
([how to build it](../../docs/BUILDING.md)).

| Folder | What |
|---|---|
| `include/pcc` | the interfaces |
| `src/achievements` | per-save achievement state, progress counters, worn-item tracking, persistence, and unlock queue |
| `src/archipelago` | the client for Archipelago multiworlds (and WebSocket client) |
| `src/audio` | music files the players bring (BRSTM, Opus) and a surround mix for headphones |
| `src/base` | what the other modules share: JSON, paths and files, sockets, report scrubbing, the log |
| `src/files` | the launcher's file browser: folder lists, starting places, parents, mounted drives |
| `src/launcher` | shared Dear ImGui launcher UI, styling, branding, and stage |
| `src/leaderboard` | local leaderboard storage, ranking, tie-breaking, and text serialization |
| `src/net` | web requests (HTTPS and LAN HTTP), and looking for, checking and installing updates |
| `src/online` | non-blocking WebSocket client for multiplayer relay rooms |
| `src/overlay` | colour-blind filter matrix, controller input display layout, and frame-time performance overlay |
| `src/saves` | the data folder, saves that a crash cannot spoil, backups, moving to another device |
| `src/settings` | setup-code codec (`PCSET1:`), changed-settings diff helpers, and translation table loader |
| `src/story` | plays a game's story from a script: the steps, the messages, finding the way over a map |
| `src/streaming` | LiveSplit Server TCP client and local HTTP server for the OBS browser-source overlay |
| `story` | the scripts of a run from a new file to the credits, in segments; made for Paper Cut |
| `tools/story_runner.py` | runs the segments one after another, each from the save of the one before |

Coordinates in scripts and interfaces are the GameCube game's units. A step for one engine alone starts with `@` and
the engine's name (`@encore press a`); an engine can also have a script of its own in place of one of ours.

## Modules

Every folder in `src` is a module and becomes a library, `pcc_NAME`. `CMakeLists.txt` finds them by itself: adding one
changes no file that is there already, but for its part of `THIRD_PARTY.md`.

- `include/pcc/NAME.h` is the interface. What a module needs of the game (a setting, a folder, a message to show) is a
  parameter or a small interface there; it never includes a header of a game.
- `src/NAME/*.cpp` and `*.c` are the sources. System headers, and any `#ifdef` for a system, stay in one file,
  `src/NAME/system.cpp`.
- `src/NAME/module.cmake`, if there is one, adds what else the library needs, for example
  `target_link_libraries(pcc_NAME PRIVATE pcc_other)`. Every module has `pcc_base` already.
- `tests/NAME/*.cpp` are the tests, each file a program of its own that uses `tests/check.h` and runs in an empty folder.
  They use made-up data, and the network only on 127.0.0.1.
- Code that isn't ours goes into `extern`, with its licence, is built by the `module.cmake` of the module that uses it,
  and is listed in `THIRD_PARTY.md`.

These tests can be built and run without the game. In this folder, with CMake 3.25, Ninja and Clang in the path (on Windows,
llvm-mingw's `bin`):

    cmake --preset default
    cmake --build --preset default
    ctest --preset default

The program adds this folder with `add_subdirectory` and links the modules it wants; the tests are then left out. A game can also
compile a module's sources itself, with `include` in its include path and those of `src/base` if the module uses them.
At the start it calls `pcc::SetLog` to get the log lines.

## Audio

`pcc/audio.h` opens a file as a `Stream` of 16-bit stereo that reads and seeks; loops, volumes and mixing are the
game's. Files may be damaged: they are refused with a reason, or play as far as they go. It has no code for one system.

| Part | Paper Cut | Encore |
|---|---|---|
| BRSTM, DSP-ADPCM | Super Paper Mario's music and sounds from the player's disc | used for custom BRSTM music files on non-Windows hosts (`OpenHostMusicFile`); its game mixer decodes its own wave ADPCM |
| Opus in the Switch's container | the remake's music, from a folder the player picked | used for custom `.lopus`/`.opus` music files on non-Windows hosts; its game streams still use Encore's windowed reader with archive loops |
| Ogg Opus | the players' own music | used for custom `.opus` music files on non-Windows hosts via `OpenHostMusicFile` |
| Headphones | its surround mix at 32 kHz | uses it at 48 kHz via `host/src/headphones.h` |

Encore's archives, waves, resampler, effects and output stay in Encore, as Paper Cut has other ones for all of them.
Super Paper Mario's streams marked 44100 Hz play at 22050 Hz in that game; `StreamInfo` has the file's number, and the
game that plays them halves it.

The Opus parts need libopus, which the including program supplies: core has no copy. Version 1.5.2 is tested. Only public
functions are used, so RFC 6716's reference decoder does as well, though a few of the tests need 1.5.2's exact seeks. In
CMake, make a target `opus` before adding core, with the folder of `opus.h` in its interface. A game that compiles the
sources itself puts that folder in the include path, or leaves out the three files with `opus` in their names. For core's
own tests, give the first `cmake` command a decoder-only source folder (`include`, `celt`, `silk`, `src`), as Encore's
`extern/opus` is:

    cmake --preset default -DPCC_OPUS_FOLDER=FOLDER

Without libopus these parts are left out, with a warning, and their test counts as skipped.

No game files, and nothing taken from one, belong here.
