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

Build A's replayer grew from game to game. Its versions are told apart by where the period table sits
(the program's length), and differ in three things:

| Period table | Rips | Arpeggios | Instrument +0 = 0 |
|---|---|---|---|
| $85E, $866 | Lord of the Rings | no | plays nothing |
| $86C | Rubicon | no | plays nothing |
| $86E | Death Trap, Dragon Wars title, Mysterious Worlds (most) | no | plays nothing |
| $876 | Mysterious Worlds loader | no | plays nothing |
| $880 | Conspiracy's intro | no | plays nothing |
| $898 | Chinese Chess | no | plays nothing |
| $8C6 | *Musicpack #3*'s Dragon Wars in-game copy (no modland rip) | yes | not known |
| $8DE | Dragon Wars combat, end and game | yes | a sample, as any other |
| $9BC | Mysterious Worlds end | yes | a synth, wave table at $1AA4 |
| $AF4 | *Musicpack #3*'s Dragon Wars combat and end copies (no modland rip) | yes | a synth, wave table at $1E06 |

Where arpeggios are "no", the replayer plays no arpeggio from instrument +14 or pattern F6 (F6 still
takes its two bytes).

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
| `F2xx` | fade in: the master volume starts at 0 and steps up by 1 every xx ticks (00: 256), to the song's |
| `F3xx` | fade out: the master volume steps down by 1 every xx ticks (00: 256) |
| `F5xx` | go to word xx of the list (a list may start with one) |
| `F6xx` | stop: the first voice to reach one stops the song |

The commands in front of each list's first pattern are read when the song starts.

### Instrument record

| Bytes | Field |
|---|---|
| +0 | builds B and C: 0 a sample, anything else a synth (below; 1 and 2 are used). Build A: 0 plays nothing (the period and volume are written, but no LC, LEN or DMA on), a synth or a sample, by replayer (see Builds) |
| +1 | synths: ticks per waveform step (0 stays on the first). Build A synths: not 0, the wave list starts again on every note; 0, it carries on |
| +2 | word: base period. A note's period is (table[note + transpose] × base) >> 10, cut to 14 bits for builds B and C's samples (their synths and build A keep 16) |
| +4 | long: the sample's offset; synths: word, the waveform list's offset |
| +8 | word: length in words |
| +A | word, signed: loop start from the sample's start, in words (builds A and B) or bytes (build C), the loop running to the end (LEN less the loop start as words, in every build); $FFFF no loop |
| +C | word: the volume envelope's offset |
| +E | volume |
| +F | ticks per envelope value (0: 256) |
| +10 | word: the vibrato table's offset, 0 none |
| +12 | vibrato delay in ticks |
| +13 | ticks per vibrato value (0: 256) |
| +14 | word: the arpeggio table's offset, 0 none (ignored by the older build A replayers, see Builds) |
| +16 | ticks per arpeggio value (0: 256) |

Every offset (tables, waveforms, patterns) is a word from the song table, and the table and waveform
offsets are signed: $8000 and up point before the song table.

### Table end codes

| Table | Build A | Builds B and C |
|---|---|---|
| Envelope | `81 xx`: while the note is held, loop back xx values (`81 01` holds the value); once released, go on past it. `80`: the end, held | a byte $80 + i: go to value i |
| Vibrato | `80 xx`: loop back xx values | `80 xx`: go to value xx |
| Arpeggio | `80 xx`: loop back xx values | a byte $80 + i: go to value i |

A vibrato or arpeggio position is a byte: stepping on, or looping back, wraps it within 256 values. In
builds B and C a code's target can be a code again, which is followed in turn, and an envelope that
starts with a code goes to its target on the note's first tick.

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
| F6 hh ll | arpeggio table hhll for the following notes, until the next F1 (no effect in the older build A replayers) |
| F9 xx | release the note and wait xx units (build A) |

A unit is the song's speed in ticks. An event's length is a 16-bit count of ticks, so a length of 0 (or a
speed of 0) is 65,536 ticks. Bytes $80–$EF act as $F0–$FF by their low nibble. The other bytes from F7
on (F9 in build B) aren't commands: the original runs past its command table.

### Patterns (build C)

| Bytes | Meaning |
|---|---|
| nn ll (nn up to $FA) | note nn, lasting ll units (past $7F the note reads past the period table) |
| FE xx | instrument xx |
| FF | the pattern's end |

FB to FD do something else, not worked out: no song uses them.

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
  value × (period >> 7), the period taken as an unsigned word, computed as the value is taken and held
  for its ticks.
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
- **Fades:** a step every xx ticks. A fade-out ends on the tick before the step that would take the
  master volume from 1 to 0: that tick is written, then DMA goes off on every voice and the song stops.
- **F6 stop:** nothing is written on that tick. On the tick before, when a voice's last tick looks ahead
  to the stop, no voice writes the DMA off it would write before its next note.

## Paula

- **A note:** LC and LEN from the record, DMA on; on the next tick, the loop's LC and LEN (for a sample
  without a loop, the replayer's 4-word silent buffer, 14 bytes before the period table). When that next
  tick is the note's last, build A writes the loop on the tick after, and build B never writes it.
- **F4 at once:** the sample's LC, LEN and DMA on again, on that tick and the next, then the loop. DMA
  is already on, so the sample doesn't restart.
- **Synths (builds B and C):** the waveform list holds words: `FFFD nnnn` sets LEN to nnnn, then
  waveform offsets (signed), one every +1 ticks (LEN, then LC), then `FFFF nnnn` goes back nnnn bytes.
  `FFFE nnnn` writes nnnn as the period on that step's tick, and the next waveform is taken on the same
  step (*Gyroscope* uses it). Before a list's first `FFFD`, LEN is whatever the voice had. The
  waveforms are pulse waves in the rip's data, so the sound is pulse-width modulation. Type 1 starts its
  list again on every note. Type 2 carries on from where the last note left it, until an instrument
  command, which starts it again even for the same instrument.
- **Build A synths:** in the two longest replayers (period table at $9BC or $AF4; see Builds), an
  instrument with +0 = 0. The list (at +4's word) holds bytes: a wave number, `FE nn` (nn ticks per
  wave) and `FF nn` (go back nn bytes). It starts with no step, on its first wave, until an `FE nn`.
  Wave n is the word pair (LEN, signed offset from the song table) at the replayer's wave table + 4n,
  a fixed place in each replayer ($1AA4 or $1E06 in the rip). LC and LEN are written every tick. With
  +1 not 0 the list starts again on every note; with +1 = 0 it carries on from the last note until an
  instrument command (F1). The tick that turns DMA off before a note counts as a step tick, unwritten;
  the note's first tick doesn't.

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

### Sweep

A sweep then tried each byte and word of the format at its edge values (0, 1, 2, 3, 4, $10, $40, $7F,
$80, $81, $FE, $FF and their word forms): 11,872 test songs, each patched into a savestate's rip in
memory and played by the original and the library (`tests/monsweep.py` in the research repository).
Every rule above that came from it (lengths and speeds of 0, signed offsets, the loop start, aliased
pattern bytes, the 14-bit period, `FFFE`, chained table codes, build C's notes, build A's +0, the fade's
end, a list starting with F5) holds on every savestate of its build. *Gyroscope*'s first subsong is the
only modland song that changed: it uses `FFFE`, and now matches the original (its data in *Unreal*'s
flying-level replayer) over 12,000 ticks.

What still differs, by design or not worked out:

- Bytes and order-list words that aren't commands (F7 on in patterns, F4 in order lists), instrument
  numbers past the instruments, offsets that point outside the file or into the replayer's variables:
  the original reads or runs whatever is there.
- *Musicpack #3*'s *Dragon Wars* in-game replayer ($8C6) works its periods out differently even on a
  plain song; its own music matches, and no modland rip uses this replayer. F6 in build B plays an
  octave lower than the library.
- A voice that plays a note before any instrument command: it reads whatever instrument state the
  voice was left with (*Dragon Wars* game subsong 4's voice 1 does this, at volume 0).
- Build A's envelope codes as a first value or right after another code.
- The LEN of a synth before its list's first `FFFD`, which depends on what the voice played before.

### Build markers

A second pass, on 2026-12-13, ran the sweep's tests on every build A replayer there is. The modland rips'
own replayers were run without their games: the rip written into a savestate's cleared memory, +0
called once (it fills the replayer's handler table, as the games had done), +8 starting a subsong
and +4 called once a tick. Run that way, each rip played exactly as its game's copy does, and the
library matches all 74 modland subsongs on their own rips' replayers over 3,000 ticks. The only
exception is the note before an instrument above, at volume 0. This is how the replayers in Builds
were told apart, and it covered the two
replayers no savestate holds: *Dragon Wars*' ($8DE, all three modland rips) and the *Mysterious
Worlds* loader's ($876).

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
