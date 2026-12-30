# Pictures between the game's own

The game calculates and draws 30 times a second. With Display > Pictures a second above 30, more pictures are shown, and each one in
between is a real drawing of the scene at a moment between two frames of the game. The code: `host/src/vulkan/replay.h`, `replay.cpp`
(what moves, the second recording) and `replay_show.cpp` (when each picture is shown); `sdk/include/pce/in_between.h` is what the game's
data says about itself.

## The choice: the frame's commands again, not the scene again

There were two ways: to let the game draw its scene again with everything put part of the way, or to run the commands of the frame again
with other numbers. The second was taken, for what the code looks like:

- `gfx::Manager::draw` hands over one list of commands for each frame (one for each eye with Stereo 3D), all through
  `vk::Renderer::Submit`, and presents once. World, battles, menus, text and effects are all in it.
- What moves is in uniform and vertex buffers that the game keeps twice and writes in turn: `gfx::UniformBuffer`, `gfx::Camera`, the
  blocks of `nn::g3d` models (skeletons, shapes, materials), and the effects' buffer of `nn::vfx`. So last frame's numbers for the same
  thing can be found by the address of the other buffer. The effects' bytes have a new place each frame; `nn::vfx` gives them names.
- Running a list again calls none of the game's code. Random numbers, timers, heaps and sounds can't be touched by it.
- Drawing the scene again would need every class with a `draw` or `calc` to be safe to call twice.

## A frame

1. `Record` walks through the list before it is run: the bytes of every range it binds, the targets it draws to, and which of those are
   read or only partly drawn over, so that the frame before still counts in them.
2. `Plan` finds each range in the frame before and sorts out which numbers are to be part of the way. Integers, colours in one word and
   handles stay as they are. A camera is put together again from its view and projection. Matrices that turn or go too far at once, texture
   moves that aren't steady (drawings of a sheet) and things without a partner stay as the game's frame has them.
   Lists that only hold what is in view (plants, crowds, lamps, decals, reflected shapes) say which thing is where in them
   (`TellOrder`, `TellLists`, `TellThing`), as one that leaves the view moves all after it. The parts of a paper character all move or
   none does (`TellFigure`), and handles of textures, which look like numbers, are known by `TellHandle`.
3. The list is recorded a second time, with those ranges in a buffer of ours and a double of every target.
4. The frame's own commands run as always. Before them, what is in the targets that count is copied, so that every picture in between
   begins with it: effects that use the frame before run on from the same state each time and never twice in a row.
5. For each picture the numbers that move are written, and the second recording runs.

A cut (the camera jumps, turns too far or zooms at once, or few things have a partner) has no pictures in between: the one before stays
until the next.

## When they are shown

The game goes on at its own pace. Its pictures are shown a few milliseconds later than they would be, so that those on the way to them can
be made: only as long as that takes. Rates that aren't multiples of 30 have an even grid of their own.

The game comes first. A picture in between is only drawn when the graphics card has done both the last of them and the game's own newest
frame, so at most one is ever in the queue before the game's work. When the game's frames come late more often with them than without,
fewer are asked for, down to none for a moment, and more again later.

What tells the player when to press in an action command (lamps, buttons, counted presses) changes with the game's own picture: a frame
in which one changes gets none before it (`HoldPicture`, called in `features/smooth_motion`).

## What still moves 30 times a second

- What Paper Cut's `features/hud` draws over the finished picture (notices and the like): it is one drawing for each of the game's frames.
- Drawings of a sheet, things that appear or go, turns of more than about 66 degrees in a frame, and moves that look like being put elsewhere.

## For tests (environment)

- `PCE_BETWEEN_SHOWN=folder` with `PCE_FAST`: every shown picture as a file and a line in `shown.tsv`, while there is a file `on` in the folder.
- `PCE_BETWEEN_PACE=file` with `PCE_FAST`: the real clock without a window; when each picture is shown and how late the game's own are.
- `PCE_BETWEEN_LOG=1`: times and counts every 120 frames. `PCE_BETWEEN_STILL=1`: the numbers that change and are not blended.

With 30 (the game's) nothing of this runs.
