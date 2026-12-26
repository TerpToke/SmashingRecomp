# Changelog

All notable changes to Smashing are recorded here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and versions follow
[Semantic Versioning](https://semver.org/).

## [1.0.0] - 2026-12-26

The complete port on Windows: the whole game, start to finish, from your own
disc.

### Added
- The Field Guide, a new tab beside Hidden Finds with everything on your disc,
  sorted. Watch all 27 movies. Turn around all 120 models and step through every
  move in their files. See all 197 painted backdrops, and pick out the pieces
  that stand in front of you as you walk. Play the 24 tunes, every sound effect
  and all 128 voice lines, and look through the small pictures and the files
  themselves. A gold dot marks what's also a Hidden Find. As always, all of it
  is read from your own disc as you look at it. The words of the voice lines
  were written down by software and then tidied; a (?) marks the ones we aren't
  sure of.

### Changed
- A neater look. Every button, card and panel in the launcher and the F10 menu
  now has the same small curve, and pictures and movies are square, like photos
  in a guide book. In the Field Guide and Hidden Finds the pictures lost the
  boxes around them, so only the one you picked is outlined, and a movie's
  title, Play button and time bar line up with the movie. The big leaf-shaped
  Play button stays.

### Fixed
- Voice lines and movies played about 9% too loud next to the music and effects.
  They're now lowered by what the PlayStation's own disc filter takes off,
  going by an accurate emulator. Nigel's lines in *Play as* match.

## [0.8.0] - 2026-12-25

Includes 0.7.1, which was prepared but never released.

### Added
- Play as Nigel, Marianne or Debbie. The developers left all three on the disc,
  finished, Debbie in her everyday clothes, and we couldn't find them in any
  level. *Play as*, in the launcher under Mods and in the game under F10 > Mods,
  puts one of them in Eliza's place, and yes, they golf. How you move and what
  you can reach stay the same. Their models are read from your own disc, and
  working out her moves for them is our part. The lion ride and the cutscenes
  keep Eliza. She's still who you start as until you change it. This one is a work
  in progress.
- Nigel talks, too. He has no lines in the levels, only in the cutscenes, so each
  of Eliza's 53 lines got what he'd say himself just then: "Perhaps you'll have
  time to chat later" to a poacher, "Good heavens!" when a croc bites, and of
  course "Smashing!". They're read from the cutscenes on your own disc and
  follow the Voices volume. Eliza keeps her conversations. Marianne and Debbie
  keep her voice.
- He cheers and groans for himself as well: when his ball drops in or the geyser
  goes off, when he's caught, falls or gets soaked, and when he wins a level. He
  has no grunts to swing on the vines with, so he does that quietly.
- They can take Debbie's place, too, in Don't Be Gull-able, and Nigel has his own
  things to say to the birds. Marianne and everyday Debbie keep Debbie's voice
  there. With Play as on Eliza, the level is as it always was.
- "Smashing!" when you press Play in the launcher, Nigel's own, off your disc.
- Ants that never marched. Grin and Capybara It was going to have ants: their
  three trails are still in the level, right in front of Darwin, and so are the
  marching ants, but we found nothing that sets them off. Turn them on under
  Mods, in Extras. The trails and the march are the game's, how big they look is
  our choice, and they leave Darwin alone. Off until you turn it on.
- Three more Hidden Finds. Donnie eating a beetle: in Sphinx Jinx he bends down
  for it and the game cuts the rest off as it starts, so here it is in full. And
  two lines Eliza has for slipping in Another Vine Mess that the game never
  rolls for.

### Changed
- A controller moves the same way on every page of the launcher. L1 and R1 change
  the page, L2 and R2 change the page's own tabs (or the player, on Controls),
  and Start or B goes to Play from anywhere. A page you open starts you on its
  main option, and the buttons are named on screen while you use a controller.
- Click a setting and it stays chosen: the card beside it, with its explanation
  and its before and after, no longer changes when the pointer crosses other
  settings on the way there. The pictures beside the mods work the same way.
- Click a country on the Play page's map, or its name below, and its card stays
  up. Click it again, or anywhere empty, to close it.
- The in-game menu (F10) opens a page when you click its name, not when the
  pointer passes over it. The names still play their notes as you pass.

### Removed
- *When you Alt+Tab*, under System. It didn't mute or pause the game when it was
  tried, and it wasn't worth keeping. The game keeps playing, as it does by
  default in 0.7.0.

### Fixed
- Hidden Finds showed Donnie walking, running and jumping with a drum and a club.
  They belong to other moves of his, and the game hides them in these. Now the
  tab does too, and the moves have new names.
- Hidden Finds said the Sphinx's rolling ball would knock Donnie down. We've since
  watched it run: he bends down to pick it up.
- A controller reaches every option in the launcher, including the Settings and
  Mods tabs, the page names at the top and the window buttons.
- The glow around what you've selected is no longer cut off at the top of the
  launcher window.
- The pointer no longer disappears from the in-game menu (F10) when you switch
  between borderless and exclusive fullscreen there, and it no longer stays
  hidden after you go from fullscreen to a window.

## [0.7.0] - 2026-12-23

### Added
- Play through the forest crossroads, an early way to pick a country that the
  developers left on the disc with no door to it. *Home between countries*, in
  the launcher under Mods > Forest crossroads and in the game under F10 > Mods, has
  three choices: *Comvee only* is the original game, and
  *Comvee first* and *Crossroads first* open both rooms, with Triangle to go
  back and forth. The one you put first is where you start and where you come
  back to. It uses the same save either way, and you can change your mind at
  any time. The room and its art are the original's. The way there and back, and
  the country names on its banners, are our reconstruction. We also cleaned up
  three of the names, such as Belize's, which is only outlines on the disc.
  Left and right follow the screen in there. In the original room she walks
  diagonally in the left and right views.
- The launcher's Settings pages have a card that explains the option you're on.
  For graphics options and 60 FPS it shows a before and after, drawn by the
  launcher from your own disc: move the line across Nigel to compare.
- **Reset to defaults** at the foot of every Settings and Mods page.
- GPU, Discord status, Pause in menu, the volumes and *When you Alt+Tab* are in
  the launcher's Settings too, not only in F10. Pause in menu is remembered now.
- The crossroads' four views, read from your disc, beside its mod in the
  launcher.
- What's new, on the Play page.
- **Menu size**, under Display: Normal, Large or Extra
  large, for a 4K screen or the couch. It sizes the launcher too.
- Hidden Finds: the crossroads' four pictures, its seven country signs (Canada's
  says Vancouver Island), and a note about the room.
