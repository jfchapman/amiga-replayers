# The Fred Editor (FredMon) format

Fred Editor, by Frederic Hahn and Julien Clermonte (1989), saved each song together with its replayer.
Modland keeps these rips as FredMon (`.fred`): music for *Fuzzball*, *Ilyad* and other games, and for
music disks and intros. This describes the format and the replayer's behaviour, as measured from the
original replayer (see the last section). Offsets are from the rip's first byte unless they say
otherwise. Numbers with $ are hexadecimal.

## Overall

| Part | Where |
|---|---|
| Jump table | `4EFA xxxx` x4 at 0: +0 start subsong d0, +4 tick, +8 stop, +C fade out (d0 speed) |
| Build 0012/00A2 only | word at $10: volume scale ($FFFF full; Fuzzball in-game $9C40) |
| Replayer code | up to the period table (executed only) |
| Period table | 72 words `2000 1E30 1C80 ... 0087` (6 octaves; $804 in the main build, $842 Ilyad, $84A Fuzzball, $86C Voodoo) |
| Header (H = period table + $90) | see below |
| Variables | H+$16 .. H+$279; per-voice blocks $80 apart, each with a 64-byte synth buffer at +$40 |
| Song table | H+$27A |
| Tracks | after the song table |
| Patterns | pattern base (from the header) |
| Instruments | instrument base (from the header), 64-byte records |
| Samples | after the instruments; referenced by offset |

## Header (H)

| Offset | Size | Meaning |
|---|---|---|
| +0 | byte | 0 |
| +1 | byte | number of song slots - 1 (some slots are unused or unfinished: see Lengths and loops) |
| +2 | byte | variable: current speed (init writes it; rips hold the ripping-time value) |
| +3 | 10 bytes | speed per song (ticks per row) |
| +$E | long | instrument base |
| +$12 | long | pattern base |

The bases, and the instruments' sample offsets, count from the rip's origin. That is the file start in
every rip but modland's *Fuzzball* title music, which was cut 0x44 bytes into the block the game
loaded: its offsets count from 0x44 bytes before the file. (Its code differs from the in-game rip's only
in the volume word and in ten bytes that are each 0x44 smaller.) The library finds the origin from the
data: 0 if every track entry is a pattern that ends and every instrument its patterns select looks like
an instrument record; otherwise the first shift for which that holds.

## Song table and tracks

Per song 4 words: each voice's track, as an offset from the song table. A track is a list of words:

