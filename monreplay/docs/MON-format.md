# The Maniacs of Noise (.mon) format

The `.mon` rips hold the replayer the Maniacs of Noise used from about 1990: Charles Deenen's, Reyn
Ouwehand's and Jeroen Tel's music for *Mazemania*, *Unreal*'s levels, *Flimbo's Quest*, *Lord of the
Rings*, *Mysterious Worlds*, *Dragon Wars*, *Rubicon*, *Chinese Chess*, *Death Trap*, *Gyroscope* and a
crack intro by Conspiracy. This describes the format and the replayer's behaviour, as measured from the
original replayers (see the last section). Offsets are from the rip's first byte unless they say
otherwise. Numbers with $ are hexadecimal.

## Builds

A rip is the replayer's program, which is position-independent, followed by its data. It starts with
three jumps (`4E FA xxxx`): +0 stops or pauses, +4 is the tick, called once a frame, and +8 starts subsong
d0 (from 1). There are three builds, told apart by the target of the +4 jump:

| Build | Rips | +4 jumps to | Song table | Song entry |
|---|---|---|---|---|
| A | Chinese Chess, Rubicon, Death Trap, Dragon Wars, Lord of the Rings, Mysterious Worlds, Conspiracy's intro | other addresses | period table + $410 | 12 bytes |
| B | Mazemania, Unreal level 2, Flimbo's Quest | $1AE | period table + $90 | 16 bytes |
| C | Unreal level 1, Unreal's flying level, Gyroscope | $162 | period table + $90 | 16 bytes |

Builds B and C read their tables' end codes the same way and have the same synth instruments. Build C's
patterns have fewer commands, with other numbers.

## Data

| What | Where | Notes |
|---|---|---|
| Subsong count | period table − 6 | a byte |
| Period table | starts `20 00 1E 30 1C 80 1A E8` | words, descending |
| Song table | see Builds | per subsong: four order-list offsets (words, from the song table; 0 = voice unused), then the master volume byte (+8, $40 = full), a byte with no effect found, and the speed byte (+10: ticks per unit) |
| Instruments | after the song table | 64-byte records, numbered from 0 |
| Order lists | song table + offset | words |
| Patterns | song table + offset | bytes |
| Tables | after the patterns | envelopes, vibratos, arpeggios and waveform lists |
| Samples | after the tables | |

Every offset in the data counts from the song table. LC values are offsets into the rip.

### Order lists

| Word | Meaning |
|---|---|
| below $F000 | a pattern (offset from the song table) |
| `F0xx` | transpose the following patterns by xx semitones (signed) |
| `F1xx` | play the next pattern xx times |
| `F2xx` | fade in: the master volume starts at 0 and steps up by 1 every xx ticks, to the song's |
| `F3xx` | fade out: the master volume steps down by 1 every xx ticks |
| `F5xx` | go to word xx of the list |
| `F6xx` | stop: the first voice to reach one stops the song |

The commands in front of each list's first pattern are read when the song starts.

### Instrument record

| Bytes | Field |
|---|---|
| +0 | builds B and C: 0 a sample, 1 or 2 a synth (below). Build A: no effect found |
| +1 | synths: ticks per waveform step (0 stays on the first). Build A: non-zero (with +0 = 0) a synth, in one replayer only |
| +2 | word: base period. A note's period is (table[note + transpose] × base) >> 10 |
| +4 | long: the sample's offset; synths: word, the waveform list's offset |
| +8 | word: length in words |
| +A | word: loop start in words from the sample's start (the loop runs to the end); $FFFF no loop |
| +C | word: the volume envelope's offset |
| +E | volume |
| +F | ticks per envelope value |
| +10 | word: the vibrato table's offset, 0 none |
| +12 | vibrato delay in ticks |
| +13 | ticks per vibrato value (0: no vibrato) |
| +14 | word: the arpeggio table's offset, 0 none |
| +16 | ticks per arpeggio value |

### Table end codes