- Hidden Finds: five more, from reading the game's code. Grin and Capybara It
  gets a hundred ants ready and never draws one. The bongo drums turn out to be
  written in two parts, and you can hear them with the second part held back and
  with it brought in, the way Savannah Snarl's code would do it. The password
  letters R to Z are drawn but can't be picked, Wild Things has a scene that
  looks like a way to lose, and the ball was a trap for the Sphinx. Where
  something is our guess, the tab says so.
- Separate volumes for music, effects and voices, under Audio. They sit on
  top of the main volume and the game's own Sound and Music options, and at 100
  the mix is exactly the original's. Some short shouts are stored with the
  effects and follow that one. Movies follow only the main volume, because
  their music and voices are one recording.
- *When you Alt+Tab*, under System: keep playing (as before), mute, or
  pause until you come back.

### Changed
- The Play page's title, Play button and switches are centered over the cards
  below them.
- The in-game menu (F10) looks like the launcher now, with the logo, the big
  title, the handwriting and the same switches. Everything is where it was.
- The analog stick is calmer. It used to press the D-pad at the slightest
  touch, and anything a little off straight became a diagonal. Now Eliza walks
  in any direction you point, with the game's own analog walking, in the levels
  that have it. In the rest, and in menus, the stick needs a real push
  and straight and diagonal get equal room. Set the pad to D-Pad under
  **Controls** for the D-pad version everywhere.
