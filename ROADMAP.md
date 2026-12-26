# Smashing Roadmap

*Last updated: 26 December 2026*

This document describes where Smashing has been and where it's going. It is a
statement of intent, not a schedule; priorities may change.

## Where we are

This is 1.0. The game is finished in the way that matters most: it is playable
from the first chapter to the last, from your own disc, at the original speed.
Around it there is now a launcher that keeps a map of your expedition, a 60 FPS mode that
leaves the game's own timing alone, a level select, a steadier analog stick,
separate volumes, and a launcher and in-game menu that look and work like one
thing.

There is also more of the game to see. The Field Guide opens up everything on
your disc, sorted. Hidden Finds shows what the developers left on the disc, and
the forest crossroads, a room the finished game can't even load, is open again
and can be played through. Nigel, Marianne and everyday Debbie, whom we found in
no level, can take Eliza's place.

What's left is checking, comfort and reach: levels compared against the
original, conveniences such as save states in the menu, and Linux and the Steam
Deck. The pieces that aren't specific to this game are for other ports to use.

## Status key

| Status | Meaning |
|---|---|
| **Done** | Shipped in a released build |
| **Open** | Known and being watched or checked |
| **Planned** | Supported by the current framework; not yet scheduled |
| **Research** | Feasibility not yet established |
| **Idea** | Worth considering; nothing decided |
| **Shelved** | Tried and set aside; the linked note says why |

## Principles

1. **Faithful by default.** Original speed, timing and behaviour come first.
   Enhancements are optional and never alter how the game plays unless the
   player chooses them.
2. **No game content.** Smashing never distributes code, assets, audio or BIOS
   from the original release. Players supply their own verified disc.
3. **Free, permanently.** Every version, feature and update is free to download
   and play. Support never unlocks content.
4. **Nothing hidden.** Network features are opt-in. Smashing never downloads
   or installs anything until you press the button that says so.
