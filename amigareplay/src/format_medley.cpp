// Medley modules and Future Player files (Medley's compiled form), played by MedleyReplay.
#include <cstdlib>

#include "format.h"
#include "medleyreplay.h"

namespace amigareplay {

namespace {

const Option kSeed = {"medley.seed", "0-65535", "0"};

class MedleyPlayer : public Player {
public:
	MedleyPlayer(medley_module *m, unsigned seed) : m_(m), seed_(seed) {
		for (int i = 0; i < medley_subsong_count(m_); i++)
			names_.push_back(utf8(medley_subsong_name(m_, i)));
	}
	~MedleyPlayer() override { medley_close(m_); }

	std::string option(const std::string &name) const override {
		return name == kSeed.name ? std::to_string(seed_) : "";
	}
	std::string metadata(const std::string &name) const override {
		if (name == "type")
			return medley_format(m_);  // "Medley" or "Future Player"
		if (name == "title")
			return utf8(medley_title(m_));
		if (name == "artist")
			return utf8(medley_artist(m_));
		if (name == "message")
			return utf8(medley_message(m_));
		return "";
	}
	std::vector<std::string> samples() const override {
		std::vector<std::string> names;
		for (int i = 1; i <= medley_sample_count(m_); i++)
			names.push_back(utf8(medley_sample_name(m_, i)));
		return names;
	}
	std::vector<std::string> instruments() const override {
		std::vector<std::string> names;
		for (int i = 1; i <= medley_instrument_count(m_); i++)
			names.push_back(utf8(medley_instrument_name(m_, i)));
		return names;
	}

	int subsongs() const override { return medley_subsong_count(m_); }
	int default_subsong() override { return medley_default_subsong(m_); }
	bool subsong_info(int index, amigareplay_subsong_info &info) override {
		medley_subsong_info i;
		if (medley_get_subsong_info(m_, index, &i))
			return false;
		info.id = index;
		info.number = i.number;
		info.duration = i.duration;
		info.loop_start = i.loop_start;
		info.loop_length = i.loop_length;
		info.looped = i.looped;
		info.audible = 1;  // silent ones are left out
		info.repeat_of = -1;
		info.name = names_[size_t(index)].c_str();
		return true;
	}
	double duration(int index) override { return medley_subsong_duration(m_, index); }
	bool select(int index) override { return !medley_select_subsong(m_, index); }

	size_t render(float *buffer, size_t frames) override { return medley_render_float(m_, buffer, frames); }
	size_t render(int16_t *buffer, size_t frames) override { return medley_render_s16(m_, buffer, frames); }
	double seek(double seconds) override { return medley_seek(m_, seconds); }
	double position() const override { return medley_position(m_); }
	bool set_settings(const amigareplay_settings &settings) override {
		medley_settings s;
		copy(settings, s, seed_);
		return !medley_set_settings(m_, &s);
	}
	void set_voice_mask(unsigned mask) override { medley_set_voice_mask(m_, mask); }

	static void copy(const amigareplay_settings &from, medley_settings &to, unsigned seed) {
		medley_default_settings(&to);
		copy_settings(from, to);
		to.led_filter = from.led_filter == AMIGAREPLAY_LED_ON ? MEDLEY_LED_ON : MEDLEY_LED_OFF;  // songs don't switch it
		to.seed = seed;
	}

private:
	medley_module *m_;
	unsigned seed_;
	std::vector<std::string> names_;  // the subsongs' names, as UTF-8
};

amigareplay_probe_result probe(const amigareplay_file &file) {
	return medley_probe(file.data, file.size) ? AMIGAREPLAY_PROBE_YES : AMIGAREPLAY_PROBE_NO;
}

std::vector<Companion> companions(const amigareplay_file &) { return {}; }

std::vector<std::string> main_files(const std::string &) { return {}; }

std::unique_ptr<Player> open(const std::vector<amigareplay_file> &files, const amigareplay_settings &settings,
                             const Options &options, amigareplay_error &error) {
	const unsigned seed = unsigned(std::atoi(options.get(kSeed).c_str()));
	medley_settings s;
	MedleyPlayer::copy(settings, s, seed);
	medley_error e = MEDLEY_OK;
	medley_module *m = medley_open(files[0].data, files[0].size, &s, &e);
	if (!m) {
		error = e == MEDLEY_ERROR_MEMORY ? AMIGAREPLAY_ERROR_MEMORY : AMIGAREPLAY_ERROR_FORMAT;
		return nullptr;
	}
	return std::make_unique<MedleyPlayer>(m, seed);
}

}  // namespace

const Format &format_medley() {
	static const Format format = {"medley", {kSeed}, probe, companions, main_files, open};
	return format;
}

}  // namespace amigareplay
