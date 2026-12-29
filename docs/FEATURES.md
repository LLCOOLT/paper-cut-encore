# Features: options and modes

What the port adds to the game lives in `features/`, one folder for each feature. A folder can hold options, a mode, or
both. The game's own source gets only calls to the functions in `game/include/encore/features.h`.

## Add an option

`features/double_coins` is a whole one:

    options.txt             what the player can set
    double_coins.as         what it does (only if a script does it)
    texts/en.txt            what the menu says; fr.txt, en-GB.txt and so on add to it or replace parts

**1. Declare it** in `options.txt`:

    group = battle
    title = DOUBLE_COINS_TITLE
    script = double_coins.as
    battles = switch, off, DOUBLE_COINS_BATTLES

`group` is the page of the options menu: adventure, helpers, battle, extras, multiplayer, display, audio, controls,
accessibility, saves, tools or general. Every other line is an option, `NAME = KIND, DEFAULT, LABEL`, and there can be many:

| Kind | Example | Its value in the program |
|---|---|---|
| a switch | `battles = switch, off, LABEL` | 0 or 1 |
| a choice | `level = choice easy normal hard, normal, LABEL` | the place in the list, from 0 |
| a number | `speed = number 50 200 25, 100, LABEL` (from, to, step) | the number |
| a button | `reset = button, LABEL` | none: something is done when it is chosen |

**2. Name it** in `texts/en.txt`. An option needs its label and `LABEL_ABOUT`, a choice also one for each value:
`LABEL_EASY`. Every label begins with the folder's name in capitals.

    DOUBLE_COINS_TITLE = Double coins
    DOUBLE_COINS_BATTLES = Double coins
    DOUBLE_COINS_BATTLES_ABOUT = Battles give twice as many coins.

**3. Use it.** An option is called `FOLDER.NAME`. Where the game's source has to know it, ask there. That is all a simple
option needs, with no script and no `script` line:

    #include "encore/features.h"        (between #if ENCORE and #endif, like the call)
    if (pce_GetOption("double_coins.battles") != 0) {
        count *= 2;
    }

Or let the game say what happens, and a script decide. Double coins does that. The game, in three places where a battle
gives coins (such as `game/src/wld/btl/item/state/get.cpp`):

    #if ENCORE
        count = pce_RunEvent("coins", count);
    #endif

And the script, whose namespace is the folder's name:

    namespace double_coins {
    void coins() {
        if (option::IsOn("double_coins.battles")) {
            event::SetValue(event::GetValue() * 2);
        }
    }
    }

The event's name is the function's name, and needs no list anywhere: every option script that has a function `coins` gets
its turn. Such a function can't wait. Use `pce_RunEvent` for what happens now and then, and `pce_GetOption` for what is
asked in every frame. Scripts have `option::Get(key)`, `option::IsOn(key)`, `option::Is(key, "hard")` and
`option::Set(key, number)`.

A button calls the function of its name in the feature's options script (`void reset()`), or its `OnButton` in C++.

**C++ code of a feature** goes in its folder too (`features/NAME/*.cpp`) and is built with the game by itself.
`features/framework/kit.h` is there for it, so that no feature needs a call of its own in the main loop:

    #include "framework/kit.h"

    using namespace pce::features;

    EachFrame s_Frame([] { ... });                              after every frame, also on the title screen
    OnEvent s_Coins("coins", [](s32 value) { return value * 2; });    what a pce_RunEvent says, before the scripts
    OnButton s_Reset("my_feature.reset", [] { ... });           a button of the menu

It also has `IsInGame`, `IsFieldFree` and `GetPlayer`, `GetText(label, values)`, `ReadLines` and `WriteLines` for small
files in the save folder, and `OpenPage`: a message with a list of any length, in the game's window like the menu's. A page
opened by a button lies on top of the menu, and B leads back to it. The texts of the features are there once a file is
being played, not on the title screen before.

