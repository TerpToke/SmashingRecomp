<p align="center">
  <img src="art/readme_banner_3x1.jpg" alt="Smashing!" width="100%">
</p>

<p align="center">
  A native PC port of <i>The Wild Thornberrys: Animal Adventures</i> (PlayStation, 2000),<br>
  statically recompiled with <a href="https://github.com/RetroPortingToolKit/psxrecomp">psxrecomp</a>.
</p>

<p align="center">
  <img src="https://img.shields.io/badge/platform-Windows%2010%20%7C%2011%20x64-2f6f4f" alt="Platform: Windows 10 | 11 x64">
  <img src="https://img.shields.io/badge/release-v0.7.0-f2872b" alt="Release: v0.7.0">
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

The whole game is playable, start to finish. All fourteen chapters across
seven countries run from your own disc, and the launcher
keeps a map of the expedition as you go: it reads your memory card, counts the
chapters you've finished, and pins the game's own postcards to the countries
you've visited.

> **No game content is included.** Smashing ships no code, graphics, audio or
> BIOS from the original release. You supply a dump of your own disc.

## Where things stand

| | |
|---|---|
| **Latest release** | [v0.7.0](../../releases/tag/v0.7.0), 23 December 2026 |
| **Game** | Complete and playable from start to finish, with an optional 60 FPS mode and a level select |
| **Launcher** | The expedition launcher: progress map, postcards, Hidden Finds, memory cards, controls, settings, opt-in updates |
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
- The jungle behind the page, with PLAY front and centre and the saves on
  your memory cards beside it
- A map of your expedition, read from the game's own save: each country shows
  how many of its chapters you've finished, and every finished chapter's
  "Postcard from the Wild" is pinned where it belongs. The postcards are read
  from your own disc when the launcher starts and never leave your PC (cue/bin,
  iso or `.chd`)
- A borderless window: one slim strip holds the name, the tabs (Play,
  Controls, Memory Cards, Mods, Settings, Hidden Finds), the disc status and the window
  buttons, and every page sits in the same centred column at any size
- A memory card editor on the Memory Cards tab, for the saves on both cards
- A Hidden Finds tab: Nigel, Marianne and everyday Debbie, finished on the disc,
  but in no level we could find, to turn around, zoom in on and watch walk. With
  20 smaller finds under them, 40 moves, seven pictures, and tunes and sounds we
  couldn't find the game using, and notes on the rest. Read from your own disc, like the postcards
- A play log for anyone who wants to help check those finds: turn it on under
  **Mods → Diagnostics → Play log**, play, and
  [send us the file](https://github.com/TerpToke/SmashingRecomp/issues/new?template=play_log.yml)
  if one turns up or you've finished a few levels. Off by default, and nothing is sent by itself

**Picture**
- Internal resolution from native up to 32×, starting at 4× on a new install
- PGXP geometry correction for stable, non-wobbling 3D
- *Faithful* and *Best* presets, plus individual control of every setting.
  *Best* matches your display's resolution (up to 4K) and turns on 60 FPS;
  *Faithful* is native resolution at the original 30
- CRT screen models, scanlines, texture filtering, antialiasing and dithering

**Play**
- Original 30 FPS game speed and timing
- 60 FPS (off until you press **Best** or turn it on in **Settings → Display**, or in game with
  **F10 → Display → 60 FPS**): in-between pictures so the 3D moves at 60 while the game keeps its own
  30 FPS timing
- Level select: **F10 → Level select**, sorted by country, for any chapter,
  part or golf hole, plus two golf test levels the developers left on the
  disc. It goes through the game's own level-change code, so your save isn't
  touched. Turn it off in the **Mods** tab
- The forest crossroads: an early way to pick a country that the developers left
  on the disc with no door to it, playable again. Off until you choose it with
  *Home between countries* (**Mods → Forest crossroads**, or **F10 → Mods**); the
  way there and the names on its signs are our reconstruction
- In-game menu on **F10**, **Ctrl+L** or **Select+L3**, usable with keyboard
  (arrows or WASD), mouse or controller
- Controller configuration in the launcher, with per-player controller types
- Analog stick: Eliza walks any way you point, in the levels where the game has
  analog walking, and the stick is a steady D-pad everywhere else. Set
  the pad to D-Pad in the launcher if you want the D-pad version everywhere
- Separate volumes for music, effects and voices, and a choice to mute or pause the game when you
  Alt+Tab away, under **Audio** and **System** in **Settings** or **F10**. At their defaults nothing changes from the original
- On a PC with both integrated and dedicated graphics, Smashing asks for the
  dedicated NVIDIA or AMD GPU (Windows' own Graphics setting still wins), and
  **F10 → Graphics → GPU** lets you choose Auto, Dedicated or Integrated

**Extras**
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
Not yet, and probably not soon. It was built and tried: the game's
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

**Does it run on Linux or the Steam Deck?**
Not officially yet. Both are on the [roadmap](ROADMAP.md#v10--complete-port).

**How do I report a problem?**
Open an [issue](../../issues) describing what happened and where in the game.
The overlay's Full mode shows the level name, which helps a lot.

## Roadmap

**0.3.0** gave Smashing the expedition launcher and a map of your progress,
with the game's own postcards pinned to it. **0.3.1** tidied the window and
added opt-in updates, so it's the last version you need to download by hand.
**0.3.2** made discs friendlier: postcards from `.chd`, a disc check that
runs once instead of every start, plain messages when a file goes missing,
and fuller Controls and Memory Cards tabs. **0.4.0** brought 60 FPS, a
level select for anyone stuck on a hard level, and a GPU choice. **0.4.1**
steadied them: the ice, logs and turtles hold still, Grin and Capybara It runs
at 60 in the rain, and the level select opens every level the way the game
does. **0.5.0** takes 60 FPS out of experimental: it has a proper place in the
display settings, *Best* turns it on, characters keep their shape when they
turn, and the menus are in a more natural order. **0.6.0** opens the Hidden
Finds: Nigel, Marianne, everyday Debbie and the rest of what we found left on
the disc, with a play log so you can help check them. **0.7.0** lets you walk
the forest crossroads the developers left behind, calms the analog stick, gives
music, effects and voices their own volumes, and puts the launcher's settings
and the in-game menu in one order and one look. After that:

- **Launcher:** recognising DecompBuddy installs
- **Picture:** a choice between the whole frame the game draws (a little more
  of the world map) and the game's own display window; HD texture packs
- **Performance:** per-level baselines, Linux and Steam Deck
- **Play:** save states in the menu, fast-forward, skippable intros
- **The Recomp Title Kit:** the overlay, Discord status, menu pages, themes and a
  brand-asset generator, packaged for any psxrecomp game

The full plan, with what is done, what is built and what is still research,
is in [ROADMAP.md](ROADMAP.md).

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
