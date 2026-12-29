# Lua mods

A mod (MODDING.md) can hold code in two ways:

    mods/NAME/mod.json                  id, name, version, author and options; it may be missing
    mods/NAME/lua/main.lua              Lua: safe, and the same on every computer
    mods/NAME/lib/windows-x64/NAME.dll  a native mod: C or C++, for what Lua can't do

The file formats and the names of the functions are Paper Cut's, so a mod can be written for both versions. What differs is
listed at the end. Everything is in Settings, Games and mods, Mods: which mods are on and their order, each mod's options, the
Lua console and the Lua dev mode. A mod that is turned on starts at once, one that is turned off stops.

## A mod in Lua

    -- mods/guards/lua/main.lua
    local guards = 0
    ttyd.on("guard", function(unit, superguard)
        guards = guards + 1
        if superguard then player.add_coins(1) end
    end)
    ttyd.on("hud", function()
        hud.text(20, 20, "Guards: " .. guards)
    end)

`main.lua` runs once, when the first game is loaded. It says with `ttyd.on` which functions are called when something
happens. Every mod has a Lua (5.4) of its own. There are `string`, `table`, `math`, `utf8`, `coroutine` and the basic
functions, but none for files, the network, the clock or the system. `require "a.b"` runs the mod's own `lua/a/b.lua`.

An error stops the mod, not the game. So does a call that takes more than a million instructions (ten million for `main.lua`),
five seconds or 32 MB of memory. `__gc` can't be used, as Lua sets no limit there. What mods print, and their errors, are in the Lua console and in the program's log,
in lines that begin with `[lua]`.

**Lua dev mode** starts a mod again by itself, within a second, when one of its files changes, and keeps the errors of stopped
mods on the screen. The mod's variables start over then, unless it hands them on:

    ttyd.on_reload(function() return {guards = guards} end,
                   function(kept) guards = kept.guards end)

### Events

| Event | Arguments | |
|---|---|---|
| `frame`, `frame_end` | | before and after each frame of the game, 30 in a second |
| `hud` | | the time to draw |
| `map_load`, `map_unload` | map | a room was entered or left, such as `gor_01` |
| `area_enter`, `area_leave` | area | the part of the name before the `_` changed |
| `battle_start`, `battle_end` | | |
| `turn_start` | turn | |
| `unit_spawn` | unit, kind, side | someone or something appeared in the battle |
| `damage`, `fp_damage` | attacker, target, damage | a hit; a number that is returned is used instead. The attacker is -1 when nobody hit |
| `guard` | unit, superguard | Mario or his partner guarded |
| `guard_result` | result | `battle.GUARD_NONE`, `GUARD` or `SUPERGUARD`; another can be returned |
| `command_level` | level | how hard an action command is, 0 to 6; another can be returned |
| `item_get`, `item_lose` | item | into Mario's things or out of them |
| `badge_equip` | badge, on | |
| `formation` | area, room, units | the fight of an enemy on the field is set up: `units` is the list of the kinds' names, as `battle.unit` gives them. Change it or return another, 1 to 5. A kind that no fight of the area has is left out; bosses and fights in a scene stay as they are |
| `enemy_changes` | area, kind, changes | an enemy enters an ordinary fight. Change the table or return another: `hp_add`, `hp_percent`, `atk_add`, `element` (-1: its own), `pierce`, and `hit` and `start`, each up to two of `{status =, chance =, turns =, strength =}`: what its attacks leave, and what it begins with |
| `state_load` | `"state"` or `"rewind"` | a save state was loaded, or the player let go of Rewind |

Several functions for one event each get the number the one before returned.

### Functions