**Several people at once.** Nothing is listed in a common file: not the folder, its options, its texts, its events or its
C++ files. So each works in a folder of their own, and the only lines two can meet on are calls at the same place of the
game. Don't edit `encore/features.h` or `features/framework` for an option.

The values are in `settings.txt` in the save folder, apart from the player's save. It holds only what was changed. Lines of
features that aren't there stay in it, and a value that can't be counts as the default. Changing an option's name loses
what players have set.

## Add a mode

    tests/features/short_rush/mode.txt         what it is
    tests/features/short_rush/short_rush.as     what it does
    tests/features/short_rush/texts/en.txt     what it says

This example is among the tests; a mode for players has its folder in `features/`.

**The description** has three lines. The folder's name is the mode's id.

    title = SHORT_RUSH_TITLE
    about = SHORT_RUSH_ABOUT
    script = short_rush.as

**The script** is AngelScript, compiled when the mode starts. Its functions are in a namespace with the mode's id. All of
them are optional, take nothing and return nothing, and may wait (for a message, some frames, a character):

| Function | Called |
|---|---|
| `start` | once, when the player's file has been kept |
| `battle` | before each battle. It names the next one with `mode::Fight`. If it doesn't, the mode is over |
| `win` | after a battle that was won; then `battle` again |
| `lose` | after a battle that was not won, or that doesn't exist; the mode is over |
| `play` | instead of `battle`, for a mode that isn't a row of battles: see below |
| `leave` | at the end in every case; the place to show a result |

The heart of this short boss rush:

    namespace short_rush {
    void battle() {
        if (g_Beaten < BOSSES.length()) {
            mode::Fight(BOSSES[g_Beaten]);
        }
    }
    void win() { g_Beaten++; }
    }

HP, FP and items go from battle to battle by themselves, because the framework touches none of them. A mode that wants
Mario fresh each time calls `pouch::RecoveryMario(false)` in `battle`.

**A mode where Mario walks** has a function `play`. While it runs, Mario is free, and the game goes on as usual: doors lead
to other maps, enemies start battles. It is over when `play` is done, when `mode::End(won)` is called or when the time is
up. After `mode::End(true)` comes `win`, after `mode::End(false)` or the end of the time `lose`, both once. A game over
leads straight back, with neither. This one is won by reaching another map within a minute:

    namespace errand {
    void start() {
        mode::GoTo("hei_00", "");
        mode::SetTimeLimit(60);
    }
    void play() {
        while (pouch::GetMapName() != "hei_01") {
            next_frame();
        }
        mode::End(true);
    }
    void win() { msg::Print("ERRAND_WON"); }
    void lose() { msg::Print("ERRAND_LOST"); }
    }

**Other maps.** `mode::GoTo` works in every one of the functions, and `features/grand_tour` has a battle on each of its
maps. A mode never has to go back: at the end the game starts again where the player was.

**The functions a script can call** are the game's own, about 6,000 (search `RegisterGlobalFunction` in `game/src`), and:

| Function | |
|---|---|
| `mode::Fight(battle)` | chooses the next battle by the game's name for it, such as `tik_gesso` |
| `mode::GoTo(map, entrance)` | goes to a map and waits until Mario is there. The entrance is a name from the map's links, `""` for the first, or a place `"*x,y,z,angle"`. False if there is no such place; the log then names the entrances |
| `mode::End(won)` | the mode is over. In a row of battles only `leave` follows |
| `mode::IsOver()`, `mode::IsWon()` | what `End` or the clock said, for `leave` |
| `mode::SetTimeLimit(seconds)` | starts the game's count-down, on the screen; 0 takes it away. In a row of battles it is looked at after each battle |
| `mode::GetTimeLeft()`, `mode::GetTime()` | the seconds left (-1 without a limit), and those since the mode began |
| `mode::SetFree(free)` | lets Mario walk or stops him, for instance for a scene within `play` |
| `mode::SetText(label, text)` | gives a label of the mode's texts another text, for instance one with numbers |
| `mode::SetStarPoints(n)` | Mario's star points. A new level fills up his HP, so boss rush sets them to 0 before each battle |
| `mode::Log(text)` | a line in the program's log |

