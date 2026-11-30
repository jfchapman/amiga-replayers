# MedleyReplay

A library for playing Paul van der Valk's Medley music: the `.mso` modules of his Medley Sound Editor,
the synthesiser-style format heard in *Turbo Imploder 4.0* while it packs a file, and Future Player, its
compiled form: the `.fp` files Wanted Team ripped from the earlier Imploders, *Hybris* and *The Third Wave*
copier.

- Every part of the format: synth buffers built from two reads of a waveform, waveforms chosen per
  octave, sliding windows, samples, five generators per instrument (volume envelope, vibrato, tremolo,
  slides and the buffer effects), tracks with calls, repeats, transposes and random choices.
- Subsongs (a module's songs), with names, lengths and loop points, and seeking. Tells songs that loop
  from ones that stop, and songs that choose at random (bird and forest sounds) from ones that don't.
- Output options: sample rate, stereo separation, interpolation (none, linear, cubic),
  Amiga output filters (A500, A1200 or none, plus the LED filter), anti-click volume ramping,
  loop count, fade-out, gain, and the seed for the random choices.
- A clean-room replayer: written from a description of the format, and checked tick by tick
  against the original replayer running in an Amiga emulator, without reading any replayer's
  code. See Status.

Building it, and what it shares with the other libraries here, is in [the main README](../README.md).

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
- **Subsongs:** a module holds several songs. `medley_subsong_count`, `medley_subsong_name` and
  `medley_get_subsong_info` give each one's name, number, length and loop. `medley_select_subsong` picks
  one, and `medley_default_subsong` gives the longest. Songs that play nothing are left out.
- **Settings:** loops and fade-out, interpolation, stereo separation, the Amiga's output filters, and
  the random seed.
- **Playback control:** seeking, and muting channels.

Both forms of the files are read: modland's, which start at the module ("MSOB"), and Paul's own 1998
releases, which are Amiga object files with the module inside.

### Lengths and loops

Each of a song's voices plays its own track, and in a looping song each starts its track again on its
own, so a song repeats when all its voices have. A song's play-through runs until then: from the point
where the last voice's cycle starts, as long as the voices' cycles take together. A repeat of 255 plays
at the end of a track counts as its loop. A song that doesn't loop ends when its last voice does.

### Random choices

Some songs choose what they play at random: birdfx's forests pick a bird, and how long to wait before the
next. The original's choices depend on how long its player had been running; here they start from
`medley_settings.seed`, so a song plays the same way each time for the same seed.

## Tools

- `amigarender` renders songs to WAV files ([the main README](../README.md) describes it).
- `medleytrace module [song] [ticks] [--counter hex] [--debug]` prints each voice's Paula state per tick,
  for comparison with the original replayer. `medleytrace module --info` lists the subsongs as the library
  finds them.

## Tests

`tests/compare.py` compares the library with the original replayer, tick by tick: every register write,
and the contents of the synth buffers. It needs the original replayer running from a savestate of the
Medley Sound Editor's player in an Amiga emulator, and the test rig for that, which can't be distributed.

## Status

Compared against the original replayer, the four modules in modland (*Turbo Imploder 4.0*'s `imploder4`,
`combat`, `atmos` and `birdfx`):

- 36 of their 38 songs match exactly over 8,000 ticks (about 3 minutes at their tempos), and the five
  longest over 30,000. The other two, birdfx's forests, differ from their start: the original staggers
  the voices' first random waits by a rule that wasn't found.
- WinUAE recordings of *Turbo Imploder*'s tune, *Combat* and *atmos1* match in level and tone (gains
  within 0.4 dB, median band differences under 1.5 dB).

### Future Player

A Future Player file is an AmigaDOS hunk with a song and the replayer it was compiled with; the library reads
only the song data (described in [docs/Future-Player-format.md](docs/Future-Player-format.md)) and plays it with
its own replayer. `medley_format` tells the two kinds of file apart, and `medley_title`, `medley_artist` and
`medley_message` give a Future Player file's header texts. Its songs have no names or instrument names.

Its replayer was worked out from the original programs: Turbo Imploder 1.0, 1.9 (demo) and 3.0 Turbo,
the *Hybris* title music in Crystal Studio's crack intro and the *Imploder* animation in Defjam's, run from
savestates, with patched songs to probe each part. Against those runs, over 3,000 ticks each:

- *Hybris*'s title music and Turbo Imploder 1.0's and 3.0 Turbo's tune match tick for tick (bar the
  programs' own fade-in at the start), and so does *Hybris*'s in-game music against the game's own
  level 1 savestate.
- *Imploder animation* and the 1.9 demo's tune match except for one and two ticks at their very start.
- Loop lengths match WinUAE recordings: 306.27 s (Imploder 1.0), 249.83 s (1.9 demo), 149.67 s (*Hybris*
  title), 261.93 s (*Hybris* in-game).

Hybris's replayer differs from the Imploders' in a few details (how a song starts, tied notes, detune);
the library uses Hybris's for the two *Hybris* files and the Imploders' for the others. *The Third Wave*
copier's and *Imploder drums*' and *Imploder tune*'s originals weren't available: they're played the
Imploders' way, unchecked. *Hybris* in-game holds three songs: the level music (the first, which leaves
voice 3 to the game's sound effects), a one-minute piece that ends, and a short jingle.
