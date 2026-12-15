# The clean-room method, checked against Fred Editor's source

Every replayer in this collection was written clean-room. Its rules came from what the original
replayer does: its Paula writes and the memory it rewrites, tick by tick, when it runs in an emulator,
and from songs built to test one thing at a time. No replayer's code was read. This approach was taken
for philosophical and practical reasons, and for some formats it is the only way: there is no
documentation and no source to read, and the alternative is disassembly.

Fred Editor is one format whose source *is* known. The editor's disk has a `source` folder holding
the replayer as 68000 assembly, together with the packer that turns an editor song into a rip.
FredReplay's work left that folder unread (see *How this was measured* in
[Fred-format.md](../fredreplay/docs/Fred-format.md)). Afterwards, as a planned experiment, a separate
session that knew nothing of the clean-room work wrote a second replayer from that source, **fredsrc**.
The two were then compared with each other and with the original. fredsrc is a control for this
comparison, kept apart from FredReplay: none of its code or reading went into the library.

The short answer: on every song in the modland archive, which is the library's main target, the
clean-room library is exact. It differs from the source only in corners that no song in the archive
reaches.

This document describes the clean-room working method that every library here follows, and then reports
the comparison: a test of that method on the one format whose source could check it. Section 2 gives
the method, sections 3–7 what was compared and the results, sections 8–10 where measuring fell short of
reading the source and where it did better, and section 11 the places where FredReplay differs from the
original. Section 12 reports the sweep (method step 6) run on Fred afterwards, section 13 explains how
the comparison was made, section 14 lists what is still open, and section 15 what to change in the
method.

**Conventions.** `$` means hexadecimal. "Word" means 16 bits. A **tick** is one run of the replayer,
once per PAL frame. Offsets into an instrument record are written +$27 and so on. Counts refer to the
modland collection's `FredMon` folder (for Fred Editor): 59 rips, 96 subsongs.

## Contents