| Word | Meaning |
|---|---|
| `$0000-$7FFF` | pattern offset from the pattern base |
| `$FFFF` | end of song: every voice gets VOL 0 then DMA off (voices 0-3), and the replayer writes nothing more (Ilyad's jingles, subsongs 4-6) |
| `$8000+n` | continue at byte n of this track ($8002 resumes at the second entry) |

The editor's mod. tracks are bytes (pattern numbers); in fuzzGame song 0 the rip's words map one to one
onto them. The editor's end bytes $84/$88 appear as $8004/$8008 in the rip: whether they mean the same
loop point in both players is open.

## Patterns

A byte stream. A row is read up to and including a note, a PSE or a wait; the commands before it
belong to the same row (also across a pattern end):

| Byte | Meaning |
|---|---|
| $00-$7F | note: one row |
| $80 | end of pattern: next track entry, reading goes on |
| $81 aa bb cc | slide to note bb over aa rows, after cc rows |
| $82 tt | tempo: the speed of every voice is tt from now on (this row's included) |
| $83 ii | instrument ii |
| $84 | PSE: DMA off, the voice is silent until its next note (one row) |
| $85-$FF | wait $100-b rows: the note carries on |

All 59 rips parse with this. They use no $82, and no wait of 97 rows or more ($85-$9F). In real rips
$81 is always directly followed by a note, and $83 by a note, $81 or $84 (1,002 times); never by a wait
or the pattern end.

## Instruments (64 bytes)

| Offset | Meaning |
|---|---|
| +0 | long: sample offset (type 0; 0 is the file's start) |
| +4 | word: loop start in bytes; bit 15 set ($FFFF) = no loop; 0 = one shot (silence after). Synths too |
| +6 | word: length in words (synth: the buffer is 2 x this bytes) |
| +8 | word: period multiplier: period = table[note] x this >> 10 ($1AC = the table as is) |
| +$A | vibrato delay (ticks) |
| +$C | vibrato step (a byte) |
| +$D | vibrato limit (a byte) |
| +$E | volume |
| +$F | attack speed |
| +$10 | attack level |
| +$11 | decay speed |
| +$12 | sustain level |
| +$13 | sustain time (ticks) |
| +$14 | release speed |
| +$15 | release end level |
| +$16..+$25 | arpeggio: semitone offsets (signed) |
| +$26 | arpeggio ticks per step |
| +$27 | type: 0 = sample, 1 = pulse synth (every synth in the rips), 2 = blend synth, 3 and up = a synth running the pulse steps without their reset. Every synth in the rips also has offset 0 and every sample type 0, so the rips can't tell type and offset apart: test songs do |
| +$28 | pulse: low byte value |
| +$29 | pulse: high byte value |
| +$2A | pulse: ticks between steps - 1 |
| +$2B | pulse: start, and the low end of the sweep |
| +$2C | pulse: high end of the sweep - 1 |
| +$2D | pulse: delay (ticks) |
| +$2E | flags: bit 0 = limit the pulse to +$31 turns, bit 1 = reset the pulse on every note, bit 2 = limit the blend to +$32 turns, bit 3 = reset the blend on every note (real rips: $08-$0B) |
| +$2F | blend: the position runs from 1 to 2^n, n = this (4 in every rip) |
| +$30 | blend: delay (ticks) |
| +$31 | pulse: turns allowed (with bit 0 of +$2E) |
| +$32 | blend: turns allowed (with bit 2 of +$2E) |
| +$33 | arpeggio length |
| +$34 | 2 x +6 in rips (the editor's samples per cycle); not used for the buffer |

## One tick

Voices are processed 3 to 0. Per voice:

1. **Loop.** On the tick after a note starts (whatever else that tick does), a loop start below $8000
   is written: LC = sample + loop (a synth: its buffer, without the loop added), LEN = length - loop
   (the loop counted in bytes, the length in words, 16-bit); loop 0 points LC at a silent spot with LEN
   $32.
2. **Rows.** The row counter counts down; at 0 the next row is read:
   - note: counter = speed; note start (below);
   - wait: counter = speed x ($100 - b); effects;
   - PSE: counter = speed; DMA off; the voice is quiet (no effects) until its next note;
   - a track word $FFFF: the song ends (see Tracks).
3. **Look-ahead.** Otherwise, when 1 tick of the row is left and the next byte as stored is $20-$9F (a
   note from $20, the pattern end, a command, or a wait of 97 rows or more), DMA goes off and nothing
   else happens this tick. Notes $00-$1F and waits from $A0 get no early DMA off.
4. **Effects**, on every other tick while the voice plays.

Note start: LC (type 0: the sample; any other type: the voice's synth buffer), LEN, VOL 0, PER (plain
period), DMA on, then this tick's effects (second PER, VOL). The note's record sets the envelope, the
vibrato delay, step and limit, and the arpeggio position. If $83 was in the note's row (not before a
pattern end), a type 1 synth's pulse is reset (start position, counters, buffer filled; also on every
note with +$2E bit 1), and a type 2 synth's blend (position 1, delay, turns, and the sample's first 32
bytes copied into the buffer; also on every note with +$2E bit 3). Other types reset nothing. A slide
started by an $81 since the last note takes its start from this note (see Slides).

Effects read the voice's current instrument (so $83 without a note would change the playing note),
except what the note start copied:

- **Arpeggio**: note + table[i]; i moves on every +$26 ticks (a byte counter: +$26 = 0 moves every 256)
  and goes back to 0 when it equals +$33 (byte-wide: with +$33 = 0, or above $10, it reads on past the
  table, into the fields after it).
- **Vibrato**: after the copied delay, a byte counter adds the copied step until it equals the copied
  limit, then subtracts it. Each time the counter reaches 0 the offset's sign flips, and when it got
  there by subtracting it adds again. The offset is the counter as a signed byte, negated while the
  sign is flipped (so -128 negated is +128). With step $FD and limit $F4 the offset runs 0, -3 ... -12
  ... 0, 3 ... 12 ... 0; a step that never lands on the limit wraps through 0, where the sign flips.
- **Slide**: an offset (below).
- PER = table[note + arpeggio] x +8 >> 10 + slide offset + vibrato offset (16-bit).
- **Envelope**: attack (+$F per tick up to +$10); then toward the sustain level, down by +$11 per tick
  or up at once; then +$13 ticks; then release, -$14 per tick down to +$15.
- **Pulse** (when the current instrument's type is 1, or 3 and up): after the delay, a step every +$2A+1
  ticks. At an end (going up: position >= +$2C+1; going down: position <= +$2B) the direction turns
  and a turn is counted. Going up writes +$28 at the position and moves up; going down moves down and
  writes +$29 there. With +$2E bit 0 set and no turns left the step is held (its counter stays at 0, so
  a later instrument without the bit steps at once). A reset fills the buffer with +$28 for the first
  position bytes and +$29 for the rest of the 2 x +6; without one the buffer keeps what it had.
- **Blend** (type 2): after the delay (+$30 ticks), one step a tick: at an end (going up: position =
  2^n; going down: position = 1) the direction turns and a turn is counted; with +$2E bit 2 set and no
  turns left, nothing more happens (also on the turn that uses the last). Otherwise the position moves
  and buffer byte i (0-31, whatever the length) = A[i] + the low byte of (B[i] x position >> n), where
  A is the sample's first 32 bytes, B the 32 signed words after them, n = +$2F, and the 32-bit product
  is shifted as unsigned (by 32 or more: 0). Before the first reset the position is 0 and the
  direction up. n = 0 (or 64) crashes the original; the library does nothing then.
- VOL = envelope x E >> 9, with E = +$E (build 0012: +$E x the volume word >> 16).

### Slides

$81 aa bb cc starts a slide when it is read, usually in a note's row:

- the slide runs from now on: n = aa x speed (a signed 16-bit count), the delay = cc x speed ticks,
  the target note = bb;
- the target period = table[bb] x the multiplier of the instrument current when $81 is read (before
  the row's $83 if that comes after it; at the start of a song that is "no instrument", see Corners);
- at the next note, if the slide still runs: start = the note's period, the target period as above,
  k = 0. Until then the slide keeps the previous slide's k, start and target period: an $81 in a wait
  row while the note plays steps on from where the last slide's counter was. A song starts with k = -1
  (and start and target 0), so such a slide before any slide has met a note takes one step more;
- each effects tick after the delay: k += 1, offset = (target - start) x k / n (truncated toward 0);
  after the step where k reaches n, the voice's note becomes bb (from the next tick, with the current
  instrument's multiplier). From 32,768 ticks n is negative: the offset rounds to 0 and the slide
  ends after one step;
- a note without $81 keeps a running slide: its offset applies to the new note.

## Corners

Things no rip does. The library keeps them within bounds; where it says so, it does what the original does.

- Notes outside the table (note + arpeggio, or a slide target, past 71; or below 0 with negative
  arpeggio steps): the original reads the bytes around the table (code before it, the header and
  variables after it). The library uses the nearest note.
- Instrument "none" (a note or $81 before any $83): the original reads a record at address 0. On an
  Amiga that is the exception vector table, so the multiplier is the high word of the bus error vector:
  $00FC with Kickstart 1.3, $00F8 with 2.0 and later. The library uses $00FC, and 0 for the record's
  other bytes, as in empty memory: a note then plays the file's first bytes as a sample of length 0,
  with the silent spot from the next tick (on an Amiga the length would be ExecBase's low word). Four rips do this:
  *Hypersports*' first slide (four seconds), and briefly *Fiddling Around*, *Wonderland*'s fourth song
  and *Crazy Mind*'s fourth.
- Values that hang the original: a pulse start above the sweep's high end (+$2B > +$2C+1) and some other
  +$2B/+$2C combinations. A pulse position of 0 fills past the buffer.
- Synth lengths above $20 words, and pulse positions outside the buffer, write past the 64-byte
  buffer, into the voices' variables. The library keeps to the buffer.
- A slide over 0 rows divides by zero, and an empty pattern ($80 first) loops forever: both crash or
  hang the original. The library goes straight to the target, and treats the pattern as damaged.
- Instrument numbers past the file's records: the original reads whatever follows the file; the
  library reads 0.
- Memory-dump rips (15 of the 59) hold the variables of the moment they were saved. Their synth buffers
  start with those bytes, in the original and the library; the other variables (slide, envelope,
  instrument pointers) aren't reset by the start routine either, and the library doesn't model that.
- *Voodoo*'s last sample runs past the end of the file; the library reads silence there.

## Text

Rips keep no song title or instrument names: the editor's files have instrument names, but its packer leaves
them out. Two kinds of text remain, which the library gives as the song's message:

- The *Ilyad* and *Voodoo* builds have a music credit just after the jump table (before the code).
- Some composers left notes in unused instrument space: runs of printable ASCII, lines ending in $0A, after the
  instrument base and outside every sample the songs play. The library takes a run with two words of three
  letters or more that is mostly letters and spaces (sample bytes that happen to be printable aren't); ten rips
  have one.

## Lengths and loops

The replayer doesn't know where a song ends; the library works it out by playing it. Each voice's track
ends in a loop word, and the play-through runs until all four voices start the entries their tracks
loop to on the same tick again (from the start, or after an introduction). A $FFFF track word stops the
song instead (*Ilyad*'s three jingles).

The editor's tracks have 256 positions. A track saved without an end mark is the whole block: 255 entries,
the unused ones 0 (pattern 0), then $8000. Many rips have one as voice 3, which games kept free for
their sound effects; its pattern 0 makes no sound. Such idle voices are left out of the loop search. A
few rips also hold song slots that were never finished (*Action Biker*'s second, *Thruster*'s fourth,
*Pelifix*'s second and *Crazy Mind*'s tenth): every voice is such a block, with up to four entries at
the start. Those songs end where the last voice reaches its empty positions. Playback is the same either
way.

One song loops only after a long time: *Fiddling Around*'s voice 3 has a track of a different length
from the others, so the whole song repeats after 7:41.

## How this was measured

Clean-room: from the rips' bytes as data, from which bytes the replayer reads and when, and from what it
writes to Paula and to its synth buffers. No replayer's code was read: not the editor's (its disk has
the replayer's source, which was left unread), nor other players'. The editor's user manual
(`FredEd.doc`, by Stein Erik Giske and Jogeir Liljedahl) gave the names of the instrument settings.

- **Savestates.** WinUAE savestates of the editor playing its three example songs, of *Fuzzball*'s title
  and in-game music, of *Ilyad*'s intro and title, and of the *Stratos Vibratos* music disk (Network and
  Razor 1911), whose 24 songs are in its memory exactly as modland's rips have them. The games' replayers, run from those savestates in
  a 68000 emulator, give each tick's Paula writes.
- **Rips played alone.** Each rip's replayer, run alone in otherwise empty memory with its jump table
  called directly, makes the same writes as the games: 3,000 ticks of each game song.
- **Test songs.** Rips built around one rip's replayer with songs made to test one thing: which
  instrument byte changes what, how a slide or a synth sweep moves, what happens at a pattern's end.
- **Comparison.** A model written from those measurements, and then the library, made every Paula write
  and every synth buffer byte the same as the original's on every tick: all 96 songs of the 59 rips over
  10,000 ticks, and 1,800 random test songs built the way the editor builds them. Random songs with
  commands in places the editor never puts them differ in 8 of 360, all in the corners above.
- **Recordings.** WinUAE recordings (48 kHz, unfiltered) of *Fuzzball*'s title and in-game music,
  *Ilyad*'s title music and ten songs from *Stratos Vibratos* (*Fiddlin' Around*, *Ark Pandora*,
  *Wonderland*'s three tunes, *Flashdance*, *Rainy Days*, *Explosion of Time*, *Hybris Light* and
  *Hypersports*) were compared with the library's output by each frame's level and third-octave
  spectrum: the same gain to within 0.01 dB (*Fuzzball*'s in-game music is 2.4 dB quieter, the game's
  volume setting), median band differences of 0.1 to 0.7 dB, and no timing drift. Spliced together in
  random 3 to 9 second stretches, they were listened to blind: no join was heard in 371.

---

This documentation was generated using AI development tools (Claude Code by Anthropic).