| | |
|---|---|
| `ttyd.on(event, f)`, `ttyd.off(event [, f])` | listens, or no longer |
| `ttyd.log(...)`, `print(...)` | a line in the console |
| `ttyd.option(key [, default])` | an option of mod.json, as a number |
| `ttyd.message(label, text)` | another wording, up to 4000 letters, for a text of the game; without a text the game's own again, but without its colours and pauses |
| `ttyd.const(name)` | a partner's number (`PARTNER_KOOPS`); this version's name for an item or a flag, also for one of Paper Cut's (`ITEM_MUSHROOM` gives `"ITEM_USE_KINOKO"`); else nil |
| `ttyd.keep(save, load)` | `save()` returns what belongs to a save state or a moment of Rewind (no more than nil, booleans, numbers, texts and tables of them); `load(value, kind)` gets it back |
| `ttyd.frame()`, `ttyd.dev_mode()`, `ttyd.mod_id`, `ttyd.api`, `ttyd.frame_rate` | |
| `ttyd.game` | `"SWITCH"`; Paper Cut has the disc's id there |
| `player.stats()` | a table: `hp`, `max_hp`, `fp`, `max_fp`, `coins`, `level`, `star_points`, `sp`, `max_sp`, `bp`, `max_bp`, `star_pieces`, `shine_sprites`, `rank`, `jump_level`, `hammer_level` |
| `player.set_hp(n)`, `set_fp`, `set_max_hp`, `set_max_fp`, `set_coins`, `set_star_pieces`, `set_shine_sprites`, `add_coins` | |
| `player.pos()`, `player.set_pos(x, y, z)` | on the field |
| `player.partner()`, `player.partner_stats([id])`, `player.set_partner_hp(id, n)` | 1 Goombella, 2 Koops, 3 Bobbery, 4 Yoshi, 5 Flurrie, 6 Vivian, 7 Ms. Mowz |
| `items.count(item)`, `items.give(item)`, `items.take(item)`, `items.exists(item)` | |
| `items.held()`, `stored()`, `key_items()`, `badges()`, `equipped()` | lists of names |
| `flags.gsw(name)`, `set_gsw(name, n)`, `gswf(name)`, `set_gswf(name [, on])` | the story's words and flags. A new name (up to 40 letters, digits and `_`) stays in the player's file; `false` when it can't be taken |
| `flags.story()`, `flags.set_story(event)` | the story's event: its name and its number |
| `map.name()`, `map.area()` | |
| `map.place{type = "block", id = "mine", pos = {0, 60, 0}, item = "ITEM_MUSHROOM"}` | puts a thing (MAP_THINGS.md) into this room until Mario leaves it; false when there is no room for it now |
| `map.remove(id)`, `map.edits([room])` | takes one away again; how many things the mods' files have for a room |
| `battle.active()`, `turn()`, `units()`, `mario()`, `partner()` | units are numbers |
| `battle.unit(id)` | a table: `id`, `kind`, `display_name`, `alliance` (`battle.MARIO_SIDE`, `battle.ENEMY_SIDE`, or 2), `level`, `hp`, `max_hp`, `fp`, `max_fp`, `x`, `y`, `z` |
| `battle.set_hp(id, n)`, `set_max_hp(id, n)`, `set_fp(id, n)` | |
| `hud.text(x, y, text [, size [, color [, shadow]]])`, `hud.rect(x, y, w, h [, color])` | only in the event `hud`. 640 by 480 in the middle of the picture; -106 to 746 across reaches its edges. Colours are `0xRRGGBBAA`. Boxes that fill the picture more than eight times are left out |
| `rules.set("challenge_ohko", 1)`, `rules.get(key)` | any hit defeats Mario or his partner; `nil` takes a rule back, and the player's setting counts again |
| `rules.set("challenge_guard", n)` | 1: only superguards, 2: no guards at all |
| `rules.set("challenge_commands", n)`, `rules.set("challenge_no_battle_items", 1)` | as the challenges of these names in the settings |
| `rules.set("pm64_enemies", n)`, `rules.set("pm64_only", 1)` | with Paper Mario 64 linked: its enemies in a quarter (1) to all (4) of the fights; and only they |
| `looks.costumes()`, `looks.costume()`, `looks.set_costume(name)` | Mario's costumes. `false` for none, `nil` for the player's own choice again |
| `looks.skins()`, `looks.skin(partner)`, `looks.set_skin(partner, name)` | the same for the partners' looks from the player's skins (SKINS.md) |
| `pm64.linked()`, `ready()`, `active()`, `enemies()`, `cousin(kind)`, `kind(name)` | Paper Mario 64's enemies: whether they can come, their names, and which of this game's stands for which |

### Options

    { "id": "me.guards", "name": "Guards", "version": "1.0", "author": "Me",
      "options": [
        {"key": "shown", "label": "Show the number", "type": "bool", "default": true},
        {"key": "size", "label": "Size", "type": "int", "min": 10, "max": 40, "default": 18},
        {"key": "corner", "label": "Corner", "type": "choice", "choices": ["Left", "Right"], "default": 0} ] }

They stand under the mod on the Mods page, and their values in `mod_options.txt` of the save folder.

## Party modes

A mod can bring a party mode for everyone in an online room. `examples/mods/party-tag` is one. The host starts it in Settings,
Multiplayer, "Mod party modes", after turning on "Party modes from Lua mods". Every player needs the same mod with the same
files and the same switch; who hasn't is left out.

    party.mode{ id = "tag", name = "Tag", rules = "...", players = 2, report_every = 15,
                start = f, frame = f, report = f, hud = f }

| function | runs | |
|---|---|---|
| `start(players)` | at the host's | returns the first state, a table |
| `frame(state, reports, seconds)` | at the host's, in every frame | `reports[player]` is what that player's `report` said last. The state it returns, or has changed, goes to everyone |
| `report()` | at everyone's, every `report_every` frames of 60 in a second | returns what the host has to know: at most 512 bytes |
| `hud(state, me)` | at everyone's, in every frame | draws the mode |

`party.finish{{player = 1, score = 30, text = "coins"}, ...}` ends it, the best first; everyone sees the results.
`party.players()`, `me()`, `host()`, `name(player)`, `running()` and `seconds()` tell the rest. A state is at most 4000 bytes of
tables, texts, numbers and booleans.

## A native mod

A library in C or C++ can do what a script can't: MOD_LIBRARIES.md.

## What differs from Paper Cut

- Items, kinds of enemies, flags and words go by the names of this version (`ITEM_USE_KINOKO`) and not by numbers.
- The game has 30 frames in a second, not 60.
- `apart` of `party.mode` means nothing: the host says for his room whether each player
  is in a game of their own.
- `battle.kind_name(kind)` gives the same name back, or nil. `battle.unit` gives the kind's name as `kind` and `name`, and `pm64.kind` gives a name and no number.

## How it is made

`features/code_mods/events.cpp` compares the game after each frame with the frame before and tells the mods what is new. Only
the numbers a mod may change are asked for by the game itself (`game/include/encore/code_mods.h`). `game.cpp` is the one file
that touches the game's classes for the mods; the Lua functions (`lua_api.cpp`) and the native tables (`native.cpp`) both
stand on it. `lua_host.cpp` keeps the mods apart and within their limits. Lua is in `libs/lua`.
