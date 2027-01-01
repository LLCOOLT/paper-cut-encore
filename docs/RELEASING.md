# Releases

Releases are on this repository's [Releases](https://github.com/LLCOOLT/paper-cut-encore/releases) page, one package for each system. The scripts only make files: signing with a key of yours, tagging, uploading and publishing is done by hand.

## Cutting a release

1. **The version.** Set `PCE_VERSION` in `game/include/encore/version.h`, in the form 1.2.3. All systems take theirs from there; phones also get a build number made of it, which has to grow with each release. Say what is new: a line for each headline in `features/paper_cut/whats_new.cpp` and on the launcher's card (`launcherNews` in `features/paper_cut/launcher_game.cpp`), and the notes in `docs/release_notes/VERSION.md`. Commit all of it.
2. **The program.** Build and link it from a clean checkout with its submodules, as [BUILDING.md](BUILDING.md#windows) says. Configure it with `-DPCE_PACKAGE=ON`, which leaves the names of your folders out of it.
3. **The shader tool,** once for each change to `tools/shaders`: `sh tools/shaders/package.sh`. If the change makes other shaders than before, raise the number of `STAMP` in `host/src/prepare.cpp`, so that every player's are made again.
4. **The package:** `python tools/release.py 1.2.3 --game <your own game folder>`. It makes `dist/paper-cut-encore-1.2.3-windows-x64.zip` and `dist/SHA256SUMS.txt`. Then the one for ARM64: the same with `--build` and `--shader-tool` naming those for it ([BUILDING.md](BUILDING.md#windows-on-arm)).
5. **Try it** as a player would, from another folder and with an empty data folder: `"Paper Cut Encore.exe" --prepare --game=<folder>`, then the same without `--prepare`.
6. **The other systems,** as below.
7. Make a draft release with the tag `v1.2.3`, upload the packages, `SHA256SUMS.txt` and `altstore-source.json`, paste the notes, publish. Keep the build folder: crash dumps can only be read with it.

`release.py` stops when a licence text is missing, when the build still has functions that nobody has written, and when a file has no place in a package: anything that comes from the game, keys, translated shaders, crash dumps, or a program that names the user's folder. With `--game` it also looks for pieces of the game's files in every file.

## The other systems

Each is built on its own system as [BUILDING.md](BUILDING.md) says, with the shader tool for it: `sh tools/shaders/native.sh linux-x64`, `osx-arm64`, `linux-bionic-arm64` (Android), and with `lib` behind it `ios-arm64`. Then `tools/release_others.py` looks through the files as `release.py` does, packs them into `dist/`, and adds their lines to `SHA256SUMS.txt`, which the updates inside the program check. Keep one `dist` folder for all of them, and run `release.py` first: it begins `SHA256SUMS.txt` anew, and the others add to it.

| System | Command | Signature |
|---|---|---|
| Linux | `release_others.py linux build-linux/paper-cut-encore build-linux/shader-tool --strip llvm-strip` | none. It makes a `.tar.gz` for players and a `.zip` that the program's own updates take: upload both |
| macOS | `release_others.py macos build-macos/paper-cut-encore.app` | see below |
| iOS and iPadOS | `release_others.py ios build-ios/paper-cut-encore.app` | none: AltStore and SideStore sign it for each player. It also writes `altstore-source.json` |
| Android | `release_others.py android port/android/app/build/outputs/apk/release/app-release.apk`, once for each processor | your key, below |

### Linux

A program runs only where the C library is as new as the one it was built with, so build on Ubuntu 22.04. `tools/linux_packages.py` then makes the AppImage and the Flatpak from the zip, for each processor.

### macOS

Players download one app for both kinds of Mac, `...-macos-universal.zip`. When the app asks for updates it takes the smaller package for its own processor, `...-macos-arm64.zip` or `...-macos-x64.zip`. So run the script three times: with each app alone, then with both. The last run changes the first app it is given, so give it copies.

Without a "Developer ID" the script signs the app for nobody ("ad hoc"), which a Mac with Apple silicon needs to start it at all. Players then have to allow it once in the system's settings. With a paid developer account, sign and notarize before the script packs it:

    codesign --force --deep --options runtime --timestamp --sign "Developer ID Application: NAME (TEAM)" paper-cut-encore.app
    ditto -c -k --keepParent paper-cut-encore.app notarize.zip
    xcrun notarytool submit notarize.zip --keychain-profile PROFILE --wait
    xcrun stapler staple paper-cut-encore.app

### Android

The usual app is for arm64: phones, tablets, headsets. `gradle -Ppce.abi=x86_64 ...`, with the shader tool `linux-bionic-x64`, makes the one for
Chromebooks with an Intel or AMD processor and for emulators; it has no graphics drivers of the player's own, which only Adreno has.

An app that isn't signed can't be installed, and an update has to be signed with the same key as the version before: keep the key and its passwords safe, for good, and never in this repository. Make one yourself with the JDK's `keytool`:

    keytool -genkeypair -keystore paper-cut-encore.jks -alias release -keyalg RSA -keysize 4096 -validity 10000

Then write a file outside the repository with four lines, `storeFile`, `storePassword`, `keyAlias` and `keyPassword` (NAME=VALUE), and name it in the build:

    PCE_ANDROID_SIGNING=/path/to/signing.properties gradle :app:assembleRelease

`assembleRelease` stops when no such file is named.

## Smaller updates

`release.py`, and `release_others.py` for Linux and Mac, also write a manifest for each package. With `--delta-from OLD.zip` (more than once for
several) they add a zip with only the files that changed since that release: its players download that one instead of all. Upload these files,
too; `SHA256SUMS.txt` names them.

## RecompLauncher

[RecompLauncher](https://recomplauncher.com) installs and updates the program from these releases, for the Nintendo Switch version of the game. The GameCube version is [Paper Cut](https://recomplauncher.com/game/paper-cut), a listing of its own. The launcher reads `recomplauncher.json`, at the top of the repository and in every package.

| What the launcher does | What the program does |
|---|---|
| asks for the player's folder | takes the RomFS, or a folder up to two above it, or a plain RomFS image, or a `.nup` file. `FindGame` in `host/src/launch.cpp` looks for the game's folders and tells the version by the size of one text file (`sdk/src/fs/rom_files.cpp`). 1.0.0 and 1.0.1 pass. `--update=FOLDER` lays the update's own files over them |
| runs `--prepare --game=FOLDER` | prints `progress NUMBER TEXT` lines. Where the folder can't be used, `wrong-input game REASON`. `progress 1 Already built` when there is nothing to do |
| looks for `{data}/shaders/prepared.txt` | writes it last, when all shaders are translated |
| runs `--game=FOLDER` | starts the game. Should the shaders be missing, it translates them first |
| sets `RECOMPLAUNCHER_DATA` | keeps `save` (with `settings.txt`), `shaders` and `logs` there. Without it they are in `data` beside the program |
| sets `RECOMPLAUNCHER_MODE=bigpicture` | starts in full screen |
| sets `RECOMPLAUNCHER=1` | shows no message boxes, and looks for no updates itself (`pce::IsStartedByLauncher`) |
| sets `RL_SESSION` | tells it the achievements (`extern/paper_cut/src/common/recomp_ach_pc.c`) |

Exit codes: 1 the folder can't be used, 2 the data folder can't be written, 4 the shaders could not be translated, 71 no Vulkan.

**Settings.** The launcher's page writes `settings.txt`. `recomplauncher.json` may only name settings that the program has; `python tools/release.py --check` compares names, values, defaults and exit codes.

**Achievements.** The launcher's own list is not in this repository's profile: it is uploaded in the launcher's developer hub. It is `docs/recomp_achievements.json`, which `python tools/recomp_achievements.py` makes from the game's own table (`kList` in `extern/paper_cut/src/common/achievements_pc.c`). Its events are the names that the game sends (`recomp_ach_pc.c`). When an achievement is added or changed, make the list again and upload it with the release that has it.
