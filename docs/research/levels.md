# Levels, level changes and passwords: research note

Status: read from the retail executable and confirmed in game (December 2026).
Shipped as the level select in v0.4.0 (`src/smashing_levelselect.cpp`, mod
`slus-01128.extras.levelselect`).
Source: `SLUS_011.28` from the USA disc, disassembled statically. No game bytes
are reproduced here, only addresses and what the code does.

## The level table

The main executable holds one table of every level at `0x8006176C`: 46 entries
of 20 bytes, each with a short name.

| Numbers | What they are |
|---|---|
| 0 to 34 | The playable chapters and their parts |
| 14 (GEYX), 15 (GEYZ) | Golf test levels the developers left on the disc (below) |
| 35 (TITL) | Boot logos and the intro; the boot code starts here |
| 36 (MENU) | A menu level |
| 37 to 43 | The seven country maps: AUS, BEL, CAN, COL, EGY, ICE, KEN |
| 44 (COMV) | Inside the Comvee: the "Game Select" hub with the board of 14 photos and the world map |
| 45 (EXT) | The title menu: logo, New Game, Load Game, Password |

All 46 have been named and checked by loading each one.

## How the game changes level

- The level state lives behind a pointer at `0x8008DA88` (`-32232(gp)`),
  which points to `0x800CB29C`. In that block: `+0x01` is the current level,
  `+0x18` bits 0 and 1 mean "change pending / running", `+0x1C` is the entry
  point within the level and `+0x1D` is the next level. The entry is copied
  to `+0x03`, the current camera (level part).
- Every exit and door calls one routine, `go_to_level(id, entry = 1)` at
  `0x8001B7C0`. It writes the next level and raises the pending flag.
- A check called once a frame from the main loop (`0x80010EA4`) at
  `0x8001D2D0` sees the flag and loads the level through `0x8001CCB4`.
  `0x8001CB3C` starts a level; the boot code calls it with 35 (TITL).

## Which entry each level starts on

The entry picks the opening camera, not where the player stands; the player's
place is fixed in the level data. Doors are zones in the level files (record
type `0x0E`, class 5): the level name is at `+0x34` and the entry at `+0x4C`.
All 46 level files and every `go_to_level` call were checked (December 2026).
Every first arrival uses entry 1, except one:

- **24 (JING)**, the Sphinx's throne room, is entered with **2**, by the doors
  in both JINE and JINF. Donnie starts beside the door at the side of the room,
  and only camera 2 shows him there. Camera 1 looks at the throne wall. Opening
  on camera 1 looks like an empty room with a staff in it.

No door leads to **23 (JINF)**: JINE's door goes straight to JING. JINF has its
own switches and its own door to JING, so it looks like a room that was cut
from the route.

## The Sphinx's throne room

The player is Donnie. He picks up the staff and plants it on two of the nine
floor spots, numbered 1 to 9 in rows from the throne side. Spot 3 (the row
nearest the throne, right) turns on the first light; then spot 5 (the centre)
turns on the second and opens the throne door (`0x801F8480` in SPHX.BIN). From
there Donnie walks to the throne by himself and the chapter ends. Spot 5 does
nothing until spot 3 has been used.

## The camera lens

Loading a level does not set the camera lens. `set_lens(h)` at `0x8001AFC0`
stores the lens at `0x800C94E0` and tail-calls `SetGeomScreen`. Only the
MENU.BIN overlay calls it: 192 for the Comvee (level 44), 440 for the other
levels it runs. When you leave the Comvee, it calls `set_lens(440)` right before
`go_to_level` (`0x801F7604`). Anything that jumps out of the Comvee another
way has to do the same, or the next level's 3D is drawn at 192/440 = 44%
size around the screen centre, over a full-size backdrop.

The level select hooks that per-frame check and asks for a level change the
same way an exit would, so the game loads it through its own code. Progress
and the memory card are not written.

## Two golf test levels

Levels 14 (GEYX) and 15 (GEYZ) are in the table like any other, but no way
into them has been found in normal play.

- **14, GEYX:** a bare purple grid floor on a grey checkerboard, with a very
  high camera. Eliza is there with a golf club and can hit a ball; there is
  no course. The camera really is that high: it is the same with the lens
  bug from picking levels in the Comvee fixed (0.4.1), seen in game on
  2026-12-22.
- **15, GEYZ:** a playable greybox golf hole: a wireframe-grid green, a
  bunker, a pond, a ramp, and a flag with a cup. Eliza has her club.

Both look like the developers' test rooms for the golf game. The level select
lists them under *Golf test levels*.

## Passwords and PPPP

The password screen takes four symbols. Each is a number from 0 to 15 shown as
a letter from A to P. The decoder at `0x8001D4D8` turns the four numbers into
progress flags and checks them.

`PPPP` (every number 15) sets every flag, passes the decoder's checks and
unlocks every chapter. It does not set the "game finished" flag
(`-0x7AC4(gp)`), which is only set when a chapter is actually finished.
Confirmed in game on 20 December 2026. It is the game's own password screen,
so it works without any mod.
