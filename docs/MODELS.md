# Models: nn::g3d

`sdk/src/g3d/` is our version of the console library that loads the game's `.bfres` and `.bfsha` files and works out
skeletons, animations and uniform blocks. The structs are in `sdk/src/g3d/layout.h`; this file has what they don't say.

Sources: the game's own headers and code (`game/include/nn/g3d`, `game/src/nn/g3d`), its shaders (what they read from
their uniform blocks), a survey of all 2668 model files, and for the names of fields KillzXGaming's BfshaLibrary (MIT).

## Files

- `.bfres` (9.1) and `.bfsha` (8.0) start with the 0x20-byte header of `binary_file.h`. The table "_RLT" at its end lists
  every place that holds an offset. `RelocateBinaryFile` turns them into pointers in place and sets bit 0 of the flags.
  It works for `.bntx` too. It checks every entry first and refuses a file whose table points outside it; the file size in
  the header is believed.
- Each shading model of a `.bfsha` holds a whole `.bnsh` file with its own table, relocated separately.
- Vertices and indices lie in one memory pool inside the file. A vertex resource's buffers follow each other, 8-aligned.
- A shape's bounds are a centre and a half size, per submesh and then for the whole; its radius is about that centre.
  Those of a skinned shape are in the space of its bones: around the vertices as each bone that moves them has them, all
  bones together.
- Program keys are sorted as unsigned numbers, so the program for a key is found by bisection.
- A uniform's offset in the file is one more than its real offset; 0 means none.

## Uniform blocks the game's shaders read

| Block | Vertex slot | Content |
|---|---|---|
| skeleton | 5 | 48 bytes per matrix: a 4x3 matrix transposed, three rows of four. Smooth ones (inverse bind matrix times world matrix) first, then rigid ones (world matrix). Vertices index it directly. |
| shape | 7 | the world matrix of the shape's bone, the same way, then the number of bones per vertex at 0x30. The game binds 0x100 bytes. |
| material | 4 | the parameters where the shader has them, std140. A texture transform is two vec4: `u' = x u + z v + x2`, `v' = y u + w v + y2`. |

## Decisions

- World matrices: a bone's scale is kept apart from what its children inherit, which makes the scale modes one formula.
  The world callback of the game's locators sees the matrix before the bone's own scale.
- A material parameter that is written is converted once for each of the buffers, when that buffer is calculated next.
- A parameter is copied with the size the model file gives it. One file (`Mobj_WallFlower`) gives two of them a number
  more than the shader has, which then lands on the next one, in the order of the file. Whether the console did the same
  is not known.
- The game's `ModelObj::InitializeArgument` setters seem to be named one off (see `model.cpp`); every kind of block gets
  the largest of the counts.
- A skinned shape is bounded by the volume around its bounds placed by each of its bones.
- The planes of a view volume face outwards, which follows from the order the game itself gives the corners in.
- Billboards turn when `CalculateView` is called, into the same blocks; there is one view.
- A program's shader is made at its first `Update` (there are 27403 programs) and kept in the room the file has for it.

## Not there

Nothing in the game's files uses these, and they stop the program with a message: key shapes, shader parameters that
are matrices or 3D or extended transforms, texture transforms that are not Maya's.

## Test

`sh tests/g3d/build.sh`, then `python tests/g3d/run.py <extracted files> unit` (also `shaders`, `bind`, `files`, `obj`).
