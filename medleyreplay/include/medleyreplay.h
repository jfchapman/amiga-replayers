/*
 * MedleyReplay: a renderer for Paul van der Valk's Medley music format (Amiga): the .mso modules of
 * the Medley Sound Editor, heard in Turbo Imploder 4.0 and elsewhere, and Future Player, its compiled
 * form (the .fp files of Turbo Imploder, Hybris and The Third Wave copier).
 *
 * Copyright (c) 2026 James Chapman. MIT licence: see LICENSE.
 *
 * A plain C API. Typical use:
 *
 *     medley_settings settings;
 *     medley_default_settings(&settings);
 *     settings.sample_rate = 48000;
 *
 *     medley_error error;
 *     medley_module *module = medley_open(data, size, &settings, &error);
 *     if (!module) { ... medley_error_string(error) ... }
 *
 *     int16_t buffer[2 * 1024];
 *     size_t frames;
 *     while ((frames = medley_render_s16(module, buffer, 1024)) > 0) {
 *         ... write 'frames' stereo frames ...
 *     }
 *     medley_close(module);
 *
 * Thread safety: a module may be used from one thread at a time. Different modules are independent.
 */
#ifndef MEDLEYREPLAY_H
#define MEDLEYREPLAY_H

#include <stddef.h>
#include <stdint.h>

#include "amiga_replayers_version.h"

#if defined(_WIN32) && defined(MEDLEY_SHARED)
#  if defined(MEDLEY_BUILDING)
#    define MEDLEY_API __declspec(dllexport)
#  else
#    define MEDLEY_API __declspec(dllimport)
#  endif
#elif defined(__GNUC__) && defined(MEDLEY_SHARED)
#  define MEDLEY_API __attribute__((visibility("default")))
#else
#  define MEDLEY_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define MEDLEY_VERSION_MAJOR AMIGA_REPLAYERS_VERSION_MAJOR
#define MEDLEY_VERSION_MINOR AMIGA_REPLAYERS_VERSION_MINOR
#define MEDLEY_VERSION_PATCH AMIGA_REPLAYERS_VERSION_PATCH

/* Returns the library version as "major.minor.patch". */
MEDLEY_API const char *medley_version(void);

typedef struct medley_module medley_module;

typedef enum medley_error {
	MEDLEY_OK = 0,
	MEDLEY_ERROR_ARGUMENT, /* a null pointer or an invalid setting */
	MEDLEY_ERROR_FORMAT,   /* not a Medley module, or damaged */
	MEDLEY_ERROR_MEMORY    /* out of memory */
} medley_error;

MEDLEY_API const char *medley_error_string(medley_error error);

typedef enum medley_interpolation {
	MEDLEY_INTERPOLATION_NONE = 0, /* nearest sample, like the Amiga (bright, with aliasing): default */
	MEDLEY_INTERPOLATION_LINEAR,
	MEDLEY_INTERPOLATION_CUBIC
} medley_interpolation;

/*
 * The fixed low-pass filter on the Amiga's audio output, always in the path whatever the power
 * LED shows. The separate LED filter is medley_settings.led_filter.
 */
typedef enum medley_amiga_model {
	MEDLEY_AMIGA_A500 = 0, /* 6 dB/octave at about 4.9 kHz: default */
	MEDLEY_AMIGA_A1200,    /* 6 dB/octave at about 29 kHz: close to flat */
	MEDLEY_AMIGA_NONE      /* no fixed filter */
} medley_amiga_model;

/* The "LED" filter (12 dB/octave at about 3.3 kHz). Medley songs don't switch it. */
typedef enum medley_led_filter {
	MEDLEY_LED_OFF = 0, /* default */
	MEDLEY_LED_ON
} medley_led_filter;

typedef struct medley_settings {
	int sample_rate;                    /* output rate in Hz, 8000-192000 (default 44100) */
	int stereo_separation;              /* 0 = mono, 100 = hard Amiga panning (default 100) */
	medley_interpolation interpolation; /* default MEDLEY_INTERPOLATION_NONE */
	int volume_ramping;                 /* anti-click ramp in microseconds, 0 = off (default 2000) */
	int loop_count;                     /* extra times to play a looped song: 0 = play once (default), -1 = forever */
	float gain;                         /* output gain, 1.0 = default */
	medley_amiga_model amiga_model;     /* the fixed output filter, default MEDLEY_AMIGA_A500 */
	medley_led_filter led_filter;       /* default MEDLEY_LED_OFF */
	float fade_seconds;                 /* after its loops, a looped song plays on, fading out over this
	                                       many seconds. 0 = stop at the loop point (default) */
	unsigned seed;                      /* where the random choices start (some songs, such as bird
	                                       and forest sounds, choose notes and waits at random). The
	                                       same seed plays the same each time. Default 0 */
} medley_settings;

