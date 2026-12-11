// FredReplay: the C API.
#define FRED_BUILDING
#include "fredreplay.h"

#include <algorithm>
#include <new>
#include <vector>

#include "fred.h"
#include "paula.h"
#include "playback.h"

namespace {

const double kMaxSeconds = 30 * 60;

struct Subsong {
	int number = 0;
	double tick_seconds = 0;
	int ticks = -1;      // one play-through
	int loop_tick = -1;  // where it continues from
	bool looped = false;
	bool audible = false;
};

// Plays a song without sound to find its length: it ends where it stops by itself, or loops where
// every voice starts the track entry its track loops to together again (if they never do, at the
// first track's return to its loop point).
Subsong analyse(fred::Replayer &r, int number) {
	Subsong s;
	s.number = number;
	if (!r.start(number))
		return s;
	s.tick_seconds = r.tick_seconds();
	const int max_ticks = int(kMaxSeconds / s.tick_seconds);
	std::vector<fred::Write> out;
	for (int t = 0; t < max_ticks; t++) {
		out.clear();
		r.tick(out);
		for (const fred::Write &w : out)
			if (w.reg == fred::Reg::VOL && w.value)
				s.audible = true;
		if (!r.running()) {
			s.ticks = t;
			break;
		}
		if (r.end_tick() >= 0) {  // a song left unfinished in the editor: it ends where its entries do
			s.ticks = r.end_tick();
			break;
		}
		if (r.restart_tick() >= 0) {
			s.looped = true;
			s.ticks = r.restart_tick();
			s.loop_tick = r.loop_tick();
			break;
		}
	}
	if (s.ticks < 0 && r.running() && r.first_return_tick() > 0) {
		s.looped = true;
		s.ticks = r.first_return_tick();
		s.loop_tick = r.loop_tick() >= 0 && r.loop_tick() < s.ticks ? r.loop_tick() : 0;
	}
	return s;
}

}  // namespace

struct fred_module {
	fred::Module song;
	fred::Replayer *replayer = nullptr;
	amiga::Paula paula;
	fred_settings settings;
	std::vector<Subsong> subsongs;
	int current = 0;

	std::vector<fred::Write> writes;
	long long ticks_done = 0;  // ticks played since the start of the subsong
	double frames_per_tick = 0;
	amiga::Playback playback;

	~fred_module() { delete replayer; }

	fred::Replayer *engine() const { return new fred::Replayer(song); }
	int songs() const { return song.songs(); }
};

