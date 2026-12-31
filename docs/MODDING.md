# Mods

Paper Cut Encore loads mods from the **mods folder**. A mod is a folder, or a `.ttydmod` or `.zip` file, in it. Settings > **Games and mods > Mods** lists yours: each can be
turned on and off and moved up and down. Where two change the same thing, the upper one counts. "Open the mods folder" there
shows where the folder is: beside the program where it can be written to, else beside your saves (on a Mac and on phones).

## The mod manager

**Installing.** Drop it on the window, or press "Add a mod..." or "Add a folder...". It can be a mod's folder, a .zip, .ttydmod
or .7z (on a computer also a .rar), several mods in one, a folder of pictures, a language pack, a character pack, a .lua file, a
.json of the map editor, or one picture. A mod with the id of one you have takes its place, with its options and its place in
the list; the older one goes to `mods_old` beside `mods`. Nothing is deleted, and mods are never downloaded.

**When it counts.** Pictures, texts, sounds, music and Lua follow at once when you turn a mod on or off. Files, data and things
in rooms are new when the game reads them again: from the next room or battle. A few files are read only when the game starts,
and libraries start only then; the page says so and offers "Restart with mods".

Mods and patches for the GameCube game can't work: this is another program with other files.

## A mod

    mods/NAME/mod.json           its name, version, author and options; it may be missing
    mods/NAME/icon.png           its picture in the list
    mods/NAME/romfs/...          files in the place of the game's own, with the same folders and names
    mods/NAME/texts/*.txt        texts for every language; texts/fr/*.txt or texts/fr-CA/*.txt only for that one
    mods/NAME/patches/*.txt      numbers and names in the game's tables: MOD_DATA.md
    mods/NAME/maps/ROOM.json     things in a room, as the map editor writes them: MAP_THINGS.md
    mods/NAME/maps/ROOM.txt      the same, shorter, for a few simple changes
    mods/NAME/scripts/ROOM.as    what happens in a room, in the language of the game's own scripts
    mods/NAME/textures/...       pictures in the place of the game's textures
    mods/NAME/fonts/...          a font in the place of the game's
    mods/NAME/sounds/...         short sounds in the place of the game's
    mods/NAME/music/...          music in the place of the game's
    mods/NAME/creations/...      levels, Troubles, battles and enemies made in the game ("Bundle your creations")
    mods/NAME/lua/main.lua       a script: LUA_MODDING.md
    mods/NAME/lib/SYSTEM/...     a library: MOD_LIBRARIES.md
    mods/NAME/lang/...           the program's own menus in another language: LANGUAGE_PACKS.md
    mods/NAME/translation.txt    makes the mod a translation of the game: TRANSLATIONS.md

`examples/mods` has a small mod of each kind to copy from. "New mod" on the page writes one of your own to begin
with, and with it a folder `names`: what the game calls its items, enemies, attacks, shops and rooms, and the sounds you have
heard since the start.

### mod.json

    { "id": "me.my-mod", "name": "My mod", "version": "1.0", "author": "Me", "description": "What it does." }

The id tells an update from another mod, so keep it. The options are explained in LUA_MODDING.md.

### romfs/: game files

Mods made for the console or for an emulator have a folder `romfs`, too, and can be put in as they are, with the
folders around it. The game first looks for a packed file, `NAME.zst`. A mod may bring `NAME.zst` or just `NAME`. A file that is
cut short or isn't what its name says is left out, the game's own is used, and the page says which. Changes to the console's
program (`exefs`, `.ips`, `.pchtxt`) mean nothing here and are left out.

### texts/: text

Also for a translation into another language ([Translations](TRANSLATIONS.md)). Each line is `LABEL = text`, in UTF-8, with the labels of the
game's message files. `\n` is a new line and `\p` a new page. The game's tags are `{GROUP.TYPE}` or `{GROUP.TYPE:BYTES}`,
with the bytes in hexadecimal; `{/GROUP.TYPE}` ends a stretch. Letters that the game's font of your language doesn't have
need a font in `romfs`. Settings, General, Language can write a mod with all of the game's texts and their labels to begin
with. It is off until you turn it on.

### textures/: texture packs

`textures/TEXTURE.png` or `.dds` takes the place of the game's texture with that name, wherever it is used.
`textures/FILE/TEXTURE.png` counts only for the texture file of that name. A picture may be larger than the game's. A .dds
file is used as it is (RGBA, BC1 to BC5 or BC7, with its smaller sizes); a .png gets its smaller sizes when it is loaded.
"Dump textures" writes the game's own as .png files while you play, in folders that fit into `textures`. A texture with several
layers is a file for each, `TEXTURE.0.png`, `TEXTURE.1.png` and so on, all of the game's size; a layer without a file stays the
game's. The textures folder
that the page opens works like a mod's, for pictures that belong to none. While you play, a picture that you add, change or take
away is seen at once. Effects can only be changed with whole files
in `romfs`.

### fonts/: fonts

`fonts/YoshiFont_EN.ttf` (or .otf) takes the place of the game's outline font, from the next start. The other languages
have `YoshiFont_JP`, `YoshiFont_CN`, `YoshiFont_TW` and `YoshiFont_KR`. The game's fonts made of pictures (`.bffnt`) can only be
changed with whole files in `romfs/font`. Every font of a mod is checked before it is used, and one
that leads outside itself is left out; still, take fonts only from sources you trust, as with any file. Only pass fonts on
whose licence allows it.

### sounds/: sound packs

`sounds/SOUND.wav` (or .ogg, .opus, .mp3, .flac) plays wherever the game plays its short sound with that name, as
loud as the game wants it and from the same place. A .wav has 8, 16, 24 or 32 bits and at most 30 seconds; one with loop points
repeats between them for a sound that the game repeats, too. One that is too loud is made quieter. The log names each that
couldn't be read.

### music/: music packs

`music/TRACK.ogg` (or .opus, .mp3, .flac, .wav) plays in the place of the track, whatever the soundtrack is set to.
`tracks.txt` in your music folder lists the names; the program writes it when you play. A file repeats between its LOOPSTART
and LOOPLENGTH tags, those of a `.loop` file beside it, or as a whole.

### maps/ROOM.txt: rooms, the short way

Each line is one change, with the game's own names and the room's coordinates:

    item gift ITEM_USE_KINOKO 120 0 -40     an item to pick up, once in a file
    object NAME KIND X Y Z TURN             a block, a sign and so on, by the name of its kind
    move NAME X Y Z                         something of the room, to another place
    remove NAME                             something of the room, taken away

## Scripts

`scripts/ROOM.as` runs each time Mario comes into the room, `scripts/all.as` in every room. A script begins with
`void main()` and ends with the room. It is written in AngelScript, like the game's own scripts and those in `features`, and can
call what they call: `msg::Print("LABEL")` says a text, `next_frame()` waits. Mistakes are in the log, with their line.
Scripts don't run while one of the game modes is on. They reach deep into the game, so take them only from people you trust.

### New rooms

`mod.json` can name rooms of the mod's own, each with the looks of one of the game's:

    "maps": { "gor_99": {"files": "gor_01"} }

The name has three letters, `_` and two digits. The room begins empty: people, things and ways out come from
`maps/gor_99.json` and `scripts/gor_99.as`, and a pipe or a zone with `"to": "gor_99"` leads there. Parts of the model that
the other room's own script hides, such as a gate or a wall in front, stand there too: `hide_model` in the .json takes them away
(MAP_THINGS.md). A new room has no entrances with names; `"entrance": "*0,0,-30,180"` says the place (in this game's own
lengths) and the turn; keep off the ways out of a room of the game's, or he leaves it at once. The places in `maps/gor_99.json` are
those of the room it looks like. A file that was saved
in a room of a mod that is off begins in Rogueport. `examples/mods/hello-script` has both.

The program's log has a line for each mod, and one for everything it couldn't read, beginning with `[mods]`.
