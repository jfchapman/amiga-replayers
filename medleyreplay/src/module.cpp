// MedleyReplay: loading a Medley module (docs/Medley-format.md).
#include "module.h"

#include <cstring>

namespace medley {

namespace {
const size_t kHunkHeader = 40;  // HUNK_UNIT header of Paul's 1998 files
}

std::string Module::name(uint32_t at) const {
	std::string s;
	for (uint32_t i = 0; i < 16 && at + i < data_.size() && data_[at + i]; i++)
		s += char(data_[at + i]);
	while (!s.empty() && s.back() == ' ')  // the editor pads some ("Unnamed ")
		s.pop_back();
	return s;
}

// A table: a word N just before 'at', then N + 1 self-relative longwords (entry 0 unused).
bool Module::table(uint32_t at, std::vector<uint32_t> &out) const {
	if (at < 2 || at > data_.size())
		return false;
	const uint32_t n = u16(at - 2);
	if (at + 4 * (n + 1) > data_.size())
		return false;
	out.assign(n + 1, 0);
	for (uint32_t i = 1; i <= n; i++) {
		const uint32_t e = at + 4 * i, v = u32(e);
		if (v) {
			if (e + v + 16 > data_.size())
				return false;
			out[i] = e + v;
		}
	}
	return true;
}

bool Module::load(const uint8_t *p, size_t size) {
	size_t start = 0;
	if (size >= 4 && !std::memcmp(p, "MSOB", 4))
		start = 0;
	else if (size >= kHunkHeader + 4 && !std::memcmp(p + kHunkHeader, "MSOB", 4))
		start = kHunkHeader;
	else
		return false;
	data_.assign(p + start, p + size);

	std::vector<uint32_t> t[4];
	for (int i = 0; i < 4; i++)
		if (!table(4 + 4 * i + u32(4 + 4 * i), t[i]))
			return false;

	songs_.assign(t[0].size(), Song());
	for (size_t i = 1; i < t[0].size(); i++) {
		const uint32_t o = t[0][i];
		if (!o || o + 50 > data_.size())
			continue;
		Song &s = songs_[i];
		s.name = name(o);
		for (int v = 0; v < 4; v++) {
			s.track[v] = u8(o + 16 + v);
			s.wait_min[v] = u8(o + 38 + v);
			s.wait_range[v] = u8(o + 42 + v);
			s.volume[v] = u8(o + 46 + v);
			s.voice_instrument[v] = u8(o + 26 + v);
		}
		s.tempo = u8(o + 24);
		s.instrument = u8(o + 30);
		s.transpose = int8_t(u8(o + 31));
		s.slow = u8(o + 32);
		s.loop = u8(o + 33) != 0;
		s.detune = u8(o + 34);
		s.detune_ticks = u8(o + 35);
		s.master = u8(o + 36);
	}

	track_table_ = 8 + u32(8);
	tracks_.assign(t[1].size(), 0);
	track_names_.assign(t[1].size(), std::string());
	for (size_t i = 1; i < t[1].size(); i++)
		if (t[1][i]) {
			tracks_[i] = t[1][i] + 16;
			track_names_[i] = name(t[1][i]);
		}

	instruments_.assign(t[2].size(), Instrument());
	for (size_t i = 1; i < t[2].size(); i++) {
		const uint32_t o = t[2][i];
		if (!o || o + 122 > data_.size())
			continue;
		Instrument &in = instruments_[i];
		const uint32_t b = o + 16;
		in.present = true;
		in.name = name(o);
		in.type = u8(b) > 3 ? 3 : u8(b);  // types 4-255 play as type 3
		in.window = u8(b + 1);
		in.offset = u8(b + 2);
		in.transpose = int8_t(u8(b + 3));
		for (int k = 0; k < 8; k++)
			in.wave[k] = u8(b + 4 + k);
		in.steps = u8(b + 12);
		for (int k = 0; k < 5; k++) {
			const uint32_t g = b + 16 + 18 * k;
			Block &bl = in.block[k];
			bl.target = u8(g);
			bl.square = u8(g + 1);
			bl.hold = u8(g + 2);
			bl.once = u8(g + 3);
			bl.invert = u8(g + 5);
			bl.delay = u8(g + 6);
			bl.start = u8(g + 7);
			for (int w = 0; w < 5; w++)
				bl.w[w] = u16(g + 8 + 2 * w);
		}
	}

	waves_.assign(t[3].size(), Wave());
	for (size_t i = 1; i < t[3].size(); i++) {
		const uint32_t o = t[3][i];
		if (!o || o + 24 > data_.size())
			continue;
		Wave &w = waves_[i];
		w.present = true;
		w.name = name(o);
		w.data = o + 24;
		w.length = w.header_length = u16(o + 16);
		w.size_class = u8(o + 20);
		if (w.data + w.length > data_.size())
			w.length = uint16_t(data_.size() - w.data);
	}
	return songs_.size() > 1;
}

}  // namespace medley
