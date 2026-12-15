# MedleyReplay

A library for playing Paul van der Valk's Medley music: the `.mso` modules of his Medley Sound Editor,
the synthesiser-style music heard in *Turbo Imploder 4.0* while it packs a file, and Future Player, its
compiled form, in the `.fp` files of the earlier Imploders, *Hybris* and *The Third Wave* copier.

- Every part of the Medley format: synth buffers built from two reads of a waveform, waveforms chosen
  per octave, sliding windows, samples, five generators per instrument (volume envelope, vibrato,
  tremolo, slides and the buffer effects), tracks with calls, repeats, transposes and random choices.
- Future Player's compiled songs: envelopes, modulation tables, arpeggios and portamento, played the way
  each original replayer plays them (Hybris's differs from the Imploders' in a few details).
- Subsongs, with names (Medley), lengths and loop points, and seeking. Tells songs that loop from ones
  that stop, and songs that choose at random (bird and forest sounds) from ones that don't.
- Output options: sample rate, stereo separation, interpolation (none, linear, cubic),
  Amiga output filters (A500, A1200 or none, plus the LED filter), anti-click volume ramping,
  loop count, fade-out, gain, and the seed for the random choices.
- A clean-room replayer: written from a description of the formats, and checked tick by tick
  against the original replayers running in an Amiga emulator, without reading any replayer's
  code. See Status.

The formats are described in [docs/Medley-format.md](docs/Medley-format.md) and
[docs/Future-Player-format.md](docs/Future-Player-format.md). Building it, and what it shares with the other
libraries here, is in [the main README](../README.md).

## Using it

```c
#include "medleyreplay.h"

medley_settings settings;
medley_default_settings(&settings);
settings.sample_rate = 48000;

medley_error error;
medley_module *module = medley_open(data, size, &settings, &error);
if (!module) { /* medley_error_string(error) */ }

int16_t buffer[2 * 1024];
size_t frames;
while ((frames = medley_render_s16(module, buffer, 1024)) > 0) {
	/* 'frames' stereo frames */
}
medley_close(module);
```

The header documents the rest:
- **Subsongs:** a file holds several songs. `medley_subsong_count`, `medley_subsong_name` and
  `medley_get_subsong_info` give each one's name, number, length and loop. `medley_select_subsong` picks
  one, and `medley_default_subsong` gives the longest. Songs that play nothing are left out.
- **The file:** `medley_format` says which kind it is ("Medley" or "Future Player"); `medley_title`,
  `medley_artist` and `medley_message` give a Future Player file's header texts; instrument and waveform
  names come from Medley modules.
- **Settings:** loops and fade-out, interpolation, stereo separation, the Amiga's output filters, and
  the random seed.
- **Playback control:** seeking, and muting channels.

Medley modules are read in both forms: modland's, which start at the module ("MSOB"), and Paul's own
1998 releases, which are Amiga object files with the module inside.

### Future Player

A Future Player file is an AmigaDOS executable holding a song and the replayer it was compiled with. The
library reads only the song data and plays it with its own replayer. The songs have no names, and a file
can hold up to three (*Hybris* in-game: the level music, a one-minute piece that ends, and a jingle).

Two replayers made these songs, and they differ in how a song starts, in tied notes and in one instrument
setting. The library uses Hybris's for the two *Hybris* files, which it knows by their title, and the
Imploders' for the others.

### Lengths and loops

Each of a song's voices plays its own track, and in a looping song each starts its track again on its
own, so a song repeats when all its voices have. A song's play-through runs until then: from the point
where the last voice's cycle starts, as long as the voices' cycles take together. A repeat of 255 plays
at the end of a track counts as its loop. A song that doesn't loop ends when its last voice does.

### Random choices

Some Medley songs choose what they play at random: birdfx's forests pick a bird, and how long to wait
before the next. The original's choices depend on how long its player had been running; here they start
from `medley_settings.seed`, so a song plays the same way each time for the same seed.

## Tools

- `amigarender` renders songs to WAV files ([the main README](../README.md) describes it).
- `medleytrace file [song] [ticks] [--counter hex] [--debug]` prints each voice's Paula state per tick,
  for comparison with the original replayers. `medleytrace file --info` lists the subsongs as the library
  finds them.

## Tests

`tests/compare.py` compares the library with Medley's original replayer, tick by tick: every register
write, and the contents of the synth buffers. It needs the original replayers running from savestates in
an Amiga emulator, and the test rig for that, which can't be distributed, as they come from the programs
themselves. The format documents' sections on how they were measured describe the method.

## Status

Compared against the original replayers:

- **Medley:** modland's four modules (*Turbo Imploder 4.0*'s `imploder4`, `combat`, `atmos` and
  `birdfx`) against the Medley Sound Editor's player. All 38 songs match exactly over 8,000 ticks
  (about 3 minutes), birdfx's random forests included, and the five longest over 30,000. Thousands of
  test songs, each changing one byte of a command, song, instrument or waveform, match too, apart from
  corners no song reaches (see the format document's open questions).
- **Future Player:** Turbo Imploder 1.0 and 3.0 Turbo, *Hybris*'s title and in-game music, the Imploder
  1.9 demo, and the *Imploder* animation in the *Power Drift +1* crack intro (Computerbrains Cracking
  Service & Defjam), from savestates of the programs themselves. The first four match exactly over 3,000
  ticks or more (Imploder 1.0 and *Hybris*'s title over 6,000); the last two differ for one or two ticks
  at their very start and a few later ones. Over two thousand test songs, each changing one byte or
  command, match *Hybris*'s and Turbo Imploder 1.0's replayers too, apart from corners no song reaches.
- **Recordings:** WinUAE recordings of 29 Medley songs and 5 Future Player songs match in level and tone
  (gains within 0.5 dB, most within 0.1, and median band differences 0.1–2.5 dB). Loop lengths match to
  the millisecond. *Hybris*'s title music differs in tone in the game's own recording (about 5 dB per
  band), but matches the same song played by a music disk (2 dB), so the difference is the game's. A blind
  listening test, splicing recordings and the library's output together, found no audible difference in
  the twelve files tried: five Medley songs and seven Future Player ones.

Known differences from the Amiga:
- The programs' own handling of the music isn't included: the Imploders fade the music in over its first
  second or so, *Hybris* plays its sound effects on voice 3 during the level music, and a Future Player
  command (`8D`) may have let the programs release a voice: here it does what the ripped replayers do.
  None of modland's songs reach that command.
- Songs play at their own tempo. Music disks and crack intros often play them once per video frame
  (49.92 Hz) instead, which changes their speed: *Hybris*'s in-game song runs about 13% faster on
  Dreamdealers' *Jukebox* music disk, and its title 3% slower.

*The Third Wave* copier's two files and *Imploder drums* and *Imploder tune* haven't been checked, as their
original programs weren't available. They play with the Imploders' replayer.
