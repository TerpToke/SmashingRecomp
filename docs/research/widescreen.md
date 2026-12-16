# Widescreen: first pass

Status: **built and played once on Cam's PC (16 Dec 2026): does not work yet.**
With Widescreen on, the game is still presented 4:3 (pillarboxed) and runs
much slower; with it off, speed is normal. Builds cleanly; the generator
reports `ws_auto_screen_x_cull = ON`.

### First-run diagnosis (open)

The slowdown says native-wide is configured (wider culls and the wide
render target cost time), but `gpu_ws_present_native_43()` (psxrecomp
`runtime/src/gpu.c`) keeps choosing the 4:3 present. It returns 4:3 when:

1. `ws_game_mode()` is false: with `gte_game_mode`, that means fewer than 3
   RTPS/RTPT projections per frame for 45 frames, i.e. levels don't project
   through the GTE the way the detector expects; or
2. the FMV veto holds: `di.depth24 || mdec_recently_active(...)`, e.g. the
   game decodes MDEC during gameplay or runs a 24-bit display.

The release build has no TCP debug server, so `gpu_state` (ws.game_mode,
ws.present_native_43, ws.gte_verts, depth24) needs a debug/qa build.
A Remote Control session with these instructions resumes on Cam's PC when
the plan limit resets (Sat 19 Dec, 2 PM ET). Next: read those fields in a
level, fix the classifier input (world-scene predicate from the game's own
state, or the MDEC/depth cause), then look at the slowdown separately.

## What is in place

Widescreen is a mod feature, the way psxrecomp titles now ship it
(psxrecomp `docs/WIDESCREEN.md`, "offer ... inert on PSX"): the runtime no
longer offers an aspect setting, and a title's own trusted plugin selects
the view.

| Piece | File | What it does |
|---|---|---|
| Mod package | `mods/preloaded/packages/slus-01128.enhancement.widescreen/1.0.0/manifest.toml` | **Widescreen** under Mods → Visual. Experimental (amber `EXP` tag), off by default. One option, *Aspect ratio*: 16:9 (default) or 21:9. |
| Plugin | `src/smashing_widescreen.cpp` | At session start, reads the option and calls `psx_mod_set_fixed_display_aspect(16, 9)` or `(21, 9)`. Nothing else. |
| `[widescreen] gte_game_mode = true` | `game.toml` (+ player copy) | Native-wide only while the GTE is projecting 3D; screens with no 3D for ~0.75 s (menus, map, load screens) fall back to a 4:3 pillarbox. |
| `[widescreen.cull] auto_screen_x = true` | `game.toml` (+ player copy) | The recompiler finds the standard GTE screen-extent reject (`sltiu x,0x140` paired with `sltiu y,0xE0`) and widens it by the live margin, so polygons in the new side strips are drawn instead of rejected. Identity at 4:3. |

`[video] aspect_ratio` stays `"4:3"`, so with the feature off the game is
presented exactly as before. No shared psxrecomp or recomp-ui code changed.

**`auto_screen_x` changes generated code: regenerate before building**
(it is part of the codegen and overlay-cache identity, so the level overlays
recompile too).

## Assumptions that the first run has to check

These are guesses, not findings. Nobody has looked at the game's renderer
for widescreen yet:

1. **Gameplay is GTE 3D.** `gte_game_mode` assumes levels project through
   RTPS/RTPT. If a level is mostly pre-projected 2D, it will flicker between
   wide and 4:3, or stay 4:3.
2. **The game's polygon culls match the `auto_screen_x` pattern.** If they
   don't, the world renders wide but the new side strips stay empty or
   objects pop in about 53 px (16:9) in from each edge.
3. **Movies are detected as FMV.** The disc's movies are `BIN/*.BIK`. The
   framework keeps MDEC video at 4:3 by watching the MDEC. If these are not
   MDEC streams, a movie could be stretched or shown wide.
4. **The HUD stays where it is.** Native-wide does not move or squash 2D
   HUD; it stays in its 4:3 position in the middle of the wide frame. That
   is fine to start with; pinning corner HUD to the real corners is a later
   step (`nw_hud_corners` or HUD packet ranges).

## Test plan (Cam's PC)

1. Pull this branch, then regenerate and build as usual
   (`setup_thornberrys.ps1`). Look for
   `ws_auto_screen_x_cull = ON (render-funnel FOV widening)` in the
   generator output. If it's missing, the config didn't reach the recompiler.
2. Launch with Widescreen **off** first. Everything should look exactly like
   0.3.0. If it doesn't, stop: that's a regression.
3. Turn on Mods → Visual → Widescreen (16:9) and start the game. The stdout
   line `psxrecomp: mod selected fixed display aspect 16:9` confirms the plugin
   ran.
4. Check, in order, and note what each looks like:
   - BIOS logo and the opening movie: 4:3 pillarbox expected.
   - Title screen and menus: 4:3 pillarbox expected.
   - First level: wide picture, nothing stretched (Eliza and the animals keep
     their shape), side strips filled.
   - Pan the camera slowly: watch the left and right edges for scenery or
     animals appearing late or vanishing early (cull pop-in).
   - HUD, photo viewfinder, pause menu and the in-game map: where they sit and
     whether they look right.
   - A level transition and a loading screen: no flicker between wide and 4:3.
5. Repeat one level at 21:9.

Screenshots of anything odd, with the level name, are the most useful report.

## Likely follow-ups, depending on what the run shows

- **Edges empty or pop-in:** find the game's own cull sites in Ghidra (main
  EXE and the level overlays) and list them under `[widescreen.cull]`
  (`slti_sites`, `bltz_sites`, `[[widescreen.cull.sxy]]`, `keep` and so on).
  Pre-projection object culls (world-space distance tests against a 4:3
  window) need `[[widescreen.cull.keep]]` or `cull.scale`/`angle` sites.
- **Wide/4:3 flicker:** register a world-scene predicate from the plugin
  (`psx_mod_set_world_scene_predicate`) keyed off the game's own state byte
  instead of GTE activity.
- **Sky or backdrop gaps at the edges:** the backdrop options in psxrecomp
  `docs/WIDESCREEN.md` (`nw_backdrop`, `nw_phase_backdrop`, background tags).
- **HUD:** pin corner HUD to the wide corners.
- **Live switching** from the F10 menu (an option-changed callback) once the
  aspect switch is proven safe mid-session.