| Table | Build A | Builds B and C |
|---|---|---|
| Envelope | `81 xx`: while the note is held, loop back xx values (`81 01` holds the value); once released, go on past it. `80`: the end, held | a byte $80 + i: go to value i |
| Vibrato | `80 xx`: loop back xx values | `80 xx`: go to value xx |
| Arpeggio | `80 xx`: loop back xx values | a byte $80 + i: go to value i |

A vibrato or arpeggio position is a byte: stepping on, or looping back, wraps it within 256 values.

### Patterns (builds A and B)

| Bytes | Meaning |
|---|---|
| nn ll (nn < $80) | note nn, lasting ll units |
| F0 | the pattern's end |
| F1 xx | instrument xx |
| F2 xx | volume xx instead of the instrument's, for the following notes until the next F1 |
| F3 nn ss | note nn, sliding over ss units to the next note byte, which gives the target and the length. The note starts at that byte, with the instrument current then |
| F4 nn ss ll | slide the playing note to note nn over ss units (0: at once), lasting ll units |
| F5 xx | rest for xx units |
| F6 hh ll | arpeggio table hhll for the following notes, until the next F1 |
| F9 xx | release the note and wait xx units (build A) |

A unit is the song's speed in ticks.

### Patterns (build C)

| Bytes | Meaning |
|---|---|
| nn ll (nn < $80) | note nn, lasting ll units |
| FE xx | instrument xx |
| FF | the pattern's end |

## Ticks

Each tick, first every voice whose event has ended reads its next event, then the fade steps, then each
voice computes its period and volume.

- **The last tick of an event** writes nothing and moves nothing, but a slide steps on. If the next event
  starts a note, DMA goes off on that tick; if it's a rest, the volume goes to 0. If the slide is still
  running on that tick, the next note slides again, from the same start to its own period, over the
  same number of ticks.
- **A rest** writes nothing after that.
- **Period:** the note's period, with the slide and the arpeggio, minus the vibrato, written as a word
  (a period below 0 wraps).
- **Volume:** ((volume × envelope) >> 6) × master >> 6. Build A computes it again only on a note's first
  tick and when the envelope steps (even when it holds), so a fade or a volume change is heard at the
  next envelope step.
- **Envelope:** the first value on the note's first tick, then the next every +F ticks, before the volume
  is computed.
- **Vibrato:** from tick +12 of the note, a value every +13 ticks; the period is lowered by
  value × (period >> 7), computed as the value is taken and held for its ticks.
