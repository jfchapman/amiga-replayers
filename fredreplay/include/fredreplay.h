/*
 * FredReplay: a renderer for Fred Editor music on the Amiga (Frederic Hahn and Julien Clermonte's
 * editor, 1989): the replayer rips modland keeps as FredMon (.fred), from Fuzzball, Ilyad and many
 * music disks.
 *
 * Copyright (c) 2026 James Chapman. MIT licence: see LICENSE.
 *
 * A plain C API. Typical use:
 *
 *     fred_settings settings;
 *     fred_default_settings(&settings);
 *     settings.sample_rate = 48000;
 *
 *     fred_error error;
 *     fred_module *module = fred_open(data, size, &settings, &error);
 *     if (!module) { ... fred_error_string(error) ... }
 *
 *     int16_t buffer[2 * 1024];
 *     size_t frames;
 *     while ((frames = fred_render_s16(module, buffer, 1024)) > 0) {
 *         ... write 'frames' stereo frames ...
 *     }
 *     fred_close(module);
 *
 * Thread safety: a module may be used from one thread at a time. Different modules are independent.
 */
#ifndef FREDREPLAY_H
#define FREDREPLAY_H

#include <stddef.h>
#include <stdint.h>

#include "amiga_replayers_version.h"

#if defined(_WIN32) && defined(FRED_SHARED)
#  if defined(FRED_BUILDING)
#    define FRED_API __declspec(dllexport)
#  else
#    define FRED_API __declspec(dllimport)
#  endif
#elif defined(__GNUC__) && defined(FRED_SHARED)
#  define FRED_API __attribute__((visibility("default")))
#else
#  define FRED_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define FRED_VERSION_MAJOR AMIGA_REPLAYERS_VERSION_MAJOR
#define FRED_VERSION_MINOR AMIGA_REPLAYERS_VERSION_MINOR
#define FRED_VERSION_PATCH AMIGA_REPLAYERS_VERSION_PATCH

/* Returns the library version as "major.minor.patch". */
FRED_API const char *fred_version(void);

typedef struct fred_module fred_module;

typedef enum fred_error {
	FRED_OK = 0,
	FRED_ERROR_ARGUMENT, /* a null pointer or an invalid setting */
	FRED_ERROR_FORMAT,   /* not a file FredReplay plays, or damaged */
	FRED_ERROR_MEMORY    /* out of memory */
} fred_error;

FRED_API const char *fred_error_string(fred_error error);

typedef enum fred_interpolation {
	FRED_INTERPOLATION_NONE = 0, /* nearest sample, like the Amiga (bright, with aliasing): default */
	FRED_INTERPOLATION_LINEAR,
	FRED_INTERPOLATION_CUBIC
} fred_interpolation;

/*
 * The fixed low-pass filter on the Amiga's audio output, always in the path whatever the power
 * LED shows. The separate LED filter is fred_settings.led_filter.
 */
typedef enum fred_amiga_model {
	FRED_AMIGA_A500 = 0, /* 6 dB/octave at about 4.9 kHz: default */
	FRED_AMIGA_A1200,    /* 6 dB/octave at about 29 kHz: close to flat */
	FRED_AMIGA_NONE      /* no fixed filter */
} fred_amiga_model;

/* The "LED" filter (12 dB/octave at about 3.3 kHz). The songs don't switch it. */
typedef enum fred_led_filter {
	FRED_LED_OFF = 0, /* default */
	FRED_LED_ON
} fred_led_filter;

typedef struct fred_settings {
	int sample_rate;                 /* output rate in Hz, 8000-192000 (default 44100) */
	int stereo_separation;           /* 0 = mono, 100 = hard Amiga panning (default 100) */
	fred_interpolation interpolation; /* default FRED_INTERPOLATION_NONE */
	int volume_ramping;              /* anti-click ramp in microseconds, 0 = off (default 2000) */
	int loop_count;                  /* extra times to play a looped song: 0 = play once (default), -1 = forever */
	float gain;                      /* output gain, 1.0 = default */
	fred_amiga_model amiga_model;     /* the fixed output filter, default FRED_AMIGA_A500 */
	fred_led_filter led_filter;       /* default FRED_LED_OFF */
	float fade_seconds;              /* after its loops, a looped song plays on, fading out over this
	                                    many seconds. 0 = stop at the loop point (default) */
} fred_settings;

