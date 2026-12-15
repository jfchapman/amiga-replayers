# SoundMonReplay

A library for playing BP SoundMon music: the format Brian Postma wrote for the Amiga, used from 1989
in games such as *Alien Breed*, *Plexu* and *Fantasy World Dizzy*, and on music disks and in demos.

- All three versions: BP SoundMon 1 (`BPSM`), 2 (`V.2`) and 3 (`V.3`) files, with V.2 and V.3 synth
  instruments and the effects that rewrite their waveforms.
- The songs of two music disks, Taipan's SoundMon music disk (Zzzax, 1991) and The Time Circle's
  Expressions (1989), play as the disk's own player plays them: each follows rules of its own
  between V.2 and V.3. They are recognised by their checksums.
- Subsongs, with lengths and loop points, seeking, the song's title and its instrument names. Tells
  songs that loop from ones that stop.
- Output options: sample rate, stereo separation, interpolation (none, linear, cubic),
  Amiga output filters (A500, A1200 or none, plus the LED filter songs can switch), anti-click
  volume ramping, loop count, fade-out, gain.
- A clean-room replayer: written from a description of the format, and checked tick by tick
  against the original replayers running in an Amiga emulator, without reading any replayer's
  code. It matches them exactly on all but two of modland's files; see Status.

The format is described in [docs/SoundMon-format.md](docs/SoundMon-format.md). Building it, and what it shares with the other
libraries here, is in [the main README](../README.md).

## Using it

```c
#include "soundmonreplay.h"

smon_settings settings;
smon_default_settings(&settings);
settings.sample_rate = 48000;

smon_error error;
smon_module *module = smon_open(data, size, &settings, &error);
if (!module) { /* smon_error_string(error) */ }

int16_t buffer[2 * 1024];
size_t frames;
while ((frames = smon_render_s16(module, buffer, 1024)) > 0) {
	/* 'frames' stereo frames */
}
smon_close(module);
```

The header documents the rest:
- **Subsongs:** a SoundMon song can hold several. `smon_subsong_count` and `smon_get_subsong_info`
  give each one's start step, length and loop. `smon_select_subsong` picks one.
- **Settings:** loops and fade-out, interpolation, stereo separation, the Amiga's output filters,
  and the LED filter, which songs switch with option 3.
- **Playback control:** seeking, and muting voices.

## Tools

- `amigarender` renders songs to WAV files ([the main README](../README.md) describes it).
- `smontrace song.bp [ticks]` prints the replayer's Paula register writes per tick, for
  comparison with the original replayers. `--player v2|taipandisk|expressions|v3` plays a song
  by another player's rules, and `--rules` switches single rules on or off.

## Tests

- `tests/featuresongs.py <folder>` writes about 110 small test songs, each using one feature (an
  option or a synth effect), as V.2 and V.3 files.
- `tests/wavsongs.py <folder>` writes test songs for checking the sound against recordings from
  an Amiga emulator, with matching renders from the library.
- `tests/compare.py` compares the library with the original replayers, tick by tick: Paula's
  registers, and with `--mem` the waveforms the synth effects rewrite. It needs the original
  replayers running from game and music-disk memory, which can't be distributed as they come from
  the games and disks themselves. The format document's section 12 describes the method.

## Status

Compared against the original replayers (Plexu's V.2 build, *Orchestral Delight*'s V.3 build, Music Mania's
SoundMon 1 build):

- **Test songs:** every feature test song matches exactly.
- **Real songs:** the whole modland corpus (336 files) matches exactly over 2,000 ticks (40
  seconds) each, in Paula's registers and in the waveforms the synth effects rewrite, except two
  V.2 files (chris, nr.1) that play an instrument number beyond 15, which can't be reproduced
  (see below). Music Mania's eight SoundMon 1 songs match too, except for the period written for
  one note in The Short One, which plays the same (see below). The Taipan music disk's 26 songs
  in modland match the disk's own player over 20,000 ticks each, apart from a few volume writes
  to a silent channel in one song, and so do the 27 of the Expressions disk's songs that are in
  modland.
- **Recordings:** WinUAE recordings of V.2, V.3 and SoundMon 1 songs match in level and tone, and
  a blind listening test, splicing recordings and the library's output together, found no
  audible difference.

Known differences from the Amiga:
- A sample instrument of length 0 plays silence here. On the Amiga it plays 65,536 words of
  whatever memory follows the song.
- An instrument number beyond 15 (when a step's sound transpose pushes it there) plays silence
  here. The original reads an instrument from whatever memory follows its table.
- In SoundMon 1 songs, a note above 36 (after the transpose) plays from the later versions' period
  table here. Music Mania's build reads past the end of its table instead; odd notes sound the
  same (Paula's fastest rate), even notes play a very low rumble there.
- History isn't modelled: every song starts from the replayer's fresh state, whereas a game that
  plays one song after another without resetting carries some state over.
