# Save files

The game has four files, as on the Switch. Paper Cut Encore keeps every save beyond those four in a library of its own. The files stay in the
game's own form, so they still move to and from a Switch or an emulator.

## Where they are

Everything is in the save folder: `save` in the folder `data`. Where `data` is:

| | |
|---|---|
| Windows | beside the program (`%LOCALAPPDATA%\Paper Cut Encore` when the program's folder can't be written) |
| macOS | `~/Library/Application Support/PaperCut/PaperCutEncore` |
| Linux | `~/.local/share/PaperCut/PaperCutEncore` |
| iPhone, iPad | the app's folder in the Files app |
| Android | the app's internal storage; **Back up everything** and **Send saves to another device** bring them out |
| RecompLauncher | the game's data folder there |

What is in the save folder:

    data00_0.bin to data00_3.bin   the four files, in the game's own form
    library/                       every save you made, each with a small picture
    file_backups/                  dated copies of each file, made at each save
    backups_import/                what an import replaced; "Restore a backup" lists it, too
    backups/                       what "Back up everything" writes
    settings.txt                   the settings
    mods.txt, mod_options.txt      which mods are on, in which order, and their options

## Portable mode

With an empty file named `portable.txt` beside the program, Paper Cut Encore keeps everything it writes beside the program too, in `data`,
so the whole folder can live on a USB stick or be copied to another computer. On Windows it does so without the file. Phones and tablets
have no such place. **Settings > Saves > Portable mode** does it for you, and copies your saves over at the next start; those in the
system's folder stay as they are. Started by RecompLauncher, the launcher's data folder wins. Updates leave `data` alone.

## The library (Saves > Saving > Save files)

With **Keep every save file** on, each save the game writes into one of its files is also copied to the library. The list shows each file's
picture, name and when it was saved.

## Moving saves

**From a Switch or an emulator.** Their files have the same names and form. "Import saves" finds them where you point, or in a
folder `import` that you make in the save folder. On a computer you can also drop a save on the window. One dropped on the launcher waits until
the game is at its title screen. **To** one: copy a `data00_N.bin` out while the game isn't running.

**From the GameCube game.** "Import saves" also reads .gci, .gcs, .sav and memory card images, and Paper Cut's own files. Mario's
and the partners' numbers, items, badges, letters, the story and the place come over; the few things that only one of the games
has don't. "Export saves" goes the other way. The file it comes from is only read, and the one it replaces is backed up first.

**To another device.** "Send saves" brings them over the same network, from one copy of the program to the other. No account
and no server is involved: one shows an address (and a picture of it for a camera), which is typed at "Receive saves" on the other.

## The key of the save files

The game encrypts its save files (AES-256-GCM), on a Switch as well as here. The key for that is part of the game's own code, the same in every
copy, and so it is in the source of Paper Cut Encore (`game/src/save/storage.cpp`). Without it no save could move between a Switch and Paper
Cut Encore: neither could read the other's files.

It opens this game's save files and nothing else. It is not a key of the console: no console keys are included, and Paper Cut Encore opens and
decrypts no game packages.

## Save states and rewind

A save state (Settings > Tools > Practice states) keeps the game where Mario stands, only on the field and only while he can move.
It belongs to this program and isn't a save file: save in the game, too. Rewind goes back some seconds on the field, or to the
beginning of a turn in a battle, and is forgotten when the room changes.
