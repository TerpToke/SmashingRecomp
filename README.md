<p align="center">
  <img src="art/readme_banner_3x1.jpg" alt="Smashing!" width="100%">
</p>

<p align="center">
  A native PC port of <i>The Wild Thornberrys: Animal Adventures</i> (PlayStation, 2000),<br>
  statically recompiled with <a href="https://github.com/RetroPortingToolKit/psxrecomp">psxrecomp</a>.
</p>

<p align="center">
  <img src="https://img.shields.io/badge/platform-Windows%2010%20%7C%2011%20x64-2f6f4f" alt="Platform: Windows 10 | 11 x64">
  <img src="https://img.shields.io/badge/release-v0.3.1-f2872b" alt="Release: v0.3.1">
  <img src="https://img.shields.io/badge/code-MIT-e8c810" alt="Code licence: MIT">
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

<!-- Launcher screenshot: uncomment once docs/screenshots/launcher.png exists.
     A 1920x1080 capture of the 0.3.1 Play page: slim title strip, PLAY, the
     memory-card saves and the map with a few postcards pinned. Keep any
     disc path out of frame.
<p align="center">
  <img src="docs/screenshots/launcher.png" alt="The Smashing launcher" width="100%">
</p>
-->

## Overview

Smashing runs *The Wild Thornberrys: Animal Adventures* (USA, SLUS-01128) as a
native Windows program. The game's code was translated ahead of time into a PC
executable instead of being emulated at runtime. It keeps the original speed and
behaviour, renders at resolutions far beyond the PlayStation's, and adds a
launcher and an in-game menu designed for the port.

> **No game content is included.** Smashing ships no code, graphics, audio or
> BIOS from the original release. You supply a dump of your own disc.

## Requirements

| | |
|---|---|
| **System** | Windows 10 or 11, 64-bit |
| **Game** | Your own dump of the USA disc (SLUS-01128), as `.cue`/`.bin` or `.chd` |
| **BIOS** | None required. The free OpenBIOS is included |

The dump must match the verified [Redump record for this disc](http://redump.org/disc/7650/).
Redump publishes checksums of verified dumps; it does not distribute games. A
clean dump of a retail copy matches exactly:

| Data track | Value |
|---|---|
| Size | 632,624,496 bytes |
| CRC32 | `3bda1388` |
| SHA-1 | `1553caad1b248ea194a4f7c72d3b96f77b52d94c` |

File names do not matter, and a `.chd` made from the same dump is accepted.

## Installation

1. Download the latest release from the [Releases](../../releases) page and
   extract the zip to any folder.
2. *(Optional)* Verify the download. In PowerShell, run
   `Get-FileHash -Algorithm SHA256 <zip>` and compare the result with the
   `.sha256` file published alongside the release.
3. Run `SmashingRecomp.exe`.
4. Select your disc (the `.cue`, or the `.chd`). The launcher checks it before
   anything starts.
5. Press **Play**.

**Installing through DecompBuddy?** By default, DecompBuddy moves the disc file
you pick into its own install folder. Smashing needs a `.cue`'s `.bin` beside
it, so if only the `.cue` moves, the disc can't be read. Use a `.chd` (one
file), turn the move off in DecompBuddy, or pick a copy of your dump rather
than the original.

To stay current, turn on **Check for updates when the launcher opens** under
PLAY. When a new version is out, press **Update**: the download is checked
against its `.sha256` and swapped in when you restart, and your saves and
settings stay where they are. If you installed through DecompBuddy, you can
leave this off and update from DecompBuddy.

## Features

**The launcher**
- The jungle behind the page, with PLAY front and centre and the saves on
  your memory cards beside it
- A map of your expedition, read from the game's own save: each country shows
  how many of its chapters you've finished, and every finished chapter's
  "Postcard from the Wild" is pinned where it belongs. The postcards come from
  your own disc when the launcher starts (cue/bin or iso; a `.chd` gets stamps
  for now)
- A borderless window: one slim strip holds the name, the tabs, the disc
  status and the window buttons, and every page sits in the same centred
  column at any size

**Picture**
- Internal resolution from native up to 32×, starting at 4× on a new install
- PGXP geometry correction for stable, non-wobbling 3D
- *Faithful* and *Best* presets, plus individual control of every setting
- CRT screen models, scanlines, texture filtering, antialiasing and dithering

**Play**
- Original 30 FPS game speed and timing
- In-game menu on **F10**, **Ctrl+L** or **Select+L3**, usable with keyboard
  (arrows or WASD), mouse or controller
- Controller configuration and memory cards in the launcher

**Extras**
- Performance overlay (Compact or Full, with a frame-time graph)
- Optional Discord status showing that you are playing Smashing (off until you
  turn it on in the in-game menu: **F10 → Smashing → Discord status**)
- Disc verification with a clear explanation when a disc is refused
- Optional updates from the launcher, checked against each release's checksum

**Feel**
- A living background behind the launcher and the in-game menu: light through
  the jungle canopy, drifting pollen and fireflies that follow the local time
  of day and respond to the pointer
- Soft synthesized sound: every hover and step plays a note from one
  pentatonic scale, and PLAY rises into the game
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

**Why 30 FPS?**
That is the original game's design: it renders one frame for every two screen
refreshes. Smashing preserves it. A 60 FPS mode is being investigated as a
separate project.

**There is a short stutter on the title screen.**
It also happens on original hardware and in emulators. It is part of the game.

**How do I report a problem?**
Open an [issue](../../issues) describing what happened and where in the game.

## Roadmap

Smashing **0.3.0** brought the expedition launcher and a map of your progress
read from your save, with the game's own postcards pinned to it. **0.3.1**
tidies the window and adds opt-in updates, so it's the last version you need
to download by hand. Next:

- **Discs:** accept a lone `.bin`, a clear message when a `.cue`'s `.bin` is
  missing, and postcards from `.chd` discs
- **Quality:** HD texture packs, better cutscene presentation (widescreen was
  tried and shelved: the game's backgrounds are painted 512 pixels wide)
- **Performance:** a 60 FPS investigation, per-level baselines, Linux and Steam Deck
- **Play:** save states in the menu, fast-forward, skippable intros
- **The Recomp Title Kit:** the overlay, Discord status, menu pages, themes and a
  brand-asset generator, packaged for any psxrecomp game

The full plan, with what is done and what is still research, is in
[ROADMAP.md](ROADMAP.md).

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
