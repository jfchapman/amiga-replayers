// MedleyReplay: the C API.
#define MEDLEY_BUILDING
#include "medleyreplay.h"

#include <algorithm>
#include <cstring>
#include <new>
#include <numeric>
#include <vector>

#include "fp.h"
#include "module.h"
#include "paula.h"
#include "playback.h"
#include "replayer.h"

namespace {

const double kMaxSeconds = 30 * 60;
// Voices of different lengths make a play-through as long as their lengths' least common multiple,
// unless that's longer than this; then it's the longest voice.
const double kMaxCommonSeconds = 10 * 60;

struct Subsong {
	int number = 0;
	double tick_seconds = 0;
	int ticks = -1;      // one play-through
	int loop_tick = -1;  // where it continues from
	bool looped = false;
	bool audible = false;
	bool random = false;
};

// Plays a song without sound to find its length. Each voice plays its track on its own: in a
// looping song (and in a voice with random waits) it starts its track again at the end, else it
// stops there and holds its last sound; a for-ever repeat in its track also makes it loop. A song
// ends when every voice has stopped; it loops once every voice still playing has come round.
Subsong analyse(medley::Engine &r, int number, unsigned seed) {
	Subsong s;
	s.number = number;
	if (!r.start(number, uint16_t(seed)))
		return s;
	s.tick_seconds = r.tick_seconds();
	const int max_ticks = int(kMaxSeconds / s.tick_seconds);
	std::vector<medley::Write> out;
	for (int t = 0; t < max_ticks; t++) {
		out.clear();
		r.tick(out);
		for (const medley::Write &w : out)
			if (w.reg == medley::Reg::VOL && w.value)
				s.audible = true;
		if (!r.running()) {
			s.ticks = t;
			break;
		}
		// Done once every voice has come round (or stopped): the song repeats from where the last
		// voice's cycle started.
		bool all = true;
		for (int v = 0; v < 4; v++)
			all &= !r.running_voice(v) || r.cycle_start(v) >= 0;
		if (!all)
			continue;
		s.looped = true;
		s.random = r.draws() != 0;
		int from = 0, longest = 0;
		long long common = 1;
		for (int v = 0; v < 4; v++)
			if (r.running_voice(v)) {
				from = std::max(from, r.cycle_start(v));
				longest = std::max(longest, r.cycle_length(v));
				common = std::min<long long>(std::lcm(common, (long long)r.cycle_length(v)), max_ticks + 1LL);
			}
		const int length = !s.random && common * s.tick_seconds <= kMaxCommonSeconds ? int(common) : longest;
		s.loop_tick = from;
		s.ticks = from + length;
		break;
	}
	s.random = s.random || r.draws() != 0;
	return s;
}

bool valid(const medley_settings *s) { return amiga::valid_settings(s) && s->seed <= 0xFFFF; }

}  // namespace

struct medley_module {
	medley::Module song;      // a Medley module
	medley::FPModule fpsong;  // or a Future Player file
	bool fp = false;
	medley::Engine *replayer = nullptr;
	amiga::Paula paula;
	medley_settings settings;
	std::vector<Subsong> subsongs;
	int current = 0;

	std::vector<medley::Write> writes;
	long long ticks_done = 0;  // ticks played since the start of the subsong
	double frames_per_tick = 0;
	amiga::Playback playback;

	~medley_module() { delete replayer; }
};

