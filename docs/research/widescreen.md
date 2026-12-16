# Widescreen (shelved)

Status: shelved, December 2026. This note records what was tried and what
was measured, so a later attempt starts from evidence instead of from scratch.

## What was tried

A preloaded mod package (`slus-01128.enhancement.widescreen`) and a small title
plugin called `psx_mod_set_fixed_display_aspect(16, 9)` on activation. In
`game.toml` it set `[widescreen] gte_game_mode = true` and
`[widescreen.cull] auto_screen_x = true`. The framework's native-wide mode
then rendered a wider surface and presented it at 16:9.

The code was removed again in the same pull request. It is in that PR's history
(SmashingRecomp PR 4) if it is ever needed.

## What we measured

The build was played on Windows with the OpenGL renderer at 9x / 3840x2160, and
the TCP debug server was read in two scenes: the Game Select room and the
VINE mini-game.

- The display is 512x240 in 15-bit colour. Native-wide used a 682-pixel-wide
  surface (85-pixel reveal on each side), and `present_ring` showed every
  frame taking the `wide` path. The widescreen machinery itself worked.
- In both scenes the backdrop is two textured rectangles covering exactly
  x = 0..512 (`gpu_state.ws.backdrop`: `rects 2`, `canon_pct 100`,
  `left_pct 0`, `right_pct 0`, `veto 1`). The scenery is painted art with no
  pixels past the 4:3 edges.
- The 3D layer on top (Eliza, the animals, the vines and trees in VINE: about
  700 projected vertices a frame) never crossed the canonical edge
  (`ovh_prims 0`). The extra width stayed black.
- A HUD element at the right edge spilled a few pixels into the right margin.
- With widescreen on, speed dropped to about 0.75x to 0.83x at 9x / 4K.
  Speed was normal with it off. The cause was not investigated.

## What the game's code does

These facts come from reading the retail executable (SLUS_011.28). They are
recorded here so nobody has to redo the work.

- Projected vertices are stored in the scratchpad as `512 - SX` and `240 - SY`
  (for example at 0x80011418 and 0x80017fe8). The main executable has only four
  RTPT sites (0x800113d4, 0x800116e4, 0x80019e8c, 0x8001a45c).
- The triangle and quad renderers (around 0x80017ea8 and 0x80018954) reject a
  polygon only when one vertex is far off screen (x outside -200..713,
  y outside -100..341). The game has no tight screen-edge cull of the kind
  `auto_screen_x` widens: there are no `sltiu` 320/224 or 512/240 pairs. So
  `[widescreen.cull]` has nothing to work on.

## Why it is shelved

Widescreen in a recomp shows more of a world that already exists. Here the
backdrops are painted at 512 pixels, and the 3D layer is built to fit them.
The remaining options are stretching the painted art, which distorts it, or
drawing new art. Neither fits the project's aim of staying faithful by default.

## If someone picks this up again

- Check other levels first. If a scene draws its world in 3D instead of over a
  painted backdrop (`backdrop.rects 0` and `ovh_prims` above 0 in
  `gpu_state`), that scene could reveal. Read it with a quick or debug build
  and `PSX_DEBUG_SERVER=1`. Release builds compile the TCP server out.
- The framework's GL backdrop stretch (`ws_backdrop_stretch`) is the route if
  a stretched background with correctly shaped 3D characters is ever wanted.
- Measure the 9x / 4K slowdown before shipping anything wide.
