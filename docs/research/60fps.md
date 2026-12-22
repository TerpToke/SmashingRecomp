# 60 FPS: research note

Status: shipped in v0.4.0, out of experimental since 22 December 2026 (every
level and cutscene played through). Off by default; Settings > Display in the
launcher, F10 > Display in game. Underneath it is a mod
(`slus-01128.enhancement.smooth60`, `src/smashing_smooth60.cpp`). The sections
below are the research log in the order it happened; the summary just below
says how the finished mode works.
Source: `SLUS_011.28` from the USA disc (text loads at `0x80010000`, gp = `0x80095870`).
Date: 14 December 2026.

## How the shipped mode works (v0.4.0)

- Game logic stays at 30. Nothing in the game's own code is changed.
- Six hooks on the ordering-table link sites (in `0x80017EA8`) tag every 3D
  packet with its object, mesh, node and triangle. On Game Select: 332 of 332
  triangles tagged, about 13 µs a frame.
- At each flip, nodes are paired with the previous frame's by identity: the
  game entity being drawn, its model, then the mesh within it. Anything
  ambiguous is not interpolated, and neither is a log, floe, turtle, crocodile,
  the Nile bird or a Raven fish on the frame the game puts it at a new place
  (see "Melting ice").
- Each node matrix is split into rotation and scale; rotations are slerped,
  quantised back to GTE registers, and corners re-projected bit-exactly
  (RTPS with the GTE's own truncation and reciprocal divide; lens read live
  from the GTE, H = 192).
- 2D packets (backdrops, HUD, sprites) are replayed exactly as the game drew
  them. The in-between is shown on the vblank the game would have repeated.
- Safety net: every tagged corner must re-project within a pixel of where the
  game put it, or the original frame is shown. Camera cuts and unknown draw
  paths fall back this way.