- New installs start with a DualShock instead of a digital pad.
- The launcher's **Settings** and the in-game menu (F10) now have the same
  sections, in the same order, with the same names: Display, Graphics, Audio,
  System and Advanced. Every option has one home. The ones most players never
  need are under Advanced.
- Settings has a search box. Point at an option's name to read what it does, or
  why it is greyed out.
- PGXP is one choice instead of two switches: Off, On, Models only or Textures
  only.
- Hotkeys and the finer controller options moved to the **Controls** tab, and
  the default card folder to **Memory Cards**.
- The launcher's **Mods** tab looks and works like Settings: a tab for each
  group, and every mod with its switch, what it does and its options.
  Installing, versions and *Disable all* are under *Manage*.

### Fixed
- Exclusive fullscreen: switching to another window no longer slows the game and
  makes the sound stutter. Windows minimizes the game then, and it went on
  waiting for a screen that wasn't showing it.
- A diagnostics file beside the game no longer appears and disappears ten times
  a second while you play.
- Hidden Finds: models now move at 60 FPS or better on any screen that can. A 144 Hz
  monitor showed 48 pictures a second and a 75 Hz one 37, and a big model on a
  slower computer could fall below that. *PlayStation look* still holds each
  pose, as the console did.
- Level select: the old forest crossroads, listed as *Menu* before 0.6.0, crashed
  the game while it loaded. It is back, as *Forest crossroads*. The original has
  the same fault, but nothing in it leads there.

### Known issues
- The game closed once on the way from the crossroads into Colombia, and we
  haven't been able to make it happen again.

## [0.6.0] - 2026-12-23

### Added
- A Hidden Finds tab in the launcher, glowing so you can't miss it. It shows
  characters the developers finished and left on the disc, and that we found in
  no level: Nigel, Marianne, and Debbie in her everyday clothes. Turn
  them around, zoom in, watch the walks that were made for them, or switch to
  the PlayStation look. The models are read from your own disc when you open
  the tab, and nothing from it is copied or shipped.
- Eight more finds under the family: a female bongo with a run of her own, a
  raven, a red cliff bird, an orange frog, a golf geyser, the Sphinx's throne,
  a vine sap icon, and a file called JON with Eliza inside.
- The small leftovers too, so the list is complete: a ball, a clump of grass,
  three splashes, a floor switch with a fish on it, and
  Eliza five more ways, two of them in files called BEAR and SQUIRREL.
- Nine voice lines we couldn't find the game playing, ready to listen to on
  the same tab, with what is said and who says it. Five are a retired lion with
  advice for crossing the Nile, and in another Darwin gives away the secret of
  monkey gloves. They need a .cue/.bin, a lone .bin or a .chd, because an
  .iso leaves them out.
- Three pictures we couldn't find the game showing: two "We Win!" cards and a
  "We have to Start Over!".
- A title tune and a drum loop we found nothing playing, put together from the
  notes and instruments on your disc, and 50 more such sounds on pads you can
  press.
- Forty moves we couldn't find the game using, on a page of their own: a
  Tasmanian devil that rears up and howls, a tiger's walk, Darwin swinging
  hand over hand through a cave, Donnie leaping with a drum over his head, and
  Eliza tapping her foot at you.
- A green and gold frame around whatever you're looking at on that tab, with a
  different animal's track in each corner.
- Notes on the finds you can't look at: the hidden reset, the game playing
  itself, a room with no way in, seven animals who all share one drum, what is
  left of a cheat room, a menu whose drawing code is empty, four more
  languages for the memory card, and a clean-up for lightning we never found.
- A play log, so you can help check those finds. We searched the whole game, but
  one of them could still turn up while you play. Turn the log on in the Mods
  tab, under Diagnostics, and just play. It writes `hidden-finds-log.txt` beside
  the game: which finds the game used after all, how much of each level you've
  played, and what the log caught there. It adds up over your sessions, and the
  file ends with a link for sending it in. Nothing is sent by itself, and the
  file holds nothing about you or your PC.

