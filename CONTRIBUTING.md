# Contributing to Smashing

Thanks for your interest. Smashing is a small, free fan project, so the most
useful contributions are clear bug reports and focused improvements.

## Reporting a problem

Open an [issue](../../issues) with the **Bug report** form. It asks for your
version, the launcher's disc check, where in the game it happened, and your
picture settings. The overlay's Full mode shows the level name, which helps a
lot.

Never attach, link or request disc images, BIOS files or saves from the
original game. Issues that do will be closed.

## Changing code

1. Build from source as described in the [README](README.md#building-from-source).
2. Keep changes focused: one fix or feature per pull request.
3. Original behaviour stays the default. Enhancements are options.
4. Changes to the `psxrecomp` or `recomp-ui` submodules go to Smashing's forks
   on the `smashing-local` branch, with a matching patch in [`patches/`](patches/)
   so the change can be reviewed and offered upstream.
5. Run recomp-ui's tests when you change the launcher or menu
   (`ctest` in a recomp-ui build).

## Theming another title

The living background, sound palette and colours come from one file,
`launcher/assets/theme_game.ini`. Its `[colors]`, `[ambient]` and `[sound]`
sections are documented in recomp-ui's `launcher_theme_overrides.h`. A new
port can get its own look and feel without touching code.

## Licence

By contributing you agree that your contribution is licensed under the
project's [MIT licence](LICENSE). Contributions to the submodules follow the
licence of that project.