- Pairing follows the frame actually on screen (both "two back" and "one
  back" are tested), so heavy levels where the flip hook lands after the
  vblank still pair correctly.

## Short answer

The game holds itself to 30 FPS with a single `VSync(2)` in its per-frame
routine. Its gameplay logic advances **one fixed step per displayed frame**:
nothing in the frame loop measures elapsed time. Unlocking the limiter
therefore makes the whole game run at **double speed**. It does not produce
smooth 30-speed play at 60 FPS.

A real 60 FPS mode would mean presenting generated in-between frames while the
logic stays at 30, which is psxrecomp's geometry interpolation route. It is
not possible to get it by changing the limiter.

## What the executable does

| Address | What it is |
|---|---|
| `0x80037a20` | PsyQ `VSync(mode)`. Identified by its use of the GPU status register (`0x1f801814`) and root counter 1 (`0x1f801110`) pointers stored at `0x80065cb8` and `0x80065cbc`. |
| `0x80037cc0` | `VSyncCallback`. At `0x8001356c` the game registers `0x800133f4` with it. |
| `0x800133f4` | The game's vblank callback. It increments a vblank counter at `0x8008da04` on every vblank (60 Hz), whatever the frame rate. |
| `0x800110e4` | The level loop: `do { frame(); done = check(); } while (!done)` (the flag is at `0x8008d9a7`). |
| `0x80010dac` | `frame()`: input, then the update calls, then the draw calls, then the flip. It increments two per-frame counters (`0x8008f2ec` word, `0x8008d9a0` byte) once per call. |
| `0x80013a34` | Flip routine, called from `0x80010f1c`. It does `DrawSync(0)`, then **`VSync(2)` at `0x80013a60`**, then swaps buffers and kicks off `DrawOTag`. **This is the 30 FPS limiter.** |
| `0x80013b54` | A second flip routine that uses `VSync(1)`. It is called only from the vblank callback, and only while flags `0x8008d8d0`/`0x8008d8d1` are set, and from `0x8005eb38`. It looks like a screen that animates from the interrupt during loading. Not yet confirmed on screen. |

Every `VSync(-1)` call (the call that reads the time) is in library code
(`0x80035xxx`–`0x8003bxxx`, which handles CD and sound timeouts). No game-side
caller reads it.

The game uses the vblank counter at `0x8008da04` in exactly two places, and
both are wall-clock timers rather than movement:

- `0x8002607c`: a deadline. It stores `seconds × 60` vblanks (`0x8008dabc`)
  and a start time (`0x8008dac0`), then fires event 11 when the time is up.
- `0x8005fa9c`: an idle timer. It resets to now + 1800 vblanks (30 s) on
  input, which is a demo or idle trigger.

Both keep real time whatever the frame rate. That is good: they won't break
under any frame-rate change.

The game also has no catch-up. If a frame takes longer than two vblanks,
`VSync(2)` returns immediately and the game simply slows down, which is the
usual PS1 behaviour. That fits a fixed-step design.

## Why "unlock and rescale" is the wrong route

Running the logic at 60 Hz at the correct speed would mean halving every
per-tick quantity in the game: velocities, gravity, animation frame holds,
AI timers, particle lifetimes and scripted waits. These are spread across the
whole executable and its level overlays as literals and tables, with no
central delta to change. It is a rewrite, not a patch, and every missed value
would show up as a speed bug.

## The route that can work

The route is psxrecomp's geometry interpolation, described in
`docs/FRAME_GENERATION.md` in psxrecomp. The game keeps its 30 Hz logic, and
the runtime builds a midpoint frame between two complete scenes from source
metadata that the title supplies (objects, transforms, camera). It needs a
**scene provider written for this game**, mapping its object list and camera
into that API.

That is a real project, and upstream's record on it is mixed: MediEvil I and
II were received well, the Ape Escape package was pulled for choppiness, and
THPS2 was abandoned after flickering. It belongs on the roadmap as research,
not as a v0.2 item.

## First experiment (cheap, confirms the finding)

This is a function override in the game repo, not a change to generated code:

```c
/* Pre-hook on PsyQ VSync: when the call comes from the flip routine,
 * change VSync(2) into VSync(1) and let the original run. */
static int vsync_unlock(CPUState *cpu) {
    if (cpu->gpr[31] == 0x80013a68u && cpu->gpr[4] == 2u)
        cpu->gpr[4] = 1u;
    return 0;                       /* decline: original VSync runs */
}
/* register on 0x80037a20 with credit 0 (declines charge nothing) */
```

Expected result if the analysis is right:

- Movement, animation and music-synced events run at about 2× speed.
- The 30 s idle timer and the event-11 deadline still take real time.
- Loading screens (the `0x80013b54` path) are unchanged.

If movement instead stays at normal speed, the analysis missed a delta
somewhere and should be revisited before building anything on it.

## Next steps, in order

1. Run the experiment above in a dev build only. Never ship it.
2. Enumerate what a scene provider needs. Find the object list the update
   calls walk (`0x8001d9e4`, `0x80016294`, `0x8002aae0` are the first
   candidates) and the camera state. Check whether levels draw through GTE
   transforms with stable per-object matrices, which interpolation needs, or
   build screen-space primitives directly, which interpolation cannot use.
3. Decide go or no-go from step 2 before writing any provider code.

## Draw path findings (20 December 2026)

Step 2 above, done from the retail executable. Verdict: **go** for a title
scene provider. This game is close to the best case for geometry
interpolation.

- **Two lenses.** `SetGeomScreen(0x1b8)` and `SetGeomOffset(256, 120)` are
  called at `0x8001347c`/`0x80013488` during init, and the centre never
  changes. The focal length does: the MENU.BIN overlay sets 192 in the Comvee
  and 440 elsewhere through `0x8001afc0` (see levels.md). The shipped mode
  reads the lens live from the GTE. (Corrected 21 December 2026; this first
  said the lens was fixed for the whole game.)
- **Painted backdrops, fixed camera.** Rooms and mini-games are painted
  512x240 backdrops (see widescreen.md: two textured rectangles) with 3D
  characters on top. Where the camera does not move, the backdrop is the same
  in both frames of a pair and needs no interpolation. Only the 3D layer moves.
- **Characters are skeletal hierarchies with explicit per-node matrices.**
  `0x800196ac` is a recursive node renderer (it calls itself at
  `0x800199f4`). Each node carries its local transform at `+0x1c`, which
  `0x8001a720` composes with the parent matrix; `+0x44` points at the node's
  mesh and `+0x08` is a node type. The root call `0x8001961c` starts from an
  identity matrix, so node matrices are already in camera space. Identity for
  interpolation is explicit: object slot plus node index. Nothing has to be
  inferred from the screen.
- **Objects have draw callbacks.** Object init near `0x8001e4b4` stores a
  draw function pointer at object `+0x38` (`0x8001e2e4`, which reaches the
  node renderer), a table entry from `0x80062288` at `+0x3c`, and scale
  `0x800` at `+0x4c`. Walking the active object list and their node trees
  gives the provider its object set.
- **The 3D engine is small.** The main executable has four RTPT sites
  (`0x800113d4`, `0x800116e4` in one renderer family and `0x80019e8c`,
  `0x8001a45c` in the node renderer) and uses PsyQ `CompMatrix` /
  `SetRotMatrix` / `SetTransMatrix` (`0x8003c190`, `0x8003c2f0`,
  `0x8003c320`). There are few paths to cover.

## Open questions before code

1. The provider redraws the whole in-between frame from triangles. The
   painted backdrop, the HUD and any 2D sprites (the arrow markers in the
   maze, the beetle) have to be supplied too, as static quads in draw order.
   How the framework expects a 2D layer to be fed has to be settled first.
2. Mesh format: the node mesh at `+0x44` (vertex list, primitive list,
   texture page and CLUT per primitive) still needs decoding.
3. Whether any level pans or scrolls its backdrop. If one does, that level
   gets a camera cut or the native frame until scroll is modelled.
4. What the `0x80011208` / `0x80011510` renderer family draws (the other two
   RTPT sites).

## Recommended plan

1. Optional: run the dev-only `VSync(1)` experiment above to confirm the
   fixed-step finding on screen. Never ship it.
2. Build a provider prototype for one fixed-camera scene (the Game Select
   room): capture node matrices and meshes at the node renderer, feed the
   backdrop and HUD as static layers, and present the 60 FPS midpoint.
3. Measure input-to-visible delay against native (upstream's budget is at
   most 16.67 ms added) and check every level for scenes that need a cut.
4. Ship as an opt-in setting, off by default, in this repository's `src/`.
   No upstream change is expected unless the 2D-layer question needs one.

## In-between renderer (20 December 2026)

Built in `src/smashing_smooth60.cpp`, mod `slus-01128.enhancement.smooth60`,
feature `smooth60` (off by default; option `mode` = `smooth` or `capture`).
Not yet run on hardware when this was written.

- **Pairing.** `flip(n)` is entered with OT n complete, before its `VSync(2)`;
  it then shows frame n-1. So at `flip(n)` the mod builds midpoint(n-1, n).
  Nodes pair by explicit identity: object address, mesh (primitive array),
  occurrence of that mesh within the object, and vertex count.
- **Pose.** Each node matrix is split into rotation x per-axis scale (a
  negative determinant keeps its sign on one axis); rotation is slerped,
  scale, translation and local (morphed) vertices are blended linearly. A
  matrix with shear falls back to a linear blend. (Until 22 December every
  turning node took that fallback; see "Turning around".)
- **Projection.** Same arithmetic as the GTE: rounded 16.16 `H/SZ`, truncated
  SX/SY, H = 440, offset (256, 120). Every tagged corner is first re-projected
  with frame n's own pose and must match the packet within one pixel. The
  stored form (SX or 512-SX) is learned from the first unambiguous packet and
  then enforced; any mismatch rejects the frame.
- **Replay.** OT n is replayed in order: tagged 3D triangles at midpoint
  positions, everything else (polygons, sprites, full-screen fills, E1/E2/E6
  state) as it is in frame n. Polylines, flipped rectangles, partial fills
  and most VRAM transfers in the OT reject the frame for now.
- **Presentation.** A VRAM snapshot is requested at `flip(n)`
  (`psx_presentation_gpu_snapshot_async`, render-thread ordered). The provider
  draws the midpoint at the native present of frame n-1 (matched by the
  drawing offset that frame used) and selects it on the repeated present that
  follows, if the GPU has finished it. Otherwise the ordinary frame shows.
- **Cuts.** Fewer than half of the nodes paired, or the camera matrix at
  `0x800c9510` turning more than 30 degrees or moving more than 2048 units in
  one step, keeps the ordinary frame. These are guard values, not measured.
- **Cost readout.** The Full performance overlay shows host time in the
  capture hooks and in the flip work, per frame and as average/max.

Open: the initial E1 texture page for sprites drawn before any E1 packet comes
from the GPU state at flip (the overlay counts such sprites as `e1?`);
untagged polygons (shadows, effects) stay at frame n's position.

### Matching the native renderer (20 December 2026)

Residual jitter on things that barely move (the postcards, the map's stars,
Eliza idling) means the in-between disagreed with the native frames around
it, not that the motion was wrong. Two ways the native renderer departs from
the packet's whole pixels, both invisible to the first in-between version:

- PGXP geometry correction. With it on, gpu.c looks every vertex word up
  (`pgxp_get_precise_vertex`). In the release build there is no dataflow
  tier, only the position cache, which is keyed by the packet's integer
  screen position and keeps the first fraction ever recorded there for the
  whole session. This game stores 512-SX / 240-SY, so the cache entry a
  packet finds belongs to whatever vertex once projected to the mirrored
  point: a stable but unrelated fraction. Sub-pixel in-betweens computed from
  the real projection (32a6680) disagreed with that more, which is why they
  looked worse.
- The texture filter. Native draws filter textured primitives by the
  renderer's mode (stable only for corners drawn sub-pixel); the replay was
  always nearest.

The in-between now asks the same lookup for frame n's corners at flip(n),
stores each corner's offset from our exact projection, and blends the two
frames' offsets when either frame drew it off the grid (static corners then
land exactly where both native frames put them). Corners drawn on the grid
in both frames kept the GTE-grid arithmetic until 21 December (see "Slow
turtles"). Materials take the native
filter rule. The overlay's `native:` and `corners` lines show which case a
run is in, and `edge:` lines report the frame's clip, offsets, fill and any
thin primitive along the edge (for the red border on the map).

### Which pair goes after which image (20 December 2026)

After the corner/filter fix Cam saw still things perfect and moving things
(Eliza, the map pins) jittering: the signature of an in-between from the
wrong pair, half a frame behind. Every overlay screenshot so far showed the
newest job's buffer differing from the buffer just presented, which the
"flip(n) shows n-1" model cannot produce. The provider used to take the
newest job whose older frame lives in the displayed buffer; with double
buffering the pair one step older matches that buffer too, and the old rule
accepted it. It now decides from what the image is: if the newest pair's
older frame lives in the displayed buffer, that pair goes next; if its newer
frame does, the image is frame n and pair (n, n+1) is drawn at the repeated
vblank once flip(n+1) has built it, or the plain repeat stays. The overlay's
`image = older / newer` counts say which case the game is in.

## Graphics debug page and frame recorder (20 December 2026)

*These tools now sit in F10 > Debug tools. The "picture" switch
became the F10 > Display > 60 FPS setting itself.*

The timing argument went back and forth on inference twice, so the next step
records what is actually shown. F10 > Graphics debug holds the 60 FPS
switches (picture, timing; session only), a "60 FPS panel" that moves all
readouts out of the performance overlay, and "Record 12 frames". The recorder
uses the runtime's display-sequence capture, which now grabs every composed
present on the GL owner's thread (it used to need the render thread) and labels
it game (0), provider in-between (1) or display-rate in-between (2): psxrecomp
claude/project-thread-vawq8v. It writes a contact sheet and a .txt with the
time between images and each image's mean difference to the one and two before
it; an in-between from the wrong pair shows as a d1 larger than half the
neighbouring game frames' d2.

Title menu and memory card at 30 FPS with "in-between first": nothing there is
smoothed (no paired 3D), so the native present goes out as is and the repeated
vblank, identical, is skipped by the runtime (present_vram_impl skip path).
"Game frame first" returned an in-between on the repeat, which counted as a
present. The counter changed, not the picture.

### Idle edge shimmer: the in-between was not the GTE (20 December 2026)

Cam's first 12-frame record (Game Select, Eliza standing still) showed clean
pacing, but every in-between differed from the native frames along some of
Eliza's edges (glasses, braid tips, backpack, an arm). Two causes, both in the
grid path that places most corners ("grid 1003" of 1038):

- The blended pose was not either endpoint even when both were equal. The
  game's 4.12 matrices are only nearly orthonormal, and the quaternion round
  trip (non-unit quaternion, rebuilt matrix) moved entries by up to half a
  4.12 unit.
- The "same arithmetic as the GTE" projected unquantized doubles, with no
  MAC >> 12 truncation and a rounded divide instead of the UNR reciprocal.

A desk test over random game-like matrices and vertices put 13% of corners a
pixel off native with identical frames. Now the blend turns each endpoint's
own matrix (exact at alpha 0, 1 and for an unmoved node), and grid corners
run bit-exact RTPS on the blended pose quantized to the registers the game
loads (4.12 rotation, integer translation, int16 vertex), with the same UNR
divide as psxrecomp's gte.cpp. The desk test: 0 of 60,000 corners off for
identical frames and at both endpoints. The panel's `corners` line adds
`off N`: frame-n corners whose packet is not our bit-exact RTPS (should be 0;
anything else means the game projected those corners some other way).

### Walking record: which pair goes with which image (20 December 2026)

Cam's first walking record (Game Select, timing in-between first) after the
bit-exact fix: in-between 2 is pixel-identical to game images 5 and 7 (which
are identical to each other: the game held a frame). An in-between of two
different frames can't equal a game frame, so in-between 2 was the pair
(image 5, image 7): about two game frames ahead of the images around it. The
rest of the sheet is consistent with that (each in-between is nearest the
game images three to five slots later), but a walk cycle can repeat poses, so
this is strong evidence, not proof. To settle it, Graphics debug > "60 FPS
in-between at" draws the older or newer end of the pair instead of halfway.
Endpoints are bit-exact now, so with "Newer frame" each in-between must equal
a game image exactly, and its slot offset is the lag. Correct timing means
in-between s equals game image s+1.

Settled by the "Newer frame" record (Cam, 07:22 UTC): in-betweens 0, 2, 4, 6
equal game images 5 (=3, a held frame), 7, 9, 11 pixel for pixel, every time
five slots later. The image at a native present is the frame captured two
flips before the newest pair. The provider now shows pair (newest - 2), and
job seqs count flips (a flip without a pair leaves a gap) so the distance is
in frames. Constant `kImageLag` in smashing_smooth60.cpp. Expected record
with "Newer frame" after this: in-between s equals game image s+1.

Proof (Cam, F4 hotkey, straight walk, "Newer frame", 07:38 UTC): every
in-between equals the game image right after it (0 pixels over 4 levels,
max 2 of 255, all six pairs). The ordering is right, and Cam reports
Halfway walking feels good.

## Melting ice: identical things swapped partners (21 December 2026)

Cam saw the ice floes in Raven Lunatics artifact when they melt and
resolidify, and the logs a little too. Read from the retail code:

- Every entity is drawn by `0x8001e2e4` (s1 = entity). It poses the model at
  `0x800c8af8[entity +0x2c]` and walks it with `0x8001961c`, whose only caller
  in the main executable it is. All floes share one model, so the "object"
  the pairing used is the same for every floe.
- `0x800196ac` skips a node's mesh when the model's visibility table says so
  for the current animation frame. A floe in another animation can therefore
  draw a different set of meshes.

Nodes were told apart by "how many times this mesh was drawn this frame". When
one floe hid or showed a mesh, that count shifted for every floe drawn after
it, so for one in-between those floes were drawn halfway to their neighbour.
Pairing now starts from the entity. Walks with no known entity pair by draw
order, and only while their number stays the same.

The logs also share one model, so the same mix-up reached them.

Separately, logs and floes re-enter at the other bank: `0x801f9c8c` sets their
x to the far marker in one step, and sets entity +0xaf at the same moment (the
next update clears it). Correct pairing alone still draws that one in-between
mid-river, because it is the same entity in both frames. The Nile's turtles
and crocodiles run the same code (`0x801f97f4`, `0x801f9820`). While the flag
is set the walk now keeps frame n's position. The 60 FPS panel counts these as
`placed`. The kinds are recognised by their update and release routines,
which the mode table at `0x8006226c` gives to those four kinds only.

The first version of this fix (PR 27) guessed instead: it held anything whose
corners moved more than 6 pixels and 4 times their recent steps, in every
level. Those numbers were picked, not measured, and are gone.

### The bird on the Nile

With the guess gone, Cam saw a very small artifact on the bird over the Nile
(the game calls it `vulture`). When it has flown past its end marker, its
update (`0x801f8420`) sets state (+0x5e) 2. The next update takes that state,
puts the bird at a random x at the start of the flight while it stays visible,
and sets state 3. The in-between drew it halfway back across the map. v0.4.0
did the same; the guess in PR 27 happened to hide it.

The fish in Raven Lunatics (`0x801f8630`) start over at the river's edge the
same way: from states 1, 6, 7 and 8 into state 2, always with a new position
(the only other ways into state 2, from 4 and 5, leave the fish where it is).

So the rule is no longer only the river flag. A table lists the four update
routines, each with its own sign: the flag, or the state change. All four also
start over when Eliza enters another part of the level (level state +3), which
each one compares for itself. The panel counts all of these as `placed`.

All fifteen level overlays were searched for position writes. The rest are
moves along a path, snaps to a marker once the thing is already near it,
things placed while hidden, things placed on another entity, or one-off
scripted placements (some in Night and Savannah). The last kind wasn't covered
here. It is since, and the table of kinds is gone: see
[Placed outright](#placed-outright-every-one-by-the-instruction-22-december-2026).

Desk test (five things sharing one model, a mesh and a whole entity blinking,
crossings, a bird and a fish starting over, a new level part), run through the
real hooks:

| | toward a neighbour | halfway to a new place |
|---|---|---|
| v0.4.0 | 29 | 4 |
| entity pairing only | 0 | 4 |
| entity pairing and the river flag | 0 | 2 |
| entity pairing and the `placed` rules | 0 | 0 |

That the melt animation hides meshes is inferred from the code, not read from
the model data, which is only on the disc.

## Slow turtles: split along the diagonal (21 December 2026)

Cam saw the turtles on the Nile flicker "like the model is split diagonally".
Two F4 records show it: a turtle's shell is one flat piece of two triangles,
and in several in-betweens one triangle is already where the next game image
has it while the other is not.

The turtles there move less than one PS1 pixel per game frame. In-between
corners drawn on the grid in both frames were rounded to whole pixels, so there
was no halfway position: each corner went to one side or the other by its own
fraction.

In-between corners now use the anchoring that off-grid corners already had:
the exact projection of the blended pose plus the blend of both frames' offsets
(drawn position minus exact projection). An unmoved corner still lands exactly
on the native pixel, and a moving one lands between its two native positions.
This isn't the reverted sub-pixel attempt (32a6680), which used the exact
projection without the offsets, so it disagreed with the native frames even for
things that stood still. The panel's `grid` count should now be about 0.

Desk test (one quad sliding, one turning, one still, 714 triangles through
the real hooks), "split" = one triangle's corners land unevenly between the two
frames by 0.75 pixel or more:

| | split | still corners off |
|---|---|---|
| whole-pixel corners | 157 | 0 |
| anchored corners | 0 | 0 |

### The pulse: texture steps per half

With the corners fixed, Cam still saw one half of a turtle jitter and later the
other. The renderer adds a one-texel step to a triangle whose texture runs
backwards along an axis that is exactly level on whole pixels (`gpu_uv.h`,
written for flipped sprites). Each half of a flat piece is judged separately.

The in-between judged this from its own fractional corners, rounded down. That
gives shapes neither game frame had, so one half could step alone in a single
in-between. Now both game frames are judged from their own whole-pixel corners,
and the in-between takes the blend, as its corners do.

Desk test (a textured quad that slides, bobs, turns and changes depth, three
speeds, about 357 quads each), counting quads whose halves disagree in the
in-between although they agree in both game frames:

| | near, slow | middle | far, fast |
|---|---|---|---|
| judged from in-between corners | 11 | 3 | 7 |
| blended from both game frames | 0 | 0 | 0 |

What is left:

- The same step happens in the game images: the halves of the test quads often
  disagree there too. It comes from the PC renderer, not from the game's data.
  By the PS1's own stepping it is right for a sprite drawn 1:1, and about one
  texel off for a stretched 3D triangle that happens to be level.
- Cam's 18:53 record measured on two shells: every in-between sits halfway
  between its game images in both halves, within 0.01 pixel. The game images
  themselves jump. The upper half of the middle turtle goes 0.5, 2.7, 3.3, 2.3,
  3.3, 5.6 (backwards once) while its lower half moves steadily. That is more
  than whole-pixel corners explain, and fits the renderer's texel step.
- An earlier reading, the lower halves leading by 0.2 pixels in the 18:07
  record, came from crops that included the wake. Disregard it.
- Fixed in the renderer (psxrecomp PR 9), with 60 FPS on or off. Cam chose this
  because it brings the picture closer to the PS1, which starts every texture
  coordinate half a texel in and has no special case for level triangles. The
  step now changes smoothly with the texture's scale. In the desk test the gap
  between two halves fell from 1 texel to 0.09 at most. The in-betweens blend
  the same values.

## Rain kept a whole level at 30 (21 December 2026)

Cam saw Grin and Capybara It listed at 30 FPS. It is the only level that turns
on the game's rain (`0x80026ab4` sets it up, `0x80026a80` sets how much,
`0x80026c80` draws it): 50 drops, each a semi-transparent single line. The
replay refused any frame with a line in it, so the level never got an
in-between.

Single lines are now replayed with the native renderer's own shape
(`line_to_quad`, a quad one PS1 pixel thick). The drops stay at frame n's
positions, like sprites, so the rain itself still moves at 30. Polylines still
reject the frame.

Desk test (moving 3D plus 50 lines, 120 frames): in-betweens built 0 of 119
before, 119 of 119 now, and every line corner is within 0.00002 pixels of the
renderer's own.

## Turning around: characters squeezed flat (22 December 2026)

Cam turned Eliza around in the Game Select room and she was gone for one
picture. The F4 record shows it: game image 5 has her back, game image 7 her
face, and in-between 6 a line about one pixel wide where she stood.

Two things in the game's code, and one wrong assumption in ours:

- **The turn takes one update.** The d-pad gives a direction, `0x8001fad4`
  the angle to it, and `0x801f7660` in MENU.BIN adds the whole difference to her
  heading (entity +0x5c). The levels' own Eliza routines do the same.
- **The camera matrix is stretched.** `0x8001ace8` multiplies the camera's
  screen-x row by `0x1999` (1.6), because a 512-wide picture has narrow pixels.
  Every node matrix the GTE gets carries that stretch.
- The blend expected rotation times a scale along the model's own axes. A
  stretch along the screen is not that, so nearly every turned node failed the
  check and was blended as plain numbers. Two opposite rotations then average
  to nothing in x and z, which is a vertical line. Smaller turns narrow by the
  cosine of half the turn: 8% at 45 degrees, 29% at 90.

What the in-between does now:

- The stretch comes out before a pose is split, and goes back in after.
- A character is blended as a whole first (the root's world matrix through the
  camera), and its nodes inside it. Blended one by one in camera space, joints
  move along straight lines, so braids and arms cut through the middle.
- A sudden turn is not turned through. The game shows no halfway there, and
  frame n's packets hold only the faces visible at the new heading (the node
  renderer drops the others), so a half turn would have holes. The in-between
  has the new heading; position and limbs still blend.