- **Arpeggio:** a value every +16 ticks from the note's first tick (not on an event's last tick), added
  to the note. The note indexes the period table as a byte, unchecked: past the table it reads whatever
  follows. The arpeggio stays on the note that started (a note byte, or F3's target) through F4 slides,
  while the slide's offset goes to F4's note; on F4's own tick the period changes only if the arpeggio
  takes a value then.
- **Slides:** start + (target − start) × i / n, rounded towards zero, over n = units × speed ticks, the
  first step on the tick after the command. The slide is kept as an offset from the target's period, so
  an arpeggio applies on top. A note keeps the transpose it started with.
- **F4:** takes the current instrument's vibrato (table, delay and speed) at the same position. A sliding
  F4 cancels a loop write still due.
- **Fades:** a step every xx ticks. A fade-out ends on the tick the master volume reaches 1: that tick
  is written, then DMA goes off on every voice and the song stops.
- **F6 stop:** nothing is written on that tick. On the tick before, when a voice's last tick looks ahead
  to the stop, no voice writes the DMA off it would write before its next note.

## Paula

- **A note:** LC and LEN from the record, DMA on; on the next tick, the loop's LC and LEN (for a sample
  without a loop, the replayer's 4-word silent buffer, 14 bytes before the period table). When that next
  tick is the note's last, build A writes the loop on the tick after, and build B never writes it.
- **F4 at once:** the sample's LC, LEN and DMA on again, on that tick and the next, then the loop. DMA
  is already on, so the sample doesn't restart.
- **Synths (builds B and C):** the waveform list holds words: `FFFD nnnn` sets LEN to nnnn, then
  waveform offsets, one every +1 ticks (LEN, then LC), then `FFFF nnnn` goes back nnnn bytes. The
  waveforms are pulse waves in the rip's data, so the sound is pulse-width modulation. Type 1 starts its
  list again on every note. Type 2 carries on from where the last note left it, until an instrument
  command, which starts it again even for the same instrument.
- **Build A synths:** only in the *Mysterious Worlds* end music, whose replayer is longer (its period
  table is at $9BC). The list holds bytes: a wave number, `FE nn` (nn ticks per wave) and `FF nn` (go
  back nn bytes). Wave n is the word pair (LEN, offset) at song table + $CD8 + 4n. LC and LEN are
  written every tick.

## Hosts

The replayer's flag byte (24 bytes before the period table) has a bit that skips every sixth tick.
Calling +0 on a stopped replayer sets it, which Conspiracy's *Black Crypt* crack intro does, so it plays
its song at 5/6 speed (its recording repeats every 73.84 s, 3,072 ticks × 6/5 at 49.92 Hz). Two trainers
with the same song, Betrayal's *Castlevania +7* and Mystic's *Bubba 'n' Stix +10*, play it at full speed,
as the file does. The library plays every song at full speed, a tick per PAL frame (49.92 Hz).

## How it was measured

The original replayers were run, without reading their code, from WinUAE savestates: Razor 1911's *Maniacs
of Noise Musicpack #2* and *#3*, Scoopex's *Music Art by the Maniacs of Noise*, Switch's *Maniacs of Noise -
Unreleased Tunes*, Sanity's *Blah Blah 3*, the Maniacs of Noise's *Music & Soundeffect Examples 4* and their
*Lord of the Rings* demos, the games *Unreal* and *Rubicon*, and the three intros above. Their Paula
writes were logged per tick. Patched songs (hand-made patterns, instruments and order lists in memory)
settled the rules one at a time.

The library matches the originals on every voice's period, volume, LC, LEN and DMA writes over 12,000
ticks (four minutes) in 91 of the 94 subsongs in those savestates. The others:

- Conspiracy's intro, at 5/6 speed (above).
- The first tick of *Mysterious Worlds*' space music (both copies), from state the savestate left
  behind; exact from the second tick on.

### Recordings

WinUAE recordings (no filter, no interpolation, 48 kHz) of 18 songs were compared with the library's
output: *Mysterious Worlds*' end music (Scoopex), *Rubicon*'s title music (the game) and end music
(*Musicpack #3*), *Chinese Chess*' title music (Scoopex), *Dragon Wars*' four long in-game tunes
(*Musicpack #3*'s copy has all five), *Unreal*'s level 2 and *Mazemania*'s first song (Scoopex), three of
*Lord of the Rings*' in-game sounds, *Flimbo's Quest*'s title and game-over music (*Musicpack #2*), and
*Unreal*'s level 1 music from three sources: *Musicpack #2* and Scoopex (modland's `unreal level 1.mon`)
and the game's flying level (`unreal flying.mon`, a slightly different rip of the same song). They cover
all three builds, including the moments the rules above came from (slides carried into the next note, F3
and F4, byte-wrapped tables, periods below 0).

- **Fit.** With 20 Hz–5 kHz band limits and each voice fitted with its own time offset (`voicefit.js`
  in `tests/wav`), the residual is −12 to −30 dB per side in builds A and B and −8 to −16 dB in build C,
  with no timing drift. With one offset per side the left side fits less well in some songs (−3 to
  −8 dB): the original writes the voices at slightly different moments in the frame, while the library
  writes all four at once.
- **Blind listening.** Each recording and the library's output were spliced together in random
  stretches of 3–9 seconds (1–2 seconds for the five-second game-over jingle), with crossfades at the
  joins. No join could be heard in any of the 18 songs (287 joins).
- **Frame rate.** *Unreal* plays its flying level at 50.0804 Hz, 0.32% faster than the library's PAL
  frame rate, so the game's recording drifts a second ahead over five minutes. Its splice was made from a
  build of the library ticking at 50.0804 Hz; the library itself plays every song at 49.92 Hz.
- *Blah Blah 3*'s copy of *Flimbo's Quest* isn't a useful reference: the music disk fades the title music
  in over about 80 seconds, outside the replayer.

---

This documentation was generated using AI development tools (Claude Code by Anthropic).