### Fixed
- Level select no longer lists *Menu*, which crashed the game.

## [0.5.0] - 2026-12-22

### Changed
- 60 FPS is no longer experimental: every level and cutscene has been played
  through with it. It is a display setting now, at the top of
  Settings > Display in the launcher instead of on the Mods tab. It stays off
  until you turn it on, and if you already had it on, it stays on.
- *Best* on the Play page turns 60 FPS on along with the high resolution, and
  *Faithful* turns it off for the original 30. Your settings stay as they are
  until you press one. If you already use Best with 60 FPS off, the Play page
  says so, and pressing Best again adds it.
- 60 FPS is in the game menu too (F10 > Display > 60 FPS). It switches at
  once when 60 FPS was on as the game started; otherwise it begins the next
  time you start.
- The game menu (F10) is in a more natural order and uses the same section
  names as the launcher's settings: Game (resume, restart, launcher, quit)
  comes first, then Level select, General, Display, Graphics, Audio and Input,
  with the 60 FPS debug tools last. The GPU choice moved to Graphics, the
  performance overlay to Display and Discord status to General.
- Settings are split the way other emulators and ports do it, in the launcher
  and in game: Display is the window, VSync and 60 FPS; Graphics is the preset,
  renderer, resolution, filtering and effects. Graphics replaces Picture.

### Fixed
- 60 FPS: Eliza no longer vanishes for one picture when you turn her around.
  The in-between pictures squeezed anyone who turned: flat to a line on a full
  about-face, and a little narrower on smaller turns. Turning characters now
  keep their shape everywhere, not only in the Game Select room.
- 60 FPS: things the game moves somewhere in one go no longer smear on the way.
  That covers every such move in every level, such as Eliza getting on the bongo
  in Savannah or being set back after she is caught.
- 60 FPS: the wild dogs in Savannah and the devils in Cover turn smoothly
  instead of in steps, and turning characters no longer lose a sliver of their
  body on the side that turns away.
- The launcher's map no longer shows a spare pin with no postcard, seen next
  to Colombia, Belize or Canada once their chapters were done.
- The launcher's line under the title wraps in a smaller window instead of
  being cut off, and is short and sweet once every country is complete.

### Removed
- The 60 FPS "Capture only" mode, a leftover from building it. If it was
  selected, 60 FPS now simply shows its in-between pictures.

## [0.4.1] - 2026-12-21

### Fixed
- 60 FPS: ice floes and logs in Raven Lunatics no longer flicker when a floe
  melts or freezes again, or when one leaves one side of the river and comes
  back on the other. The in-between pictures mixed up floes that look alike.
  The Nile's turtles and crocodiles cross the same way and get the same fix.
- 60 FPS: the bird over the Nile and the fish in Raven Lunatics no longer flash
  halfway across the picture when the game sends them back to their start.
- 60 FPS: slow things, like the Nile's turtles, no longer flicker as if split
  along a diagonal. The in-between pictures rounded each corner to a whole
  PlayStation pixel, and now place it between the two game frames.
  Their textures also follow the two game frames, so one half no longer shifts
  on its own.
- 3D textures: one half of a flat piece, like a turtle's shell, no longer jumps
  by a texel. This was the PC renderer, with 60 FPS on or off.
- 60 FPS: Grin and Capybara It now runs at 60. Its rain kept the whole level at
  30. The raindrops themselves still move at 30.
- Level select: picking a level while inside the Comvee (the Game Select
  room) no longer shrinks everything 3D toward the middle of the picture. In
  Raven Lunatics that put Eliza in the water instead of on the shore. The
  Comvee uses a wider camera lens than the levels do, and the jump now
  switches it back first, the way the game does when you leave by the map.
- Level select: Sphinx Jinx, part 7 (the throne room) no longer opens on an
  empty-looking room. It started on a camera that didn't show Donnie, so it
  seemed like nothing was happening. It now opens on the same camera as when
  you walk in from the room before.

