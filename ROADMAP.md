# Smashing Roadmap

*Last updated: 23 December 2026*

This document describes where Smashing has been and where it's going. It is a
statement of intent, not a schedule; priorities may change.

## Where we are

The game is finished in the way that matters most: it is playable from the
first chapter to the last, from your own disc, at the original speed. Little more than
a week after the first playtest build, Smashing has a launcher of its own, a map that
remembers your expedition, the game's own postcards pinned to it, updates that
arrive when you ask for them, a 60 FPS mode that leaves the game's own timing
alone, a level select built on the game's own level-change code, a tab for
the characters left behind on the disc, and a way to walk the room they left
behind too.

What's left is polish, reach and sharing. Polish: per-level checks against the original. Reach: Linux, the
Steam Deck, more installers. Sharing: packaging the pieces that aren't
specific to this game so other ports can use them.

## Status key

| Status | Meaning |
|---|---|
| **Done** | Shipped in a released or playtest build |
| **Built** | Implemented and tested; not yet in a released build |
| **Next** | In progress or scheduled for the coming milestone |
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

## Milestones

### v0.1 — Playtest

| Item | Status |
|---|---|
| Complete game playable from the player's own verified disc | Done |
| Themed launcher with logo, cover art and application icon | Done |
| Sidebar settings layout across nine sections | Done |
| In-game menu matching the launcher, with mouse, keyboard and controller input | Done |
| Performance overlay with frame-time graph and GPU wait statistics | Done |
| Optional Discord status | Done |
| Disc verification against the Redump record, with an actionable refusal message | Done |
| Release packaging with licence and asset notices, verified on a second PC | Done |
| Source repository with framework changes published as forks | Done |

### v0.2 — Public release (released 14 December 2026)

