# MONreplay

A library for playing the Maniacs of Noise's Amiga music, from both of their replayers:

- Jeroen Tel's replayer: the `.jt` rips of *Onslaught*, *Unreal*, *Stormlord*, *Insects in Space* and
  *Tusker* (1989–1990), with music by Jeroen Tel, Charles Deenen, Johannes Bjerregaard and Kim
  Christensen.
- The later Maniacs of Noise replayer: the `.mon` rips of *Mazemania*, *Unreal*'s levels, *Flimbo's
  Quest*, *Lord of the Rings*, *Mysterious Worlds*, *Dragon Wars*, *Rubicon*, *Chinese Chess*, *Death Trap*,
  *Gyroscope* and others (1990–1991), with music by Charles Deenen, Reyn Ouwehand and Jeroen Tel.

- Every part of Jeroen Tel's replayer as the games use it: envelopes with gate times, arpeggio tables (also fixed
  notes, and per-note tables), slides, vibrato (also the quick vibrato of notes with bit 7), holds and
  rests, order-list transposes, songs that stop, and per-voice loop positions.
- Every part of the `.mon` replayer: volume envelopes, vibrato, arpeggio tables, slides, rests,
  instrument and volume changes, order-list transposes, repeats, fades and stops, and the synth
  instruments' waveform lists (pulse-width modulation).
- The differences between the rips' replayer builds, recognised from the files.
- Subsongs, with lengths and loop points, and seeking. Tells songs that loop from ones that stop.
- Output options: sample rate, stereo separation, interpolation (none, linear, cubic),
  Amiga output filters (A500, A1200 or none, plus the LED filter), anti-click volume ramping,
  loop count, fade-out and gain.
- A clean-room replayer: written from the original's Paula writes, checked tick by tick against the
  original replayers running in an Amiga emulator, without reading any replayer's code. See Status.

The formats are described in [docs/Jeroen-Tel-format.md](docs/Jeroen-Tel-format.md) and
[docs/MON-format.md](docs/MON-format.md). Building it, and what it
shares with the other libraries here, is in [the main README](../README.md).

## Using it

```c
#include "monreplay.h"

mon_settings settings;
mon_default_settings(&settings);
settings.sample_rate = 48000;

mon_error error;
mon_module *module = mon_open(data, size, &settings, &error);
if (!module) { /* mon_error_string(error) */ }

int16_t buffer[2 * 1024];
size_t frames;
while ((frames = mon_render_s16(module, buffer, 1024)) > 0) {
	/* 'frames' stereo frames */
}
mon_close(module);
```

The header documents the rest:
- **Subsongs:** a `.jt` rip holds up to five songs, a `.mon` rip up to twelve. `mon_subsong_count` and `mon_get_subsong_info` give each
  one's number, length and loop. `mon_select_subsong` picks one, and `mon_default_subsong` gives the
  longest. Entries of a rip's song table that aren't songs, or play nothing, are left out.
- **Settings:** loops and fade-out, interpolation, stereo separation and the Amiga's output filters.
- **Playback control:** seeking, and muting channels.

A rip holds its tables after the replayer's program, so `mon_probe` needs the whole file.

### Lengths and loops

When any voice reaches the end of its order list, every voice goes back to its loop position: the
list's start, or for *Stormlord*'s title music a point after its introduction. A song's play-through
runs until all four voices start their loop positions on the same tick again. Two short songs in
*Stormlord* (a jingle and the game-over tune) stop instead.

## Tools

- `montrace file song [ticks] [--load hex] [--immediate]` prints the Paula writes of each tick, for
  comparison with the original replayer (for a `.mon` file, song is the subsong from 1, and only ticks
  applies). `montrace file --info` lists the subsongs as the library finds
  them, and `montrace file --wav out.wav [subsong index] [seconds]` renders one.

[AmigaReplay](../amigareplay/README.md) and its `amigarender` play both formats too (format `mon`).

## Tests

`tests/compare.py` (`.jt`) and `tests/compare_mon.py` (`.mon`) compare the library with the original
replayers, tick by tick: every register write.
It needs traces of the original replayers running from savestates in an Amiga emulator, and the test rig
for that, which can't be distributed, as they come from the games themselves. The format document's last
section describes the method.

## Status

Compared against the original replayers, every Paula write on every tick:

- *Onslaught*'s three songs (the game, Dreamdealers' *Jukebox* music disk and Razor 1911's), *Unreal*'s title,
  menu and highscore music, *Stormlord*'s five songs and its title music, *Insects in Space*, and *Tusker*'s
  title and in-game music (Razor 1911's *Maniacs of Noise Musicpack #1*): exact over a full loop of each,
  or up to the end of the songs that stop.
- **Recordings:** WinUAE recordings of the games and music disks line up with the library's output with
  no timing drift. A blind listening test, splicing recordings and the library's output together, found
  no audible joins in nine songs (337 joins): *Insects in Space*, *Onslaught*'s three songs, *Unreal*'s
  menu music, *Stormlord*'s in-game, title and highscore music, and *Tusker*'s in-game music. The other
  songs, whose recordings run at other frame rates, sounded the same as their recordings.

The `.mon` replayer, compared the same way (every voice's period, volume, LC, LEN and DMA writes):

- 91 of the 94 subsongs in savestates of eight music disks and demos, two games and three intros are
  exact over 12,000 ticks (four minutes). The others, listed at the end of
  [docs/MON-format.md](docs/MON-format.md), are Conspiracy's crack intro, which plays its song at 5/6
  speed, and the first tick of one song, from state its savestate left behind.
- Every one of modland's 28 `.mon` files loads and gives its subsongs, lengths and loops.
- **Recordings:** WinUAE recordings of 18 songs from all three builds (music disks, *Rubicon* and
  *Unreal*) fit the library's output at −8 to −30 dB per side, with no timing drift. A blind listening
  test, splicing recordings and the library's output together, found no audible joins in any of them
  (287 joins). Details are in [docs/MON-format.md](docs/MON-format.md).

Known differences from the Amiga (`.mon`):
- Every song plays at 49.9204 Hz, the PAL frame rate. *Unreal* plays its flying level at 50.0804 Hz, so
  that song plays 0.3% slower than in the game.
- Conspiracy's crack intro plays its song at 5/6 speed; the library plays it at full speed, as the
  file and two trainers with the same song do.

Known differences from the Amiga (`.jt`):
- Every song plays at 49.9204 Hz, the PAL frame rate. *Unreal*'s title screen runs at 50.000 Hz and its
  highscore table at 50.0804 Hz, so those two songs play up to 0.3% slower than in the game.
- *Stormlord* plays each sample from one byte early, an error in the game's own copy of the music. The
  library plays them as the rip has them.
- A note past the period table reads a period from the bytes that follow it, which depend on where the
  game loaded the music. One note in *Insects in Space* does; it plays as in the game.

Modland's `stormlord title.jt` is 360 bytes longer than the music disk's copy, which is the one that was
checked; the library makes the same writes from both, apart from where the samples are.