## [0.4.0] - 2026-12-21

### Added
- 60 FPS (experimental). Turn it on in the launcher's Mods tab, and
  the 3D characters and objects move at 60 FPS while the game itself still
  runs at its own 30, so its timing, physics and difficulty are exactly as
  they were. Each in-between picture is made from the game's own frames on
  either side of it, and is only shown when every 3D point checks out against
  the game's own frame; when one doesn't, you see the original frame instead.
  Off unless you turn it on.
- A GPU choice in the game menu (F10 > Smashing > GPU) for PCs with two
  graphics chips: Auto, Dedicated or Integrated. Auto uses the dedicated GPU,
  unless you already picked one for Smashing in Windows' graphics settings.
  A change takes effect the next time Smashing starts. The performance
  overlay's Full view now names the GPU drawing the game, so you can see
  which one it is.
- Level select. Open the in-game menu (F10), go to Level select, pick a
  country, and press any chapter, part or golf hole: the menu closes and the
  game takes you there, the same way its own maps and doors do. This game
  doesn't forgive much, so if a level has you stuck, you can now carry on.
  Your progress and memory card stay as they are. It's on by default and can
  be turned off under Extras in the launcher's Mods.
- Two levels the developers left on the disc are in the list too, under
  Golf test levels: a flat grid with a sky-high camera, and a greybox golf
  hole with a bunker, a pond and a flag. Both are still playable.

## [0.3.2] - 2026-12-20

### Changed
- The Memory Cards tab shows both cards side by side, with every save on
  each: its icon, name and size, laid out as the card's 15 places. Your
  Thornberrys save is marked with how many chapters it has done. Copy and
  delete saves from the button beside the title.
- The Controls tab has a bigger controller card that shows what each button
  is bound to, and under it the keys that work while you play.

### Fixed
- The launcher opens at a comfortable size: bigger on a big screen, and
  never so small that the tabs disappear. Before, a fresh install opened
  small enough to hide every tab but Play and push the Picture note under its
  buttons. On a narrow window the title strip now gives up the handwritten
  line and the pill's words first, so all the tabs stay.
- When a disc's file is missing, the launcher now says so and names it. A
  `.cue` copied without its `.bin` (DecompBuddy moves only the file you give
  it), or a disc file that was moved after you picked it, used to be refused
  as if your dump were bad. A `.bin` on its own works as the disc, and always
  has.
- The postcards on the map now show when your disc is a CHD too. Before, a
  CHD got stamps instead of the game's own postcards.
- Opening Smashing with a CHD disc no longer freezes the launcher. The CHD
  is checked once, the first time you use it, behind a "Checking your
  disc..." screen; after that Smashing remembers it and opens straight away.

## [0.3.1] - 2026-12-18

### Added
- Updates from the launcher: turn on "Check for updates when the launcher
  opens" under PLAY, and when a new version is out, press Update. The
  download is checked against the release's checksum and swapped in when you
  restart, and your saves and settings are kept. Off unless you turn it on.
  Only an installed release updates itself: a folder you built from source
  never offers updates, so a release can't replace your own build.
- A borderless launcher window: the header is now one slim title strip, with
  the name, tabs, disc status and minimize, maximize and close all on one
  line. Drag the strip to move the window.
- On a PC with both integrated and dedicated graphics, Smashing now asks
  the NVIDIA or AMD driver for the dedicated GPU. Before, it could run on the
  integrated chip without you knowing. Windows' own Graphics setting still
  wins if you set one.

### Changed
- Controls, Memory Cards and Settings sit in the same centred column as the
  Play page, so the tabs line up on a wide window instead of hugging the left
  edge.
- The Play page keeps its layout together on wide and small windows: the disc
  panel is a card beside PLAY instead of a strip across the top, the title
  shrinks to fit instead of running under it, and on very wide screens the
  page stays centred.

## [0.3.0] - 2026-12-15