Texts are lines `LABEL = text`; `\n` is a new line. The game finds these labels wherever it takes a label:
`msg::Print("SHORT_RUSH_RESULT")`.

**A mode with choices, conditions or stronger enemies** is easier in C++ on `features/battle_kit`: pages with lists, any
battle or a mix of enemies, HP and strength in percent, the Glitz Pit's conditions, what happened in a battle, equipment
for practice, and records. `battle_kit.h` tells what there is, and `features/boss_rush` is an example. The script of such a mode
is only `wait(run("kit::main"))`.

## The menu

It is in the pause menu, not on the title screen: a mode needs a loaded file and gives it back afterwards, and the pause
menu is where the game has its own settings. On the page with the cogwheel, X opens it, in the game's message window with
its list. Modes and options appear in it by themselves. The options are on the page of their group; a feature with several
options gets a page of its own, named by its `title`. A change is written at once.

## Start a mode without the menu

`PCE_MODE=short_rush`, then load a file: the mode begins as soon as Mario can walk. `PCE_FEATURES` names the folder of
the packages; without it, it is `features` in the folder the program is started from. The log has a line for everything
that happens, beginning with `[mode]`. Errors in a script appear as `[script] NAME (line, column): ...`.

## What the framework does

`framework/mode.cpp` keeps a copy of the player's file (the pouch and all story flags) and starts `framework/run.as`, a
script itself, which stops Mario and calls the mode's functions. When it ends, for whatever reason, the screen goes dark,
the copy is put back, and the game's scene starts again on the player's map and place, as if the file had been loaded. So
characters, doors, the partner, clocks and everything else that a mode changed on a map are as in a loaded file. After a
return to the title, only the copy is put back. An error in one of the mode's functions ends only that function.
While a mode is on, nothing is saved, not even the copy that the game keeps for "try again". A lost battle leads back to
the field with 1 HP, by the switch the game itself has for battles that may be lost.

The events, in `game/include/encore/features.h` and `texts.h`:

| Event | Called by |
|---|---|
| `pce_FeatureFrame` | the main loop, after each frame |
| `pce_GetOption`, `pce_RunEvent` | the places in the game that an option changes |
| `pce_GetFeatureText` | the message system, for each text by its label |
| `pce_OpenMenu` | the settings page of the pause menu, when X is pressed |
| `pce_RestartGame` | the game's scene, when its map has ended |
| `pce_IsSavingAllowed` | the save code, before it writes |

Add an event when a feature needs it, and only the call goes into `game/`.

## Limits

- A map that a mode goes to is in the state that the player's story flags give it. A mode that needs another sets the flags
  before `mode::GoTo`; they are put back with the rest.
- What isn't in the player's file nor on a map stays as a mode left it, such as the game's own settings.
- The game holds the battles of one area at a time. The framework loads the area by the battle's name (`gon_11_...` is
  `gon`), so a battle whose name begins otherwise can only be used on a map of its own area.

## Test them

    python tools/check_features.py

It takes seconds, needs no game, and finds what neither the compiler nor the linker says when features made apart live in one
program: a script function registered twice (the game then refuses every script), the same type in one C++ namespace, a label or
an option that isn't there or is there twice, two folders for one feature. So name namespaces, script functions and files after
the feature's folder.

    python tests/features/run.py [TEST..]        with PCE_ROM set to your game files

It plays the short boss rush once to the end and once to a loss, with the automatic battle player. Each time it saves before the
mode begins and after it, and compares the two saves. `tests/features/taker` is a mode that spoils the file on purpose.
For a new mode, add a function like `won` to `run.py`: `play` starts the mode, makes the comparison and returns the log's
lines, which the function then looks at. With `settings=` it gets a settings file, and with `menu=` the
buttons to press. A missing text, an option that can't be
read or an error in a script fails every test.

`run.py together` plays the menu, a game over on another map, the grand tour and the time limit in one game, for a quick
look after a change of the framework.