extern "C" {

const char *medley_version(void) { return AMIGA_REPLAYERS_VERSION; }

const char *medley_error_string(medley_error error) {
	switch (error) {
	case MEDLEY_OK:
		return "no error";
	case MEDLEY_ERROR_ARGUMENT:
		return "invalid argument";
	case MEDLEY_ERROR_FORMAT:
		return "not a Medley module";
	case MEDLEY_ERROR_MEMORY:
		return "out of memory";
	}
	return "unknown error";
}

void medley_default_settings(medley_settings *s) {
	if (!s)
		return;
	s->sample_rate = 44100;
	s->stereo_separation = 100;
	s->interpolation = MEDLEY_INTERPOLATION_NONE;
	s->volume_ramping = 2000;
	s->loop_count = 0;
	s->gain = 1.0f;
	s->amiga_model = MEDLEY_AMIGA_A500;
	s->led_filter = MEDLEY_LED_OFF;
	s->fade_seconds = 0;
	s->seed = 0;
}

static double play_seconds(const medley_module *m, const Subsong &s) {
	if (s.ticks < 0)
		return -1;
	double t = s.ticks * s.tick_seconds;
	if (s.looped) {
		if (m->settings.loop_count < 0)
			return -1;
		t += m->settings.loop_count * (s.ticks - s.loop_tick) * s.tick_seconds + m->settings.fade_seconds;
	}
	return t;
}

int medley_select_subsong(medley_module *m, int index) {
	if (!m || index < 0 || index >= int(m->subsongs.size()))
		return -1;
	m->current = index;
	const Subsong &s = m->subsongs[size_t(index)];
	m->replayer->start(s.number, uint16_t(m->settings.seed));
	m->paula.reset();
	m->paula.set_memory(&m->replayer->memory());
	amiga::set_output(m->paula, m->settings);
	m->paula.set_led(m->settings.led_filter == MEDLEY_LED_ON);
	m->ticks_done = 0;
	m->frames_per_tick = s.tick_seconds * m->settings.sample_rate;
	m->playback.start(m->settings.sample_rate, play_seconds(m, s), s.looped ? m->settings.fade_seconds : 0);
	return 0;
}

medley_module *medley_open(const void *data, size_t size, const medley_settings *settings, medley_error *error) {
	medley_error dummy;
	medley_error &err = error ? *error : dummy;
	if (!data) {
		err = MEDLEY_ERROR_ARGUMENT;
		return nullptr;
	}
	medley_module *m = new (std::nothrow) medley_module();
	if (!m) {
		err = MEDLEY_ERROR_MEMORY;
		return nullptr;
	}
	if (settings) {
		if (!valid(settings)) {
			delete m;
			err = MEDLEY_ERROR_ARGUMENT;
			return nullptr;
		}
		m->settings = *settings;
	} else {
		medley_default_settings(&m->settings);
	}
	try {
		const uint8_t *bytes = static_cast<const uint8_t *>(data);
		m->fp = medley::FPModule::probe(bytes, size);
		if (m->fp ? !m->fpsong.load(bytes, size) : !m->song.load(bytes, size)) {
			delete m;
			err = MEDLEY_ERROR_FORMAT;
			return nullptr;
		}
		const size_t songs = m->fp ? m->fpsong.songs().size() + 1 : m->song.songs().size();
		for (size_t n = 1; n < songs; n++) {
			Subsong s;
			if (m->fp) {
				medley::FPReplayer r(m->fpsong);
				s = analyse(r, int(n), m->settings.seed);
			} else {
				medley::Replayer r(m->song);
				s = analyse(r, int(n), m->settings.seed);
			}
			if (s.audible)
				m->subsongs.push_back(s);
		}
		if (m->subsongs.empty()) {
			delete m;
			err = MEDLEY_ERROR_FORMAT;
			return nullptr;
		}
		if (m->fp)
			m->replayer = new medley::FPReplayer(m->fpsong);
		else
			m->replayer = new medley::Replayer(m->song);
	} catch (const std::bad_alloc &) {
		delete m;
		err = MEDLEY_ERROR_MEMORY;
		return nullptr;
	}
	medley_select_subsong(m, 0);
	err = MEDLEY_OK;
	return m;
}

int medley_probe(const void *data, size_t size) {
	const uint8_t *p = static_cast<const uint8_t *>(data);
	if (!p)
		return 0;
	if (size >= 4 && !std::memcmp(p, "MSOB", 4))
		return 1;
	if (medley::FPModule::probe(p, size))
		return 1;
	// Paul van der Valk's own releases: a HUNK_UNIT header first.
	return size >= 44 && !std::memcmp(p, "\0\0\x03\xE7", 4) && !std::memcmp(p + 40, "MSOB", 4) ? 1 : 0;
}

void medley_close(medley_module *m) { delete m; }

const char *medley_format(const medley_module *m) {
	return !m ? "" : m->fp ? "Future Player" : "Medley";
}

const char *medley_title(const medley_module *m) { return m && m->fp ? m->fpsong.title().c_str() : ""; }

const char *medley_artist(const medley_module *m) { return m && m->fp ? m->fpsong.author().c_str() : ""; }

const char *medley_message(const medley_module *m) { return m && m->fp ? m->fpsong.message().c_str() : ""; }

int medley_instrument_count(const medley_module *m) {
	return m && !m->fp ? int(m->song.instruments().size()) - 1 : 0;
}

const char *medley_instrument_name(const medley_module *m, int instrument) {
	if (!m || instrument < 1 || instrument >= int(m->song.instruments().size()))
		return "";
	return m->song.instruments()[size_t(instrument)].name.c_str();
}

int medley_sample_count(const medley_module *m) { return m && !m->fp ? int(m->song.waves().size()) - 1 : 0; }

const char *medley_sample_name(const medley_module *m, int sample) {
	if (!m || sample < 1 || sample >= int(m->song.waves().size()))
		return "";
	const std::string &name = m->song.waves()[size_t(sample)].name;
	return name == "Unnamed" ? "" : name.c_str();
}

int medley_subsong_count(const medley_module *m) { return m ? int(m->subsongs.size()) : 0; }

const char *medley_subsong_name(const medley_module *m, int index) {
	if (!m || m->fp || index < 0 || index >= int(m->subsongs.size()))
		return "";
	return m->song.songs()[size_t(m->subsongs[size_t(index)].number)].name.c_str();
}

int medley_get_subsong_info(const medley_module *m, int index, medley_subsong_info *info) {
	if (!m || !info || index < 0 || index >= int(m->subsongs.size()))
		return -1;
	const Subsong &s = m->subsongs[size_t(index)];
	info->number = s.number;
	info->duration = s.ticks < 0 ? -1 : s.ticks * s.tick_seconds;
	info->loop_start = s.ticks < 0 || !s.looped ? -1 : s.loop_tick * s.tick_seconds;
	info->loop_length = s.ticks < 0 || !s.looped ? 0 : (s.ticks - s.loop_tick) * s.tick_seconds;
	info->looped = s.looped ? 1 : 0;
	info->random = s.random ? 1 : 0;
	return 0;
}

int medley_default_subsong(const medley_module *m) {
	if (!m)
		return 0;
	int best = 0;
	double longest = -2;
	for (size_t i = 0; i < m->subsongs.size(); i++) {
		const Subsong &s = m->subsongs[i];
		const double d = s.ticks < 0 ? kMaxSeconds : s.ticks * s.tick_seconds;
		if (d > longest) {
			longest = d;
			best = int(i);
		}
	}
	return best;
}

double medley_subsong_duration(const medley_module *m, int index) {
	if (!m || index < 0 || index >= int(m->subsongs.size()))
		return -1;
	return play_seconds(m, m->subsongs[size_t(index)]);
}

static void run_tick(medley_module *m) {
	m->writes.clear();
	m->replayer->tick(m->writes);
	for (const medley::Write &w : m->writes) {
		amiga::Channel &c = m->paula.channel(w.channel);
		switch (w.reg) {
		case medley::Reg::LC:
			c.lc = w.value;
			break;
		case medley::Reg::LEN:
			c.len = uint16_t(w.value);
			break;
		case medley::Reg::PER:
			c.per = uint16_t(w.value);
			break;
		case medley::Reg::VOL:
			c.vol = int(w.value & 0x7F);
			break;
		case medley::Reg::DMA_ON:
			m->paula.dma_on(w.channel);
			break;
		case medley::Reg::DMA_OFF:
			m->paula.dma_off(w.channel);
			break;
		}
	}
	m->ticks_done++;
}

size_t medley_render_float(medley_module *m, float *buffer, size_t frames) {
	if (!m || !buffer)
		return 0;
	return m->playback.render(m->paula, buffer, frames, [m] {
		run_tick(m);
		return m->frames_per_tick;
	});
}

size_t medley_render_s16(medley_module *m, int16_t *buffer, size_t frames) {
	if (!m || !buffer)
		return 0;
	return m->playback.render_s16(buffer, frames, [m](float *out, size_t n) { return medley_render_float(m, out, n); });
}

double medley_seek(medley_module *m, double seconds) {
	if (!m)
		return 0;
	medley_select_subsong(m, m->current);
	const double tick = m->subsongs[size_t(m->current)].tick_seconds;
	const long long target = (long long)(std::max(0.0, seconds) / tick);
	while (m->ticks_done < target) {
		if (m->playback.past_end(double(m->ticks_done + 1) * m->frames_per_tick))
			break;
		run_tick(m);
	}
	m->playback.skip_to((long long)(double(m->ticks_done) * m->frames_per_tick));
	return m->ticks_done * tick;
}

double medley_position(const medley_module *m) {
	return m ? double(m->playback.frames()) / m->settings.sample_rate : 0;
}

int medley_set_settings(medley_module *m, const medley_settings *settings) {
	if (!m || !settings || !valid(settings))
		return -1;
	const int rate = m->settings.sample_rate;
	m->settings = *settings;  // the seed is used from the next medley_select_subsong
	m->settings.sample_rate = rate;
	amiga::set_output(m->paula, m->settings);
	m->paula.set_led(m->settings.led_filter == MEDLEY_LED_ON);
	return 0;
}

int medley_set_voice_mask(medley_module *m, unsigned mask) {
	if (!m)
		return -1;
	m->paula.set_voice_mask(mask);
	return 0;
}

}  // extern "C"