5. **Built to share.** Work that is not specific to this game is designed to be
   reused by other ports (see [The Recomp Title Kit](#the-recomp-title-kit)).

---

## Released

Every change is in the [changelog](CHANGELOG.md).

| Version | Date | What it brought |
|---|---|---|
| **1.0.0** | 26 December 2026 | The complete port on Windows, with the Field Guide to everything on your disc and a neater look for the launcher and F10 |
| **0.8.0** | 25 December 2026 | Play as Nigel, Marianne or Debbie (a work in progress), with Nigel's own voice. A launcher that moves the same way everywhere by controller, menus that hold still, and ants that finally march |
| **0.7.0** | 23 December 2026 | The lost crossroads, playable. Calmer analog stick, separate volumes, and one look and order for the launcher and F10 |
| **0.6.0** | 23 December 2026 | Hidden Finds: Nigel, Marianne, everyday Debbie and the rest, with a play log to help check them |
| **0.5.0** | 22 December 2026 | 60 FPS out of experimental, in every level and cutscene |
| **0.4.1** | 21 December 2026 | Steadier 60 FPS and level select |
| **0.4.0** | 21 December 2026 | 60 FPS, level select and GPU choice |
| **0.3.2** | 20 December 2026 | Friendlier discs: `.chd` postcards, a lone `.bin`, plain messages for missing files |
| **0.3.1** | 18 December 2026 | Opt-in updates and the borderless window |
| **0.3.0** | 15 December 2026 | The expedition launcher, its progress map and the postcards |
| **0.2.0** | 14 December 2026 | First public release |

---

## Open now

| Item | Status | Notes |
|---|---|---|
| Play as Nigel, Marianne or Debbie | Open | A work in progress. Not every level has been seen with everyone, golf holes 2 to 9 among them, and a small piece of Debbie may stretch for a moment in Savannah Snarl. The lion ride and the cutscenes keep Eliza |
| The crossroads' path into Colombia | Open | The game closed there once and it hasn't happened again. Cause unknown. If it happens to you, please [open an issue](../../issues) |
| The rest of the Hidden Finds | Open | Each one is something we couldn't find in use, not something proven unused. Play logs from full playthroughs are how we find out |

---

## After 1.0

1.0 means the whole game, start to finish, on Windows. This list used to share
its milestone; it comes next instead.

| Item | Status | Notes |
|---|---|---|
| Per-level behaviour verified against the original | Open | The first part of Savannah Snarl was run beside the disc in an accurate emulator: for the first 58 seconds of play, every character, the camera and the game's random numbers matched. The rest hasn't been compared this way. Two early notes to look at: the staircase in the NIGHT level and the camera on golf hole 8 |
| Linux build and AppImage | Planned | Supported by the psxrecomp packager |
| Steam Deck verification | Planned | Controls, resolution and performance |
| Profile-guided optimisation for release builds | Planned | |
| Framework changes merged upstream | Planned | Retires the psxrecomp and recomp-ui forks |
| Code-signing decision | Planned | Azure Artifact Signing or a conventional certificate |

---

## Development tracks

What has shipped is in the [changelog](CHANGELOG.md); this is what hasn't.

### Picture quality

| Item | Status | Notes |
|---|---|---|
| Per-level review of PGXP and filtering settings | Planned | |
| HD texture pack support | Planned | Framework support exists; requires a texture pack and dumping guide |
| Whole frame or the game's display window | Idea | Smashing shows the whole 512×240 frame the game draws (a little more of the world map, and the game's own 1-pixel frame edge); a setting could crop to the game's display window instead |

### Frame rate and performance

| Item | Status | Notes |
|---|---|---|
| Per-level performance baselines | Planned | Average, 1% low and hitch counts, recorded with the overlay |
| Low-end hardware testing and recommended settings | Planned | Integrated graphics and older processors |
| Vulkan renderer | Research | Dependent on psxrecomp support for this title |

### Gameplay and convenience

| Item | Status | Notes |
|---|---|---|
| Save states in the in-game menu | Planned | The menu already supports state slots |
| Rewind defaults and presentation | Planned | |
| Fast-forward hotkey | Planned | |
| Option to skip boot and intro videos | Planned | |
| Controller prompts matching the connected pad | Planned | |
| Marianne and Debbie's own voices in *Play as* | Idea | They use the original voices today: Eliza's, and Debbie's in Don't Be Gull-able. Nigel's lines came from the cutscenes |
| Optional cheat mods | Research | Unlimited lives |
| Achievements | Research | |

### Accessibility

| Item | Status |
|---|---|
| High-contrast theme | Planned |
| Complete input remapping review | Planned |
| Translatable interface text | Planned |

### Launcher and in-game menu

| Item | Status | Notes |
|---|---|---|
| Recognise DecompBuddy installs and leave updating to DecompBuddy | Planned | |
| A disc picker on the Play page for switching dumps | Planned | Today the disc is chosen once and kept in `settings.toml` |
| Screenshot capture and gallery | Planned | |
| Compact controller-first quick menu | Planned | |

---

## The Recomp Title Kit

Many of Smashing's additions are not specific to this game. The Title Kit will
package them for reuse by any psxrecomp title and, where possible, by other
ports built on recomp-ui.

| Phase | Scope | Status |
|---|---|---|
| **1. Extract** | Generic performance overlay with an optional per-game location hook; Discord status module; in-game menu page helpers; theme files with a documented palette and contrast requirements | Planned |
| **1a. Feel** | Motion layer, living background (canopy, motes, embers, snow), synthesized sound palettes (marimba, glass, soft) and the PLAY transition, each chosen per title in `theme_game.ini` | Done (in recomp-ui on `smashing-local`) |
| **1b. Expedition shell** | The launcher layout, progress map read from a save, disc-extracted art and the updater, all driven by `theme_game.ini` `[shell]`, `[map]` and `[update]` so another title can reuse them without code | Done (in recomp-ui on `smashing-local`) |
| **2. Brand pack** | Generator that turns one master image into the logo mark, cover art, Windows and window icons and Discord art, together with their packaging notices and fingerprints; brand guidelines template | Planned |
| **3. Onboarding** | Generalised setup wizard and GitHub publishing wizard for any psxrecomp title; "start a new port" guide | Planned |
| **4. Other consoles** | Adaptation to other recomp-ui platforms | Research |

---

## Project infrastructure

| Item | Status |
|---|---|
| Release automation: package, checksum, release notes and draft release in one step | Planned |
| Automated checks for Smashing's own code, requiring no game data | Planned |
| Support link in the README | Planned |
| Regular rebasing of the forks onto upstream psxrecomp and recomp-ui | Planned |

---

## Shelved, and why

Some ideas were tried properly and set aside. They're recorded so nobody has
to rediscover the reason.

- **16:9 widescreen** (16 December 2026). It worked technically: the game
  rendered a wider frame. But the game-select screen and the level we
  measured both draw a painted backdrop exactly 512 pixels wide, and the 3D
  scenery never crosses those edges, so the extra space was empty. Stretching the art was rejected.
  Revisit only if a scene turns up with 3D past the edge and no painted
  backdrop. See [docs/research/widescreen.md](docs/research/widescreen.md).

---

Suggestions and bug reports are welcome through the repository's
[issue tracker](../../issues).
