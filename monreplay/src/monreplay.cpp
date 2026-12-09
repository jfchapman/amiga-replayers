// MONreplay: the C API.
#define MON_BUILDING
#include "monreplay.h"

#include <algorithm>
#include <new>
#include <vector>

#include "jt.h"
#include "mon.h"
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
// every voice starts the pattern at its loop position together again (if they never do, at the first
// list's return to its loop position).
Subsong analyse(mon::Engine &r, int number) {
	Subsong s;
	s.number = number;
	if (!r.start(number))
		return s;
	s.tick_seconds = r.tick_seconds();
	const int max_ticks = int(kMaxSeconds / s.tick_seconds);
	std::vector<mon::Write> out;
	for (int t = 0; t < max_ticks; t++) {
		out.clear();
		r.tick(out);
		for (const mon::Write &w : out)
			if (w.reg == mon::Reg::VOL && w.value)
				s.audible = true;
		if (!r.running()) {
			s.ticks = t;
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

struct mon_module {
	mon::JTModule song;
	mon::MONModule mon_song;
	bool is_mon = false;  // a Maniacs of Noise (.mon) rip, else Jeroen Tel's (.jt)
	mon::Engine *replayer = nullptr;
	amiga::Paula paula;
	mon_settings settings;
	std::vector<Subsong> subsongs;
	int current = 0;

	std::vector<mon::Write> writes;
	long long ticks_done = 0;  // ticks played since the start of the subsong
	double frames_per_tick = 0;
	amiga::Playback playback;

	~mon_module() { delete replayer; }

	mon::Engine *engine() const {
		if (is_mon)
			return new mon::MONReplayer(mon_song);
		return new mon::JTReplayer(song);
	}
	int songs() const { return is_mon ? mon_song.songs() : song.songs(); }
};

extern "C" {

const char *mon_version(void) { return AMIGA_REPLAYERS_VERSION; }

const char *mon_error_string(mon_error error) {
	switch (error) {
	case MON_OK:
		return "no error";
	case MON_ERROR_ARGUMENT:
		return "invalid argument";
	case MON_ERROR_FORMAT:
		return "not a Jeroen Tel or Maniacs of Noise file";
	case MON_ERROR_MEMORY:
		return "out of memory";
	}
	return "unknown error";
}

void mon_default_settings(mon_settings *s) {
	if (!s)
		return;
	s->sample_rate = 44100;
	s->stereo_separation = 100;
	s->interpolation = MON_INTERPOLATION_NONE;
	s->volume_ramping = 2000;
	s->loop_count = 0;
	s->gain = 1.0f;
	s->amiga_model = MON_AMIGA_A500;
	s->led_filter = MON_LED_OFF;
	s->fade_seconds = 0;
}

static double play_seconds(const mon_module *m, const Subsong &s) {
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

int mon_select_subsong(mon_module *m, int index) {
	if (!m || index < 0 || index >= int(m->subsongs.size()))
		return -1;
	m->current = index;
	const Subsong &s = m->subsongs[size_t(index)];
	m->replayer->start(s.number);
	m->paula.reset();
	m->paula.set_memory(&m->replayer->memory());
	amiga::set_output(m->paula, m->settings);
	m->paula.set_led(m->settings.led_filter == MON_LED_ON);
	m->ticks_done = 0;
	m->frames_per_tick = s.tick_seconds * m->settings.sample_rate;
	m->playback.start(m->settings.sample_rate, play_seconds(m, s), s.looped ? m->settings.fade_seconds : 0);
	return 0;
}

mon_module *mon_open(const void *data, size_t size, const mon_settings *settings, mon_error *error) {
	mon_error dummy;
	mon_error &err = error ? *error : dummy;
	if (!data) {
		err = MON_ERROR_ARGUMENT;
		return nullptr;
	}
	mon_module *m = new (std::nothrow) mon_module();
	if (!m) {
		err = MON_ERROR_MEMORY;
		return nullptr;
	}
	if (settings) {
		if (!amiga::valid_settings(settings)) {
			delete m;
			err = MON_ERROR_ARGUMENT;
			return nullptr;
		}
		m->settings = *settings;
	} else {
		mon_default_settings(&m->settings);
	}
	try {
		const uint8_t *bytes = static_cast<const uint8_t *>(data);
		m->is_mon = m->mon_song.load(bytes, size);
		if (!m->is_mon && !m->song.load(bytes, size)) {
			delete m;
			err = MON_ERROR_FORMAT;
			return nullptr;
		}
		for (int n = 0; n < m->songs(); n++) {
			mon::Engine *r = m->engine();
			const Subsong s = analyse(*r, n);
			delete r;
			if (s.audible)
				m->subsongs.push_back(s);
		}
		if (m->subsongs.empty()) {
			delete m;
			err = MON_ERROR_FORMAT;
			return nullptr;
		}
		m->replayer = m->engine();
	} catch (const std::bad_alloc &) {
		delete m;
		err = MON_ERROR_MEMORY;
		return nullptr;
	}
	mon_select_subsong(m, 0);
	err = MON_OK;
	return m;
}

int mon_probe(const void *data, size_t size) {
	try {
		const uint8_t *bytes = static_cast<const uint8_t *>(data);
		return mon::MONModule::probe(bytes, size) || mon::JTModule::probe(bytes, size) ? 1 : 0;
	} catch (const std::bad_alloc &) {
		return 0;
	}
}

void mon_close(mon_module *m) { delete m; }

const char *mon_format(const mon_module *m) { return m ? (m->is_mon ? "Maniacs of Noise" : "Jeroen Tel") : ""; }

int mon_subsong_count(const mon_module *m) { return m ? int(m->subsongs.size()) : 0; }

int mon_get_subsong_info(const mon_module *m, int index, mon_subsong_info *info) {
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

int mon_default_subsong(const mon_module *m) {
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

double mon_subsong_duration(const mon_module *m, int index) {
	if (!m || index < 0 || index >= int(m->subsongs.size()))
		return -1;
	return play_seconds(m, m->subsongs[size_t(index)]);
}

static void run_tick(mon_module *m) {
	m->writes.clear();
	m->replayer->tick(m->writes);
	for (const mon::Write &w : m->writes) {
		amiga::Channel &c = m->paula.channel(w.channel);
		switch (w.reg) {
		case mon::Reg::LC:
			c.lc = w.value;
			break;
		case mon::Reg::LEN:
			c.len = uint16_t(w.value);
			break;
		case mon::Reg::PER:
			c.per = uint16_t(w.value);
			break;
		case mon::Reg::VOL:
			c.vol = int(w.value & 0x7F);
			break;
		case mon::Reg::DMA_ON:
			m->paula.dma_on(w.channel);
			break;
		case mon::Reg::DMA_OFF:
			m->paula.dma_off(w.channel);
			break;
		}
	}
	m->ticks_done++;
}

size_t mon_render_float(mon_module *m, float *buffer, size_t frames) {
	if (!m || !buffer)
		return 0;
	return m->playback.render(m->paula, buffer, frames, [m] {
		run_tick(m);
		return m->frames_per_tick;
	});
}

size_t mon_render_s16(mon_module *m, int16_t *buffer, size_t frames) {
	if (!m || !buffer)
		return 0;
	return m->playback.render_s16(buffer, frames, [m](float *out, size_t n) { return mon_render_float(m, out, n); });
}

double mon_seek(mon_module *m, double seconds) {
	if (!m)
		return 0;
	mon_select_subsong(m, m->current);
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

double mon_position(const mon_module *m) { return m ? double(m->playback.frames()) / m->settings.sample_rate : 0; }

int mon_set_settings(mon_module *m, const mon_settings *settings) {
	if (!m || !settings || !amiga::valid_settings(settings))
		return -1;
	const int rate = m->settings.sample_rate;
	m->settings = *settings;
	m->settings.sample_rate = rate;
	amiga::set_output(m->paula, m->settings);
	m->paula.set_led(m->settings.led_filter == MON_LED_ON);
	return 0;
}

int mon_set_voice_mask(mon_module *m, unsigned mask) {
	if (!m)
		return -1;
	m->paula.set_voice_mask(mask);
	return 0;
}

}  // extern "C"
