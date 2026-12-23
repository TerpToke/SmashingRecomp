# What a Thornberrys save holds

Research for the launcher's Play page: what the game writes to a memory card,
and what of it the launcher can honestly show. Read from the game's own code
(SLUS-01128 main program) and checked against a real card.

## The save on the card

- One block, file name `BASLUS-01128WILDTHRN`, title "Wild Thornberrys Animal Adv".
- A one-frame icon.
- **Five bytes of game data**, at offset 0x200 of the block. The rest of the block
  is zeros or unused (`FF`).

The card code (around `0x80055EE0`) copies the five bytes to and from five
globals (gp = `0x80095870`):

| byte | global | meaning |
|---|---|---|
| 0 | `0x8008DA58` (`-32280(gp)`) | progress flags, set A (bits 0–6) + parity (bit 7) |
| 1 | `0x8008DA59` (`-32279(gp)`) | progress flags, set B (bits 0–6) + parity (bit 7) |
| 2 | `0x8008D948` (`-32552(gp)`) | sound volume (effects, voice lines, movies), 0–9 (×14 → SPU volume) |
| 3 | `0x8008D949` (`-32551(gp)`) | music volume, 0–9 (×14) |
| 4 | `0x8008D94A` (`-32550(gp)`) | stereo (1) or mono (0): `0x800178DC` or `0x800178B4` on load |

The save has no time, no score, no current level, and no photos. Progress is
14 yes/no flags.

## The 14 progress flags

`0x8001D308`, called when a level ends (`0x80027C9C`) with the current level's
ID (byte 1 of the level struct at `-32232(gp)`), looks the ID up in two
7-entry tables and sets its bit. The tables are walked from the end, so bit
*k* is table entry 6−*k*:

- table A `0x8006175C`: 4, 31, 30, 17, 26, 32, 34
- table B `0x80061764`: 27, 3, 1, 13, 24, 16, 25

Level IDs are matched to levels through the briefing switch at `0x80028458`
(jump table `0x8008A9D4`, IDs 0–34). The flag is set by the last level of each
chapter:

| byte.bit | level ID | chapter (from its briefing) |
|---|---|---|
| A.0 | 34 | Temple: chase the Nightwalkers out (after 33, the crystals) |
| A.1 | 32 | Eliza's rain forest vine climb |
| A.2 | 26 | Nile River crossing |
| A.3 | 17 | Debbie's cliff climb |
| A.4 | 30 | Savannah: the bongo's charcoal (after 28–29, the wild dogs) |
| A.5 | 31 | Darwin's two-handed climb |
| A.6 | 4 | Dance with the wild girl |
| B.0 | 25 | Donnie's monkey chain |
| B.1 | 16 | Darwin and the capybaras |
| B.2 | 24 | Sphinx: the last mystery (18–24) |
| B.3 | 13 | Ice golf, hole 9 (holes 1–9 are IDs 5–13) |
| B.4 | 1 | Bamboo Forest, level 2 (after 0) |
| B.5 | 3 | Tasmanian tiger tracks, level 2 (after 2) |
| B.6 | 27 | Iceberg Lake |

IDs 14 and 15 share one branch with no briefing of their own (not yet identified).

### The tables pair chapters by country

Bit *k* of byte 0 and bit *k* of byte 1 are always the two chapters of the same
country: byte 0 holds each country's first chapter, byte 1 its second. In table
order (entry 0 to 6, i.e. bit 6 down to bit 0):

| bit | byte 0 | byte 1 | country |
|---|---|---|---|
| 6 | Wild Things (the dance, ID 4) | Raven Lunatics (Iceberg Lake, 27) | Canada (Vancouver Island) |
| 5 | In a Stalactite Spot (Darwin's climb, 31) | Cover Your Tracks (2–3) | Tasmania |
| 4 | Savannah Snarl (28–30) | Bamboo Baffle (0–1) | Kenya |
| 3 | Don't Be Gull-able (Debbie's cliff, 17) | Geyser Golf (5–13) | Iceland |
| 2 | After the Nile Crocodile (26) | Sphinx Jinx (18–24) | Egypt |
| 1 | Another Vine Mess (32) | Grin and Capybara It (16) | Colombia |
| 0 | The Nightwalkers (33–34) | Monkey Tales (25) | Belize |

Sources: the pairing and the chapter contents are from the game's code (flag
tables and briefings). Country and chapter names come from an outside summary
citing the game's manual (not read directly); every one matches its briefing,
and PSXDataCenter lists the game as "14 adventures". The table order (Canada
to Belize) is probably the game's own country order, not yet confirmed.

Bit 7 of each byte is the parity (XOR) of its seven flags. `0x8001D4D8` rebuilds
both bytes from four 0–15 digits (byte 0 = d0<<4 | d1, byte 1 = d2<<4 | d3) and
zeroes them if a parity bit is wrong. That reads like the game's password
system, next to a "pass" string by the save name. When all four digits are 15
(every flag set), the game sets `-31428(gp)` to 1.

## Checked against a real card

Card 1, December 2026: `0c 84 05 07 01`.

- byte 0 `0x0c` = A.2 + A.3, parity 0 (even): **After the Nile Crocodile, Don't Be Gull-able**
- byte 1 `0x84` = B.2, parity 1 (odd): **Sphinx Jinx**
- so: Egypt complete, Iceland one of two
- music 5, effects 7, setting on

Both parity bits agree with the flags, as the decoder requires.

## What this means for the launcher

- It can show which of the 14 chapters a save has finished, and how many.
- It cannot say where you are inside a chapter, when you saved, or what you
  scored. The card file's time is not a save time: the runtime also writes
  the card files when it sets them up.
- Only bytes 0–1 are progress; 2–4 are settings, and are not shown as progress.