| Item | Status | Notes |
|---|---|---|
| Live verification of Discord status | Next | Requires art upload to the Discord application |
| Review of first-run defaults | Done | Discord status now opt-in; other defaults confirmed (4× resolution, overlay off, Playable Replays off) |
| Launcher and menu motion: eased hovers, sliding selections, page fades, smooth scrolling | Done | |
| In-game menu rework: launcher font, header, rows, steppers, footer key caps | Done | |
| Living background, themed per title and following the local time of day | Done | `theme_game.ini` `[ambient]` |
| Synthesized sound palette for the launcher and menu | Done | `theme_game.ini` `[sound]` |
| Transition from PLAY into the game | Done | |
| Gliding focus ring for controller and keyboard | Done | |
| README screenshots and support link | Next | Gameplay and launcher screenshots added; the support link remains |
| Issue templates | Done | Bug report and idea forms in `.github/ISSUE_TEMPLATE/` |
| `CHANGELOG.md` and release notes | Done | |
| First public GitHub release | Done | v0.2.0 |
| QuiverLauncher catalog listing | Done | Listed on [QuiverLauncher](https://quiverlauncher.com/apps/the-wild-thornberrys-animal-adventures-smashing). Art in `art/quiver/` |

### v0.3 — The expedition launcher

**0.3.0** (released 15 December 2026) gave the launcher a home of its own: the
jungle behind the page, and a map that remembers where you've been.

| Item | Status | Notes |
|---|---|---|
| Expedition launcher: jungle scene, brand and tabs across the top, big PLAY button, memory-card saves on the Play page | Done | `theme_game.ini` `[shell]` |
| Progress map read from the game's own save, chapter by chapter | Done | `theme_game.ini` `[map]`; see [docs/research/save-format.md](docs/research/save-format.md) |
| The game's "Postcards from the Wild" pinned to the map, read from your own disc at start-up | Done | cue/bin and iso; never shipped with Smashing |
| Best preset matches the display's resolution | Done | `theme_game.ini` `best_resolution` |
| Discord status off on a new install | Done | |

**0.3.1** (released 18 December 2026) tidied the window and made itself the
last version you need to download by hand.

| Item | Status | Notes |
|---|---|---|
| Opt-in updates from the launcher: checked against the release's `.sha256`, swapped in on restart, saves and settings kept | Done | Off unless turned on; `theme_game.ini` `[update]`. Only an installed release updates itself, never a source build. Verified end to end on Windows |
| Borderless window with one slim title strip (name, tabs, disc status, window buttons) | Done | `theme_game.ini` `[shell]` `frame = borderless` |
| Every tab in the Play page's centred column; Play page holds its layout at any size | Done | |
| Ask hybrid-graphics PCs for the dedicated NVIDIA or AMD GPU | Done | Windows' own Graphics setting still wins |

### v0.3.2 — Friendlier discs

**0.3.2** (released 20 December 2026) made discs friendlier and filled out
the Controls and Memory Cards tabs.

| Item | Status | Notes |
|---|---|---|
| Postcards from a `.chd` disc | Done | Read through recomp-image-core; before, a `.chd` got stamps instead |
| A disc is checked once per file, then remembered | Done | A `.chd` is hashed once behind a "Checking your disc..." screen and remembered in `cache/disc-digests.txt` beside the exe, so later starts open straight away. Fixes the launcher freezing on a `.chd` |
| Name the missing file when a `.cue` has lost its `.bin`, or a disc file was moved | Done | Used to be refused as if the dump were bad. Matters for DecompBuddy, which moves only the one file you give it |
| A lone `.bin` as the disc | Done | Always verified like its `.cue`; now documented |
| Fuller Controls and Memory Cards tabs | Done | Both cards side by side with every save, the Thornberrys save marked with its chapter count; a bigger controller card with the in-game hotkeys under it |
| Release packaging keeps its CMake cache on Windows | Done | Developer-facing: a path-spelling mismatch made the packager wipe and rebuild from scratch |

### v0.4.0 — 60 FPS and a level select

**0.4.0** (released 21 December 2026) made the game move at 60 FPS without
changing how it plays, and opened every level to anyone who gets stuck.

| Item | Status | Notes |
|---|---|---|
| 60 FPS mode (experimental, opt-in) | Done | In-between pictures from the game's own 3D, checked against each real frame; the game logic stays at 30. See [docs/research/60fps.md](docs/research/60fps.md) |
| Level select in the in-game menu | Done | Every chapter, part and golf hole, by country, through the game's own level-change routine. On by default; turn it off in the Mods tab. See [docs/research/levels.md](docs/research/levels.md) |
| All 46 levels in the game's table named | Done | Chapters, country maps, the Comvee, the title menu, and two developer golf test levels (14 GEYX, 15 GEYZ) found on the disc |
| The game's password system documented | Done | Four symbols A to P are numbers 0 to 15; `PPPP` unlocks every chapter without the finished flag |
| GPU choice: Auto, Dedicated or Integrated | Done | F10 → Smashing → GPU; the Full overlay names the GPU drawing the game |

### v0.4.1 — Steadier 60 FPS and level select

**0.4.1** (released 21 December 2026) fixes what a level-by-level check of
0.4.0 turned up.

| Item | Status | Notes |
|---|---|---|
| Ice, logs, turtles and crocodiles hold still at 60 FPS | Done | Look-alike things are told apart by the game's own object for each, and river crossings and restarts follow the game's own signals. See [docs/research/60fps.md](docs/research/60fps.md) |
| Slow-moving 3D no longer splits along a diagonal at 60 FPS | Done | In-between corners sit between the two game frames instead of on whole pixels |
| Grin and Capybara It at 60 FPS | Done | Its rain kept the whole level at 30; the drops themselves still move at 30 |
| 3D textures no longer jump by a texel | Done | A PC renderer bug, with 60 FPS on or off; closer to the PlayStation. Fixed in psxrecomp |
| Level select from the Game Select room draws levels at the right size | Done | The Comvee's wider camera lens is switched back before the jump |
| Level select opens the Sphinx's throne room on the right camera | Done | Sphinx Jinx, part 7. See [docs/research/levels.md](docs/research/levels.md) |

### v0.5.0 — 60 FPS, out of experimental

**0.5.0** (released 22 December 2026) makes 60 FPS a proper display setting,
finishes the in-between pictures, and puts the menus in order.

| Item | Status | Notes |
|---|---|---|
| 60 FPS out of experimental | Done | Every level and cutscene played through at 60. A display setting now: Settings → Display in the launcher, F10 → Display in game (live). Off until turned on; *Best* turns it on, *Faithful* turns it off |
| Turning characters keep their shape at 60 FPS | Done | Eliza no longer vanishes for one picture on an about-face. See [docs/research/60fps.md](docs/research/60fps.md) |
| One-off scripted moves at 60 FPS, in every level | Done | No longer blur for an in-between picture. Found in the game's code. The build had a general pass in game, not a check of each moment. See [docs/research/60fps.md](docs/research/60fps.md) |
| Stepped turns move smoothly at 60 FPS | Done | The wild dogs in Savannah and the devils in Cover. Same general pass in game |
| Menus tidied | Done | The game menu starts at Resume and uses the launcher's section names; window settings are under Display and drawing settings under Graphics, as in other emulators and ports; debug tools come last |
| Launcher map without a spare pin, and a progress line that wraps | Done | The pin showed beside Colombia, Belize or Canada once their chapters were done |

### v0.6.0 — Hidden Finds

**0.6.0** (released 23 December 2026) shows what the developers left on the
disc, and gives players a way to help check it.

| Item | Status | Notes |
|---|---|---|
| Hidden Finds tab: Nigel, Marianne, everyday Debbie and 18 smaller models, 40 moves, three pictures, two tunes, nine voice lines, 50 sounds and 13 notes | Done | Things we searched the whole game for and couldn't find in use. Read from the player's own disc; never shipped with Smashing |
| Play log: players help check the finds while they play | Done | Mods → Diagnostics, off by default; writes a text file, sends nothing |

### v0.7.0 — The lost crossroads

**0.7.0** (released 23 December 2026) opens a room the game never led to, and
makes everything around the game sound, steer and read better.

| Item | Status | Notes |
|---|---|---|
| Play through the forest crossroads, level 36 | Done | Off until chosen under Mods → Forest crossroads. The room is the original's; the way there and back and the banner names are our reconstruction. The game closed once on the way into Colombia and it hasn't happened again. See [docs/research/levels.md](docs/research/levels.md) |
| Calmer analog stick, with the game's own analog walking | Done | Built in. See [docs/research/analog-stick.md](docs/research/analog-stick.md) |
| Separate music, effects and voices volumes | Done | At their defaults the mix is the original's. See [docs/research/sound.md](docs/research/sound.md) |
| One settings map for the launcher and F10, with search, explanations, before and after pictures and Reset to defaults | Done | F10 wears the launcher's look; Menu size makes both larger |
| Hidden Finds: five more from the game's code, the crossroads' pictures and signs, and models at 60 FPS | Done | Read from the player's own disc |
| What's new, on the Play page | Done | `theme_game.ini` `[news]` |
| Exclusive fullscreen keeps its speed when you switch away | Done | Not yet tried again on the laptop that showed the slowdown |

### v0.7.1 — Menus that hold still

**0.7.1** (released 23 December 2026) is a small one for the menus.

| Item | Status | Notes |
|---|---|---|
| A clicked setting, mod or map country keeps its card up | Done | Pointing still previews until you click |
| F10 opens a page on a click, not as the pointer passes over its name | Done | |
| The pointer stays in F10 when you switch to exclusive fullscreen | Done | |
| *When you Alt+Tab* removed | Done | It didn't work |

### Next

| Item | Status | Notes |
|---|---|---|
| Whole frame or the game's display window | Idea | Smashing shows the whole 512×240 frame the game draws (a little more of the world map, and the game's own 1-pixel frame edge); a setting could crop to the game's display window instead |
| Recognise DecompBuddy installs and leave updating to DecompBuddy | Planned | |
| A launcher screenshot in the README | Done | |

