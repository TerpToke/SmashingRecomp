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
| 36 (MENU) | The old forest crossroads for choosing a country (below) |
| 37 to 43 | The seven country maps: AUS, BEL, CAN, COL, EGY, ICE, KEN |
| 44 (COMV) | Inside the Comvee: the "Game Select" hub with the board of 14 photos and the world map |
| 45 (EXT) | The title menu: logo, New Game, Load Game, Password |

All 46 have been named. All but 36 were checked by loading each one; 36
crashed the game until the fix described below.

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

## The old crossroads (level 36, MENU)

Nothing in the finished game leads here, and the finished game can't load it.
Seen on 2026-12-22, when picking it in Level select crashed the game; the rest
of this section is read from the disc and the code.

**Why it crashes.** The level places three things named `lev`, the country
signs. The game's list of things (`0x8006226C`) has no `lev`. The lookup
(`0x80031A00`) returns -1, and the set-up routine (`0x8001E3DC`) uses that as a
row number without checking, so it reads the row in front of the list and calls
address 0. The same bytes run on a PlayStation, so the original has the same
fault. `lev` is the only name in all 46 levels that the list doesn't know.

**The fix.** A hook on the set-up routine (`src/smashing_crossroads.cpp`) recognises `lev`, fills
in the same fields and gives the sign routines that do nothing. The signs stand
where the level puts them, but you can hardly see them: their board is only
about 21 by 2 of the picture's 512 by 240 pixels.

**What is still there.**

- Seven doors named `aus`, `bel`, `can`, `col`, `egy`, `ice` and `ken`, of the
  same kind as every other door, so the game's own door code should lead to the
  seven country maps.
- Four cameras and the zones that switch between them. Each camera has its own
  Eliza, but only as a place to start: the one the room opens on walks through
  all the views.
- Eliza's code for the maps and the Comvee (`0x801F69E0` and `0x801F7888` in
  MENU.BIN) still checks for level 36 by number, to use the Comvee's wide lens
  (192) on camera 1.
- Nineteen `name` zones, numbered 1 to 7, in front of the paths. On the country
  maps the same zones tell the sign `lev2` which place Eliza is facing.

**What is gone.** The code that ran `lev`. `lev2` can't stand in for it: it
only handles levels 37 to 43, and it expects a `room` zone that level 36 lacks.
Without it nothing sets where the X button goes, so X takes its starting value,
level 1 (Bamboo Baffle, part 2). Triangle goes to the Comvee, as on the maps.

### Playing through it, our reconstruction

`src/smashing_crossroads.cpp`, the mod *Forest crossroads* in Extras. *Home
between countries* (F10 > Mods, and Mods > Extras > Forest crossroads in the launcher): Comvee only (the default, the original
game), Comvee first, or Crossroads first. The hook sits at `0x8001D2D0` and
changes the destination `go_to_level` left behind:

| From | To, in the original | With the crossroads open |
|---|---|---|
| Title menu, ending, maps, chapters | Comvee | Crossroads, if that is first, on the camera that shows the country just left |
| Comvee, Triangle | Title menu | Crossroads |
| Crossroads, Triangle | Comvee | Comvee |
| Crossroads, pause and Quit | Comvee | Title menu |

- The save holds the 14 finished chapters, two volumes and one switch, and no
  place, so both homes share it.
- X goes to the level in Eliza's `+0x62`, and nowhere at 0. The mod fills in the
  `name` zone's number plus 36, the country's map. In her code 43, Kenya's map,
  stands for level 0, so a trip from here to level 0 is sent on to 43.
- Camera 1 uses the wide lens (192). The mod puts 440 back on the way out.
- The checkpoint box says "the forest" for "Commvee" when the crossroads is first.

- Left and right follow the screen. Eliza's code (`0x801F702C` to `0x801F712C`)
  takes the pad and the stick along the level's axes, right as +x and up as -z.
  The middle view looks along them, but the left and right views are turned 36
  degrees, so there she walks diagonally in the original. The mod turns the point
  she walks to by the camera, where her code measures how far off it is
  (`0x8001FEE0`, called at `0x801F7130`).

The routing, X, the text and the walking were run against the disc's own level
data and program outside the game. The trips and the walking were then seen
working in the game on 2026-12-22.

### Crossroads signs, our reconstruction

Part of the *Forest crossroads* mod, on when it is played through. It writes the
country Eliza is facing on the blank red banner. The art and the places are the
disc's; the code is ours.

Read from the disc and the code:

- One `lev` for each close-up camera (2, 3, 4), in that order in the level.
  Each lands on the middle of the banner from its own camera: x 257, y 38 of
  512 by 240.
- One model, a flat board of 332 by 37 with seven pictures of 248 by 48:
  Belize, Colombia, Egypt, Iceland, Kenya, Tasmania, Vancouver Island. A
  thing's move (+0x46) picks the picture.
- The `name` zones count in door order (`aus` 1 to `ken` 7). Eliza's code
  (`0x801F7888`) hands the number to the sign, but looks for `lev2`.

Guessed:

- That the banner names the path you stand in front of, and between two zones the
  nearest path in the view. On the country maps the game takes the name down
  between zones.
- The size and place. Every name has the same capital height, about 20 of 240
  lines, and is centered on the banner. The finished country maps don't use
  `lev2`'s own board (its start routine hides it for good); their names are
  painted into the picture, with "Tasmania" about 236 pixels wide. Ours is
  about 187, so every letter stays on the red of the ragged banner.
- Turning the board square to its camera.

Three pictures are touched up, in memory only. Belize's letters are empty
outlines on the disc and are filled in black like the other six. Colombia's
solid black background becomes see-through, and the red blot around its second
"o" is cut down to an outline. Tasmania's loses a thin line around its edge.

In a model x runs to the left as you look at it, y in depth and z up, and the
game turns the finished picture half way round as it draws (`0x80017FE8`). The
first version missed that, and in the game its names were upside down and
squashed. The corners now come from the game's own drawing code, run outside the
game on the level's data; the same run gives the upside-down names for the first
version. Seen the right way up in the game on 2026-12-22.

## Passwords and PPPP

The password screen takes four symbols. Each is a number from 0 to 15 shown as
a letter from A to P. The decoder at `0x8001D4D8` turns the four numbers into
progress flags and checks them.

`PPPP` (every number 15) sets every flag, passes the decoder's checks and
unlocks every chapter. It does not set the "game finished" flag
(`-0x7AC4(gp)`), which is only set when a chapter is actually finished.
Confirmed in game on 20 December 2026. It is the game's own password screen,
so it works without any mod.
