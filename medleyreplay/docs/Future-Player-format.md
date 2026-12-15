# The Future Player format

Future Player is how Paul van der Valk's Medley songs were built into programs: a song compiled into data for a small replayer, linked into the program with it. It plays the music of the Turbo Imploder versions before 4.0, of Discovery Software's *Hybris* (1989), and of *The Third Wave* copier. modland's `.fp` files are Wanted Team's rips: each is one AmigaDOS executable holding the song, the replayer and a header with the program's title and credits. Compiling drops the editor's names and turns Medley's generators into tables (section 6), so the result is a format of its own. There was never a public description of it.

This document describes the song data as far as it's known: how to find it, what every field and command does, and how the replayer plays it. It's detailed enough to write a player from, and [MedleyReplay](../README.md) was written from it. The editor's own format is in [Medley-format.md](Medley-format.md). Section 10 sets out where the two replayers differ, section 12 explains how the behaviour was measured, and section 13 lists what's still unknown.

**Conventions.** All values are big-endian. "Word" means 16 bits and "long" 32 bits. `$` means hexadecimal. Voices are numbered 0–3. A **tick** is one run of the replayer. Offsets are from the start of the file's code hunk. Counts refer to the modland collection: 9 files in `Future Player`, 14 songs.

## Contents

1. [Concepts](#1-concepts)
2. [Files](#2-files)
3. [Songs](#3-songs)
4. [Tracks](#4-tracks)
5. [Instruments and waveforms](#5-instruments-and-waveforms)
6. [Envelopes and tables](#6-envelopes-and-tables)
7. [Periods](#7-periods)
8. [The tick, in order](#8-the-tick-in-order)
9. [Ends and loops](#9-ends-and-loops)
10. [Replayers](#10-replayers)
11. [What the programs add](#11-what-the-programs-add)
12. [How this was measured](#12-how-this-was-measured)
13. [Open questions](#13-open-questions)

---

## 1. Concepts

- **Handle:** every object is addressed by a handle, and its data starts 8 bytes after it. The 8 bytes before an object's data belong to other things (often the end of the object before), so objects overlap.
- **Song:** four track handles, a speed and a tempo.
- **Track:** a body of byte pairs, notes and commands. Bodies can sit anywhere and share their endings.
- **Instrument:** a waveform and an envelope record: the volume's envelope, the instrument's volume, and four slots for modulation tables.
- **Table:** a list of signed bytes, one per tick, added to the period or to the sample's start: what Medley's generators compile into.

## 2. Files

A file is an AmigaDOS load file (`HUNK_HEADER`) with one code hunk and its `HUNK_RELOC32` table. All pointers in the hunk are offsets from its start, before relocation, and are read as such; the relocation table also shows which longs are pointers, which is how songs are found (section 3). The hunk starts:

| Offset | |
|---|---|
| 0 | `moveq #-1,d0` / `rts` |
| 4 | "F.PLAYER" |
| 12, 16, 20 | Pointers to the title, author and credits texts (zero-terminated, lines separated by LF, ISO 8859-1) |
| 24, 28 | Two numbers (the first is the hunk's length) |
| 32 | Wanted Team's song entries: (pointer, word, word), up to a 0 pointer |

The song entries belong to Wanted Team's player. Most point at the songs, but not all (*Hybris* in-game lists one song four times, and its first entry points at a jump), so a player should find the songs by their records.

## 3. Songs

At song handle +:

| Offset | |
|---|---|
| 8, 12, 16, 20 | Track handles for voices 0–3 (each track's body pointer is at its handle + 8); 0 = the voice is unused (*Hybris* in-game leaves voice 3 to the game's sound effects) |
| `$18` | **Speed**: a note of length d lasts d × s ticks, where s = ((speed − 1) AND 7) + 1: speeds 1–8 as given, 9 plays as 1, 0 and 16 as 8 |
| `$19` | **Tempo**: a tick lasts (tempo × 256 + 1) / 709,379 seconds, as in Medley |

The bytes after the tempo aren't read as song settings. A song is any place whose four track pointers are relocated pointers to handles with a relocated body pointer, or 0 (at least two used), with a tempo of `$20`–`$80` (any speed plays). The files hold one to three songs.

## 4. Tracks

A body is read two bytes at a time:

| Bytes | |
|---|---|
| n, d | **Note** n, lasting (d AND `$7F`) units (0 = 256); n = 0 is a **rest**. **Bit 7 of d ties** the note to the one before (below) |
| `80 00` | **End of body**: back to the caller. At the top level the voice stops and freezes: its registers are written again unchanged every tick, its tables and envelope stopped. The long that may follow is the next body's header, not a jump |
| `81 00` handle | **Instrument**. The next note, tied or not, restarts every table, free-running ones too; a rest uses that up |
| `82 00` handle | **Arpeggio**: a table of signed semitones ending in `$80` (data at the handle + 8). It steps one entry per tick from the note's first tick; on the `$80` entry it goes back to entry 0 and plays that entry without moving on (so 1 2 3 plays 1 2 3 1 1 2 3 1 …). It restarts at untied notes, carries on through tied ones, and stays on for later notes |
| `83 00` | Arpeggio off |
| `84 00` word | **Portamento**: the period glides towards each new note's by word a tick and stops there; 0 = off |
| `86 00` handle | **Call** a track. The call keeps the caller's repeat, which the return gives back. A call followed directly by `80 00` never returns to anything, so it's a jump (*Hybris* in-game's voice 2 loops by calling its own track) |
| `87 00` handle | **Jump** to a track. Each voice's top-level body ends with one: its loop |
| `88` n … `89 00` | **Repeat** n times (0 = 256). A voice has **one** repeat: an `88` inside another in the same body replaces it, so the outer `89` then finds its count at 0 and goes round 255 more times. A repeat around a call nests properly, as the call keeps it |
| `8B` n, `8C` n | **Two transposes**, each absolute (signed semitones), added together |
| `8D 00` word | *Hybris*: the voice stops and freezes, as at a top-level `80`. The Imploders': the voice starts its track again from the beginning, its tables from their first entry without their delay. The word is ignored (section 11) |
| `8E 00` | Resets a row counter that nothing in the music reads |

Commands `$C0`–`$CE` act as `$80`–`$8E` (bit 6 is ignored); `85` does nothing and `8A` acts as `89`. The others, `$8F`–`$BF` and `$CF`–`$FF`, crash the original replayers. An `89` with no `88` before it goes back to wherever the voice's repeat pointer points.

A **tie** changes the pitch and takes the instrument's volume and record, but restarts neither the sample nor the envelope, and the tables carry on. After an instrument command it restarts every table from its first entry, without its delay. After a rest, the envelope goes back to the stage the rest interrupted (so the level jumps to that stage's target if it's moving the wrong way). A tie as a voice's first note starts its sample and tables (without their delays) but leaves the envelope at its start (section 6).

**Rests.** A rest re-applies the current instrument without sounding it: the envelope releases with that instrument's record (taking its tables, and keeping any that are already running), the pitch is worked out again from the last note with the current transposes and waveform transpose, and a one-shot instrument goes over to the silent loop. So an instrument change or a transpose just before a rest changes the held pitch and the release. This happens before any instrument has been set too: a song that starts with a transpose of −1 and a rest has a period of 0. A rest after an instrument command uses up the restart the command asked for, so a free-running table runs on from the rest into the next note.

A rest after an instrument but before the voice's first note runs the instrument silently: its tables start (a period table moves the period, a window moves the sample start) but no sample starts. In the Imploders' replayer, a song that starts this way starts those tables without their delays, and skips one entry after the first tick.

## 5. Instruments and waveforms

At instrument handle + 8: the handle of a waveform-table entry; at + 12: the handle of the envelope record (section 6). A waveform-table entry's data is a word (0 in every file) and the waveform's handle. With bit 15 of the word set, the original takes the waveform from somewhere else (not followed up); other values make no difference.

A **waveform**, at its handle + 8:

| Offset | Size | |
|---|---|---|
| 0 | 4 | Pointer to the samples |
| 4 | 2 | Length in bytes |
| 6 | 2 | 0 |
| 8 | 1 | **Flags**: 0 = play the whole waveform, looping (LEN = length / 2 words); bit 0 = play its first half (LEN = length / 4), the window that tables in slots 3 and 4 move; bit 1 = **one-shot**: the note's first tick plays the sample (its whole length, or its first half with bit 0 too), then a 2-word silent loop until the next note. A one-shot's window never moves. The other bits are ignored. A length of 0 or 2 gives LEN 0 |
| 9 | 1 | **Transpose**, signed semitones, added to every note |

There are no synth buffers: Paula plays the waveforms straight from the song data.

## 6. Envelopes and tables

The envelope record, at its handle +:

| Offset | |
|---|---|
| 8 | **Volume** (the byte; the next is ignored): Paula's volume is (level × volume × 255) >> 18, 255 being the master volume |
| 14 | A signed word: a detune, in the Imploders' replayer only (section 10) |
| 18–25 | **Envelope**: four (rate, target) byte pairs |
| 25 | Also: non-zero = the level restarts at each note (below) |
| 26, 34, 42, 50 | **Four table slots** of 8 bytes: the table block's handle (4), shift (1), delay (1), flags (1), invert (1). Slots 1 and 2 add to the period; slots 3 and 4 move the sample window, and add together. The fourth slot has no delay. It lies in the next record's first 8 bytes, as records are 50 bytes apart |

**The envelope.** The level is a byte (0–255). A voice starts at level 0 in stage 2. At an untied note the level restarts at the first rate if byte 25 is non-zero; if it's 0, it becomes max(level, first rate), so a level still sounding carries on and the attack rises from there. The stage becomes 0. Every tick the volume is worked out from the level, and then the level moves:

1. While the stage is 0, 1 or 2 and the level equals that stage's target, the stage moves on. The exception: when the note carried a level above the first rate that already equals the attack's target, the attack spends one tick there.
2. Stage 0 rises by its rate, stage 1 falls by its rate, stage 2 rises by its rate (or, if the rate's bit 7 is set, falls by rate AND `$7F`). Moving the wrong way for a target means going straight to it; reaching the target moves on to the next stage. Stage 3 holds.
3. After a rest, the level falls by the fourth rate to 0 (the fourth pair's second byte isn't a target) and stays there.

**Tables.** A table block, at its handle + 8, is a pointer to the table, its length (a word) and two words. The table holds one signed byte per tick. A slot gives 0 for its delay in ticks, then steps through the table one entry a tick and starts again at its end; with flags bit 7 set it plays the table once, then gives 0.

With **flags bit 0** set (and bit 7 clear), a table is free-running: it has no delay, and a new note doesn't restart it if the note's instrument has the same table there, unless an instrument command came since. Other tables restart at every untied note.

- A **period** slot adds the value shifted left by the shift, taken mod 64 (so `$40` and `$80` are 0), as a word: shifts of 16 and more give 0. It's negated if the invert byte is non-zero.
- A **window** slot gives ((2 × value) AND `$1FF`) shifted left by s = ((shift + 1) mod 64) − 1, as a word; s = −1 (shift `$3F`, `$7F` or `$FF`) halves it instead. The invert byte has no effect. The two window slots are added (the sum can pass `$1FF`), and LC = sample + sum, written every tick for a waveform with flags bit 0 (not a one-shot), with LEN = length / 4: so with both slots empty, LC goes back to the sample's start.

## 7. Periods

One table serves every note 1–`$60` after the transposes, and gives the start-up period as entry 0. From note `$24`:

904 856 808 762 720 678 640 604 570 538 508 480, 452 428 404 381 360 339 320 302 285 269 254 240, 226 214 202 190 180 170 160 151 143 135 127 120, 113 107 101 95 90 85 80 76 72 68 64 60, 57 53 50 47 45 42 40 38 36 34 32 30, 28 (note `$60`)

Notes 0–`$23` double those, octave by octave, so note 0 is 7,232. It's Medley's one-shot table, moved up `$23` notes. The note is 7 bits: (note + transposes + waveform transpose) AND `$7F`, and the same for an arpeggio's entries, so a transpose of `$80` changes nothing and `$7F` is −1. The original reads past its table for notes `$61`–`$7F`; a player can give 0 there. The period is written as a word: a table that takes it below 0 wraps round to `$FFxx`.

## 8. The tick, in order

1. Every voice's sequencer step: a voice whose note has run out reads its track, up to the next note or rest, which starts.
2. Then each voice, in order:
   1. Portamento moves the base period towards the note's.
   2. The period: the base period, or with an arpeggio the period of the note plus its entry; plus the detune (section 10); plus the two period tables' values.
   3. The sample: the window from slots 3 and 4, or the one-shot's switch to the silent loop.
   (A stopped voice writes its last values again instead, and nothing of it moves.)
   4. The volume, from the level.
   5. Paula's LC, LEN, period and volume are written.
   6. The envelope's level moves.

The voices' sequencer steps all come before any voice's output, which matters for *Hybris*'s detune (section 10).

## 9. Ends and loops

Each voice's top-level body ends with a jump (`87`) back to a body it has played before, usually its own start, so each voice loops on its own and a song repeats when all its voices have. A repeat of 255 at the top level, which plays for minutes, is in practice a loop too. A top-level `80` stops the voice, which holds its last sound: *Hybris* in-game's last song ends that way, its voices jumping into a closing body.

## 10. Replayers

Two replayers made these songs. *Hybris*'s differs from the Imploders' in two details, besides `8D` (section 4). Ties, once thought to differ, behave the same in both (section 4):

| | Imploders' (*Turbo Imploder* 1.0–3.0, the 1.9 demo, the animation) | *Hybris*'s |
|---|---|---|
| Starting a song | Runs one sequencer step and one table step, with no output; the first tick then plays the notes' first sounding tick (for a voice that starts with a rest, see section 4) | Only silences the voices; the first tick is a whole one. A voice's last note isn't cleared |
| Envelope byte 14 | A detune for that voice: period + (word >> 8) | One shared value, set by every instrument command on any voice, added to voice 0's period only |

Among modland's files only *Hybris*'s title song has a non-zero byte 14, so the detune difference is heard nowhere else. The library takes *Hybris*'s replayer for files whose title starts with "Hybris". The rules for *The Third Wave* copier and *Imploder drums* and *tune* haven't been checked, as their programs weren't available; the library plays them the Imploders' way.

## 11. What the programs add

Some behaviour belongs to the programs, not the songs:
- The Imploders fade the music in: their master volume starts at 8 and rises by 4 a tick to 255.
- *Hybris* plays its sound effects on voice 3 during the level music, which leaves that voice unused.
- `8D` was perhaps meant for the programs to release or restart a voice: the Imploders' replayer starts the voice's track again, *Hybris*'s stops it. None of modland's songs reach it.

## 12. How this was measured

**Method.** The original programs' replayers were run in a 68000 emulator from WinUAE savestates: Turbo Imploder 1.0, 1.9 (demo) and 3.0 Turbo, *Hybris* (the game, and the title and in-game music in The Band's *Studio 24* crack intro and Black Monks' *Black Knight's New Intro*), and the *Imploder* animation in the *Power Drift +1* crack intro by Computerbrains Cracking Service & Defjam. Each run went from just before the song started, with the program's own interrupts and operating system calls, and every Paula write was logged. The replayers were run, not disassembled. Each part of the format was then probed with patched song data and test songs written into the programs' memory, comparing the writes, and a Python model of the replayer was matched against the runs. Last, a **sweep** wrote over two thousand test songs into *Hybris*'s and Turbo Imploder 1.0's memory, each changing one byte or command of a test track (every command and its variants, every song, instrument, waveform, envelope and table byte, shifts and delays in each slot), and compared the original with MedleyReplay on each; the corners it found are in sections 4–7. The savestates belong to the programs and aren't distributed, so the comparisons can't be rerun without them.

A match there means that MedleyReplay sends Paula what the original does. For the sound itself, **WinUAE recordings** of the programs (48 kHz, no filter, no interpolation) were compared with renders, tick by tick, by level and spectrum in third-octave bands from 25 Hz to 5 kHz.

**Results.**

| Reference | Result |
|---|---|
| Turbo Imploder 1.0 and 3.0 Turbo | Exact over 6,000 ticks (1.0) and 3,000 (3.0), apart from the program's fade-in |
| *Hybris* title (the game; *Studio 24*) | Exact over 6,000 ticks: period and volume on all four voices, and sample starts |
| *Hybris* in-game (the game) | Exact over 3,000 ticks on the three music voices |
| Imploder 1.9 demo | Exact over 14,000 ticks apart from two ticks at its very start and eight around tick 11,263, where one voice's period is 1–3 off |
| *Imploder* animation | Exact over 7,000 ticks apart from one tick at its very start and 48 silent ticks from tick 5,759, where a voice at volume 0 has another sample start |
| Sweep | 2,352 test songs: 1,445 the same as the original, 776 that crash the original, and 131 that differ, all in corners no song reaches: garbage pointers, notes and transposes past the period table, an `89` without `88`, commands that crash, and the open questions below |
| Envelopes | Exact on 80 random envelopes, with random note lengths |
| Recordings | Imploder 1.0, the 1.9 demo, the animation and *Hybris* in-game: levels within 0.5 dB, median band difference 0.6–2.5 dB, loops to the millisecond. *Hybris*'s title in the game's recording: the same level, but a median band difference of about 5 dB; played by the DRD Jukebox music disk, within 0.05 dB and 1.4–2.0 dB, so the difference is the game's |

**Listening.** Blind tests were made from seven recordings: Turbo Imploder 1.0's and the 1.9 demo's tunes, the *Imploder* animation, and *Hybris*'s title and in-game music, both from the game and from the DRD Jukebox disk. Each file is made of random 3–9 second stretches taken in turn from the recording and from MedleyReplay, joined with 20 ms crossfades, both sides high-passed alike where the recording had a DC offset. No joins could be heard.

Dreamdealers' *Jukebox* music disk, like the crack intros, plays the songs once per video frame (49.92 Hz) rather than at their tempo, so its recording was compared with renders ticking at that rate. *Black Knight's New Intro* also skips frames and changes voice 2, so it wasn't used for the results.

## 13. Open questions

- ***Hybris*'s title in the game:** the replayer matches the game's exactly, and a music disk's recording of the song matches the library, yet the game's own recording differs in tone (about 5 dB per band, level the same). Something the game does alongside the music, not identified.
- **The newer replayer** (the 1.9 demo and the animation): one envelope step and one window step differ at their very start, and the few later ticks in section 12. Its rules otherwise match Turbo Imploder 1.0's.
- **A tie as *Hybris*'s first note:** its period table's negative entries give odd periods (`$FC`, `$1DC`, `$3BE` for −2, −4, −2) for one pass.
- **Bit 15 of the waveform-table entry's word** (0 in every file): the original then takes the waveform from elsewhere.
- **Notes `$61`–`$7F` and `89` without `88`:** the original reads past its tables; the library gives period 0 and goes on.
- **The replayers of *The Third Wave* copier and *Imploder drums* and *tune*,** which couldn't be run.

---

This documentation was generated using AI development tools (Claude Code by Anthropic).