### v1.0 — Complete port

| Item | Status | Notes |
|---|---|---|
| The whole game playable from start to finish | Done | Played through on 0.3.1 |
| Per-level behaviour verified against the original | Planned | Includes the NIGHT staircase and Hole 8 camera observations |
| Linux build and AppImage | Planned | Supported by the psxrecomp packager |
| Steam Deck verification | Planned | Controls, resolution and performance |
| Profile-guided optimisation for release builds | Planned | |
| Framework changes merged upstream | Planned | Retires the psxrecomp and recomp-ui forks |
| Code-signing decision | Planned | Azure Artifact Signing or a conventional certificate |

---

## Development tracks

### Picture quality

| Item | Status | Notes |
|---|---|---|
| Per-level review of PGXP and filtering settings | Planned | |
| 16:9 widescreen | Shelved | Backgrounds are painted at 512 pixels wide and the 3D scenery stops at the same edges, so there is nothing to show in the extra space. See [docs/research/widescreen.md](docs/research/widescreen.md) |
| HD texture pack support | Planned | Framework support exists; requires a texture pack and dumping guide |
| Improved cutscene presentation | Planned | Filtering and scaling presets for full-motion video |

### Frame rate and performance

| Item | Status | Notes |
|---|---|---|
| 60 FPS mode | Done | Opt-in since v0.4.0. In-between pictures from the game's own 3D; game logic stays fixed-step at 30. See [docs/research/60fps.md](docs/research/60fps.md). |
| Per-level performance baselines | Planned | Average, 1% low and hitch counts, recorded with the overlay |
| Low-end hardware testing and recommended settings | Planned | Integrated graphics and older processors |
| Cached disc verification for unchanged discs | Done | Checked once per file and remembered. v0.3.2 |
| Vulkan renderer | Research | Dependent on psxrecomp support for this title |

