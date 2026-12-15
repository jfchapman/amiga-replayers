# The Medley music format

Paul van der Valk's Medley Sound Editor is an Amiga music editor for synthesised sound. Its music was first heard in Discovery Software's *Turbo Imploder 4.0* (1991), which plays a Medley song while it packs a file; Paul released the editor and a command-line player in 1998. Instruments build their sound each tick in a small buffer, from two reads of a waveform, shaped by a volume envelope and four modulation generators, so a few kilobytes make a whole song. Tracks are lists of notes and commands, one per voice, and a module holds several songs. There was never a public description of the format.

This document describes the module format as far as it's known: the file layout, what every field and command does, and how the replayer turns them into sound. It's detailed enough to write a player from, and [MedleyReplay](../README.md) was written from it. Future Player, the compiled form of Medley songs found in other programs, is described in [Future-Player-format.md](Future-Player-format.md). Section 12 explains how the behaviour was measured, and section 13 lists what's still unknown.

**Conventions.** All values are big-endian. "Word" means 16 bits and "long" 32 bits. `$` means hexadecimal. Voices are numbered 0–3 (0 and 3 on the left, 1 and 2 on the right). A **tick** is one run of the replayer. Counts refer to the modland collection: 4 files in `Medley` (`atmos`, `birdfx`, `combat` and `imploder4`), 38 songs.

## Contents

