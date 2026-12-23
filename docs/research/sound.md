# Music, effects and voices

Read from the game's code (main program and MENU.BIN, SLUS-01128). The separate
volumes haven't been listened to in the running game yet.

## Who is making the sound

| Address | What |
|---|---|
| `0x80049EE0` | Starts a sound on a PS1 voice, for effects and music alike |
| `0x800FD6A8` | Half-word: the voice (0-23) being started |
| `0x800FCEA0` + 56 × voice | Half-word: who asked for it. `0x21` is an effect, anything else a tune's number |
| `0x80049440` | Starts an effect (`SsUtKeyOnV`). Two callers: the effects update `0x80022EC4` and a memory-card sound `0x80057388` |
| `0x8004A8F0` | Starts a note of a tune |
| `0x80025B94` | Starts a voice line from the disc |
| `0x800CE6E8` | Byte: 1 when no voice line is playing |
| `0x80054CD4` | Plays a movie |

Tunes only use their own instrument banks and effects only use theirs, so the
split follows the game's own, with two limits:

- Some short shouts, such as Eliza's when she falls, are stored with the
  effects. They follow the effects volume.
- A movie's music, effects and voices are one recording. It follows only the
  main volume.

## The game's own options

The options screen has Sound, Music and Stereo/Mono, saved on the memory card
([save-format.md](save-format.md)). Sound covers effects, voice lines and
movies. Each step is 14 on the PS1's volume scale. Smashing's volumes scale what
comes out after that, so the two multiply and neither moves the other.

## What we do (`src/smashing_sound.cpp`)

Each sound is tagged as it starts, and the runtime scales tagged sounds as it
mixes. At 100 the result is the same, sample for sample. After a savestate loads,
every voice is tagged again from the table above.
