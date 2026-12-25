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
| `0x80025FC0` | Asks for a voice line: file, channel, seconds. Does nothing while another one plays |
| `0x80025B94` | Starts a voice line from the disc: file (1 to 4: XA1, XA2, XA3, LONGXA), channel |
| `0x80025EF8` | Ends a voice line. Called at its end mark, to cut it off (`0x80025CD0`) and when pausing (`0x800283C8`) |
| `0x8002607C` | Every frame: mutes the disc once the asked-for seconds are over |
| `0x800CE6D8` | Word: first sector of the line's file, then its channel |
| `0x800CE6E8` | Byte: 1 when no voice line is playing, 2 starting, 3 playing, 4 ended, 5 stopping |
| `0x80061C14` + 4 × file | Word: first sector of each voice file |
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

## Nigel's voice (`src/smashing_playas_voice.cpp`)

None of the 128 voice clips is Nigel: he only talks in the movies. With *Play as*
set to Nigel, 53 of Eliza's lines are heard as lines of his from there. The game
still plays hers, so its timing doesn't change. The runtime swaps what is heard
(`psx_mod_spu_replace_cd`).

A movie's sound is on channel 1, stereo at 37.8 kHz, in every eighth sector
starting with the eighth, without a gap. So a time in seconds gives the sector.
This was checked in the ten movies his lines come from, and the swap has been
heard in the running game.

Her cheers and groans are not voice clips but effects, in each level's own effects
file (`GEY_SFX`, `COV_SFX` and so on), started by program and tone through
`0x8002D834`. The level waits for them to end. So for Nigel hers plays at volume
zero and his is heard in place of the disc. Which is which was read from the level
code and a machine transcript of each effect; the table is in the source. In Don't
Be Gull-able they are Debbie's. Whoever she meets keeps their own.

`0x80027C7C` shows the message at a level's end (`a1` = 2 when won, 1 at a
checkpoint). Nigel says a line there that has no counterpart of hers. The
effect swaps have been heard in the running game, though not every one of them.

## What we do (`src/smashing_sound.cpp`)

Each sound is tagged as it starts, and the runtime scales tagged sounds as it
mixes. At 100 the result is the same, sample for sample. After a savestate loads,
every voice is tagged again from the table above.
