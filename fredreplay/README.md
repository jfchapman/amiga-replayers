# FredReplay

A library for playing Fred Editor music on the Amiga. Frederic Hahn and Julien Clermonte's editor (1989)
saved each song together with its replayer. Modland keeps those rips as FredMon (`.fred`): music for
*Fuzzball*, *Ilyad* and other games, and for many music disks and intros, by Bug, Jogeir Liljedahl,
Ziphoid, Shorty, Fred himself and others.

- Every part of the replayer the rips use: sampled instruments with or without a loop, and pulse synth
  instruments (a 32–64 byte wave whose high/low split sweeps back and forth). Also attack, decay,
  sustain and release envelopes, vibrato, arpeggios, slides, PSE (note off) and waits.
- The rips' replayer builds, recognised from the files, including the Fuzzball rips' volume scale.
- Subsongs, with lengths and loop points, and seeking. Tells songs that loop from ones that stop.
- The text in a rip, as its message: the music credit in *Ilyad*'s and *Voodoo*'s, and notes composers left in
  unused instrument space. Rips hold no song title or instrument names: the editor's packer leaves them out.
- Output options: sample rate, stereo separation, interpolation (none, linear, cubic), Amiga output
  filters (A500, A1200 or none, plus the LED filter), anti-click volume ramping, loop count, fade-out
  and gain.
- A clean-room replayer: written from the original's Paula writes, and checked tick by tick against the
  original replayer running in an Amiga emulator. No replayer's code was read, neither the editor's own
  nor other players'. See Status.

The format is described in [docs/Fred-format.md](docs/Fred-format.md). Building it, and what it shares
with the other libraries here, is in [the main README](../README.md).

## Using it

```c
#include "fredreplay.h"

fred_settings settings;
fred_default_settings(&settings);
settings.sample_rate = 48000;

fred_error error;
fred_module *module = fred_open(data, size, &settings, &error);
if (!module) { /* fred_error_string(error) */ }

int16_t buffer[2 * 1024];
size_t frames;
while ((frames = fred_render_s16(module, buffer, 1024)) > 0) {
	/* 'frames' stereo frames */
}
fred_close(module);
```

The header documents the rest:
- **Subsongs:** a rip holds up to ten songs (the editor's song slots). `fred_subsong_count` and
  `fred_get_subsong_info` give each one's number, length and loop. `fred_select_subsong` picks one, and
  `fred_default_subsong` gives the longest. Song slots that play nothing are left out.
- **Message:** `fred_message` gives the rip's text, if it has any.
- **Settings:** loops and fade-out, interpolation, stereo separation and the Amiga's output filters.
- **Playback control:** seeking, and muting channels.

A rip holds its tables after the replayer's program, so `fred_probe` needs the whole file.

### Lengths and loops

Each voice's track ends in a loop back to one of its entries. A song's play-through runs until all four
voices start those entries on the same tick again. Ilyad's three jingles end with a stop mark instead.

The editor's tracks have 256 positions. A track saved without an end mark plays all of them, the unused
ones pattern 0. This is common for voice 3, which games kept free for sound effects. Such idle voices are
left out when looking for the loop. A few rips also hold song slots that were never finished: a handful
of entries, then empty positions in every voice. Those songs end where their entries do. The replayer
plays all of these as the original does; only the length changes.

## Tools

- `fredtrace file song [ticks] [--waves]` prints the Paula writes of each tick (song is the file's own
  number, from 0), with `--waves` the four synth buffers too, for comparison with the original replayer.
  `fredtrace file --info` lists the subsongs as the library finds them, and
  `fredtrace file --wav out.wav [subsong index] [seconds]` renders one.

[AmigaReplay](../amigareplay/README.md) and its `amigarender` play these songs too (format `fred`).

## Tests

`tests/compare.py` compares the library with a model of the original replayer, tick by tick: every
register write, and the synth buffers' bytes. The model was itself checked against the original replayer
running in an Amiga emulator. The model and the test rig can't be distributed, as they come from the
games and music disks themselves. The format document's last sections describe the method.

## Status

Compared against the original replayer, every Paula write (period, volume, sample address and length,
DMA) and every synth buffer byte, on every tick:

- All 96 songs in modland's 59 rips: exact over 10,000 ticks (three minutes and twenty seconds).
- 1,800 random test songs, built the way the editor builds them: exact over 2,000 or 4,000 ticks.
- *Fuzzball*'s title and in-game music and *Ilyad*'s title music, played by the games themselves in an
  emulator: the rips played alone make the same writes (given the game's volume setting).
- *Stratos Vibratos* (Network and Razor 1911's music disk): its 24 songs sit in its memory byte for byte
  as modland's rips have them, replayer included.
- **Recordings:** WinUAE recordings of 13 songs (the games' three, and ten from the music disk) match the
  library's output tick by tick in level and spectrum, with no timing drift. A blind listening test,
  splicing recordings and the library's output together, found no audible joins in any of them (371
  joins).

Known differences from the Amiga:
- Every song plays at 49.9204 Hz, the PAL frame rate (the games call the replayer once a frame, the
  editor from a timer at the same rate).
- A slide before any instrument is chosen takes its period multiplier from the Amiga's exception vectors.
  The library uses the value an Amiga with Kickstart 1.3 has there. One song does this
  (*Hypersports*' first four seconds); with Kickstart 2.0 or later it would slide slightly less far.
- Values no rip uses, which the original replayer handles badly (some hang the Amiga, or write past the
  synth buffer), are kept within bounds instead.