1. [Concepts](#1-concepts)
2. [Files](#2-files)
3. [Header and tables](#3-header-and-tables)
4. [Songs](#4-songs)
5. [Tracks](#5-tracks)
6. [Instruments](#6-instruments)
7. [Waveforms](#7-waveforms)
8. [Periods](#8-periods)
9. [Randomness](#9-randomness)
10. [The tick, in order](#10-the-tick-in-order)
11. [Subsongs, ends and loops](#11-subsongs-ends-and-loops)
12. [How this was measured](#12-how-this-was-measured)
13. [Open questions](#13-open-questions)

---

## 1. Concepts

- **Song:** a tempo and one track for each voice it uses, with a few settings: starting instruments, a transpose, voice and master volumes, a detune pattern, whether it loops, and for some songs random waits.
- **Track:** a named list of byte pairs: notes with their lengths, and commands (instrument, velocity, transpose, calls to other tracks, repeats, random choices).
- **Instrument:** an oscillator (which waveform, and how it's played) and five generator blocks: the volume envelope and four modulation generators, each driving one target (pitch, volume, or the synth buffer).
- **Waveform:** a short synthesis waveform (8 to 128 bytes, usually in sets of the same shape at several sizes) or a sample.
- **Synth buffer:** each voice's 32-byte buffer in chip memory, rebuilt from the waveform when needed, which Paula plays in a loop.

## 2. Files

modland's files start with the module itself (the magic "MSOB") and end with a 12-byte `HUNK_SYMBOL`/`HUNK_END` trailer. Paul's 1998 releases are Amiga object files: a 40-byte `HUNK_UNIT` header (`$000003E7` first), then the same module and trailer. The replayer sees only the module, so a player should accept both.

## 3. Header and tables

| Offset | Size | |
|---|---|---|
| `$00` | 4 | "MSOB" |
| `$04` | 4 longs | The song, track, instrument and waveform tables, each as an offset from the long's own address |
| `$14` | 20 | 0 in every module, except `$FFFF` at `$24` |

Each table is a word N, just before the table's address, then N + 1 longs; entry 0 is unused. Each long is an offset, from its own address, to a record, or 0 for none. Records follow one another in table order, one section after the other. Names are 16 bytes, padded with zeros; the editor names most synth waveforms "Unnamed".

## 4. Songs

A song record is 50 bytes:

| Offset | Size | |
|---|---|---|
| 0 | 16 | Name |
| 16 | 4 | Track number for voices 0–3; 0 = the voice is unused |
| 20 | 4 | 0 in every song |
| 24 | 1 | **Tempo**: a tick lasts (tempo × 256 + 1) / 709,379 seconds (the CIA timer counts E-clocks). `$42` gives 23.82 ms |
| 25 | 1 | 0 in every song |
| 26–29 | 4 | **Starting instrument** for each voice, until its track sets one; 0 = byte 30's |
| 30 | 1 | **Starting instrument** for voices without their own; bytes 26–30 all 0 means instrument 1 |
| 31 | 1 | **Song transpose**, signed semitones (`$20`: note `$30` plays as `$50`) |
| 32 | 1 | **Slow-down** n: the envelope and generators move on a note's first tick, then on every (n + 1)th; the count starts again at each note, note off and tie. Values above `$80` act as 0. 0 in every song |
| 33 | 1 | **Loop**: `$FF` = each voice starts its track again at its end; 0 = it stops there (§11) |
| 34 | 1 | **Detune pattern** 1–5, 0 = none (§8) |
| 35 | 1 | **Detune step**: ticks per step of the pattern, counted from the song's start; 0 = the first step for ever |
| 36 | 1 | **Master volume**, `$3F` = full; only the low 6 bits count (`$40` is 0, the quietest) |
| 37 | 1 | 0 in every song; no effect found |
| 38–41 | 4 | **Random wait minimum** for each voice; not 0 makes the voice a random one (§9; birdfx's forests only, 0 elsewhere) |
| 42–45 | 4 | **Random wait range** for each voice, a power of two in the songs; 0 = 256. Without a minimum it does nothing |
| 46–49 | 4 | **Voice volumes** 0–`$3F`; only the low 6 bits count |

The voice and master volumes, and the velocity (§5), scale the envelope's volume the same way: with V the setting AND 63 and L the 6-bit volume, the result is 0 if L is 0, else min(L, L × V / 63 + 1), in integer arithmetic.

## 5. Tracks

A track record is a 16-byte name, then byte pairs (a, b). For a command (a ≥ `$80`) only a's low nibble counts: `$90`–`$FF` act as `$80`–`$8F`, and `$81` and `$89`–`$8F` do nothing.

| a | b | |
|---|---|---|
| `$01`–`$6B` | length | **Note** a, lasting b AND `$7F` ticks; length 0 skips the note, except b = `$80`, which lasts 256 ticks. **Bit 7 of b ties** the note to the one before: its pitch changes at once, but nothing restarts (the envelope, generators and buffer carry on) |
| `$00` | length | **Note off**: the envelope's release starts (§6.4) |
| `$80` | 0 | **End of track.** In a called track, back to the caller; at the top level, the end of the voice's track (§11) |
| `$82` | n | **Velocity**: scales later notes' volume by (n >> 1) AND 63, as in §4 |
| `$83` | n | **Instrument** n AND `$7F`; 0 leaves the instrument as it is |
| `$84` | n | **Random choice**: one of the next n pairs, whatever it holds, calls the track its second byte names, by a faulty address; then the voice carries on after the n pairs (§9). No song uses it |
| `$85` | n | **Call** track n, then carry on here. Calls nest 8 deep; a call past that is skipped |
| `$86` | n | **Repeat**: the pairs up to the matching `$87` play n times; n = 0 repeats for ever, and `$FF` means 255 times |
| `$87` | 0 | End of a repeat. A `$87` without a `$86` does nothing |
| `$88` | n | **Transpose**: later notes play n semitones up (signed). It replaces the one before rather than adding to it, and applies to notes in called tracks too; a `$88` inside a called track applies as well |

The transposes (song, `$88` and the instrument's own, §6.1) are added to the note every tick, not when it starts, so a `$88` between a note and its note off moves the note already playing. Notes are bytes, so the sum wraps.

## 6. Instruments

An instrument record is a 16-byte name, then 106 bytes: a 16-byte oscillator part and five 18-byte generator blocks, at offsets 16, 34, 52, 70 and 88 of those 106.

### 6.1 The oscillator

| Byte | |
|---|---|
| 0 | **Type**: 0 = a waveform for each octave, 1 = a sliding window, 2 = the synth buffer, 3 = a sample played once (§6.2); 4–255 act as 3 |
| 1 | Type 1: added, × 256, to the window position (§6.2). `$20` in a few type 0 instruments, where it does nothing |
| 2 | Type 2: an offset added to read A (§6.6) |
| 3 | **Transpose**, signed semitones |
| 4 | **Waveform**: the only one type 2 uses |
| 5–11 | Types 0, 1 and 3: one waveform for each band of 12 notes, from note `$26` up (§6.2); 0 = none |
| 12 | Type 2: the **steps of the two reads**, one per nibble: the high nibble read A's, the low read B's; 0 means 16. `$22` in most instruments |
| 13–15 | Unknown |

### 6.2 The four types

**Type 0** plays a waveform straight from the module. Bytes 4–11 are a list: byte 4, then one waveform per band of 12 notes: byte 5 for notes below `$26`, byte 6 for `$26`–`$31`, byte 7 for `$32`–`$3D`, and so on up to byte 11. A note takes the last non-zero entry at or below its band, else byte 4. Paula plays the whole waveform (LEN = length / 2 words), at the period in §8, which follows the waveform's size class.

**Type 1** chooses its waveform the same way but plays only its first half (LEN = length / 4 words), and the generators with target 3 slide that window along the waveform. Their values' high bytes and oscillator byte 1 are added up as a 16-bit word, P = byte 1 × 256 + Σ (y AND `$FF00`), and LC = waveform + ((2 × (P >> (9 + c))) AND (length / 2 − 1)), with P signed and c the waveform's size class (§7): for a 128-byte waveform (c = 1) the offset is (2 × (P >> 10)) AND 63. The offset wraps at half the waveform.

**Type 2** builds the synth buffer (§6.6) from the byte-4 waveform.

**Type 3** plays a sample once. It chooses its waveform and is tuned as type 0 is (bands and size class; a sample is class 0). The note's first tick sets LC and LEN to the whole waveform; the next sets a 2-word silent loop, so the sample plays to its end and then stays quiet.

A waveform number with no waveform (0, or past the table) makes the original read whatever the table entry points at; MedleyReplay plays silence. No instrument in the songs does it.

### 6.3 Generator blocks

Each block is a target byte, seven mode bytes and five words:

| Offset | |
|---|---|
| 0 | **Target**: 0 = volume envelope (block 1 always; in blocks 2–5, an unused slot); 1 = vibrato; 2 = tremolo; 3 = window position (type 1); 4 = read A's offset (type 2); 5 = pitch slide down; 6 = pitch slide up; 7 = the read steps (type 2); 8–255 act as 7 |
| 1 | Target 1: **square**, the target sees D while y rises and 0 while it falls |
| 2 | **Hold**: notes don't restart the generator (§6.5) |
| 3 | **Once**: not 0 = the generator stops for good when it falls back to 0 (§6.5) |
| 4 | No effect found |
| 5 | **Invert**: the target sees D − y |
| 6 | **Delay** in ticks before the generator moves |
| 7 | **Start high**: the values 7–9, 13 and 15–78 start the generator at D, falling (a delayed vibrato still starts at its centre, falling). No rule was found. Of the values from `$BE` up, some do the same, but which ones changes from one test to another, as if they depended on other state in the replayer; MedleyReplay uses one measured set (190–192, 194–196, 228). 0 in the songs but one block (1, which does nothing) |
| 8, 10 | The envelope's levels (block 1); unused otherwise |
| 12, 14, 16 | The envelope's rates (block 1); otherwise D (the depth), U (the rising rate) and W (the falling rate) |

Several blocks may act on the same target; pitch offsets then add up.

### 6.4 The volume envelope (block 1)

A 16-bit level, which gives Paula's volume as level >> 10 (before the scalings of §4):

| Word | |
|---|---|
| 8 | L1, the attack level |
| 10 | L2, the sustain level |
| 12 | R1: from a note's start the level rises by R1 a tick to L1 (`$FFFF` reaches it at once) |
| 14 | R2: then it falls by R2 a tick to L2 and holds there. A level already below L2 (an instrument change can leave one there) goes straight up to it |
| 16 | R3: from a note off it falls by R3 a tick to 0 |

A tie after a note off goes back to the phase the note off interrupted, from the level the release has reached.

### 6.5 The modulation generators (blocks 2–5)

Each generator runs a value y between 0 and D. Each tick, after any delay, y rises by U, clamped at D; once there it falls by W, clamped at 0; then it rises again, unless the once byte is set, which stops it at 0. A clamped tick ends on the bound itself. During the delay the target sees 0, or D if the hold byte is set. With song byte 32 the generators, like the envelope, move only on some ticks (§4).

What the targets do, with P the note's period from §8, s its octave shift (below) and A = D / 2:

| Target | Effect |
|---|---|
| 1 | Vibrato: (A − y) >> 8 sixteenths of a period unit. y starts at 0, so the swing starts at +A, going down |
| 2 | Tremolo: volume from max(0, level − y) >> 10, on every type |
| 3 | Window position, type 1 (§6.2) |
| 4 | Read A's offset: (y >> 8) AND 63 (§6.6) |
| 5 | Slide down: y >> 5 sixteenths |
| 6 | Slide up: −(y >> 5) sixteenths |
| 7 | Read steps: byte 12 + (y >> 8), AND `$FF` (§6.6) |

Each pitch generator is cut to whole sixteenths of a period unit first; then they're added up, shifted by the octave and rounded once: period + ((Σ sixteenths) << s) >> 4. So a small vibrato and a small slide don't cancel out: each has already been rounded down. The shifts are arithmetic, rounding down. For type 2, s is the note's octave shift below the base octave (`$30`–`$3B`): 0 for notes from `$30` up, one more for each octave below. For types 0, 1 and 3 it's 4, whatever the note.

The generator slots belong to the voice, not the instrument, so a new instrument's block carries on from the value its slot already has. At a new note (not a tie):
- A block with the **hold** byte set isn't restarted: it runs on from the song's start, and the note only gives it the block's delay.
- A block with target 0 leaves its slot alone: the value and direction the last instrument left there stay as they were, frozen, for a later instrument to carry on from.
- Any other block restarts, rising, with the block's delay, from D / 2 if it's a delayed vibrato (target 1 with a delay, so it waits at its centre) and from 0 otherwise (or falling, from D, with byte 7, §6.3).

### 6.6 The synth buffer (type 2)

The buffer is the sum of two reads of the byte-4 waveform W. For a note in the base octave and a 64-byte waveform:

```
m    = (oscillator byte 12 + (y7 >> 8)) AND $FF       y7: the target 7 generator, 0 if none
hi   = m >> 4,  lo = m AND 15                         (0 means 16)
o    = (oscillator byte 2 + (y4 >> 8)) AND 63         y4: the target 4 generator, 0 if none
B[i] = W[(hi × i + o) AND 63] + W[(lo × i) AND 63]    for i = 0 to 31
```

With byte 12 = `$22` and no generators both reads step by 2, so B is twice every other sample of W. Target 4 slides read A against read B, so the two partly cancel (the moving "fold" in many of the songs); target 7 changes the steps, the low nibble's carry spilling into the high one.

**Octaves.** Each octave above the base halves the buffer (32, 16, 8, 4, 2 bytes, so LEN 16 to 1 words) and doubles both steps; the offset o isn't shifted: B[i] = W[((hi << k) × i + o) AND 63] + W[((lo << k) × i) AND 63] for i below 32 >> k. Below the base octave the buffer stays 32 bytes and only the period doubles.

**Other lengths.** Each read steps on from the last and is masked with AND (length − 1) at every step, the length being the header's, even past the data. For the power-of-two lengths of every waveform in the songs that's a plain wrap at the length; other lengths get stuck in part of the waveform (48 = `%110000`: steps of 2 stay in bytes 0–15).

**When it's rebuilt:** at a note's first tick, at a note off and at a tie, and on any tick where o changes. A change of y7 alone takes effect at the next rebuild. A voice whose volume is 0 doesn't rebuild its buffer.

## 7. Waveforms

| Offset | Size | |
|---|---|---|
| 0 | 16 | Name |
| 16 | 2 | Length in bytes |
| 18 | 2 | 0 |
| 20 | 1 | Size class c: the waveform is 256 >> c bytes (1 = 128, 2 = 64, … 6 = 4); 0 for samples. Types 0, 1 and 3 are tuned by it, not by the length (§8) |
| 21 | 1 | 1 for synth waveforms, 0 for samples |
| 22 | 2 | 0 |
| 24 | length | The data, signed 8-bit |

## 8. Periods

**Type 2.** Notes `$30`–`$3B` play the buffer at the periods 480, 452, 428, 404, 381, 360, 339, 320, 302, 285, 269, 254. Higher octaves keep those periods (the buffer gets shorter instead, §6.6); each octave below doubles them, down to 7,232 for note `$01`.

**Types 0, 1 and 3** share one table T(k) for k = 1–61:

904 856 808 762 720 678 640 604 570 538 508 480, 452 428 404 381 360 339 320 302 285 269 254 240, 226 214 202 190 180 170 160 151 143 135 127 120, 113 107 101 95 90 85 80 76 72 68 64 60, 57 53 50 47 45 42 40 38 36 34 32 30, 28

with each octave below k = 1 doubling. Types 0 and 3 play at T(note − 12 × c), and type 1 an octave lower, at T(note − 12 × (c + 1)), c being the waveform's size class (§7). For every waveform in the songs the class matches the length, so the period follows the length Paula plays; a waveform whose class doesn't is tuned by its class. Classes above 7 read outside the table in the original (no waveform has one; MedleyReplay goes on by octaves). Above k = 61 the original reads past its table; only inaudible notes in the songs go there.

**Detune.** Song byte 34 chooses a pattern of small offsets added to each voice's period, one step every byte 35 ticks from the song's start, cycling through four steps:

| Pattern | Voice 0 | Voice 1 | Voice 2 | Voice 3 |
|---|---|---|---|---|
| 1 | 1 0 1 0 | 1 0 1 0 | 0 1 0 1 | 0 1 0 1 |
| 2 | 0 1 0 1 | 1 0 1 0 | 2 −1 2 −1 | −1 2 −1 2 |
| 3 | 0 1 2 −1 | 1 2 −1 0 | 2 −1 0 1 | −1 0 1 2 |
| 4 | 0 1 2 1 | 0 −1 −2 −1 | −2 −1 0 −1 | 2 1 0 1 |
| 5 | −2 −1 0 1 | −1 0 1 2 | 0 1 2 −1 | 1 2 −1 −2 |

## 9. Randomness

The replayer keeps a 16-bit state R (0 when the module is loaded) and a 16-bit counter C, which counts every tick from the moment the replayer starts, whether a song is playing or not. Each draw makes R = (R + C) AND `$FFFF` and uses the new R.

- **Random waits** (song bytes 38–45). A voice with a minimum moves on only every fourth tick, counted from the song's start (msplay starts songs on them). On the first such tick after its track ends, or on the song's first tick, it draws a wait of W = min + ((R >> 4) AND ((range − 1) AND `$FF`)) units. 4W − 4 ticks later it chooses: its track's first pair, whatever its command, is taken as n (the songs have `84 20` there), and the pair (R >> 4) AND (n − 1) of the next n, whatever it holds, names a track by its second byte, which is called (the songs have `85` calls there). The called track's first note comes on the next tick, and its end is the end of the voice's track: the pairs after the n are never read. A choice naming no track ends the track on that next tick. From its track's end to that note the voice holds its sound, its last registers written again every tick, as a stopped voice does. Every voice of birdfx's forests is such a voice, so they start in silence: a voice's first note comes 4W − 3 ticks into the song.
- **`$84 n`** in a track works the same way, but the call goes to the track table's address plus the entry's offset, which is relative to the entry itself, so it lands 4 × b bytes before track b's record, inside the one before (whose zero name padding reads as nothing). Then the voice carries on after the n pairs. A track number whose entry is 0 (a missing track, or past the table where it reads 0) makes no call: the voice plays on from the n pairs themselves. With n not a power of two, some entries are never chosen. No song uses it.

Nothing else draws, and with no random-wait voice R stays 0 until a `$84`. What makes two plays differ is only C when the song starts (how long the player had been running), so a player can start C at a chosen value and play the same each time.

## 10. The tick, in order

1. The counter C goes up by one.
2. Each voice whose current note has run out reads its track: commands, up to the next note or note off, which starts (§5, §6.5); a random-wait voice draws or chooses instead, when it's due (§9).
3. For each voice, in order:
   1. The envelope's level moves (§6.4).
   2. The generators move (§6.5).
   3. The pitch: the note plus the song, `$88` and instrument transposes; the period from §8; the detune; then the vibratos and slides.
   4. The volume: the envelope level less any tremolo, >> 10, then the velocity, voice and master volume scalings (§4).
   5. The sound: type 0's or 1's waveform and window, type 2's buffer (rebuilt if due), or type 3's sample or silent loop.
   6. Paula's LC, LEN, period and volume are written.
4. The current notes' remaining ticks count down.

## 11. Subsongs, ends and loops

Each of a song's tracks plays on its own. At the end of its track, in a looping song (byte 33), a voice starts its track again with nothing reset: generators, instrument, transpose and velocity carry on. In other songs it stops, and from then on its last registers are written again every tick, so its sound holds as it was. A voice with random waits chooses again after each wait, whatever byte 33 says (§9).

So a looping song repeats once every voice has come round, and its voices may take different times to do it. A repeat of 255 plays (or a for-ever repeat) at the end of a track is how several songs loop.

## 12. How this was measured

**Method.** The replayer of Paul's command-line player (`msplay`, in the 1998 release) and *Turbo Imploder 4.0*'s were run in a 68000 emulator from WinUAE savestates, with the Amiga's operating system running, and every Paula write was logged, tick by tick, along with the synth buffers. Songs were started by typing the player's commands into the emulated keyboard. The replayers were run, not disassembled; the release includes the replayer's source, which wasn't read. Test songs that use one feature at a time established each behaviour: patched modules, and instruments built from scratch, including impulse waveforms (all zeros but one sample) to work out which samples each buffer byte adds up. Whole songs were then compared with MedleyReplay (`tests/compare.py`). The savestates belong to the programs and aren't distributed, so the comparisons can't be rerun without them.

A match there means that MedleyReplay sends Paula what the original does. For the sound itself, **WinUAE recordings** of the player (48 kHz, no filter, no interpolation) were compared with renders, tick by tick, by level and spectrum in third-octave bands from 25 Hz to 5 kHz.

**Results.**

| Reference | Result |
|---|---|
| *Turbo Imploder 4.0* against `msplay` | The same writes, synth buffers included, over 2,587 ticks |
| `msplay`, modland's four modules | All 38 songs exact over 8,000 ticks (about 3 minutes): every write and every byte of the buffers, birdfx's forests included (their random waits and choices, from the song's start). The five longest exact over 30,000 |
| Test songs | Every command, each instrument type, the envelope, each target, the buffer (3,600 ticks of impulse and random waveforms, every byte), velocity on all 64 × 128 combinations, 508 random waits |
| Sweep | 9,893 test songs, each changing one byte (or word) of a track command, the song record, an oscillator, a generator block, the envelope, a waveform header or the module header, over 400 ticks: 9,573 the same, 105 that crash the original or never start, and 215 that differ, all in the open questions of §13 |
| Tempo | The tick rule exact on five tempos (`$38`, `$3C`, `$3E`, `$42`, `$46`), to the millisecond over each song's loop in the recordings |
| Recordings | 29 songs of the four modules: levels within 0.5 dB (most within 0.1 dB), median band difference 0.1–1.6 dB |

**Listening.** Blind tests were made from five songs (*PlodeMusic*, *requester deun*, *Combat*, *atmos1* and *crickets*): one file each, made of random 3–9 second stretches taken in turn from the recording and from MedleyReplay, joined with 20 ms crossfades, and listened to past the songs' loop points. No joins could be heard.

## 13. Open questions

None of these is reached by a song.

- **Oscillator bytes 13–15, song byte 37 and generator byte 4:** no effect found at the values tried.
- **Generator byte 7 from `$BE` up:** whether a value starts the generator high changes between tests (§6.3).
- **Reads outside the module:** waveform numbers with no waveform, notes past the period tables (`$6C` and up after the transposes; only inaudible notes in the songs go there), size classes above 7, track numbers past the table in `$85` and in random choices, and `$84` entries whose offset points outside the module. The original reads whatever memory holds there; MedleyReplay plays silence, skips the call, or extends the tables by octaves.
- **A random-wait voice whose first pair gives n = 0:** a few ticks differ.

---

This documentation was generated using AI development tools (Claude Code by Anthropic).