### Gameplay and convenience

| Item | Status | Notes |
|---|---|---|
| Save states in the in-game menu | Planned | The menu already supports state slots |
| Rewind defaults and presentation | Planned | |
| Fast-forward hotkey | Planned | |
| Option to skip boot and intro videos | Planned | |
| Controller prompts matching the connected pad | Planned | |
| Level select | Done | v0.4.0 |
| Optional cheat mods | Research | Unlimited lives |
| Achievements | Research | |

### Accessibility

| Item | Status |
|---|---|
| Reduced motion (title setting, and Windows' animation switch) | Done |
| Interface scaling and larger text (Menu size, v0.7.0) | Done |
| High-contrast theme | Planned |
| Complete input remapping review | Planned |
| Translatable interface text | Planned |

### Launcher and in-game menu

| Item | Status | Notes |
|---|---|---|
| Dashboard redesign to match the settings layout | Done | The expedition shell, v0.3.0 |
| Hidden Finds tab: characters, pictures, music and sounds left on the player's own disc, and notes on the rest | Done | v0.6.0. 21 models, 40 moves, three pictures, two tunes, nine voice lines, 50 unnamed sounds, 13 notes; each is a line in `theme_game.ini` |
| Play log: players help check the Hidden Finds while they play | Done | v0.6.0. Mods > Diagnostics, off by default; writes a text file, sends nothing |
| "What's new" panel | Done | v0.7.0. `theme_game.ini` `[news]`; update its lines and version with each release |
| Updates from GitHub Releases | Done | Opt-in; downloads only after you press Update, and verifies the checksum first. v0.3.1 |
| Fuller Controls and Memory Cards tabs | Done | v0.3.2 |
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
| Contribution guide (`CONTRIBUTING.md`) | Done |
| Checksummed release zips (`.sha256` beside every zip) | Done |
| Listing on DecompBuddy | Done |
| Listing on [PlayPorted](https://playported.com/ports/4203-the-wild-thornberrys-animal-adventures/) | Done |
| Release automation: package, checksum, release notes and draft release in one step | Planned |
| Automated checks for Smashing's own code, requiring no game data | Planned |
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