/* Fills settings with the defaults. */
MEDLEY_API void medley_default_settings(medley_settings *settings);

/*
 * Opens a module. The data is copied, so the caller may free its buffer afterwards. settings may
 * be NULL for the defaults, and error may be NULL. Subsong 0 is selected.
 */
MEDLEY_API medley_module *medley_open(const void *data, size_t size, const medley_settings *settings, medley_error *error);

/* Returns 1 if the data looks like a Medley module or a Future Player file. Only the first 64 bytes are needed. */
MEDLEY_API int medley_probe(const void *data, size_t size);

MEDLEY_API void medley_close(medley_module *module);

/* --- song information --- */

/*
 * The kind of file: "Medley" (an .mso module) or "Future Player" (Medley's compiled form, in Wanted Team's
 * .fp rips of Turbo Imploder, Hybris and The Third Wave copier).
 */
MEDLEY_API const char *medley_format(const medley_module *module);

/* Future Player files: the title, author and text their header holds (ISO 8859-1); "" for Medley modules. */
MEDLEY_API const char *medley_title(const medley_module *module);
MEDLEY_API const char *medley_artist(const medley_module *module);
MEDLEY_API const char *medley_message(const medley_module *module);

/* Number of instruments, and the name of instrument 1 and up ("" for a number out of range). */
MEDLEY_API int medley_instrument_count(const medley_module *module);
MEDLEY_API const char *medley_instrument_name(const medley_module *module, int instrument);

/*
 * Number of waveforms, and the name of waveform 1 and up: a sample's name (Snaredrum), or "" for a synth waveform
 * the editor left as "Unnamed", or a number out of range.
 */
MEDLEY_API int medley_sample_count(const medley_module *module);
MEDLEY_API const char *medley_sample_name(const medley_module *module, int sample);

/* Number of subsongs: the module's songs, in their order. Songs that play nothing are left out. */
MEDLEY_API int medley_subsong_count(const medley_module *module);

/* A subsong's name as the editor stored it (up to 16 characters); "" for an index out of range. */
MEDLEY_API const char *medley_subsong_name(const medley_module *module, int index);

typedef struct medley_subsong_info {
	int number;         /* the song's number in the module's own table, from 1 */
	double duration;    /* one play-through in seconds, -1 if no end was found */
	double loop_start;  /* where the song continues from at the end of a play-through, in seconds; -1 if it doesn't */
	double loop_length; /* seconds from loop_start to the end of the play-through, 0 if it doesn't loop */
	int looped;         /* 1 if the song loops. Other songs stop at the end of a play-through,
	                       whatever loop_count and fade_seconds say */
	int random;         /* 1 if it makes random choices: what it plays depends on the seed */
} medley_subsong_info;

/* Fills info for a subsong. Returns 0 on success. */
MEDLEY_API int medley_get_subsong_info(const medley_module *module, int index, medley_subsong_info *info);

/* The subsong to play when only one will do: the longest. */
MEDLEY_API int medley_default_subsong(const medley_module *module);

/*
 * Playing length of a subsong in seconds with the current settings: one play-through, plus
 * loop_count extra loops and fade_seconds if it's a looped song. -1 if no end was found.
 */
MEDLEY_API double medley_subsong_duration(const medley_module *module, int index);

/* --- playback --- */

/* Selects and restarts a subsong. Returns 0 on success. */
MEDLEY_API int medley_select_subsong(medley_module *module, int index);

/*
 * Renders up to 'frames' stereo frames (interleaved left, right). Returns the number rendered,
 * which is less than 'frames' only at the end of the song (0 once it has ended).
 */
MEDLEY_API size_t medley_render_s16(medley_module *module, int16_t *buffer, size_t frames);
MEDLEY_API size_t medley_render_float(medley_module *module, float *buffer, size_t frames);

/*
 * Seeks by time played since the start of the subsong, in seconds. Returns the new position. It
 * plays from the start without rendering audio, so the sound is exact.
 */
MEDLEY_API double medley_seek(medley_module *module, double seconds);

/* Time played since the start of the subsong, in seconds: it keeps rising through loops. */
MEDLEY_API double medley_position(const medley_module *module);

/*
 * Changes settings on an open module. sample_rate and seed take effect from the next
 * medley_select_subsong; the others take effect at once.
 */
MEDLEY_API int medley_set_settings(medley_module *module, const medley_settings *settings);

/* Chooses which voices are heard, bit n for Paula channel n (0xF = all, the default). */
MEDLEY_API int medley_set_voice_mask(medley_module *module, unsigned mask);

#ifdef __cplusplus
}
#endif

#endif
