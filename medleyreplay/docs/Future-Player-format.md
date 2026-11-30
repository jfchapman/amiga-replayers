# Future Player format

Future Player is how Paul van der Valk's Medley songs were built into programs (Turbo Imploder before 4.0,
*Hybris*, *The Third Wave* copier): the song compiled into data for a small replayer. modland's `.fp` files
are Wanted Team's rips: one AmigaDOS executable each, with the song, the replayer and a header.

Everything here was found by running the original programs' replayers (from WinUAE savestates) on the songs
and on patched copies of them, and comparing the sound chip writes tick by tick; no replayer code was read.
"Verified" means checked that way. Two replayers exist with small differences, called *Imploder* and
*Hybris* below; the library takes the Hybris one for files whose title starts with "Hybris".

## The file

An AmigaDOS load file (`HUNK_HEADER`) with one code hunk and its `HUNK_RELOC32` table. All pointers in the
hunk are offsets from the hunk's start before relocation, and are read as such. At the start of the hunk:

| Offset | |
|---|---|
| 0 | `moveq #-1,d0` / `rts` |
| 4 | "F.PLAYER" |
| 12, 16, 20 | pointers to the title, author and credits texts (zero-terminated, lines separated by LF) |
| 24, 28 | two numbers (the first is the hunk length) |
| 32 | Wanted Team's song entries: (pointer, word, word) up to a 0 pointer |

The song entries belong to Wanted Team's player and aren't needed: songs are found by their records (below).

## Handles

Every object is addressed by a **handle**: its data starts 8 bytes after the address. The 8 bytes before
an object's data belong to other things (often the end of the previous object), so objects overlap.

## Song

| At handle + | |
|---|---|
| 8, 12, 16, 20 | track handles for voices 0-3 (each track's body pointer is at its handle + 8); 0 = the voice is unused (*Hybris* in-game leaves voice 3 to the game's sound effects) |
| $18 | **speed**: a note of duration d lasts d x speed ticks. Verified (speeds 1, 2, 3, 5) |
| $19 | **tempo**: a tick is (tempo x 256 + 1) / 709,379 s, Medley's rule (CIA timer high byte) |

A song is any place whose four track handles are relocated pointers, each to a handle with a relocated body
pointer, or 0 (at least two used), with a speed of 1-31 and a tempo of $20-$80. The files hold one to three.

## Tracks

A body is a list of byte pairs read in order; commands $80 and up:

| Bytes | |
|---|---|
| n, d | **Note** n (0 = rest), d AND $7F units long; **bit 7 of d = tie** (the pitch changes, nothing restarts) |
| 80 00 | End of body: back to the caller. At the top level the voice stops (a pointer that may follow is the next body's header, not a jump) |
| 81 00 handle | **Instrument** |
| 82 00 handle | **Arpeggio**: signed semitones, one per tick from the note's first tick; on the $80 entry it goes back to entry 0 and plays it without moving on. Restarts at untied notes, stays on for later notes |
| 83 00 | Arpeggio off |
| 84 00 word | **Portamento**: the period glides towards each new note's by word per tick and stops there; 0 = off |
| 86 00 handle | **Call** a track. A call followed by 80 00 is played as a jump: it sounds the same, without piling up returns (*Hybris* in-game's voice 2 loops by calling its own track) |
| 87 00 handle | **Jump** to a track (each voice's top level ends with one: its loop) |
| 88 n ... 89 00 | **Repeat** n times |
| 8B n, 8C n | **Transposes**, two separate ones, each absolute (signed semitones), added together |
| 8D 00 word | The voice **halts** for good (the programs may release it; nothing in the songs does) |
| 8E 00 | Resets a row counter that nothing played reads |

**A rest re-applies the current instrument without sounding it**: the envelope releases with that
instrument's record (and takes its tables, keeping ones with the same handle running), the pitch is
worked out again from the last note with the current transposes and waveform transpose, and a one-shot
instrument goes over to the silent loop. Verified with test songs (an instrument change or a transpose just
before a rest changes the held pitch and release).

## Instruments

At instrument handle + 8: the handle of a waveform-table entry; + 12: the handle of the **envelope record**.
The waveform-table entry's data is a word (0 in every file) and a **waveform** handle.

**Waveform** (at handle + 8): sample pointer (4 bytes), length in bytes (2), 0 (2), flags (1), transpose (1):

- flags 0: the whole waveform, looping (LEN = length / 2 words);
- flags bit 0: its first half (LEN = length / 4), with the window moved by the window tables (below);
- flags bit 1: one-shot: the note's first tick plays the whole sample, then a 2-word silent loop;
- transpose: signed semitones added to every note.

**Periods**: one table for every note 1-$60 after transposes, also used for entry 0 (the start-up period).
From note $24: 904 856 808 762 720 678 640 604 570 538 508 480, 452 428 404 381 360 339 320 302 285 269 254
240, 226 214 202 190 180 170 160 151 143 135 127 120, 113 107 101 95 90 85 80 76 72 68 64 60, 57 53 50 47 45
42 40 38 36 34 32 30, 28 (note $60); notes 0-$23 double those, octave by octave (note 0 = 7232). Above $60,
or below 0, the period is 0 here (the original reads past its table).

**Envelope record** (at handle +):

| | |
|---|---|
| 8 (byte) | **Volume**: Paula volume = (level x volume x 255) >> 18 (255: the master volume) |
| 14 (word) | Imploder: signed detune, period + (word >> 8), for that voice. Hybris: one value, set by every instrument command on any voice, added to voice 0's period only |
| 18-25 | **Envelope**: four (rate, target) byte pairs, below |
| 26, 34, 42, 50 | **Four table slots** of 8 bytes: table block handle (4), shift (1), delay (1), flags (1), invert (1). +26 and +34 add to the period, +42 and +50 move the sample window. (The +50 slot lies in the next record's first 8 bytes: records are 50 bytes apart.) |

**Envelope** (level 0-255; verified exactly on 80 random envelopes): at an untied note the level restarts at
the first rate if byte +25 is non-zero, else it becomes max(level, first rate); the stage becomes 0. Every
tick the volume is output, then the level moves:

1. while the stage is 0-2 and the level equals that stage's target: next stage;
2. stage 0 rises by its rate, stage 1 falls, stage 2 rises (rate bit 7 set: falls by rate AND $7F), stage
   3 holds; release (from a rest) falls by the fourth rate to 0. Moving the wrong way for a target means
   jumping to it; stopping at the target moves to the next stage.

**Tables** (block at handle + 8: table pointer, length word, two words): one signed byte per tick, value
<< shift, negated if invert is non-zero. After delay ticks (0 meanwhile) the table steps one entry per tick
and starts again at its end; flags bit 7: once, then 0. Flags bit 0: **free-running**: no delay, and a
new note keeps it running if it's the same table, unless an instrument command came since (a tied note uses
that up). Other tables restart at every untied note. Window: LC = sample + ((2 x value) AND $1FF).

## Ticks

Every voice's sequencer step comes first, then each voice's output (pitch: portamento, arpeggio, detune,
period tables; window; one-shot; volume; then the envelope step). The Imploder's replayer, when a song
starts, runs one sequencer step and one table step without output; Hybris's starts with a plain tick.

Hybris also differs at ties: tables that aren't free-running start again from their first entry, without
their delay.
