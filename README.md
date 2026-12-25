<p align="center">
  <img src="art/readme_banner_3x1.jpg" alt="Smashing!" width="100%">
</p>

<p align="center">
  A native PC port of <i>The Wild Thornberrys: Animal Adventures</i> (PlayStation, 2000),<br>
  statically recompiled with <a href="https://github.com/RetroPortingToolKit/psxrecomp">psxrecomp</a>.
</p>

<p align="center">
  <img src="https://img.shields.io/badge/platform-Windows%2010%20%7C%2011%20x64-2f6f4f" alt="Platform: Windows 10 | 11 x64">
  <img src="https://img.shields.io/badge/release-v0.8.0-f2872b" alt="Release: v0.8.0">
  <img src="https://img.shields.io/badge/code-MIT-e8c810" alt="Code licence: MIT">
</p>

<p align="center">
  <a href="https://decompbuddy.com/games/the-wild-thornberrys-animal-adventures-smashing-playstation"><img src="https://decompbuddy.com/badge.svg" alt="Listed on Decomp Buddy" height="28"></a>
  <a href="https://playported.com/ports/4203-the-wild-thornberrys-animal-adventures/"><img src="https://playported.com/badge.svg" alt="Listed on PlayPorted" height="28"></a>
  <a href="https://quiverlauncher.com/apps/the-wild-thornberrys-animal-adventures-smashing"><img src="https://img.shields.io/badge/Quiver-Listed-0369a1?style=for-the-badge&amp;labelColor=090f17" alt="Listed on Quiver" height="28"></a>
</p>

<p align="center">
  <a href="../../releases">Download</a> ·
  <a href="#requirements">Requirements</a> ·
  <a href="#installation">Installation</a> ·
  <a href="#faq">FAQ</a> ·
  <a href="ROADMAP.md">Roadmap</a> ·
  <a href="#building-from-source">Building</a> ·
  <a href="#licence">Licence</a>
</p>

<p align="center">
  <img src="docs/screenshots/gameplay.png" alt="Gameplay: the tomb" width="49%">
  <img src="docs/screenshots/gameplay2.png" alt="Gameplay: the long grass" width="49%">
</p>

<p align="center">
  <img src="docs/screenshots/crossroads.png" alt="The lost crossroads: Eliza in front of the path to Colombia, its name on the red banner" width="49%">
  <img src="docs/screenshots/crossroads2.png" alt="The lost crossroads from above, with paths leading into the forest" width="49%">
</p>

<p align="center">
  <img src="docs/screenshots/launcher.png" alt="The Smashing launcher: the expedition map with every postcard pinned" width="100%">
</p>

<p align="center">
  <img src="docs/screenshots/hidden-finds.png" alt="The Hidden Finds tab: Nigel, left on the disc, in his green and gold frame" width="100%">
</p>

## Overview

Smashing runs *The Wild Thornberrys: Animal Adventures* (USA, SLUS-01128) as a
native Windows program. The game's code was translated ahead of time into a PC
executable instead of being emulated at runtime. It keeps the original speed and
behaviour, renders at resolutions far beyond the PlayStation's, and wraps the
game in a launcher and an in-game menu made just for it.

The whole game is playable, start to finish: fourteen chapters across seven
countries, from your own disc. The launcher keeps a map of the expedition as you
go. It reads your memory card, counts the chapters you've finished, and pins the
game's own postcards to the countries you've visited.

And there's a little more of the game than there was in 2000.

### The lost crossroads

There's a clearing in the forest on your disc. Seven paths lead out of it, with
animals on the signs beside them, and nothing we found in the finished game ever
takes you there. It can't: try to load that room and the game crashes.

