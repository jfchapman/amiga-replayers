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
| No rest bytes; entries with bits 7 and 6 both set skip a byte | arpeggio table 0 is `00 00 00 00 FE` (the others: `00 00 FE`) | *Onslaught* |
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

Some song entries aren't songs: one of *Stormlord* title's points into pattern data, and one of
*Unreal* title's has only transpose bytes. The library leaves out songs whose order lists use patterns
that aren't there, or no patterns at all, and songs that play nothing.

## Order lists

Each voice steps through its own list of pattern numbers, one pattern after another.

- **$A0-$DF:** transpose the following patterns by (byte − $C0) semitones ($C0 = none), applied to the
  entries' notes and slide targets. It stays until the next one.
- **$FF:** the list's end. When any voice reaches it, every voice's list position goes back to its
  loop position (0 unless the rip holds loop positions; see Versions), and that voice reads from there.
  Voices are handled 3, 2, 1, 0 within a tick, so a voice already past on this tick keeps the pattern it
  has just started. The others finish the pattern they are playing first.
- **$FE** (not *Onslaught*): the song stops. All four voices' DMA goes off on that tick, and nothing is
  written after.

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

Bits 7 and 6 together:

- *Onslaught*: one byte is skipped, the next is the note; the instrument is kept and there is no slide.
- later rips, $C0-$DF: a **rest byte**, alone: (d & $1F) + 1 units in which the note carries on.
- later rips, $E0-$FE: an arpeggio byte (4 × table) and the note: the note plays that arpeggio table,
  and the voice's following notes keep it until an entry with an instrument byte.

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

## Volume envelope

A note starts at level 0 in its attack. The envelope steps on the note's even ticks (k = 0, 2, 4 ...):

- attack: level += attack; once it passes the peak it is clamped to the peak and the decay starts
  (landing exactly on the peak takes one more step)
- decay: below the sustain level it jumps to it; above, level −= decay, clamped at sustain

On the note's last tick there is no step, and the volume written is max(0, level − release).

Gate time (when not 0): on the note's ticks k > gate, level −= release each tick (no envelope step)
and max(0, level) is written, in place of the last-tick release.

## Arpeggios

Every instrument runs an arpeggio table (table 0 when +$1C is 0). Byte 0 of a table is its loop
position; the offsets follow. Each tick the position advances (a note's tick 0 plays position 1):

- at $FF it goes to byte 0's position (a looping arpeggio)
- at $FE it stays: the arpeggio has ended

Until the arpeggio has ended, the period is note + offset (semitones in the period table); an offset
with bit 7 set is a fixed note (bits 0-6). Slides and vibrato wait for the end: for table 0 that is
the note's tick 3 in *Onslaught*; looping tables never end, so those instruments have no slides or
vibrato. Only a note sets the position back; a hold carries it on, also when the hold changes the
instrument (it can then point past the new table's end, and the bytes there are read). On the tick an
entry is read nothing moves.

## Slides

The direction is fixed when the entry is read: up if the target note's period is above the entry's
note's period, otherwise down. Once moving, the period changes by the speed per tick:

- up: passing the target clamps the period to it and ends the slide; landing exactly on it ends it on
  the next tick, with no change
- down: reaching or passing the target clamps and ends it

A note whose first slide step would already end the slide has no slide at all. A hold's slide always
runs, from the current period.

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

Notes past the period table read on into the instrument pointers and records after it, as words. A
pointer there reads as its value at the address the replayer runs from, so it depends on where the
game loaded the rip: one note in *Insects in Space* reads a pointer's high word, period 6 in the game.
The library plays a rip from the address it was saved from. A rip saved from below $10000, where no
game could have run it, plays from $10000 higher. A pointer's high word then reads as 1 or more, as
from any real load address, and Paula plays all such periods alike, at its fastest rate.

A voice that plays a note before it has an instrument reads through a null pointer in the original;
here it is silent.

## How it was measured

The original replayers were run, without reading their code, from WinUAE savestates of the games (*Onslaught*,
*Unreal*, *Stormlord*, *Insects in Space*), of Dreamdealers' *Jukebox* music disk, and of Razor 1911's *Maniacs of
Noise Musicpack #1*, which has the *Tusker* songs and *Stormlord*'s title music. Their Paula writes were
logged per tick. Patched songs (hand-made patterns, instruments and order lists in the games' memory)
settled the rules one at a time. Every rule here was checked that way, and the library matches the
originals on every tick of a full loop of every song in those savestates.

---

This documentation was generated using AI development tools (Claude Code by Anthropic).
