// Fred Editor songs (modland's FredMon rips), played by FredReplay.
#include "format.h"
#include "fredreplay.h"

namespace amigareplay {

namespace {

class FredPlayer : public Player {
public:
	explicit FredPlayer(fred_module *m) : m_(m) {}
	~FredPlayer() override { fred_close(m_); }

	std::string option(const std::string &) const override { return ""; }
	std::string metadata(const std::string &name) const override {
		if (name == "type")
			return fred_format(m_);  // "Fred Editor"
		if (name == "message")
			return fred_message(m_);  // ASCII
		return "";
	}

	int subsongs() const override { return fred_subsong_count(m_); }
	int default_subsong() override { return fred_default_subsong(m_); }
	bool subsong_info(int index, amigareplay_subsong_info &info) override {
		fred_subsong_info i;
		if (fred_get_subsong_info(m_, index, &i))
			return false;
		info.id = index;
		info.number = i.number;
		info.duration = i.duration;
		info.loop_start = i.loop_start;
		info.loop_length = i.loop_length;
		info.looped = i.looped;
		info.audible = 1;  // silent ones are left out
		info.repeat_of = -1;
		info.name = "";
		return true;
	}
	double duration(int index) override { return fred_subsong_duration(m_, index); }
	bool select(int index) override { return !fred_select_subsong(m_, index); }

	size_t render(float *buffer, size_t frames) override { return fred_render_float(m_, buffer, frames); }
	size_t render(int16_t *buffer, size_t frames) override { return fred_render_s16(m_, buffer, frames); }
	double seek(double seconds) override { return fred_seek(m_, seconds); }
	double position() const override { return fred_position(m_); }
	bool set_settings(const amigareplay_settings &settings) override {
		fred_settings s;
		copy(settings, s);
		return !fred_set_settings(m_, &s);
	}
	void set_voice_mask(unsigned mask) override { fred_set_voice_mask(m_, mask); }

	static void copy(const amigareplay_settings &from, fred_settings &to) {
		fred_default_settings(&to);
		copy_settings(from, to);
		to.led_filter = from.led_filter == AMIGAREPLAY_LED_ON ? FRED_LED_ON : FRED_LED_OFF;  // songs don't switch it
	}

private:
	fred_module *m_;
};

amigareplay_probe_result probe(const amigareplay_file &file) {
	return fred_probe(file.data, file.size) ? AMIGAREPLAY_PROBE_YES : AMIGAREPLAY_PROBE_NO;
}

std::vector<Companion> companions(const amigareplay_file &) { return {}; }

std::vector<std::string> main_files(const std::string &) { return {}; }

std::unique_ptr<Player> open(const std::vector<amigareplay_file> &files, const amigareplay_settings &settings,
                             const Options &, amigareplay_error &error) {
	fred_settings s;
	FredPlayer::copy(settings, s);
	fred_error e = FRED_OK;
	fred_module *m = fred_open(files[0].data, files[0].size, &s, &e);
	if (!m) {
		error = e == FRED_ERROR_MEMORY ? AMIGAREPLAY_ERROR_MEMORY : AMIGAREPLAY_ERROR_FORMAT;
		return nullptr;
	}
	return std::make_unique<FredPlayer>(m);
}

}  // namespace

const Format &format_fred() {
	static const Format format = {"fred", {}, probe, companions, main_files, open};
	return format;
}

}  // namespace amigareplay