1. [Concepts](#1-concepts)
2. [The clean-room working method](#2-the-clean-room-working-method)
3. [The two versions](#3-the-two-versions)
4. [What was compared](#4-what-was-compared)
5. [Results on the real rips](#5-results-on-the-real-rips)
6. [Results on test songs](#6-results-on-test-songs)
7. [Song structure and text](#7-song-structure-and-text)
8. [Where measuring fell short](#8-where-measuring-fell-short)
9. [Where measuring did better](#9-where-measuring-did-better)
10. [Effort](#10-effort)
11. [Where FredReplay differs from the original](#11-where-fredreplay-differs-from-the-original)
12. [The sweep, run on Fred](#12-the-sweep-run-on-fred)
13. [How this was measured](#13-how-this-was-measured)
14. [Open questions](#14-open-questions)
15. [Changes to the working method](#15-changes-to-the-working-method)

---

## 1. Concepts

- **Clean-room:** written only from what a program is seen to do, never from its code.
- **The original:** each rip's own replayer, the 68000 code saved inside the rip, run alone in a
  68000 emulator. It is the reference for both versions.
- **Rip:** a song as a game or music disk holds it, replayer included. Most are the packer's output.
- **Memory-dump rip:** a rip saved from a running machine. Its variables and synth buffers hold
  whatever they held at that moment, and its pointers are absolute addresses. 15 of the 59 are dumps.
- **Build:** a version of the replayer code. The disk's source is one build; the two *Fuzzball* rips
  carry another.
- **Test song:** a song made for one question, packed onto a real rip's replayer so that the original
  plays it.

## 2. The clean-room working method

Every replayer in this collection (TFMX, SoundMon, Hippel, MON, Medley, Fred) was made the same way.

**The rules.**

- No replayer code is read: not the original's (disassembled or as source), and not other players'
  implementations of the format. Program code is *executed*, never read. Entry points and variables
  are found by watching what the program calls, reads and writes.
- Written sources are limited to the songs themselves (as data), user manuals and other
  documentation, and what the traces show.
- The library is written from the resulting description, by the project, under the MIT licence.
- **The modland archive comes first.** The main goal is that every song in the archive sounds as
  the original plays it, and the archive is where every rule is proved. Beyond it, the library
  still aims to be accurate: behaviour no song reaches is worth getting right, at a lower priority,
  measured from the original with test songs.

**The steps.**

1. **Survey.** The modland corpus for the format: how many files, which builds of the replayer they
   carry (the code is copied into every song, game and music disk), what varies between them.
2. **Savestates.** WinUAE savestates of the original programs playing the format: games, music
   disks, the editor itself. They are made by hand on an emulated Amiga.
3. **Harness.** A private 68000 harness (Unicorn, with just enough of the Amiga around it) loads a
   savestate or a lone rip and calls the replayer once per frame. It logs every Paula register write
   and the memory the replayer rewrites, such as synth buffers. This is the black box everything
   else is measured against.
4. **Probes and test songs.** Small experiments ask one question each: which bytes the replayer
   reads and when, what one instrument byte changes, how a slide or a sweep moves, what happens at a
   pattern's end. Test songs are built around a real rip's replayer, so the original plays them.
5. **Model.** A per-tick model, written from those observations alone, is compared with the original
   tick by tick: every Paula write and every rewritten byte, on every song of every rip, and on random
   songs built the way the format's editor builds them. Differences send the work back to step 4.
6. **Sweep.** Test songs then take the format past what the archive uses, one thing at a time,
   played by the original and compared with the model:
   - every command and control byte, including values no song uses, with its arguments at edge
     values (0, 1, $7F, $80, $FF) and at several speeds;
   - each command in more than one place: at a pattern's start before any instrument, after a note,
     and mid-note while other effects run;
   - every value of every instrument byte, and every word at $7FFF, $8000 and $FFFF, on base records
     with every effect switched on, so that a field has something to act on;
   - the same field changes made mid-note, by switching to a copy of the instrument;
   - fields that always change together in real songs, set apart so that each can be seen on its
     own;
   - counters, lengths and products pushed past 8 and 16 bits, and steps that are negative.

   Differences go back to step 4, as for the archive. A value that crashes or hangs the original is
   noted, and the library only has to stay safe there. This step was added after the comparison
   below: FredReplay's work didn't have it, and §12 reports it run on Fred.
7. **Library.** The C++ library is written from the model and the format description, and compared
   with the model and the original in the same way.
8. **Recordings.** WinUAE recordings of the original programs (48 kHz, unfiltered) are compared with
   the library's output per frame, by level and third-octave spectrum. Tick-exact registers are the
   means; how the song sounds to a listener is the end.
9. **Blind listening.** Recordings and library output are spliced together in random 3–9 second
   stretches and listened to without knowing where the joins are.
10. **Documentation.** A format description detailed enough to write a player from, with a section
   on how it was measured and a list of what is still open.

For Fred Editor, the editor's disk held the replayer's source. It stayed unread through all of the
above, so that it could serve as a check afterwards.

## 3. The two versions

| | FredReplay (clean-room) | fredsrc (from source) |
|---|---|---|
| Sources | WinUAE savestates of games, music disks and the editor; the rips run alone in a 68000 emulator; test songs; recordings; the editor's user manual | The disk's `source` folder: the replay routine (`FREDPLAF`) and the packer (`PackerAsmone.s`), plus the rips' own code where the source doesn't cover them |
| Form | A model of the behaviour: per-voice state (envelope phase, slide, pulse position, ...), reading the rip as data | The routine rendered line by line in C++ on a byte image of the module, keeping the 68000's operand sizes, flags and out-of-range accesses |
| Output | Paula writes and audio; song lengths, loops, subsong list, messages | Paula writes and synth buffers per tick; no mixer |
| Verified by | The original, over every rip and 1,800 random test songs; recordings; blind listening | The original, through the clean-room project's harness (§13) |

## 4. What was compared

- **Every rip.** All 96 subsongs, 10,000 ticks each: every Paula write, in order, and the four synth
  buffers after each tick. Each version was compared with the other and with the original.
- **Test songs.** 27 songs, each aimed at a place where the source and FredReplay's rules might
  disagree, played by all three.
- **Song structure.** Subsong lists, lengths and loops, and the text each version gives as the
  song's message.

## 5. Results on the real rips

| | Paula writes | Synth buffers |
|---|---|---|
| fredsrc vs original | 96 of 96 identical | 96 of 96 identical |
| FredReplay vs original | 96 of 96 identical | 84 of 96 identical |
| fredsrc vs FredReplay | 96 of 96 identical (also over 30,000 ticks) | 84 of 96 identical |

On everything the rips do, the clean-room library and the source agree, and both agree with the
original. fredsrc was exact on its first run. FredReplay was exact before the source was opened.

The 12 subsongs whose buffers differ are memory-dump rips. Their synth buffers still hold the bytes
from the moment of the dump. The original starts with those bytes; FredReplay starts with zeros. In
all 12, the differing bytes lie past the 2 × LEN bytes that Paula plays, until a note's synth reset
overwrites them, so nothing different is ever heard. The clean-room check compared only the played
bytes, so it counted these as equal, which is right as far as sound goes. (The comparison for this
document at first compared all 64 bytes and reported three songs as audibly different. That was
wrong: they aren't.) Since the fixes in §11, FredReplay starts with those bytes too, and all 96 are
identical.

## 6. Results on test songs

Each test song targets one rule. "=" means identical to the original over 400 ticks.

| Test | What it checks | fredsrc | FredReplay |
|---|---|---|---|
| Tempo command `$82` | a speed change mid-song (shared by all voices) | = | played as note $82 |
| Wait `$9F` after a note | the last-tick DMA-off look-ahead | = | no DMA off |
| Wait `$85`, speed 1 | the same at speed 1 (no look-ahead tick) | = | = |
| Arpeggio speed 0 | +$26 = 0 | = | steps every tick, not every 256 |
| Sample record of type 1 | synth or sample: +$27, not the sample offset | = | plays the sample |
| Offset-0 record of type 0 | the same, the other way round | = | plays the synth buffer |
| Type 2 (blend) | the second synth generator | = | not implemented |
| Type 3 | any other type runs the pulse code | = | no pulse |
| Vibrato limit changed by `$83` mid-note | limit copied at the note | = | reads the new limit |
| Vibrato limit 0 | the counter's wrap | = | differs after 256 ticks |
| Vibrato with a negative step | the counter and sign model | = | differs |
| Vibrato step not landing on the limit | runaway and wrap | = | = |
| Arpeggio or envelope changed by `$83` mid-note | read live | = | = |
| Slide over 200 rows at speed 200 | 16-bit signed slide length | = | differs |
| `$81` in a wait row after an earlier slide | the old slide's step applies at once | = | differs |
| `$81` in a wait row, speed 2 | (DMA is already off) | = | = |
| Notes past the period table | reads past the table | = | nearest note (by design) |
| Song end on the tick after a sample note | the loop write before the end | = | = |
| Synth with loop word 0 / 4 | the repeat write also applies to synths | = | no repeat write |
| Note before any instrument | instrument record at address 0 | LEN differs (below) | synth buffer instead of address 0, no repeat write |
| Speed 0 | | = | = |
| Slide over 0 rows | divide by zero | (the original crashes) | |
| Synth length over $20 words | buffer overrun into the next voice | (the original crashes) | |
| Pulse start above the sweep end | | (the original hangs) | |

fredsrc matches the original in 23 of the 24 songs the original survives. The 24th is a note before
any instrument, where the routine reads an instrument record from address 0 of the Amiga's memory.
fredsrc models that memory with ExecBase at address 4, as on a real Amiga; the test harness leaves
it 0, so the note's LEN differs. Both use $00FC at address 8 (the bus-error vector's high word on
Kickstart 1.3) as the period multiplier.

FredReplay matches in 8 and differs in 16. No rip does any of these things: that is why the
clean-room measurements never met them. They are listed in §11. (This column is FredReplay before
the fixes in §11. It now matches in 23 of the 24, all but the notes past the period table.)

## 7. Song structure and text

The source says nothing about song length: the replayer just plays until a track word $FFFF stops
it. Lengths, loops, the subsong list and messages are FredReplay's own work, so the source can't be
the reference here. fredsrc's per-tick output was used to check them.

- **Subsong lists.** FredReplay lists the 89 of 96 song slots that ever write a nonzero volume.
  fredsrc's traces agree on which 7 are silent. They are unfinished slots in *Thruster* and
  *Crazy Mind*.
- **Loops.** For each of FredReplay's 82 looped songs, the Paula writes after its restart tick were
  compared with those after its loop tick:
  - 64 repeat exactly;
  - 7 repeat except for an idle voice's DMA-off writes (a silent voice 3), which make no sound;
  - 7 repeat exactly from the second pass on: the first pass carries a few ticks of slide or pulse
    state into the loop (12 to 383 ticks of differing writes once);
  - 4 don't repeat at the reported length: *Crack Intro (Razor)*, *Moods*, *2002* and
    *Highlander*. Their voices' loops never line up again within 30 minutes, and FredReplay then
    takes the first track's return as the length, by design (`analyse()` in `fredreplay.cpp`).
- **Messages.** The credit after the jump table (*Ilyad*, *Voodoo* ×2) is the same in both.
  FredReplay also finds composers' notes in unused instrument space in 7 more rips, which nothing
  in the source would suggest looking for.

## 8. Where measuring fell short

On the archive it didn't: every song is exact. This section is about the format as a whole, beyond
what the archive uses.

**Values that no rip uses.** Every rule FredReplay got wrong is one that the rips never exercise:

- the tempo command;
- the look-ahead range: `cmp.b #$A0,(a1)` / `bpl` tests the sign of byte − $A0, so bytes $20–$9F
  turn DMA off and $A0–$FF and $00–$1F don't. The measured rule, $20–$84, was the part of that range
  the rips use;
- blend synths;
- the role of +$27;
- 8- and 16-bit overflows in arpeggio, vibrato and slides.

The test songs did probe instrument fields one at a time, but mostly with the kinds of values real
songs hold. Where real data never separates two things, the measurements couldn't either. Every
synth in every rip has sample offset 0 *and* type 1, so "offset 0 means synth" fitted every
observation, but it is not the rule.

**Fields the format doc calls unknown.** The source names them: +$2F is the blend speed, +$30 the
blend delay, +$32 the blend shot count, and +$2E bits 2 and 3 are the blend's shot and sync flags,
which is why real rips hold $08–$0B there. "No effect found" was the correct measurement, for type-1
instruments.

**State the model never held.** FredReplay keeps its voice state in its own variables and starts
them clean. The original keeps it in the rip's own memory, so a memory-dump rip starts with whatever
was there: synth buffers, and also slide flags, instrument pointers and envelope state that the
start routine doesn't reset. Only the buffers showed up in the comparison, and they are never
heard. But this is a class of difference that a behavioural model can't show by itself.

## 9. Where measuring did better

**Everything outside the source's build.** The source describes one replayer build, and the rips
hold two:

- **The *Fuzzball* build** (two rips) adds a volume-scale word, a channel mask at absolute address 0,
  a "music stopped" byte at address 1, and a stop without the DMACON write. The source has none of
  this. fredsrc had to decode it from the rips' code, which is disassembly by another name.
  FredReplay found the volume scale by measurement.
- ***Fuzzball*'s title rip** was cut 68 bytes into the block the game loaded, so all its offsets count
  from before the file. fredsrc found this from the rip's code (`lea Lab2_Base(PC)` points before
  the file). FredReplay found it from the data alone.
- **Memory-dump rips**: 15 of the 59. The source can't know about them.

**What the source can't say at all:**

- the machine around the replayer: the $00FC at address 8, Paula's behaviour, filters, gain;
- song lengths, loops, idle voices and unfinished slots;
- composers' notes;
- whether the result sounds right. FredReplay was checked against WinUAE recordings and listened to
  blind; fredsrc has no mixer.

**Verification.** fredsrc could be shown exact only because the clean-room project had built the
means to run the original: the standalone 68000 harness, which plays each rip's own code, and the
test-song builder. Without them, the from-source version would have been a careful reading that no
one had checked. Reading the source gave the rules; the measurement tools showed they were right.

**Safety.** The original routine hangs or crashes on some values (a pulse start above the sweep end,
a slide over 0 rows, a synth longer than its buffer) and overruns its buffers into other voices'
variables. FredReplay keeps within bounds by design. fredsrc reproduces the overruns and has to guard
against the endless loops itself.

## 10. Effort

The two efforts are not alike, and the numbers below are what is known, not a fair race.

- **fredsrc**: 11 minutes by the clock from opening the disk to exact output on every rip (one AI
  session). Most of that went on the 68000 details that decide behaviour on real data: operand
  widths, the condition codes behind each branch, and which counters wrap. Another 10 minutes went on
  the comparison, using the clean-room project's harness. The time doesn't include building that
  harness, which fredsrc couldn't have been checked without.
- **FredReplay**: the clean-room project's notes and its single commit are all dated the same day,
  over several sessions. They cover WinUAE savestates and recordings made by hand, a 68000 harness,
  31 probe and test scripts, a per-tick model checked against 1,800 random songs, the library,
  song-length analysis, and blind listening (no join heard in 371). Exact timings weren't kept.

Reading the source was much faster to exactness on the rips. Measuring gave a great deal that the
source doesn't contain, and it built the tools that both versions were verified with.

## 11. Where FredReplay differs from the original

None of these is heard in any modland rip. All of them were confirmed against the original replayer,
using the test songs in §6. They have since been fixed (see the end of this section).

1. `$82` (tempo) is not implemented: the original sets the speed for all voices from then on;
   FredReplay plays it as a note.
2. The row look-ahead turns DMA off for next bytes $20–$9F, not $20–$84: waits $85–$9F count too.
3. Arpeggio speed 0 steps every 256 ticks (the byte counter wraps), not every tick.
4. Synth or sample is decided by the instrument type (+$27 = 0: sample), not by a sample offset of 0.
5. Type 2 (blend) is not implemented. In the original it mixes the first 32 bytes of the sample
   with 32 words after them, scaled by a position stepping up and down by the blend speed. Types
   other than 0 and 2 run the pulse code.
6. The tick after a note, the repeat write (LC and LEN, or the silent block for loop word 0) applies
   to synth instruments as well as samples, whenever their loop word is below $8000.
7. The vibrato limit is copied at the note, like the delay and step.
8. Vibrato runs an unsigned byte counter with separate direction and sign bits. With limit 0, or a
   step that wraps the counter to exactly 0, it differs from a signed offset.
9. Slides: the slide length (rows × speed) is a 16-bit signed word, so 32,768 and over is negative.
   An `$81` takes effect as soon as it is read, so in a wait row the previous slide's step applies
   at once.
10. A note with no instrument plays from the rip's first byte (address 0 + offset 0, as a sample), not
    the synth buffer, and gets the silent block's repeat write.
11. Synth buffers start with the file's bytes, not zeros (memory-dump rips; never heard).

[Fred-format.md](../fredreplay/docs/Fred-format.md) could add two more points: the loop fallback for
songs whose voices never line up again (§7); and that of the ten rips with a message, three are credits
and seven are composers' notes. The blend's settings (+$2F, +$30, +$32 and +$2E bits 2–3, §8) are now
in it.

Items 1–10 are corners no song in the archive reaches, but they are still worth getting right.
FredReplay stays a clean-room implementation, though: it is not changed on the strength of the
from-source version, since fixing these from this list would bring the source into the library.
Each fix is discussed first and re-derived by measurement, with test songs like these played by the
original. The sweep in §12 found all ten by measurement alone, so that is where fixes start from.

**The fixes.** All eleven have since been fixed, each starting from the sweep's finding and measured on
the original with new test songs; nothing was taken from fredsrc or the source. The measurements
settled the details the list leaves open: the blend's step (A plus the low byte of B × position shifted
right by n, the 32-bit product shifted as unsigned), its delay, turns and flags; the vibrato counter;
and the slide state an `$81` sets, which is kept until the next note. The checking turned up two more
small corners, both from the state the original's variables start a song in: a voice's first slide,
when an `$81` starts it with no note after it, takes one step more; and a blend that runs without a
reset starts at position 0. [Fred-format.md](../fredreplay/docs/Fred-format.md) now describes all of
these. After the fixes:

- every subsong in the archive is still exact, now including all 64 bytes of each synth buffer (96
  of 96);
- 900 random songs built the way the editor builds them, and 360 with commands anywhere, are exact
  (before, 8 of the 360 differed);
- the 48 random blend instruments tried (shifts from 1 to 255, delays, turns and both flags)
  are exact;
- the sweep (§12) differs only in the by-design corners listed there.

## 12. The sweep, run on Fred

The question was whether measuring alone, done more widely, would have found the corners in §11
without the source. The sweep was written to know the format only as the archive shows it: pattern
bytes, 64-byte instrument records and the song speed. Each test song was played for 800 ticks by
the original (a main-build rip's replayer in the standalone harness) and by FredReplay, and every
Paula write and synth buffer was compared.

**The first pass** (4,639 songs) tried every pattern byte $80–$FF after a note, with an argument at
edge values and at six speeds; every instrument byte at edge values and every word at word edges, on
a synth and a sample record; and the four pairs of fields that always change together in the archive,
set apart. It found 6 of the 10 corners: the tempo command, the look-ahead range, +$27 deciding synth
or sample, the repeat write for synths, negative vibrato steps and the slide length past 16 bits.

It missed four, and in each case the sweep's design was at fault, not measuring:

- its base records had their arpeggio and vibrato switched off, so arpeggio speed 0 and the vibrato
  limit had nothing to act on;
- edge values skip small ones, and the blend type is 2;
- each command was tried in one place only, so a note before any instrument and an `$81` read while
  an earlier slide runs never came up;
- no field was changed mid-note, so the vibrato limit copied at the note didn't show.

**The second pass** (36,004 songs) mended those: base records with every effect switched on, every
value 0–255 of every instrument byte, each field changed mid-note, and each pattern byte at a
pattern's start and mid-note after a slide. It found the other four. Together the two passes found
all 10 corners of §11 (the 11th, memory-dump buffers, isn't a property of a song) in under half
an hour of running, without the source.

| Corner (§11) | Found by |
|---|---|
| 1. `$82` tempo | first pass, pattern bytes (25 of 30 tests) |
| 2. look-ahead $20–$9F | first pass, pattern bytes $85–$9F at speeds above 1 |
| 3. arpeggio speed 0 | second pass, every value with arpeggio on |
| 4. +$27 decides synth or sample | first pass, instrument bytes; fields set apart |
| 5. blend (type 2) | second pass, every value (synth buffer differs) |
| 6. repeat write for synths | first pass, the loop word on a synth |
| 7. vibrato limit copied at the note | second pass, changed mid-note |
| 8. vibrato counter and sign | first pass (negative steps); second pass (limits with bit 7, steps that overshoot) |
| 9. slides | first pass (length past 16 bits); second pass (`$81` mid-note after a slide) |
| 10. note before any instrument | second pass, pattern bytes at a pattern's start |

The sweep also met behaviour the source comparison hadn't targeted, all outside what a song can
reasonably do:

- **Notes outside the period table**, now including notes below it (a low note with a negative
  arpeggio offset) and arpeggio lengths over 18, which run past the 16-entry table into the
  following fields. FredReplay reads the same values but plays the nearest note, by design; the
  original reads outside the table.
- **Synth buffer overruns.** Synth lengths under 4 or over $20 words, and pulse ranges outside the
  buffer, make the original write into other voices' variables. In the sweep this changed only idle
  voices' DMA-off writes, which are silent; with other voices playing it could be heard.
- **Instrument numbers past the file's records** (`$83` with $7F and up): the original reads
  whatever follows the file.
- **Values that crash or hang the original** (331 of the second pass's songs): a slide over 0 rows,
  an empty pattern, pulse starts above the sweep end, and synth lengths far past the buffer. There
  is no reference for these; FredReplay stays safe.

So a sweep would have found every corner of §11 by measurement. Fixes can come from the sweep's
findings, each confirmed by test songs played by the original, without the source.

**After the fixes**, a third pass ran the whole sweep again (43,203 songs, adding each command with
its second and third bytes at edge values). 342 crash or hang the original. The rest differ only
where FredReplay keeps within bounds by design: notes outside the period table (from the pattern, a
slide target, arpeggio values that leave the table, or arpeggio lengths of 0 or over 18 that read
past it), synth lengths under 4 or over $20 words and pulse starts outside the buffer, and one
sample offset past the file (the same address, which the two tracers write differently).

## 13. How this was measured

- **fredsrc** is a C++ rendering of the disk's replay routine (`FREDPLAF`), with the packer
  (`PackerAsmone.s`) read for the file layout. It runs on a byte image of the rip, with 24-bit
  addresses, the rip's variables in place, and an Amiga's low memory (ExecBase at 4, Kickstart 1.3's
  vectors from 8). It finds the routine's variables from the rip's own PC-relative instructions, so
  it plays both builds and the cut *Fuzzball* title. A trace tool prints each tick's Paula writes in
  the clean-room harness's format.
- **FredReplay** was traced with its own per-tick tool, in the same format.
- **The original** was run by the clean-room project's standalone harness: the rip at $10000 in
  zeroed memory, with $00FC at address 8, called once per tick. Its sample pointers outside the rip
  were mapped back to file offsets before comparing.
- **Comparisons** were made line by line over 10,000 ticks per subsong (fredsrc against FredReplay
  also over 30,000), with the synth buffers compared after each tick, both in full and over the
  2 × LEN bytes Paula plays.
- **Test songs** were built with the clean-room project's test-song tool, on the replayer of a
  main-build rip, and played for 400 ticks. Where a mid-note `$83` was tested, rows were one tick
  long at speed 1, since on longer rows the look-ahead turns DMA off first and hides the change.
- **The sweep** (§12) built its songs with the same test-song tool on the same host rip, and
  compared the original with FredReplay only: fredsrc took no part. The fields that always change
  together were found from the 745 instrument records the rips' patterns select.
- **Loops** were checked by comparing the Paula writes after each reported restart tick with those
  after its loop tick, for one and two passes.

## 14. Open questions

- **The editor's track end bytes.** The disk's packer turns the editor's $84 into the jump word
  $8008 (`bclr #7`, `mulu #2`, `bset #15`: jump to entry 4). Yet the *Fuzzball* rip has $8004 where
  the editor's *fuzzGame* has $84, so *Fuzzball* was packed by a different packer, which fits its
  different replayer build. Which of the two the editor itself means is open: the editor's own
  player isn't in the source folder.
- **A note before any instrument** reads its record from address 0, so its LEN depends on the
  machine: ExecBase's address on a real Amiga, 0 in the harness. What a given game had there wasn't
  measured.
- **The three songs the original can't play** (a slide over 0 rows, a synth longer than its buffer,
  a pulse start above the sweep end) have no reference: the original crashes or hangs.
- **Memory-dump state other than buffers.** The slide flags, instrument pointers and envelope state
  a dump carries come from the source; none was seen to change a rip's output.

## 15. Changes to the working method

The comparison supports the method: on the archive, measuring was exact. The first three points
below reach past the archive, where the library should still be accurate, and they need nothing but
test songs played by the original. They are now step 6 of the method (§2). Run on any format, the
sweep finds corners like Fred's without a source, so fixes found that way stay clean-room.

1. **Sweep every value, not just the ones that occur.** For each command byte ($80–$FF), and for each
   instrument field at its edges (0, 1, $7F, $80, $FF), play a test song and compare with the
   original. Real rips use four commands ($80, $81, $83, $84) and waits only from $A1 up (95 rows or
   fewer); a sweep would have found the tempo command and the true look-ahead range at once.
2. **Separate fields that always change together in real data.** When two properties always go
   together (synth / offset 0 / type 1), build test songs that pull them apart before choosing which
   one the rule depends on.
3. **Push arithmetic past 8 and 16 bits.** Test counters at 0 (often meaning 256), lengths and
   products past 32,767, and signed steps, wherever the model uses a plain integer.
4. **Start from the file's own state.** Where the original keeps its state inside the module,
   initialise the model from the module's bytes (buffers, flags, pointers), and test memory-dump rips
   for state carried into a song.
5. **Watch for effects that mask a test.** A mid-note `$83` is only heard after rows of a single tick:
   on any longer row the look-ahead turns DMA off before it. Check that a test song really reaches
   the case it targets before reading its result as "no difference".
6. **Keep the harness.** Running the original exactly was what made both versions checkable. It is
   the part of the method that is worth most, whether or not a source exists.
7. **Compare what is heard.** The clean-room comparison counted only the buffer bytes Paula plays,
   and was right to. Hidden state is worth listing, as above, but not counting as an audible
   difference.

---

This documentation was generated using AI development tools (Claude Code by Anthropic).
