# The story run

`tools/story.py` plays the game from a new file to the credits, a segment at a time, each from the save that the one
before it wrote. The segments' scripts are core's (`extern/core/story`, made for Paper Cut on the GameCube game). Both
games tell the same story: the story numbers, the maps' and exits' names and the messages' labels are the same. The
maps' coordinates and the objects' names are not, so a segment that needs its own way here has a script of the same
name in this folder, used in place of core's.

    python tools/story.py --only 03 --start --headless      one segment, from its #start line
    python tools/story.py --from 01 --to 12 --headless      a chain through saves
    python tools/story.py --script FILE --fast --shots      any script, with pictures
    python tools/names.py MAP [WORD]                        what a map holds, by name

- Go by names: `BB_...` areas (often named after the event they start), `n_bero`/`e_bero`... exits, objects. `walk_to`
  finds its own way over the ground and jumps up steps.
- Steps: the list is in core's `src/story/player.cpp`. Coordinates are GameCube units, ten to one of this game's.
- A talk takes longer here than there: give `press_until_story` 20000 frames or more.
- When a step fails, the log lists the scripts that run and the game's function each waits in, and what is near.
- `#start` sets the story up for a segment on its own: map, story, partners, items. Flag numbers and `@groups` are the
  GameCube game's and are left out here; name this game's flags.

## Learnt on the way (pipes, floors, Plane Mode)
- A pipe to stand on is taken with A, not with the stick down: `enter NAME` does it (also onto a raised one).
- From story 11 to the Thousand-Year Door Professor Frankly walks along: a `#start` there needs `guest=12`
  (without him a scene's script crashes on a handle that names nothing).
- Moving floors are map objects: `wait_hit Mobj_NAME x >= N` waits for one, then walk on.
- A walk over a step edge that finds no way goes straight and may fall: `where` after it, and go by hand
  (`stick X Y FRAMES a` hops) on paper stairs.
- Plane Mode: stand on the panel, `press y`, then nose-up pulses (`hold left 30` when flying east). A `#start`
  needs `items=ITEM_KEY_PLANE`, or Y does nothing.
- Some of this game's maps lie as the GameCube's, only moved (tik_04: about 345 -25 130).
- A script function that never ends: `PCE_CALLS=NAME python tools/story.py ...` with `where all` in the script prints what the function
  NAME calls, its jumps and fixed numbers, and its variables now. Two such prints a few frames apart show which counter stands still.
- Plane Mode's lesson counts how long the nose is up (90, about 6 for `hold left 50`, `wait 50`); B ends the flight.