### Added
- A new launcher look, the "expedition" shell: the jungle scene behind the
  page, the Smashing! brand and tabs across the top (Play, Controls, Memory
  Cards, Mods, Settings), and a Play page with a big PLAY button and the saves
  on your memory cards.
- A progress map on the Play page, read from the game's own save on your
  memory card: each country shows how many of its chapters you've finished.
  When the postcards can't be read from your disc (a CHD, for now), finished
  countries get a stamp instead.
- The game's own "Postcards from the Wild" on the map: each finished
  chapter's postcard is pinned to its country. They're read from your own
  disc when the launcher starts (cue/bin or iso; not CHD yet) and are never
  shipped with Smashing.
- New launcher art (scene, map, logo, icon, memory card and controller
  pictures) and the Lilita One and Caveat fonts, with their notices.

### Changed
- Discord status is off on a new install. Turn it on in the in-game menu
  (F10 → Smashing → Discord status). An existing `smashing.ini` keeps the
  value it already holds.

### Fixed
- The Best picture preset now sets the internal resolution to match your
  display, and its button stays lit if you pick 4K yourself. Before, Best set
  4x and choosing a higher resolution made it show as Custom.
- The map's corner brackets are no longer cut off on the right.
- A country clicked on the map no longer stays highlighted after you move to
  another one.
- The README's support section no longer shows a placeholder link.

## [0.2.0] - 2026-12-14

The first public release.

### Added
- A living background behind the launcher and the in-game menu: light shafts
  through the jungle canopy, pollen on a turning current of air, and fireflies
  that blink, wander and gather around a resting pointer or the PLAY button.
  The light follows the local time of day.
- Synthesized interface sound (marimba): hover and navigation notes from one
  pentatonic scale, confirm and back cues, value changes, menu open and close,
  and a rising swell when the game starts. No sample files are used.
- A transition from PLAY into the game, and a fade in from black when the game
  starts.
- A focus ring that glides between items when using a controller or keyboard.
- Smooth mouse-wheel scrolling in the launcher and the in-game menu.
- Reduced motion: `motion = reduced` in `theme_game.ini`, or automatically when
  Windows' animation effects are turned off.
- Gameplay screenshots in the README.
- GitHub issue forms for bug reports and ideas, and a contributing guide.

### Changed
- The in-game menu uses the launcher's typeface (Lato) at a sharp, native size,
  with a new header, a centred value column, a single stepper for number
  settings, key-cap control hints and a primary Resume button.
- The in-game menu panel is shorter so more of the game shows around it.
- Hover and press colours on buttons, checkboxes, dropdowns and sliders ease
  instead of switching.
- Settings sections and in-game menu pages open at the top of their list.
- Slimmer, rounded scrollbars.
- Playable Replays (Mods → Diagnostics) is off by default, so nothing is
  recorded and no message appears at boot unless you turn it on.
- Updated to the latest recomp-ui: per-player controller types, linked seats
  and device options on the controller Configure page.

## 0.1.0-playtest - 2026-12-13

### Added
- The complete game, recompiled to run natively on Windows from the player's own
  verified disc (SLUS-01128).
- A themed launcher with the Smashing logo, cover art and application icon.
- Settings in a sidebar layout across nine sections, with Faithful and Best
  picture presets.
- An in-game menu matching the launcher, usable with mouse, keyboard (arrows or
  WASD) and controller.
- A performance overlay with a frame-time graph and GPU wait statistics.
- Optional Discord status.
- Disc verification against the Redump record, with a clear message when a
  disc is refused.
- Release packaging with licence texts and asset notices.

[Unreleased]: ../../compare/v0.5.0...HEAD
[0.5.0]: ../../releases/tag/v0.5.0
[0.4.1]: ../../releases/tag/v0.4.1
[0.4.0]: ../../releases/tag/v0.4.0
[0.3.2]: ../../releases/tag/v0.3.2
[0.3.1]: ../../releases/tag/v0.3.1
[0.3.0]: ../../releases/tag/v0.3.0
[0.2.0]: ../../releases/tag/v0.2.0