/* Fills settings with the defaults. */
FRED_API void fred_default_settings(fred_settings *settings);

/*
 * Opens a module. The data is copied, so the caller may free its buffer afterwards. settings may
 * be NULL for the defaults, and error may be NULL. Subsong 0 is selected.
 */
FRED_API fred_module *fred_open(const void *data, size_t size, const fred_settings *settings, fred_error *error);

/*
 * Returns 1 if the data looks like a file FredReplay plays. A rip holds its tables after the
 * replayer's program, so this needs the whole file.
 */
FRED_API int fred_probe(const void *data, size_t size);

FRED_API void fred_close(fred_module *module);

/* --- song information --- */

/* The kind of file: "Fred Editor". */
FRED_API const char *fred_format(const fred_module *module);

/*
 * Text in the file, "" if none: the replayer's credit (in two of the builds) and messages left in unused
 * instrument space, lines separated by "\n". Rips hold no song title or instrument names.
 */
FRED_API const char *fred_message(const fred_module *module);

/* Number of subsongs: the file's songs, in their order. Songs that can't play or play nothing are left out. */
FRED_API int fred_subsong_count(const fred_module *module);

typedef struct fred_subsong_info {
	int number;         /* the song's number in the file's own table, from 0 */
	double duration;    /* one play-through in seconds, -1 if no end was found */
	double loop_start;  /* where the song continues from at the end of a play-through, in seconds; -1 if it doesn't */
	double loop_length; /* seconds from loop_start to the end of the play-through, 0 if it doesn't loop */
	int looped;         /* 1 if the song loops. Other songs stop at the end of a play-through,
	                       whatever loop_count and fade_seconds say */
} fred_subsong_info;

/* Fills info for a subsong. Returns 0 on success. */
FRED_API int fred_get_subsong_info(const fred_module *module, int index, fred_subsong_info *info);

/* The subsong to play when only one will do: the longest. */
FRED_API int fred_default_subsong(const fred_module *module);

/*
 * Playing length of a subsong in seconds with the current settings: one play-through, plus
 * loop_count extra loops and fade_seconds if it's a looped song. -1 if no end was found.
 */
FRED_API double fred_subsong_duration(const fred_module *module, int index);

/* --- playback --- */

/* Selects and restarts a subsong. Returns 0 on success. */
FRED_API int fred_select_subsong(fred_module *module, int index);

/*
 * Renders up to 'frames' stereo frames (interleaved left, right). Returns the number rendered,
 * which is less than 'frames' only at the end of the song (0 once it has ended).
 */
FRED_API size_t fred_render_s16(fred_module *module, int16_t *buffer, size_t frames);
FRED_API size_t fred_render_float(fred_module *module, float *buffer, size_t frames);

/*
 * Seeks by time played since the start of the subsong, in seconds. Returns the new position. It
 * plays from the start without rendering audio, so the sound is exact.
 */
FRED_API double fred_seek(fred_module *module, double seconds);

/* Time played since the start of the subsong, in seconds: it keeps rising through loops. */
FRED_API double fred_position(const fred_module *module);

/*
 * Changes settings on an open module. sample_rate takes effect from the next fred_select_subsong;
 * the others take effect at once.
 */
FRED_API int fred_set_settings(fred_module *module, const fred_settings *settings);

/* Chooses which voices are heard, bit n for Paula channel n (0xF = all, the default). */
FRED_API int fred_set_voice_mask(fred_module *module, unsigned mask);

#ifdef __cplusplus
}
#endif

#endif