extern "C" {

const char *fred_version(void) { return AMIGA_REPLAYERS_VERSION; }

const char *fred_error_string(fred_error error) {
	switch (error) {
	case FRED_OK:
		return "no error";
	case FRED_ERROR_ARGUMENT:
		return "invalid argument";
	case FRED_ERROR_FORMAT:
		return "not a Fred Editor file";
	case FRED_ERROR_MEMORY:
		return "out of memory";
	}
	return "unknown error";
}

void fred_default_settings(fred_settings *s) {
	if (!s)
		return;
	s->sample_rate = 44100;
	s->stereo_separation = 100;
	s->interpolation = FRED_INTERPOLATION_NONE;
	s->volume_ramping = 2000;
	s->loop_count = 0;
	s->gain = 1.0f;
	s->amiga_model = FRED_AMIGA_A500;
	s->led_filter = FRED_LED_OFF;
	s->fade_seconds = 0;
}

static double play_seconds(const fred_module *m, const Subsong &s) {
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

int fred_select_subsong(fred_module *m, int index) {
	if (!m || index < 0 || index >= int(m->subsongs.size()))
		return -1;
	m->current = index;
	const Subsong &s = m->subsongs[size_t(index)];
	m->replayer->start(s.number);
	m->paula.reset();
	m->paula.set_memory(&m->replayer->memory());
	amiga::set_output(m->paula, m->settings);
	m->paula.set_led(m->settings.led_filter == FRED_LED_ON);
	m->ticks_done = 0;
	m->frames_per_tick = s.tick_seconds * m->settings.sample_rate;
	m->playback.start(m->settings.sample_rate, play_seconds(m, s), s.looped ? m->settings.fade_seconds : 0);
	return 0;
}

fred_module *fred_open(const void *data, size_t size, const fred_settings *settings, fred_error *error) {
	fred_error dummy;
	fred_error &err = error ? *error : dummy;
	if (!data) {
		err = FRED_ERROR_ARGUMENT;
		return nullptr;
	}
	fred_module *m = new (std::nothrow) fred_module();
	if (!m) {
		err = FRED_ERROR_MEMORY;
		return nullptr;
	}
	if (settings) {
		if (!amiga::valid_settings(settings)) {
			delete m;
			err = FRED_ERROR_ARGUMENT;
			return nullptr;
		}
		m->settings = *settings;
	} else {
		fred_default_settings(&m->settings);
	}
	try {
		const uint8_t *bytes = static_cast<const uint8_t *>(data);
		if (!m->song.load(bytes, size)) {
			delete m;
			err = FRED_ERROR_FORMAT;
			return nullptr;
		}
		for (int n = 0; n < m->songs(); n++) {
			fred::Replayer *r = m->engine();
			const Subsong s = analyse(*r, n);
			delete r;
			if (s.audible)
				m->subsongs.push_back(s);
		}
		if (m->subsongs.empty()) {
			delete m;
			err = FRED_ERROR_FORMAT;
			return nullptr;
		}
		m->replayer = m->engine();
	} catch (const std::bad_alloc &) {
		delete m;
		err = FRED_ERROR_MEMORY;
		return nullptr;
	}
	fred_select_subsong(m, 0);
	err = FRED_OK;
	return m;
}

int fred_probe(const void *data, size_t size) {
	try {
		const uint8_t *bytes = static_cast<const uint8_t *>(data);
		return fred::Module::probe(bytes, size) ? 1 : 0;
	} catch (const std::bad_alloc &) {
		return 0;
	}
}

void fred_close(fred_module *m) { delete m; }

const char *fred_format(const fred_module *m) { return m ? "Fred Editor" : ""; }

const char *fred_message(const fred_module *m) { return m ? m->song.message().c_str() : ""; }

int fred_subsong_count(const fred_module *m) { return m ? int(m->subsongs.size()) : 0; }

int fred_get_subsong_info(const fred_module *m, int index, fred_subsong_info *info) {
	if (!m || !info || index < 0 || index >= int(m->subsongs.size()))
		return -1;
	const Subsong &s = m->subsongs[size_t(index)];
	info->number = s.number;
	info->duration = s.ticks < 0 ? -1 : s.ticks * s.tick_seconds;
	info->loop_start = s.ticks < 0 || !s.looped ? -1 : s.loop_tick * s.tick_seconds;
	info->loop_length = s.ticks < 0 || !s.looped ? 0 : (s.ticks - s.loop_tick) * s.tick_seconds;
	info->looped = s.looped ? 1 : 0;
	return 0;
}

int fred_default_subsong(const fred_module *m) {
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

double fred_subsong_duration(const fred_module *m, int index) {
	if (!m || index < 0 || index >= int(m->subsongs.size()))
		return -1;
	return play_seconds(m, m->subsongs[size_t(index)]);
}

static void run_tick(fred_module *m) {
	m->writes.clear();
	m->replayer->tick(m->writes);
	for (const fred::Write &w : m->writes) {
		amiga::Channel &c = m->paula.channel(w.channel);
		switch (w.reg) {
		case fred::Reg::LC:
			c.lc = w.value;
			break;
		case fred::Reg::LEN:
			c.len = uint16_t(w.value);
			break;
		case fred::Reg::PER:
			c.per = uint16_t(w.value);
			break;
		case fred::Reg::VOL:
			c.vol = int(w.value & 0x7F);
			break;
		case fred::Reg::DMA_ON:
			m->paula.dma_on(w.channel);
			break;
		case fred::Reg::DMA_OFF:
			m->paula.dma_off(w.channel);
			break;
		}
	}
	m->ticks_done++;
}

size_t fred_render_float(fred_module *m, float *buffer, size_t frames) {
	if (!m || !buffer)
		return 0;
	return m->playback.render(m->paula, buffer, frames, [m] {
		run_tick(m);
		return m->frames_per_tick;
	});
}

size_t fred_render_s16(fred_module *m, int16_t *buffer, size_t frames) {
	if (!m || !buffer)
		return 0;
	return m->playback.render_s16(buffer, frames, [m](float *out, size_t n) { return fred_render_float(m, out, n); });
}

double fred_seek(fred_module *m, double seconds) {
	if (!m)
		return 0;
	fred_select_subsong(m, m->current);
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

double fred_position(const fred_module *m) { return m ? double(m->playback.frames()) / m->settings.sample_rate : 0; }

int fred_set_settings(fred_module *m, const fred_settings *settings) {
	if (!m || !settings || !amiga::valid_settings(settings))
		return -1;
	const int rate = m->settings.sample_rate;
	m->settings = *settings;
	m->settings.sample_rate = rate;
	amiga::set_output(m->paula, m->settings);
	m->paula.set_led(m->settings.led_filter == FRED_LED_ON);
	return 0;
}

int fred_set_voice_mask(fred_module *m, unsigned mask) {
	if (!m)
		return -1;
	m->paula.set_voice_mask(mask);
	return 0;
}

}  // extern "C"
