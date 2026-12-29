# Things in rooms

`mods/NAME/maps/ROOM.json` puts things into a room and changes what is there. The map editor (Settings, Games and mods) writes
such files; they can also be written by hand, and are Paper Cut's own format. `ROOM` is the room's name, such as `gor_01`.

    {
      "room": "gor_01",
      "things": [
        {"type": "pipe", "pos": [100, 0, 50], "to": "gor_02", "entrance": "w_bero"},
        {"type": "heart_block", "pos": [0, 60, 0], "price": 10, "when": {"story": 20}},
        {"type": "block", "pos": [-60, 60, 0], "item": "ITEM_MUSHROOM", "flag": {"gswf": 6000}},
        {"type": "switch", "pos": [150, 0, 0], "shows": ["secret"]},
        {"type": "pipe", "id": "secret", "hidden": true, "pos": [200, 0, 0], "to": "tik_01", "entrance": "dokan_1"},
        {"type": "npc", "model": "c_kinopio", "pos": [-100, 0, 80], "ry": 90, "say": "Welcome!<p>Have a look."}
      ]
    }

Lengths are the GameCube game's: ten of them are one of this game's own (which `maps/ROOM.txt` and Lua's `player.pos` use).
Items, flags and steps of the story have Paper Cut's names or numbers.

| type | what | fields |
|---|---|---|
| `pipe` | a pipe to another room; `pos` is the floor under it | `to`, `entrance` |
| `save_block`, `heart_block` | the game's Save and Heart Blocks | `price` in coins |
| `jump_stand` | a jump stand | `power` (130); `to`, `entrance` to be thrown into another room |
| `block`, `badge_block` | a ? block, a badge block | `item`, `flag` |
| `brick`, `hidden_block` | a brick block, a ? block that isn't seen | `item`, `flag` |
| `switch` | a blue switch | `flag`, `shows`: the ids of what appears |
| `sign` | a signboard | `say` or `text` |
| `item` | an item on the floor | `item`, `flag`: set once it is taken |
| `coin` | a coin on the floor | |
| `npc` | a character by its model | `model`, `ry`, `say` or `text`, `shop`: up to 8 items |
| `enemy` | an enemy with one of the area's battles | `battle` or `target`, `ry` |
| `zone` | walking into it leads to another room | `radius` (40), `to`, `entrance` |
| `exit` | a way out of the room leads elsewhere | `target`, `to`, `entrance` |
| `hide_model`, `show_model` | a part of the room's model | `target` |
| `hide_collision`, `show_collision` | a part of what can be walked on or into | `target` |
| `remove_mobj`, `remove_npc`, `remove_item` | something of the room, taken away | `target` |
| `move` | something of the room, to another place | `target`, `pos` |
| `music` | the room's music | `target`: the track's name |
| `light` | 1 night mist, 2 white haze, 3 dusk, 4 alarm, 5 deep red | `light` |

For every thing:

- `id`: a name of its own, for `shows` and for Lua. `hidden`: it isn't there until a switch shows it.
- `when`: `story` (at least) and `story_below`, `gswf` or `gswf_off` (a flag that is set or isn't), `gsw` with `gsw_min`.
- `uses`: `{"gsw": n, "value": v}`, a number that is saved when Mario goes through a pipe, a zone or off a jump stand.
- `say` has the words themselves, with `<p>` for a new page. `text` has the label of a text, for more than one language.
- `flag`: `{"gswf": n}` stays in the player's file. A block without one is full again each time.

A room takes up to 128 things. One with a mistake is left out; the page shows the first, and the log all of them.
