/*
 * MONreplay: a renderer for the Maniacs of Noise's music on the Amiga. It plays Jeroen Tel's
 * replayer rips (.jt: Onslaught, Unreal, Stormlord, Insects in Space, Tusker) and the Maniacs of
 * Noise replayer's (.mon: Mazemania, Unreal's levels, Flimbo's Quest, Mysterious Worlds and others).
 *
 * Copyright (c) 2026 James Chapman. MIT licence: see LICENSE.
 *
 * A plain C API. Typical use:
 *
 *     mon_settings settings;
 *     mon_default_settings(&settings);
 *     settings.sample_rate = 48000;
 *
 *     mon_error error;
 *     mon_module *module = mon_open(data, size, &settings, &error);
 *     if (!module) { ... mon_error_string(error) ... }
 *
 *     int16_t buffer[2 * 1024];
 *     size_t frames;
 *     while ((frames = mon_render_s16(module, buffer, 1024)) > 0) {
 *         ... write 'frames' stereo frames ...
 *     }
 *     mon_close(module);
 *
 * Thread safety: a module may be used from one thread at a time. Different modules are independent.
 */
#ifndef MONREPLAY_H
#define MONREPLAY_H

#include <stddef.h>
#include <stdint.h>

#include "amiga_replayers_version.h"

#if defined(_WIN32) && defined(MON_SHARED)
#  if defined(MON_BUILDING)
#    define MON_API __declspec(dllexport)
#  else
#    define MON_API __declspec(dllimport)
#  endif
#elif defined(__GNUC__) && defined(MON_SHARED)
#  define MON_API __attribute__((visibility("default")))
#else
#  define MON_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define MON_VERSION_MAJOR AMIGA_REPLAYERS_VERSION_MAJOR
#define MON_VERSION_MINOR AMIGA_REPLAYERS_VERSION_MINOR
#define MON_VERSION_PATCH AMIGA_REPLAYERS_VERSION_PATCH

/* Returns the library version as "major.minor.patch". */
MON_API const char *mon_version(void);

typedef struct mon_module mon_module;

typedef enum mon_error {
	MON_OK = 0,
	MON_ERROR_ARGUMENT, /* a null pointer or an invalid setting */
	MON_ERROR_FORMAT,   /* not a file MONreplay plays, or damaged */
	MON_ERROR_MEMORY    /* out of memory */
} mon_error;

MON_API const char *mon_error_string(mon_error error);

typedef enum mon_interpolation {
	MON_INTERPOLATION_NONE = 0, /* nearest sample, like the Amiga (bright, with aliasing): default */
	MON_INTERPOLATION_LINEAR,
	MON_INTERPOLATION_CUBIC
} mon_interpolation;

/*
 * The fixed low-pass filter on the Amiga's audio output, always in the path whatever the power
 * LED shows. The separate LED filter is mon_settings.led_filter.
 */
typedef enum mon_amiga_model {
	MON_AMIGA_A500 = 0, /* 6 dB/octave at about 4.9 kHz: default */
	MON_AMIGA_A1200,    /* 6 dB/octave at about 29 kHz: close to flat */
	MON_AMIGA_NONE      /* no fixed filter */
} mon_amiga_model;

/* The "LED" filter (12 dB/octave at about 3.3 kHz). The songs don't switch it. */
typedef enum mon_led_filter {
	MON_LED_OFF = 0, /* default */
	MON_LED_ON
} mon_led_filter;

typedef struct mon_settings {
	int sample_rate;                 /* output rate in Hz, 8000-192000 (default 44100) */
	int stereo_separation;           /* 0 = mono, 100 = hard Amiga panning (default 100) */
	mon_interpolation interpolation; /* default MON_INTERPOLATION_NONE */
	int volume_ramping;              /* anti-click ramp in microseconds, 0 = off (default 2000) */
	int loop_count;                  /* extra times to play a looped song: 0 = play once (default), -1 = forever */
	float gain;                      /* output gain, 1.0 = default */
	mon_amiga_model amiga_model;     /* the fixed output filter, default MON_AMIGA_A500 */
	mon_led_filter led_filter;       /* default MON_LED_OFF */
	float fade_seconds;              /* after its loops, a looped song plays on, fading out over this
	                                    many seconds. 0 = stop at the loop point (default) */
} mon_settings;

/* Fills settings with the defaults. */
MON_API void mon_default_settings(mon_settings *settings);

/*
 * Opens a module. The data is copied, so the caller may free its buffer afterwards. settings may
 * be NULL for the defaults, and error may be NULL. Subsong 0 is selected.
 */
MON_API mon_module *mon_open(const void *data, size_t size, const mon_settings *settings, mon_error *error);

/*
 * Returns 1 if the data looks like a file MONreplay plays. A rip holds its tables after the
 * replayer's program, so this needs the whole file.
 */
MON_API int mon_probe(const void *data, size_t size);

MON_API void mon_close(mon_module *module);

/* --- song information --- */

/* The kind of file: "Jeroen Tel" (.jt) or "Maniacs of Noise" (.mon). */
MON_API const char *mon_format(const mon_module *module);

/* Number of subsongs: the file's songs, in their order. Songs that can't play or play nothing are left out. */
MON_API int mon_subsong_count(const mon_module *module);

typedef struct mon_subsong_info {
	int number;         /* the song's number in the file's own table, from 0 */
	double duration;    /* one play-through in seconds, -1 if no end was found */
	double loop_start;  /* where the song continues from at the end of a play-through, in seconds; -1 if it doesn't */
	double loop_length; /* seconds from loop_start to the end of the play-through, 0 if it doesn't loop */
	int looped;         /* 1 if the song loops. Other songs stop at the end of a play-through,
	                       whatever loop_count and fade_seconds say */
} mon_subsong_info;

/* Fills info for a subsong. Returns 0 on success. */
MON_API int mon_get_subsong_info(const mon_module *module, int index, mon_subsong_info *info);

/* The subsong to play when only one will do: the longest. */
MON_API int mon_default_subsong(const mon_module *module);

/*
 * Playing length of a subsong in seconds with the current settings: one play-through, plus
 * loop_count extra loops and fade_seconds if it's a looped song. -1 if no end was found.
 */
MON_API double mon_subsong_duration(const mon_module *module, int index);

/* --- playback --- */

/* Selects and restarts a subsong. Returns 0 on success. */
MON_API int mon_select_subsong(mon_module *module, int index);

/*
 * Renders up to 'frames' stereo frames (interleaved left, right). Returns the number rendered,
 * which is less than 'frames' only at the end of the song (0 once it has ended).
 */
MON_API size_t mon_render_s16(mon_module *module, int16_t *buffer, size_t frames);
MON_API size_t mon_render_float(mon_module *module, float *buffer, size_t frames);

/*
 * Seeks by time played since the start of the subsong, in seconds. Returns the new position. It
 * plays from the start without rendering audio, so the sound is exact.
 */
MON_API double mon_seek(mon_module *module, double seconds);

/* Time played since the start of the subsong, in seconds: it keeps rising through loops. */
MON_API double mon_position(const mon_module *module);

/*
 * Changes settings on an open module. sample_rate takes effect from the next mon_select_subsong;
 * the others take effect at once.
 */
MON_API int mon_set_settings(mon_module *module, const mon_settings *settings);

/* Chooses which voices are heard, bit n for Paula channel n (0xF = all, the default). */
MON_API int mon_set_voice_mask(mon_module *module, unsigned mask);

#ifdef __cplusplus
}
#endif

#endif
