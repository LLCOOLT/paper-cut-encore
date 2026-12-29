# Effects (nn::vfx)

`sdk/src/vfx` is our own version of the library that plays the game's particle effects (`effect/particle/*.ptcl.zst`,
31 files). It was written from three sources only, and this document says for every fact which of them it comes from:

- **H**: the game's headers and source (`game/include/nn/vfx`, `game/src/eft`, `game/src/gfx/effect_*.cpp`), which use the library.
- **S**: the shaders inside the effect files, translated to SPIR-V (`local/shaders`) and read as GLSL. A shader is named by
  the start of its hash in `local/shaders/index.tsv`.
- **F**: the bytes of the effect files: statistics over all 1112 emitter sets and 5195 emitters (4261 of the first level,
  934 children), and what a field does to the choice of shader.

**Guess** marks what these sources do not settle: the simplest sensible behaviour was chosen. Nothing here was taken from
other tools, documents or programs about this file format.

## Sections (F)

All numbers are little-endian. The file begins with 0x40 bytes: `VFXB    `, the version 0x00160400, the byte order mark, at
0x16 the offset of the first section (0x40), at 0x1c the file size. Checked in all 31 files.

A section begins with 0x20 bytes: tag, size, then offsets of the first child, the next section, the first attribute and the
data (from the section's own start; all ones: none), a zero, and the number of children. An attribute's size counts its
header (`EAES`: 0x4c = 0x20 + 12 + 2 keys of 16).

| Tag | Contents |
|---|---|
| `ESTA` > `ESET` > `EMTR` > `EMTR` | sets, their emitters, and those emitters' children |
| `GRTF` > `GTNT` | the textures (a BNTX file) and the table of their ids |
| `G3PR` > `G3NT` | the meshes (a BFRES file) and the table of their ids |
| `PRMA` > `PRIM` | simple meshes with their ids |
| `GRSN` > `GRSC` | the draw shaders (a BNSH file), and the compute shaders (another one) |

An `ESET`'s data has the name at 0x10 (64 bytes), the number of emitters at 0x50, billboard flags at 0x54 and a speed at 0x58
(H: `ResEmitterSet`). An `EMTR`'s data lies on a multiple of 0x100 in the file, is 0xac0 bytes long and has the name at 0x10.

## The uniform blocks

The first 0x750 bytes of an emitter's data are the shaders' block `sysEmitterStaticUniformBlock` as it is (S: the block's
offsets used by the shaders hold matching values in the file; for instance the scale keys at 0x600, used by 303d486f, or the
base values at 0xb0 to 0xc0, used by 2e687382). The words the shaders read there but the files leave zero, the library fills
in: the flags at 0x50 and 0x54, the loop lengths at 0x80 to 0x90 and the loops' random parts at 0x94 to 0xa4.

`sysEmitterDynamicUniformBlock` (0xb0 bytes, all S):

| Offset | Value | Where it is seen |
|---|---|---|
| 0x00, 0x0c | colour 0 and alpha 0 of the emitter | multiplied with the colour keys, 303d486f |
| 0x10, 0x1c | colour 1 and alpha 1 | the same |
| 0x20 | the emitter's time in frames | minus the birth it is a particle's age, all shaders |
| 0x24 | number of particles | the loop limit of the compute shaders, 2e687382 |
| 0x28 | frames of this step | the step of the compute shaders |
| 0x2c | added to the age where the vertex shader moves the particle | a939bc61; guess: 0 |
| 0x30 | the fade's alpha | passed to the pixel shader |
| 0x34 | scale, x to z | multiplied with the particle's scale, 303d486f. Guess: the set's scale (H: the game's lights multiply `CalcParticleScale` with `EmitterSet::m_Scale`) times the scale fade |
| 0x40 to 0x6f | the emitter's matrix, three rows with the translation in w | particle positions of follow type 0 |
| 0x80 to 0xaf | the same without scale | turns gravity into the emitter's coordinates |

`sysViewUniformBlock` is the game's `ViewParam` as it is (H: its size and members; S: 303d486f reads the eye at 0x110).

### The flag words

Which file byte sets which bit was found by counting: over all emitters, the byte's value and whether the emitter's shader
tests the bit go together.

- 0x50: bits 0 to 2 fluctuation by sine, saw or rectangle (0x9e7 = 8, 0x10, 0x20; guess: the order); 4 to 15 the texture
  patterns' types, four bits a texture (0xa50, 0xa60, 0xa70); 16 to 18 random turning direction (0x8b0 to 0x8b2);
  19 to 24 random flips u and v (0xa55, 0xa56; next texture 0x10 on); 25 to 27 random start of a looping pattern (0xa57: the
  shaders test the bit in 36 of the 43 emitters that have the byte, and in none that has 0xa58); 29 and 30 the kind of offset (0x8ac = 2, 1).
- 0x300, 0x304 (0x350, 0x3a0 for the other textures): how often the texture is repeated in u and v. The shaders divide it by
  the number of pictures at 0x308 (S: `* Stat[0x300] / Stat[0x308]`), and it is 0 in all files. It comes from 0xa54: 1 is
  only used where u is mirrored, 2 where v is, 3 mostly where both are (114 + 38, 16 + 15, 922 of 934 emitters), so bit 0 is
  twice in u and bit 1 twice in v: halves and quarters of pictures that mirroring makes whole. This also shows that wrap 0 is
  mirrored; 1 is repeated (nearly all textures that scroll have it), 2 is held at the edge.
- The first keys of the colours and alphas. 0x99c (colour 0), 0x99d (colour 1), 0x99e (alpha 0) and 0x99f (alpha 1) say what the
  keys are: 2 animated, 3 one of them for each particle (S: `keys[int(count * random.x)]`), 0 fixed. This decides which shader
  an emitter has in 4389 of 4444, 1767 of 1774, 4149 of 4176 and 641 of 641 cases (the rest have type 2 with a single key).
  The shaders for fixed values read the first key, where the file has 0 (the colours) or what was animated once (the alphas).
- The fixed values themselves stand right behind the types: colour 0 at 0x9a0, alpha 0 at 0x9ac, colour 1 at 0x9b0, alpha 1 at
  0x9bc; the library puts them into the first keys. F: the emitters `Front_L_White` and `Front_L_Blue` of the ship's splash
  (`gor_FLD_Wave_ShipMAR02`) are alike but for their places, sizes and these: colour 1 (0.4, 0.7, 1) and (0.04, 0.2, 0.75).
  `Cross1_pink` has (0.87, 0, 1), `Cross1_purple` (0.35, 0, 1), `Jewelry2_Red` (1, 0, 0), `Star_Gold_Glow` (1, 0.76, 0). Alpha 0 is 0.8
  in 75 of the 80 emitters that also have 0.8 as their only key.
- 0x680, the keys that scale the shift of texture coordinates: the 616 shaders that use them always read 8 (S, e3d8b86b's vertex
  shader), all 616 emitters have 4 (0x74), and the others are 0 with the time 0. `(k7 - k6) / (t7 - t6)` is then 0 / 0 and
  the effect is gone, so the library repeats the last key at later times. Checked: for all other keys the shader reads exactly
  as many as the file counts.
- 0x54: 0x200, 0x400, 0x800 for follow type 0, 2, 1 (S: the compute shaders pick their matrix by them, 1ea76b6b).

## An emitter's fields for the library

From 0x750 on no shader reads the data. `file_format.h` has the whole layout.

| Offset | Meaning | Evidence |
|---|---|---|
| 0x750 | visible | F: 0 for parents that only carry their children (121 of 585) |
| 0x751, 0x760 | seed type, seed | F: pairs like GlowA and KiraKiraA in `Eff_CMN_FLD_Starstone_Kirakira_04_2D` share the seed (7) and all placement. Guess: seeds of type 0 differ from set to set, the others do not |
| 0x752 | calculation: 0 library, 1 vertex shader, 2 compute shader | F and S: type 2 exactly when there is a compute program (0x918); the vertex shaders of type 1 contain the movement |
| 0x753 | follow type | H: `m_CoordType` |
| 0x755, 0x75b | alpha, scale fade out at `Fade` | H: `EmitterBrightness` multiplies the two fade values by these flags. F: set on 492 of 802 emitters of loops, 55 of 473 of single hits |
| 0x756, 0x75c | the same for fading in | guess, from the values next to them |
| 0x764 | draw path | H |
| 0x768, 0x76c | frames of the fade out and in | F: 10 as the usual value; guess: which is which (0x768 differs from 10 where 0x755 is set) |
| 0x770, 0x77c, 0x788, 0x794, 0x7a0 | translation, its random part, rotation (radians), its random part, scale | F: values like 1.57, 3.14; the curves `EAET`, `EAER`, `EAES` replace them |
| 0x7ac to 0x7c8 | colours and alphas 0 and 1 | F: 1 as the usual value; `EAC0`, `EAA0` replace them |
| 0x7d8 to 0x7da | a child particle takes over the velocity, scale, rotation of the parent's particle, times 0x7e8 and 0x7ec | F: only set on children; velocity on smoke that goes on where its parent ends (324 of them), scale on `RandomSize` > `Confetti` of `Eff_kpa_FLD_Firework` |
| 0x7dc to 0x7df | the same for colours and alphas | S: the last two go with the use of `sysColor0Attr.w`; guess: at the child's birth |
| 0x7f0 | one-time | F: 453 of 473 emitters of hits and landings, but 474 of 802 of loops, which then have endless life |
| 0x7f1 | gravity along the world's axes | S: exactly the emitters whose compute shader turns the gravity (292 of 292) |
| 0x7f2, 0x824 to 0x82c | emission by distance moved: unit, least, most | F: on ship wakes and slides (22 emitters); guess: least and most |
| 0x7f4, 0x7f8 | start frame; for children the start in percent of the parent particle's life | F: 25 children have a start frame after their parent's end but a percentage; smoke of life 10 has 80. Guess: the percentage counts when it is not 0 |
| 0x7fc, 0x800, 0x804 | duration, rate, percent of the rate that is random | F |
| 0x808, 0x80c | frames between emissions less one, random frames more | F: 9 is the most frequent value, then 0, 99, 499 |
| 0x810 | random offset of the start | F |
| 0x838 to 0x88c | the shape, see below | F |
| 0x898 to 0x8a0 | render state, see "Drawing" | H for 0x898, F |
| 0x8a8 | endless life | F: with 0x7f0 on 1106 of 1107; these are light shafts, glows and the like |
| 0x8b8, 0x8bc | life, percent of it that is random | F |
| 0x8c0 | random part of the movement's factor `sysScaleAttr.w` | S: a factor of the movement in a939bc61; guess: the source |
| 0x8d8, 0x8dd, 0x8e4 | for colour 0, alpha 0, colour 1, alpha 1, scale: loops, random start, frames | S and F |
| 0x914, 0x918 | draw program, compute program | F: always inside the containers' ranges; attributes and features fit |
| 0x924 | custom shader | H: `m_CalcType`; 7 gives the game's `CustomShader8`, so the callback is 8 + this |
| 0x960 | custom action, from 1 | F: 1 to 5, not 0 exactly for the 83 emitters with a `CADP`; H: the slots 0 to 4 |
| 0x964 | speed away from the shape's middle | F |
| 0x968, 0x96c, 0x978 | speed along a direction, the direction, an angle to spread it (degrees) | F: directions are not of length 1 (0.83 0.99 0) and the smoke of `Eff_MAR_FLD_Hummer_Smoke_BG` needs them as they are |
| 0x97c, 0x980, 0x98c, 0x990 | spread in x and z, random velocity, percent of the speed that is random, part of the emitter's own velocity | F; guess: details |
| 0x9c0, 0x9cc | scale, percent that is random | F |

Random percentages take away: `value * (1 - random * percent / 100)`. Guess.

### Shapes (F, 0x838)

Which parameters differ from their usual values shows what a shape uses. 0 point; 1 circle; 2 circle, divided; 3 disc;
4 sphere; 5 and 6 sphere, divided; 7 ball; 8 cylinder; 9 filled cylinder; 10 box; 11 filled box; 12 line; 13 line, divided;
14 rectangle; 15 vertices of a mesh (it alone has an id at 0x878). The particles of a
divided shape take its points in turn: the emitters `Ptcl_7Stars_*` of `Eff_CMN_Gdokan_Light_Pattern` have 7 points, a rate of
1, an emission every 7 frames and a duration of 43 frames, so 7 emissions. Shape 5 emits all points at once (guess: its rate
is 1 in 38 of 42 emitters, among them confetti of explosions). 0x874 = 1 takes the points at random (guess).

An angle a on a circle is at (sin a, 0, cos a): the start angles 20, 80 ... 320 degrees of SmokeA to SmokeF in
`Eff_MAR_FLD_Hummer_Smoke_BG` fit their directions that way. Guesses: the axis of a line (z), the axis of a sphere's sweep
(from +y), the number of points of shape 5, even random distribution.

### Curves (`EA..`)

A byte for on, one for looping, two more, the number of keys, a zero, then keys of three floats and a time in frames. The
second letter pair says what: `ES` scale, `ER` rotation (degrees: values like 360), `ET` translation, `C0`, `A0` colour and
alpha 0, `TR` rate, `PL` particle life (in `Eff_EVT_S7_014_Guide_Beacon` it falls from 1020 to 1 within 1020 frames),
`DV`, `OV` the two speeds, `GV` gravity, `SS` particle scale, `SL` the shape's scale (guess).

## Particles

Movement of a step of r frames (S, all compute shaders, for instance 2e687382):

    position += velocity * r
    velocity  = velocity * |airResistance|^r + gravityDirection * gravityScale * r

The library does this for the emitters of type 0 and 2 alike. Type 1 leaves it to the vertex shader. The attributes `F...`
add to it (S; the file's layout by matching its values with the shaders' `sysEmitterFieldUniformBlock`):

| Tag | Shader | Effect |
|---|---|---|
| `FRND` | e3d3fd31 | the difference of four sine waves between this and the last step |
| `FRN1` | 500ebd9c | a push every n frames |
| `FMAG` | 40689bad | towards a point, as a force |
| `FCOV` | | towards a point, as a movement |
| `FSPN` | 951674d3 | turning about an axis and outwards |
| `FCOL` | 1ea76b6b | a floor that bounces or kills. F: byte 0 kills, byte 1 is for world height |
| `FCLN` | 2e687382 | a force from a 3D noise texture. The texture is not in the files: ours is random (guess) |
| `FPAD` | none | an offset added every frame; guess, only on emitters of type 0 |

A particle is drawn from its birth while its age is less than its life in whole frames (S: the start of every vertex shader).
Scale, colour and alpha keys: straight lines between keys over age / life, or over a loop; rotation: 303d486f. These are also
`CalcParticleScale`, `CalcParticleColor` and `CalcParticleRotate`, which the game calls for its lights.

## Drawing

`graphics.cpp` reads what the GPU needs when a file is entered, `draw.cpp` binds it.

**Particles.** The vertex shaders place, turn, scale and colour the particles themselves. Each particle is one instance with
ten vectors of four floats, `ParticleVertex` (S: the inputs `sysLocalPosAttr` to `sysEmtMat2Attr`; their slots differ from
program to program and come from the shader container's reflection). A shader that takes no mesh builds a square from
`gl_VertexIndex`: bit 0 is x, bit 1 is y (S, d3e642cb).

**Meshes** are turned into one format, `MeshVertex`, because the shaders take every input as four floats.
Vertex colours have the format 0x0b01 (four bytes), 0x1505 (four halves) or 0x0b02, four bytes with a sign: F, the meshes of
`jin_ENV_Lightshaft01`, `02`, `03` and `05`, whose sister `04` has the same kind of values as halves, also below 0. The formats
of all meshes in the 31 files are known to `ReadAttribute` (counted).

- `G3NT` (F): entry n belongs to model n of the BFRES file (the numbers agree in all 30 files). Behind the id stand six bytes:
  which vertex attribute is position, normal, tangent, colour, texture coordinates 0 and 1; 0xff is none. `_p0 _n0 _c0 _u0`
  has `00 01 ff 02 03 ff`, `_p0 _n0 _u0 _u1` has `00 01 ff ff 02 03`.
- `PRIM` (F): the id; at 0x08 six pairs of a count and a width in the same order; at 0x38 the number of indices; at 0x3c where
  positions, normals, tangents, colours and texture coordinates begin, four floats each; at 0x50 the 32-bit indices. In all
  40 sections the parts end where the next one begins or, for the indices, where the section does.
- 0x8c8 is found in one of the two tables for every emitter that has one (3073 and 109 emitters); 67 emitters name a second
  mesh at 0x8d0 that is in neither. Not used: 0x8d0.

**Textures.** The entries of `GTNT` carry the names of the BNTX file's textures in its order (1250 of 1250). An emitter's three
textures are at 0x9f0, 0xa10 and 0xa30: the id, wrapping of u, v and w (0 mirrored, 1 repeated, 2 held at the edge, see "The flag
words"), the filter (guess: 0 linear, 1 nearest), the highest mip level (15.99) and the bias (0 or -3; guess: which is which).

**States** (F, 0x898 on). The usual bytes are `01 01 03 00 01 04` with a reference of 0 for transparent emitters and
`00 01 03 01 00 04` with 0.5 for solid ones: blending (H: `m_UsesDrawObjBlend`), depth test, its comparison (3 is
less-or-equal in nn::gfx), depth writing, alpha test and its comparison (4, greater). The alpha test is in the pixel shaders
(`discard` against 0x5e8). 0x89e is the kind of blending: 0 normal (3676 emitters), 1 adds light (glows and glares). Guesses:
2 subtracts, 3 and 4 add (one ripple and the rings of a lens flare), 5 is normal (two suns). 0x89f is the side left out: 0 none; guess: 1 the
back, 2 the front.

**Order.** Guesses: 0x757 is 0 for the oldest particle first, 1 the newest first, 2 the farthest first; `DrawSortBuffer` sorts whole
emitters by the distance of their centres along the view.

**The game's part** (H). Textures 3 and 4 are its copies of the picture and the depth, by descriptor slot in `ProcessingFlags`;
an emitter asks for them if its shader has these textures. The file's attribute `CSDP` is the block
`sysCustomShaderReservedUniformBlockParam` as it is (F: 64 or 100 bytes, and no shader reads beyond that), and
`eft::BindCustomShader` binds it. A custom shader's callback that returns false leaves the emitter out (guess). The callbacks of the
draw path come last and replace states: `EffectDrawObj` binds blending for the second render target there.

### Stripes (0x93c)

| Type | Attribute | Emitters | |
|---|---|---|---|
| 3 | `EP03` | 47 | a stripe behind each particle, along the way it came |
| 2 | `EP02` | 6 | one stripe through all particles of the emitter |
| 4 | `EP04` | 3 | not drawn: the shader searches along a ray for the ground |

Their shaders take `StripeVertex` and the block at slot 9 (S, 3a2d5123, and the stripe `Trail_R` of `muj`): the middle of the stripe with
the side in w; the direction with the point's number; the direction again for stripes that face the camera, or an axis; v of
two textures. The block holds four random numbers, alpha and width at both ends, the particle's two colours, its age, the
number of points, a switch that turns the stripe by a quarter, and the life.

From the attributes (F): `EP03` 0x00 decides between facing the camera (0, 3) and an axis (1, 2), without exception in 47
emitters; 0x18 is the length. Guesses: 0x20 and 0x24 alpha, 0x5c and 0x60 width at the newest and the oldest point (the trail of
an explosion goes from 0.5 to 1 and fades from 1 to 0); axis 1 is the emitter's z, 2 its y. The width runs along
`cross(direction, axis)` (S, 270b264a), so the wakes of ships lie flat with y, and the tapes of the title and the ending, which
fly along x and fall along y, show their face only with z;
in `EP02` 0x10 and 0x1c alpha, 0x20 width. Not used: the other values, among them those only the tapes have (0x44, 0x48).

## Tests

`sh tests/vfx/build.sh NAME [ARGUMENTS]` builds and runs a test; `--asan` builds it with the address and undefined behaviour
checkers. The effect files are read unpacked from `local/shaders/raw`.

- `simulate [quick] [FILES]`: every set of every file for 200 frames, then faded out. Handles, bounds, callbacks, the balance of
  the heap, equal runs, a full heap, sets running out; without `quick` also 40 damaged copies of each file behind a guard page.
- `draw FILE[:SET[:FRAME]]... [--sheet N] [--zoom Z] [--move RADIUS] [--textures] [--out FOLDER]`: draws off screen with Vulkan's
  validation and writes PNG files into `local/vfx`. The light is a stand-in without the game's light probes (textures 16 to 20
  and 30), so what they light, water puddles and confetti among it, is black there. It also gives a depth with nothing in
  the way; without one, soft particles vanish.
- `draw FILE... --damage N`: draws N damaged copies of each file; every third is whole but the heap fails at a random moment.

Of 1112 sets 18 have no particle in the frame of the picture, and 34 show nothing in it. Drawn over 141 frames, 24 of those
appear. Never seen: `mri_ENV_Sunlight` and `bom_ENV_Fall_Snow_Wide` (they fade in with the distance, from 20 units on),
`eki_ENV_Smoke` (an alpha of 0.03), `mri_ENV_Rayshaft` (fades in over 360 frames), and a leaf effect whose leaves are smaller than
a pixel. These counts are from before the fixed colours and the signed vertex colours were read; since then `bom_EVT_Light_Red`
and `jin_ENV_Lightshaft01`, `03` and `05` show too (`02` has the same kind of mesh and was not drawn again). The shafts are
faint: their alpha is 0.1.

## Children

Each particle gets its own emitter for every child in the file, at the particle's place (F: children that follow with a follow
type of 0; H: the game walks a list of children per emitter, `m_pChildHead`). When the particle ends the child stops emitting
and its particles live on. Guess: children with endless life then fade as with `Fade`.

## The game's side (H)

- `Handle` compares a number that every new set gets; it is 0 in a set that is gone.
- Emptied sets go away in the next `Calculate`, not in `ForceCalc`: `NormalEmitter::calc` uses the set after it.
- `GetAliveEmitter` counts the emitters of the first level in the file's order; ended ones are null.
- `Emitter::m_DrawViewFlag` is the draw path actually used: `EffectDistributor` moves emitters of path 10 to 3 or 8 with it.
- `Emitter::m_ScreenPosition` is set to the start place once by the game, so it is taken as the place of the last step.
- `m_HasStreamOutEmitter` stays false: there is no compute pass.

## Damaged files

`resource.cpp` copies the emitters and checks every offset and count; walks only go forwards and read at most as many sections
as have room in the file. The texture file is relocated and then used by code inlined from the game's header, which trusts it,
so `OpenTextures` first compares every field that code reads with what all 1250 textures have; one that differs costs the
whole texture file, and the effects are drawn without. The size in the header is believed, because the game hands over no other. A file that is no effect
file is entered as an empty resource.
