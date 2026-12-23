# The analog stick

Read from the game's code (main program and level overlays, SLUS-01128). The
new stick was played and approved in the running game on 23 December 2026; the
per-level list below comes from the code only.

## What was wrong

The pad started digital, and the runtime turned each stick axis into a full
D-pad press at 10% of its travel. At full tilt, about 6 degrees off straight was
already a diagonal, so running straight kept veering.

## What the game does with a DualShock

| Address | What |
|---|---|
| `0x80016294` | Reads the pads, once per game frame. Each axis byte `0x64`..`0x9B` counts as centre; past that, 41 per step, up to `0x1000` |
| `0x80016934` | `get_axis(player, &x, &y)`, the left stick |
| `0x800168E4` | Buttons, including the stick when it acts as a D-pad |
| `0x800C7C80` | Player 1's pad flags. `0x20`: the left stick is a D-pad. `0x10`: the right one is |
| `0x8001708C` / `0x80017034` | Set / clear flag `0x20` |

Where the code calls `get_axis`, D-pad bits win; otherwise the stick is added to
Eliza's position and she walks toward that point, any direction. In the code
that was read (MENU.BIN) the point must be at least 1502 of 4096 away or she
only turns on the spot, and there is one walking speed. A full round diagonal
gives about 3400, so diagonals work.

Each level picks when the player starts:

- Real stick: COVER, NILE, RAVEN, SAVANNAH, MENU (SAVANNAH's player code reads
  buttons only).
- Stick as a D-pad: BAMBOO, CAPYBARA, GEYSER, GULL, MTAILS, NIGHT, SPHX, STALAC,
  VINE and WTHINGS (right stick too).

The game's own stick-to-D-pad conversion needs about 94% of the travel, and at
full tilt registers nothing between roughly 20 and 31 degrees off straight.
Menus and cutscenes read buttons only.

## What we do (`src/smashing_stick.cpp`)

The left stick goes to the game as a real stick while the game is reading it for
walking, and as a D-pad otherwise: when the level's flag asks for one, or when
nothing has called `get_axis` for a frame. The D-pad version is eight equal
45-degree directions from half the travel. The real stick is made a third
stronger, so walking starts at about 38% of the travel.