Smashing opens it. Walk Eliza up to a path, press **X**, and play the country at
the end of it, on the save you already have. Choose it under
**Mods → Forest crossroads** by setting *Home between countries* to *Crossroads
first*. It's off until you do, so the original game is still what you get by
default. The room, its art and its seven doors are the original's. The way there
and back, and the names on the banner, are our reconstruction. The whole story is
in [docs/research/levels.md](docs/research/levels.md#the-old-crossroads-level-36-menu).

### Play as the Thornberrys

Nigel, Marianne and everyday Debbie are on your disc too, finished, and we
couldn't find a level that uses them. Choose one with *Play as*, under
**Mods → Extras** in the launcher or **F10 → Mods** while you play, and they take
Eliza's place, golf included, and Debbie's in Don't Be Gull-able. Nigel even
talks, cheers and groans, in his own words from the cutscenes.

It's a work in progress. Marianne and everyday Debbie still use the original
voices, and the lion ride and the cutscenes keep Eliza. It's still her game underneath: how
you move, what you can reach and your save stay the same.

> **No game content is included.** Smashing ships no code, graphics, audio or
> BIOS from the original release. You supply a dump of your own disc.

## Where things stand

| | |
|---|---|
| **Latest release** | [v0.8.0](../../releases/tag/v0.8.0), 25 December 2026 |
| **Game** | Complete and playable from start to finish, with 60 FPS, a level select, the lost crossroads and three more Thornberrys to play as if you want them |
| **Launcher** | Progress map and postcards, Field Guide, Hidden Finds, memory cards, controls, mods and settings, opt-in updates. The in-game menu shares its look and its order |
| **Also on** | [QuiverLauncher](https://quiverlauncher.com/apps/the-wild-thornberrys-animal-adventures-smashing), [PlayPorted](https://playported.com/ports/4203-the-wild-thornberrys-animal-adventures/) and [DecompBuddy](https://decompbuddy.com/games/the-wild-thornberrys-animal-adventures-smashing-playstation), which installs the same release zips |

## Requirements

| | |
|---|---|
| **System** | Windows 10 or 11, 64-bit |
| **Graphics** | Any GPU with OpenGL support. Higher internal resolutions want a dedicated card |
| **Game** | Your own dump of the USA disc (SLUS-01128), as `.cue`/`.bin`, a lone `.bin`, or `.chd` |
| **BIOS** | None required. The free OpenBIOS is included |

The dump must match the verified [Redump record for this disc](http://redump.org/disc/7650/).
Redump publishes checksums of verified dumps; it does not distribute games. A
clean dump of a retail copy matches exactly:

| Data track | Value |
|---|---|
| Size | 632,624,496 bytes |
| CRC32 | `3bda1388` |
| SHA-1 | `1553caad1b248ea194a4f7c72d3b96f77b52d94c` |

File names do not matter. A `.chd` made from the same dump is accepted, and so
is the `.bin` on its own without its `.cue`.

## Installation

1. Download the latest release from the [Releases](../../releases) page and
   extract the zip to any folder you like.
2. *(Optional)* Verify the download. In PowerShell, run
   `Get-FileHash -Algorithm SHA256 <zip>` and compare the result with the
   `.sha256` file published alongside the release.
3. Run `SmashingRecomp.exe`.
4. Select your disc: the `.cue`, the `.bin` on its own, or the `.chd`. The
   launcher checks it before anything starts.
5. Press **Play**.

**Installing through DecompBuddy?** DecompBuddy asks for one disc file and, by
default, moves it into the game's `Game Files` folder. Give it the `.bin` (or
a `.chd`), then select that file in Smashing's launcher. If you give it the
`.cue`, only the `.cue` moves and its `.bin` stays behind, and the launcher
names the missing file instead of refusing the disc.

### Staying up to date

Turn on **Check for updates when the launcher opens** under PLAY. When a new
version is out, the launcher shows it and waits for you: press **Update**, and
the download is checked against its `.sha256` and swapped in when you restart.
Your saves and settings stay exactly where they are. Nothing is downloaded
until you press the button, and a copy you built from source never offers to
update itself. If you installed through DecompBuddy, you can leave this off
and update from DecompBuddy instead.

### Your saves

Your memory cards are `saves/card1.mcd` and `saves/card2.mcd`, in the folder
beside `SmashingRecomp.exe`, together with your settings (`settings.toml`,
`smashing.ini`, `keybinds.ini`, `input.ini`, `menu.ini`). Updating from the
launcher keeps all of them. If you update by hand, copy that folder and those files into the
new version's folder before you play.

## Features

**The launcher**
- A map of your expedition, read from the game's own save: each country shows
  how many of its chapters you've finished, and every finished chapter's
  "Postcard from the Wild" is pinned where it belongs
- A Hidden Finds tab, for what the developers left on the disc and we couldn't
  find the game using. Nigel, Marianne and everyday Debbie are there to turn
  around, zoom in on and watch walk, with 20 smaller finds under them, 41 moves,
  seven pictures, and tunes, voices and sounds to play
- A Field Guide to everything on your disc: the movies, every model and its
  moves, the painted backdrops, music, sound effects, voices and pictures,
  sorted and read from your own disc as you look
- Settings that explain themselves: click one and a card says what it does. For
  graphics and 60 FPS it shows a before and after. There's a search
  box, and *Reset to defaults* on every page
- Both memory cards side by side, with an editor for the saves on them
- What's new in this version, on the Play page

The postcards, finds and before and after pictures are read from your own disc,
and never leave your PC.

**Picture**
- Internal resolution from native up to 32×, starting at 4× on a new install
- PGXP geometry correction for stable, non-wobbling 3D
- *Faithful* and *Best* presets, plus individual control of every setting.
  *Best* matches your display's resolution (up to 4K) and turns on 60 FPS;
  *Faithful* is native resolution at the original 30
- CRT screen models, scanlines, texture filtering, antialiasing and dithering

**Play**
- Original game speed and timing, at the original 30 FPS
- 60 FPS, if you want it: in-between pictures make the 3D move at 60 while the
  game keeps its own timing. *Best* turns it on, or find it under
  **Settings → Display** or **F10 → Display**
- [Play as Nigel, Marianne or Debbie](#play-as-the-thornberrys), a work in
  progress
- Ants that never marched: the ants left behind in Grin and Capybara It, set off
  at last. Under **Mods → Extras**, off until you turn it on
- Level select: **F10 → Level select**, sorted by country, for any chapter,
  part or golf hole, plus two golf test levels the developers left on the
  disc. It goes through the game's own level-change code, so your save isn't
  touched. Turn it off in the **Mods** tab
- [The lost crossroads](#the-lost-crossroads) as your home between countries
- An analog stick that behaves: Eliza walks any way you point, in the levels
  where the game has analog walking, and the stick is a steady D-pad everywhere
  else. It's built in. Set the pad to D-Pad under **Controls** if you want the
  D-pad version everywhere
- Separate volumes for music, effects and voices, under **Audio**. At their
  defaults the mix is the original's
- An in-game menu on **F10**, **Ctrl+L** or **Select+L3**, for keyboard (arrows
  or WASD), mouse or controller. It has the launcher's look, with the settings in
  the same order, and *Menu size* makes both larger for a 4K screen or the couch
- Controller setup in the launcher, with per-player controller types. A controller
  reaches everything in the launcher, too: L1 and R1 change the page, and Start
  or B goes to Play from anywhere
- On a PC with both integrated and dedicated graphics, Smashing asks for the
  dedicated NVIDIA or AMD GPU (Windows' own Graphics setting still wins).
  **Graphics → GPU** lets you choose

**Extras**
- A play log for anyone who wants to help check the Hidden Finds: turn it on under
  **Mods → Diagnostics → Play log**, play, and
  [send us the file](https://github.com/TerpToke/SmashingRecomp/issues/new?template=play_log.yml)
  if one turns up or you've finished a few levels. Off by default, and nothing is
  sent by itself
- Performance overlay (Compact or Full, with a frame-time graph and the
  current level)
- Optional Discord status showing that you are playing Smashing (off until you
  turn it on: **Settings → System → Discord status**, or **F10 → System**)
- Disc verification with a clear explanation when a disc is refused
- Optional updates from the launcher, checked against each release's checksum

**Feel**
- A living background behind the launcher and the in-game menu: light through
  the jungle canopy, drifting pollen and fireflies that follow the local time
  of day and gather around the pointer
- Soft synthesized sound: every hover and step plays a note from one
  pentatonic scale, and PLAY rises into the game. No sample files, just a
  little marimba made on the fly
- Smooth motion throughout: sliding selections, gliding controller focus,
  smooth scrolling and a transition from the launcher into the game
- Reduced motion, on request or whenever Windows' animation effects are off

## FAQ

**Windows shows "Windows protected your PC".**
Smashing is a free fan project and its executable is not code-signed, so
SmartScreen does not recognise it yet. Choose **More info**, then **Run anyway**.
You can verify the download first (see [Installation](#installation)).

**My disc is refused.**
Smashing runs only on the exact retail disc it was built from. Another game,
another release or region, or a rip with errors is refused, and the launcher
says why. Re-dump your disc and compare it against the [requirements](#requirements).
If the launcher says a file is missing instead, your dump is fine: the `.cue`
has been separated from its `.bin`. Put them back in one folder, or pick the
`.bin` on its own.

**The first start with a `.chd` takes a moment.**
A `.chd` is compressed, so checking it means reading the whole disc once. That
happens once per file, behind a "Checking your disc..."
screen, and Smashing remembers the result; after that it opens straight away.

**The map has no postcards on it.**
Postcards appear for chapters you've finished, so a fresh save has an empty
map. They come from your disc each time the launcher starts, whether it is a
`.cue`/`.bin`, `.iso` or `.chd`.

**I'm stuck on a level.**
Press **F10**, open **Level select**, and jump to the next chapter or part.
Or type the password **PPPP** on the title menu's Password screen: it's the
game's own password system, and PPPP unlocks every chapter without marking
the game as finished. How both work is in
[docs/research/levels.md](docs/research/levels.md).

**What are the golf test levels?**
Two levels left on the disc that we haven't found a way into in normal play:
a bare grid with a sky-high camera where Eliza can still hit a ball, and a
greybox golf hole with a bunker, a pond and a flag. They look like the
developers' test rooms for the golf game, and the level select lists them
under *Golf test levels*.

**Why does the game run at 30 FPS?**
That is the original game's design: it renders one frame for every two screen
refreshes, and its game logic advances one step per frame, so simply
unlocking it would make everything run at double speed. Smashing keeps that.
The **60 FPS** setting (**Settings → Display** in the launcher, or
**F10 → Display** in game) adds an in-between picture on every other refresh
instead, so the game still runs at its own 30 FPS
underneath. Each in-between is built from the game's own 3D, projected with
the same arithmetic as the PlayStation's geometry chip, and checked against
the real frames first; if it doesn't line up, you see the original frame.
How it works is in [docs/research/60fps.md](docs/research/60fps.md).

**Is there a widescreen mode?**
No. It was built and tried, and it's shelved: the game's
backgrounds are painted exactly 512 pixels wide and the 3D scenery stops at
the same edges, so a wider view only shows empty borders. The full story is in
[docs/research/widescreen.md](docs/research/widescreen.md).

**It's running on my integrated graphics.**
Smashing asks hybrid-graphics PCs for the dedicated GPU, but Windows has the
final say. Set `SmashingRecomp.exe` to *High performance* in Windows Settings
→ System → Display → Graphics. On a desktop, also check that your monitor is
plugged into the graphics card rather than the motherboard.

**There is a short stutter on the title screen.**
It also happens on original hardware and in emulators. It is part of the game.

**How do I get to the crossroads?**
Set *Home between countries* to *Crossroads first* or *Comvee first*, in the
launcher under **Mods → Forest crossroads** or in the game under **F10 → Mods**.
**Triangle** goes back and forth between the clearing and the Comvee. You can
change your mind at any time, and your save is the same either way.

**Does it run on Linux or the Steam Deck?**
Not officially yet. Both are on the [roadmap](ROADMAP.md#v10--complete-port).

**How do I report a problem?**
Open an [issue](../../issues) describing what happened and where in the game.
The overlay's Full mode shows the level name, which helps a lot.

## Roadmap

The game is finished. What's left is checking, comfort and reach.

- **Being checked now:** *Play as*, which is new and hasn't been through every
  level with everyone, and one crash on the way from the crossroads into Colombia
  that happened once and hasn't come back. If anything looks wrong,
  [tell us](../../issues)
- **Planned:** save states and fast-forward in the menu, skippable intros, HD
  texture packs, Linux and Steam Deck
- **For other ports:** the overlay, menus, themes and launcher, packaged as the
  Recomp Title Kit

The full list is in [ROADMAP.md](ROADMAP.md), and what each version brought is in
the [changelog](CHANGELOG.md).

## Building from source

Requirements: Windows, Git, Python 3.11 or newer, psxrecomp's cmake-clang
toolchain (see psxrecomp's documentation), and your own disc dump.

```powershell
git clone --recurse-submodules https://github.com/TerpToke/SmashingRecomp.git
cd SmashingRecomp
python psxrecomp\tools\title.py build --project-root . --mode quick --disc "<path to your .cue>"
```

`quick` builds with the bundled OpenBIOS. A `release` build also compiles a
retail SCPH-1001 v2.2 BIOS backend and needs your own dump of that BIOS
(`--bios "<path>"`). The BIOS is read only at build time and is never copied
into the program or a package. Release packages are produced with
`psxrecomp\tools\package_title_release.py`, which rejects disc images, retail
BIOS files and save data.

The `psxrecomp` and `recomp-ui` submodules track Smashing's forks on the
`smashing-local` branch. They add the in-game menu's title page and overlay
hooks, mouse support in the menu, the launcher settings layout, the
wrong-disc message, and the motion, living-background and sound layers that
any recomp-ui title can theme. Each change is also kept as a patch in
[`patches/`](patches/).

## Support

Smashing is free, and every version will remain free to download and play.
<!-- Add the support link here, then delete this comment:
If you would like to support its development: **[Support Smashing](https://...)**.
-->
Support does not unlock any features or content.

## Credits

- [**psxrecomp**](https://github.com/RetroPortingToolKit/psxrecomp) and
  [**recomp-ui**](https://github.com/RetroPortingToolKit/recomp-ui) by Matthew
  Stanley and RetroPortingToolKit: the recompiler, runtime and launcher.
- [**OpenBIOS**](https://github.com/grumpycoders/pcsx-redux) by the PCSX-Redux
  authors: the free PlayStation BIOS included with Smashing.
- [**Redump**](http://redump.org): the verified disc record.
- *The Wild Thornberrys: Animal Adventures* was developed by KnowWonder and
  published by Mattel Interactive.

## Licence

| Component | Terms |
|---|---|
| Smashing's code (`src/`, `tools/`, project configuration) | [MIT](LICENSE) |
| psxrecomp | PolyForm Noncommercial 1.0.0, with additional permissions |
| recomp-ui | MIT |
| Smashing logo, cover and icon | Identification of this port only; see [`packaging/release/notices/`](packaging/release/notices/) |

Every release includes the full licence texts and third-party notices in its
`licenses` folder. Under psxrecomp's terms, Smashing and all of its updates
remain free of charge.

---

<sub>Smashing is an unofficial fan project, not affiliated with or endorsed by
the owners of <i>The Wild Thornberrys</i>, Nickelodeon, Mattel or Sony. All
trademarks belong to their respective owners. No original game content is
included or distributed.</sub>