What counts as sudden is read from the game. Smooth turns add up to a fixed
step per update, passed to `0x8001fc74` / `0x8001fdac`; over the main executable
and all fifteen overlays the largest smooth step is `0x190` (35 degrees). The
smallest d-pad turn is `0x200` (45). No fixed step lies between those two. Some
characters in Cover and Savannah turn toward someone in steps of `0x200`; those
steps showed at 30 FPS until the next section. The panel counts sudden turns as
`turned`.

Desk test: a figure of six jointed boxes, posed and projected the way the game
does it and run through the real hooks, 20 headings per row. Width in PS1
pixels, "off" is the worst corner against a figure posed at the wanted heading
(about 1.6 is the game's own whole-pixel rounding).

| turn | game image | in-between before | off | in-between now | off |
|---|---|---|---|---|---|
| 0 | 61.4 | 61.4 | 1.6 | 61.4 | 1.6 |
| 17.6 | 61.5 | 60.7 | 1.8 | 61.5 | 1.7 |
| 35.2 | 61.8 | 58.6 | 3.1 | 61.5 | 1.6 |
| 45 | 61.8 | 57.0 | 17.6 | 61.8 | 1.6 |
| 90 | 61.3 | 43.4 | 31.3 | 61.3 | 1.5 |
| 180 | 61.5 | 1.0 | 42.1 | 61.5 | 1.6 |

Still figures: 0 of 12,018 corners off. "Newer frame" setting: 0 of 60,180.

## Placed outright: every one, by the instruction (22 December 2026)

The table of kinds covered four things. Read again, every store to an entity's
position in the main executable and the fifteen level files falls into one of
these groups:

| kind of write | what the in-between does |
|---|---|
| along a path, root motion, riding or following something each frame | blends |
| a step undone in the same update | blends (nothing moved) |
| a snap onto a point the thing had walked up to | blends (a few units) |
| put somewhere else outright | keeps frame n's place |

The last group is 44 instructions in ten level files (`kPlaceSites` in
`src/smashing_smooth60.cpp`, the same list in `game.toml`). An instruction hook
on each marks the entity it moves, whatever kind it is. That replaces the table
of kinds: logs, floes, turtles, crocodiles, the bird and the fish are in the
list by the same stores that set their flag or state. A mark waits for the
entity's next draw, because one thing's update can move another that has
already been drawn. The set-up routine every new entity goes through
(`0x8001e3dc`) marks too.

All level files load at `0x801f6000`. None of the 44 addresses holds a store to
`+0x1c` in more than one of them, and a hook runs only when the instruction in
memory is the registered one. Recompiled with this `game.toml`, all 44 stores
and the three routines get their hook.

In Savannah those are: Eliza when she gets on the bongo (also when that scene is
skipped), Eliza or the bongo set back along their trail (80 remembered points, back until
at least `0x190` from whoever caught them), scene starts and ends, and Neil and
Kip entering. In Night, contrary to the note above, the only outright
placements are at set-up.

## Turning, by the routine (22 December 2026)

- **Stepped turns.** `0x8001fc74` and `0x8001fdac` turn an entity toward a point
  by at most a given step. A hook on both records entity and step. A heading
  change within that step is a turn on its way, whatever its size, so the wild
  dogs in Savannah and the devils in Cover now turn at 60. A step of `0x800`
  writes the heading whole and does not count.
- **Whole writes** keep the size rule. Eliza's d-pad code adds the whole
  difference every update; while she runs under a moving camera that is a stream
  of small corrections. Going by routine alone would show those at 30.
- **Faces.** The node renderer leaves out a one-sided face that points away, so
  frame n's packets lack what a turn just hid. Those come from frame n-1's
  packets when the game's own test (NCLIP, `0x80017fbc`) has them facing the
  viewer in the in-between's pose. Each goes into the ordering-table slot it had,
  moved by the change in its average depth. The other way round, a face that
  turned into view in frame n is left out while the in-between still sees it from
  behind. This applies to every blended thing: ordinary turns had the same gaps,
  only narrower. The panel counts them as `faces +in -out`.
- **An animation that turns.** The animals pacing in Night (`0x801f6840`:
  nightwalkers, kinkajous, howlers) play a turning animation and, when it ends,
  switch to another one and swing the heading by `0x800` in the same update
  (`0x801f7304` to `0x801f7520`). If the heading takes over what the animation
  did, nothing turns on screen, but the sudden-turn rule blended every joint half
  a turn around the body. A sudden turn is now read both ways, inside the heading
  and in the world, and the one in which the body moves less is used. That the
  animations end turned around is inferred from the code; the animation data is
  only on the disc. If they don't, the first reading wins and nothing changes.

Desk test: a two-part figure, posed, culled, sorted and packed the way the game
does it, run through the real hooks at 8 headings and cameras. The in-between
is compared with what the game would draw at the wanted pose. Percent of the
figure's pixels, worst case; "wrong face" includes seams between faces.

| | missing before | now | wrong face before | now |
|---|---|---|---|---|
| standing still | 0.0 | 0.0 | 0.0 | 0.0 |
| walking | 1.8 | 1.8 | 12.5 | 12.5 |
| smooth turn 0x100 | 7.5 | 3.3 | 15.7 | 16.1 |
| stepped turn 0x200 | 29.6 | 1.3 | 98.8 | 11.6 |
| turn animation hands over | 75.1 | 2.2 | 69.2 | 8.0 |
| quarter turn (whole) | 0.2 | 0.2 | 0.4 | 0.4 |
| about-face (whole) | 0.1 | 0.1 | 0.4 | 0.4 |

Things put somewhere outright are never drawn between the two places.

Cam played the combined build (22 December 2026): all looking good. That was a
general pass, not a check of each moment, so the Night case is still unconfirmed.
