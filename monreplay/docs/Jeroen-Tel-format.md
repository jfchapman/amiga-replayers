# Jeroen Tel format

Jeroen Tel's Amiga replayer, as used by the Maniacs of Noise in 1989–1990 (*Onslaught*, *Unreal*,
*Stormlord*, *Insects in Space*, *Tusker*). There is no file format as such: each `.jt` file is a rip,
the replayer's program and the music data as they sat in memory, and the replayer changed from game to
game. This describes the data and what the replayer does with it, as worked out from the original's
Paula writes. No replayer code was read; see "How it was measured".

Pointers in a rip are absolute addresses. Offsets here are into the rip.

## Finding the tables

The tables move from rip to rip, so they are found from the data:

1. **Period table:** the first place the words `$0358 $0328 $02FA $02D0` occur: 36 Protracker periods
   (octaves 1-3, $358 ... $072), then 4 × $0050.
2. **Instrument pointers:** right after the period table (+$50), one long per instrument, while the
   values stay within -$2000/+$4000 of the first. The first instrument record follows the table, which
   gives the address the rip was saved from (its first byte's address).
3. **Voice records:** four pointers $28 apart, pointing at the replayer's variables $A0 bytes before
   the pointers themselves.
4. **Songs:** 18-byte entries ending 6 bytes before those variables, counted backwards while their four
   pointers point into the rip after the voice pointers.
5. **Pattern pointers:** after the voice pointers (+16), one long per pattern, up to the first order list.
6. **Arpeggio pointers:** after the last instrument record, a list of pointers whose first table
   follows the list.

## Versions

The rips differ in a few ways. The library tells them apart as follows.

| | How it's recognised | Rips |
|---|---|---|
| Slides, $FE in order lists, voices the song doesn't use: see those sections | arpeggio table 0 is `00 00 00 00 FE` (the others: `00 00 FE`) | *Onslaught* |
| PER/VOL written after the notes, with this tick's values | a 10-byte sequence of that build's program | *Insects in Space*, both *Tusker*s |
| Order lists go back to per-voice loop positions | four byte constants 8 bytes apart early in the program | *Stormlord* title (7, 5, 8, 8); *Unreal* (all 0) |

## Timing

One tick per PAL frame (49.9204 Hz). The games ran the replayer from the vertical blank. The rate was
the screen's, so *Unreal*'s interlaced title ran at 50.000 Hz and its highscore table at 50.0804 Hz;
the library plays every song at 49.9204 Hz (at most 0.3% slower).

## Songs (18 bytes)

| Offset | Size | Meaning |
|---|---|---|
| +0, +4, +8, +12 | long ×4 | order list of voice 0, 1, 2, 3 (list n drives Paula channel n) |
| +16 | byte | 4 × (number of voices − 1); $0C in every rip, all four voices |
| +17 | byte | speed: one duration unit = (byte + 2) ticks |

With fewer voices (+16 below $0C), voices 0 up to the number play and the others are left alone: no
entries are read and nothing is written for them, except in *Onslaught*, which writes their PER (the
period their record held), VOL 0 and DMA on every tick. A voice starts from its record's period, so a
note-less start keeps the period the last song left there.

Some song entries aren't songs: one of *Stormlord* title's points into pattern data, and one of
*Unreal* title's has only transpose bytes. The library leaves out songs whose order lists use patterns
that aren't there, or no patterns at all, and songs that play nothing.

## Order lists

Each voice steps through its own list of pattern numbers, one pattern after another.

- **$A0-$DF:** transpose the following patterns by (byte − $C0) semitones ($C0 = none), applied to the
  entries' notes and slide targets. It stays until the next one.
- **$FF:** the list's end. When any voice reaches it, every voice's list position goes back to its
  loop position (0 unless the rip holds loop positions; see Versions), and that voice reads from there.
  Loop positions count bytes from the list's start, transpose bytes included, and may point past a
  short list's end into the next one. Voices are handled 3, 2, 1, 0 within a tick, so a voice already
  past on this tick keeps the pattern it has just started. A voice in the middle of a pattern goes on
  at the same place in the pattern at its loop position (after any transpose bytes there, which take
  effect).
- **$FE:** the song stops (in every build). All four voices' DMA goes off on that tick. Later builds
  write nothing after. In *Onslaught* the song goes on: the rest of that tick is skipped (the voice and
  the ones after it in the tick only count the tick), and the voice reads the $FE again on its next
  entry tick, so each time it comes round all four voices' DMA goes off.
- A list whose first pattern number is $FE or $FF plays nothing.

A song loops where all four voices start the pattern at their loop position on the same tick again.
*Stormlord* title is a 3,840-tick introduction, then a 5,376-tick loop. *Onslaught*'s credits have
one-pattern lists of different lengths, which come round together after 2,560 ticks.

## Patterns

A pattern is a list of entries ending in $FF. Each entry:

1. byte d: bits 0-4: duration = (d & $1F) + 1 units; bit 5: hold; bit 6: a slide follows; bit 7: an
   instrument byte follows
2. [instrument number] if bit 7
3. [slide speed, target note] if bit 6
4. note: index into the period table

The instrument stays selected for following entries without one. A slide of speed 0 is no slide.

Bits 7 and 6 together (in every build):

- $C0-$DF: a **rest byte**, alone: (d & $1F) + 1 units in which the note carries on.
- $E0-$FE: an arpeggio byte (4 × table) and the note: the note plays that arpeggio table, and the
  voice's following notes keep it until an entry with an instrument byte.

The note byte, after the transpose is added (as a byte): bits 0-6 are the note; bit 7 starts the
note's vibrato without the instrument's delay, from the note's tick 1, even for an instrument whose
delay is 0. A note transposed below 0 thus gets bit 7.

An entry's ticks are k = 0 ... duration − 1. The entry is read on its tick 0.

### Holds (bit 5)

No new note: no DMA off, no sample restart, the period stays. An instrument byte still changes the
instrument; the note still feeds the arpeggio; a slide runs, from the current period. The volume: level
= the instrument's sustain level, then on every tick of the hold level −= release, written as
max(0, level).

### Rest bytes

The playing note carries on: the period, slide, arpeggio and vibrato run on, with no pause on the rest's
first tick (which also counts towards the vibrato delay), and the volume fades from the value last
written by the release level per tick, max(0, level).

### Past an entry's end

The release also runs when an entry's ticks (k) run past its duration, which happens when *Onslaught*
skips a voice's entry tick (see $FE above): each such tick, level −= release, written as max(0, level).

## Instruments (34 bytes)

| Offset | Meaning |
|---|---|
| +0 | word: peak level (the attack's top) |
| +2 | word: sample length in words |
| +4 | long: sample start |
| +8 | long: repeat start |
| +$C | word: repeat length in words |
| +$E | word: attack (level added per envelope step) |
| +$10 | word: decay (level taken per step, down to sustain) |
| +$12 | word: sustain level |
| +$14 | word: release |
| +$16 | word: vibrato delay (0 = no vibrato) |
| +$18 | word: vibrato depth |
| +$1A | word: vibrato step (period change per tick) |
| +$1C | byte: arpeggio = 4 × table number |
| +$1E | word: gate time in ticks (0 = none) |
| +$20 | word: sample sweep (not 0 = on; see Paula) |

The attack, decay, sustain, release and gate words are signed: a value of $8000 or more is negative. A
negative release makes the level grow; a negative gate never triggers.

## Volume envelope

A note starts at level 0 in its attack. The envelope steps on the note's even ticks (k = 0, 2, 4 ...):

- attack: level += attack (a 16-bit word); once it passes the peak, compared unsigned, it is clamped to
  the peak and the decay starts (landing exactly on the peak takes one more step)
- decay: level −= decay (a word), compared signed with the sustain level and clamped at it; below the
  sustain level it jumps to it

On the note's last tick there is no step: level −= release, and max(0, level) is written and kept as
the level.

Gate time (when above 0): on the note's ticks k > gate, the same release runs each tick in place of the
envelope step.

## Arpeggios

Every instrument runs an arpeggio table (table 0 when +$1C is 0). Byte 0 of a table is its loop
position; the offsets follow. Each tick the position advances (a note's tick 0 plays position 1):

- at $FF it goes to byte 0's position (a looping arpeggio)
- at $FE it stays: the arpeggio has ended

Until the arpeggio has ended, the period is note + offset (semitones in the period table), bits 0-6 of
the sum; an offset with bit 7 set is a fixed note (bits 0-6). A table whose first offset is $FE has
ended at once: the note keeps the period the voice had. Slides and vibrato wait for the end: for table 0 that is
the note's tick 3 in *Onslaught*; looping tables never end, so those instruments have no slides or
vibrato. Only a note sets the position back; a hold carries it on, also when the hold changes the
instrument (it can then point past the new table's end, and the bytes there are read). On the tick an
entry is read nothing moves.

## Slides

The direction is fixed when the entry is read: up (towards longer periods) if the target note, bits
0-6, is below the entry's transposed note byte compared as signed bytes (so a note byte of $80 or more
counts as negative), otherwise down. The target's period is a signed word. Once moving, the period
changes by the speed per tick, compared signed with the target:

- up: passing the target clamps the period to it and ends the slide; landing exactly on it ends it on
  the next tick, with no change
- down: reaching or passing the target clamps and ends it

In *Onslaught* a note whose first slide step would already end the slide has no slide at all, and on
the tick the step would have taken a running vibrato moves without stepping its counter. In the other
builds the slide runs. A hold's slide always runs, from the current period.

## Vibrato

A note sets the swing state from its instrument: direction +1, count = depth >> 1. The counter steps
while the note's age is past the instrument's delay (age = ticks since the note started, holds' first
ticks not counted), and pauses while a slide is active, on the tick a slide ends and on a hold's first
tick. Each step: if the arpeggio has ended, period += direction × step; then if count = 0, the direction
turns and count = depth, else count − 1. A hold that changes the instrument carries the state on, with
the new instrument's delay, depth and step.

## Paula

A note: on its tick 0, DMA off and LC/LEN = sample start/length; on the next tick, LC/LEN = repeat
start/length. PER, VOL and DMA on are written every tick for voices 3 to 0, with the values computed on
the previous tick, before the notes are set up. The *Insects*/*Tusker* build writes them after, with
this tick's values. Holds and rests write no DMA off or LC/LEN.

**Sample sweep** (+$20 not 0): LC is written again on a note's later ticks, at sample start + 0, 1,
2 ... (one more each time), so the sample's start moves through it. Which ticks depends on one toggle
shared by all voices: voice 0's note sets it, voice 0's hold keeps it, and every other tick of voice 0
(rests included) flips it. Voices 3 to 1 sweep on ticks where it is clear, voice 0 where it is set; no
voice sweeps on its own entry ticks. The sweep's LC comes before the tick's repeat LC/LEN.

Notes past the period table read on into the instrument pointers and records after it, as words. A
pointer there reads as its value at the address the replayer runs from, so it depends on where the
game loaded the rip: one note in *Insects in Space* reads a pointer's high word, period 6 in the game.
The library plays a rip from the address it was saved from. A rip saved from below $10000, where no
game could have run it, plays from $10000 higher. A pointer's high word then reads as 1 or more, as
from any real load address, and Paula plays all such periods alike, at its fastest rate.

A voice that plays a note before it has an instrument reads through a null pointer in the original;
here it is silent.

## Sweep

A sweep ran the original replayers in four rips (*Onslaught*, *Unreal*'s menu, *Tusker*'s title and
*Stormlord*'s title) with patched songs at edge values of every field: instrument words and bytes,
entry, note, slide and arpeggio bytes, order-list bytes, list lengths and the song entry. Every result
was compared per tick with the library; a second set of rips (*Unreal*'s title, *Insects in Space*,
*Tusker* in-game) judged the same songs. The rules above include what it found. What still differs:

- notes, instruments and arpeggio tables past the tables' ends, and arpeggio bytes that read the
  replayer's live variables: the original reads whatever is there in the game
- the start delay of *Unreal*'s menu rip, whose init holds a song back speed + 2 ticks (the library,
  like the other builds, starts at once): at a speed of $FF the song never starts, and at +17 of $40
  or more the delay runs past what the comparison allows for
- a vibrato step of $100 or more: the original then leaves out the repeat LC/LEN on some note ends
- an arpeggio table starting with $FE in *Unreal*: its period comes out 3 off; the other builds match
- very short order lists in *Stormlord*'s title, where loop positions point past the lists

None of these occur in a real song.

## How it was measured

The original replayers were run, without reading their code, from WinUAE savestates of the games (*Onslaught*,
*Unreal*, *Stormlord*, *Insects in Space*), of Dreamdealers' *Jukebox* music disk, and of Razor 1911's *Maniacs of
Noise Musicpack #1*, which has the *Tusker* songs and *Stormlord*'s title music. Their Paula writes were
logged per tick. Patched songs (hand-made patterns, instruments and order lists in the games' memory)
settled the rules one at a time. Every rule here was checked that way, and the library matches the
originals on every tick of a full loop of every song in those savestates.

---

This documentation was generated using AI development tools (Claude Code by Anthropic).
