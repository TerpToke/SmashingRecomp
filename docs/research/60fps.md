# 60 FPS: research note

Status: static analysis complete; no runtime test yet.
Source: `SLUS_011.28` from the USA disc (text loads at `0x80010000`, gp = `0x80095870`).
Date: 14 December 2026.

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
