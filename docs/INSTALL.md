# Installing Paper Cut Encore

Paper Cut Encore needs your own copy of the game. Nothing from the game comes with any download.

It also needs a graphics chip with Vulkan 1.3 (on Apple's devices, Metal). Many older phones and graphics cards don't have it, and can't run Paper Cut Encore.

## 1. Extract the files of your game

You need the files of your own Paper Mario: The Thousand-Year Door for Nintendo Switch, version 1.0.0 or 1.0.1.

Dump the game from your own Switch. Paper Cut Encore can read it in any of these forms, where it lies, without copying it:

- **A folder** with the game's extracted files: its RomFS, with the folders `map`, `character`, `sound` and `ui` in it. With the update extracted into
  it as well, that is version 1.0.1; without, it is 1.0.0. Both play.
- **Two folders**, one with the game (1.0.0) and one with the files of its update. Add the game's folder in the launcher, then the update's
  folder the same way. The update's files then count over the game's. If you add the update first, the launcher remembers it and asks for the
  game. When both lie in one folder, adding that folder is enough. To play without the update again, take the game off the list and add only
  its own folder.
- **One RomFS image**: a single plain file, often called `romfs.bin`. Add it with **A file...** on the Play tab, or add the folder it lies in.
  In place of either of the two folders above, an image works too.
- **A `.nup` file** made from your own copy. It is an open format without encryption and needs no keys. Add it like an image. One file may hold
  the game together with its update; two files, one for each, work like the two folders.

Paper Cut Encore asks for no console keys, and opens and decrypts no game packages (`.nsp`, `.xci`, `.nca` and the like). If your dump is one of
those, extract its RomFS first.

The one key in the source is the one this game uses for its own save files, so that saves can move between a Switch and Paper Cut Encore
([more](SAVE_FILES.md#the-key-of-the-save-files)).

## 2. Pick your download

Get it from
[Releases](https://github.com/LLCOOLT/paper-cut-encore/releases). `<version>` is the release number.

| You have | Download | Then |
|---|---|---|
| Windows PC | `paper-cut-encore-<version>-windows-x64.zip` | Unzip it anywhere and start `Paper Cut Encore.exe`. |
| Windows PC with an ARM processor (Snapdragon X) | `paper-cut-encore-<version>-windows-arm64.zip` | The same. |
| Mac with Apple silicon (M1 or newer) | `paper-cut-encore-<version>-macos-arm64.zip` | Unzip it and open `Paper Cut Encore.app`. |
| Mac with an Intel processor | `paper-cut-encore-<version>-macos-x64.zip` | The same. |
| Linux PC | `paper-cut-encore-<version>-linux-x64.tar.gz` | Unpack it and start `paper-cut-encore`. |
| Linux PC, one file | `Paper_Cut_Encore-<version>-x86_64.AppImage` | Allow it to run (`chmod +x`) and start it. |
| Linux PC, Flatpak | `paper-cut-encore-<version>-linux-x64.flatpak` | `flatpak install --user` with the file's name. |
| Linux on ARM (Raspberry Pi 5, Asahi) | the same three with `arm64` or `aarch64` in the name | The same. |
| Steam Deck | `paper-cut-encore-<version>-linux-x64.tar.gz` | See [Steam Deck](#steam-deck) below. |
| Android | `paper-cut-encore-<version>-android-arm64.apk` | Open it to install (allow "Install unknown apps" when asked). |
| Chromebook with an Intel or AMD processor | `paper-cut-encore-<version>-android-x86_64.apk` | The same. |
| iPhone, iPad | `paper-cut-encore-<version>-ios-unsigned.ipa` | See [iPhone](#iphone) below. |

Every download plays both versions of the game. On phones and tablets the app is called **PC Encore**. `SHA256SUMS.txt` on the same page has a checksum for each file.
[PLATFORMS.md](PLATFORMS.md) says what has been tested.

## 3. First start

The program isn't signed by Microsoft or Apple, so the system warns you the first time:

- **Windows:** "Windows protected your PC". Click **More info**, then **Run anyway**.
- **macOS:** "Paper Cut Encore.app can't be opened". Open **System Settings > Privacy & Security**, scroll down and click
  **Open Anyway**. (Before macOS 15: right-click the app > Open.)

Then the launcher opens. Add your game's folder (or its RomFS image or `.nup` file) on the **Play** tab, pick it and press **Play**. The first time, the game's shaders are made
for your graphics card, on your own device. It takes a few minutes, and longer on a phone: leave the program open. It happens
again only when a new version makes them differently.

**Android** asks for access to all files when your game's folder is outside the app. It is needed to read the game from there, and
can be taken back in the system's settings; then copy the folder into the app's own storage. For a RomFS image or a `.nup` file, add the folder it lies in.

## Steam Deck

Untested on a Deck.

1. Hold the power button > **Switch to Desktop**.
2. Download `paper-cut-encore-<version>-linux-x64.tar.gz` with the browser and unpack it into your home folder.
3. Start `paper-cut-encore`. Add your game's folder on the Play tab and play once: the shaders are made then.
4. In Paper Cut Encore: **Settings > General > More > Add to Steam**. Close Steam first (Steam > Exit), or the change is
   lost.
5. Use **Return to Gaming Mode** on the desktop. Paper Cut Encore is in your library under Non-Steam.

More in [STEAM_DECK.md](STEAM_DECK.md).

## iPhone

What it takes: a computer once, an Apple ID, and the IPA.

1. Install **AltStore** or **SideStore** on the phone (their sites have the steps; both need a computer the first
   time).
2. Open the IPA with it to install. On a free Apple ID the app has to be refreshed in AltStore or SideStore every
   7 days. Before it runs out, Paper Cut Encore reminds you (Settings > General > Install expiry). Refreshing, or installing
   a newer IPA over it, keeps your saves; only deleting the app loses them.
3. Copy your game's folder into the app's folder: the **Files** app > On My iPhone > **PC Encore**, or from a
   computer through Finder's device window (Files tab). A RomFS image goes there too, with `romfs` in its
   name or ending in `.bin`, and so does a `.nup` file; the launcher finds it by itself.
   You can also pick such a file with **A file** in the launcher: it is moved into that folder.
4. For updates, add Paper Cut Encore's source in AltStore or SideStore (Sources, +):
   `https://github.com/LLCOOLT/paper-cut-encore/releases/latest/download/altstore-source.json`

The iPad is untested.

## Updates

Windows, Mac, Linux and Android update from inside the game. The IPA doesn't update by itself: download the new file from the
release page (or let AltStore or SideStore do it). Saves, settings and mods stay. More in [UPDATES.md](UPDATES.md).

## If it won't start

- "Paper Cut Encore needs a graphics card with Vulkan 1.3": the message names the card it found, its Vulkan version and what is missing. It also says
  whether a newer driver helps or the card is too old, as far as that is known. Get drivers from the maker of the card. On phones only a
  system update brings a newer driver, and many older ones never get it. A phone with an Adreno chip may also take a driver of your own, such
  as Turnip: turn on **Custom GPU driver** in the settings, then pick one in **Settings > Graphics > GPU driver**. That is at your own risk.
- "The GPU driver ... isn't used any more": pick it again in **Settings > Graphics > GPU driver**.
- "Android doesn't let Paper Cut Encore read your game's files": allow it the access to all files in Android's settings.
- After a crash, the next start offers the crash report. It is `last_crash.txt` in your save folder ([SAVE_FILES.md](SAVE_FILES.md) says
  where that is). On Linux, `start_linux.txt` in the data folder says how far the start got.
- **Settings > General > Updates and help > Report a problem** gathers all of it for you.
- **Make a report file** (the launcher's About page, and Settings > General > Updates and help) zips your settings, system and last log for
  whoever is helping you. It holds no saves, and your name is taken out of folder paths.

## Help

- [Discord](https://discord.gg/qkSQuRPzcQ) for questions.
- [GitHub issues](https://github.com/LLCOOLT/paper-cut-encore/issues/new/choose) for bugs: say your platform, the Paper Cut Encore
  version and your game's version.
