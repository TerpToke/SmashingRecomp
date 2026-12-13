# Smashing! The Wild Thornberrys: Animal Adventures Recompiled

A native PC port of *The Wild Thornberrys: Animal Adventures* (PlayStation, 2000, SLUS-01128),
built with [PSXRecomp](https://github.com/RetroPortingToolKit/psxrecomp).

No game data is included. Select your own copy of the original disc in the launcher.

## Build

```
python psxrecomp/tools/title.py build --project-root . --mode release --disc <original-disc.cue> --bios <your-SCPH1001-v2.2-dump>
```

The retail BIOS is a developer-side build input only (it compiles an optional second BIOS backend);
it is never packaged. Players use the bundled OpenBIOS by default.

## Release

```
python psxrecomp/tools/package_title_release.py --root . --channel public --bios <your-SCPH1001-v2.2-dump>
```
