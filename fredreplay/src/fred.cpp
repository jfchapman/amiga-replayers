// FredReplay: the Fred Editor replayer. Written from what the original replayer does (traces of its
// Paula writes and synth buffers, songs made to test one thing), never from its code; the rules are
// in docs/Fred-format.md.
#include "fred.h"

#include <algorithm>
#include <cstring>
#include <set>

#include "paula.h"

namespace fred {

namespace {

// The start of the period table (72 words, 6 octaves), which every build has.
const uint8_t kPeriods[6] = {0x20, 0x00, 0x1E, 0x30, 0x1C, 0x80};
const int kHeaderGap = 0x90;    // from the period table to the header
const int kSongTable = 0x27A;   // from the header to the song table
const int kMaxRowBytes = 4096;  // a row (or a track's run of loop words) longer than this: a damaged file

// "No instrument" (a note or slide before any $83): the original reads its record from address 0,
// the 68000's exception vectors. Its multiplier is then the bus error vector's high word: $00FC on a
// Kickstart 1.3 Amiga.
const uint16_t kNoInstrumentMultiplier = 0x00FC;

int s8(int x) {
	x &= 0xFF;
	return x & 0x80 ? x - 0x100 : x;
}

int64_t find_periods(const uint8_t *d, size_t size) {
	if (size < sizeof kPeriods)
		return -1;
	const uint8_t *p = std::search(d, d + size, kPeriods, kPeriods + sizeof kPeriods);
	return p == d + size ? -1 : p - d;
}

// The fixed part every rip has: the jump table, the period table and a header and song table after it.
bool plausible(const uint8_t *d, size_t size, int64_t &periods) {
	if (!d || size < 0x400)
		return false;
	for (int i = 0; i < 16; i += 4)
		if (d[i] != 0x4E || d[i + 1] != 0xFA)
			return false;
	periods = find_periods(d, size);
	if (periods < 0)
		return false;
	const int64_t last = periods + 2 * 71;
	if (last + 2 > int64_t(size) || d[last] != 0x00 || d[last + 1] != 0x87)
		return false;
	const int64_t header = periods + kHeaderGap;
	if (header + kSongTable + 8 * (d[header + 1] + 1) > int64_t(size))
		return false;
	return d[header] == 0;
}

}  // namespace

bool Module::probe(const uint8_t *data, size_t size) {
	int64_t periods;
	return plausible(data, size, periods);
}

uint8_t Module::instrument(int i, int off) const {
	if (i < 0)
		return off == 8 ? uint8_t(kNoInstrumentMultiplier >> 8) : off == 9 ? uint8_t(kNoInstrumentMultiplier) : 0;
	return byte(instruments_ + 64 * int64_t(i) + off);
}

bool Module::pattern_ok(int64_t a) const {
	for (int i = 0; i < kMaxRowBytes; i++) {
		if (a < 0 || a >= int64_t(d_.size()))
			return false;
		const uint8_t b = d_[size_t(a)];
		if (b == 0x80)
			return true;
		a += b == 0x81 ? 4 : b == 0x82 || b == 0x83 ? 2 : 1;
	}
	return false;
}

bool Module::instrument_ok(int64_t base, int i) const {
	const int64_t a = base + 64 * int64_t(i);
	if (a < 0 || a > int64_t(d_.size()) - 64)
		return false;
	const uint32_t so = longword(a);
	const uint16_t len = word(a + 6), mul = word(a + 8);
	if (mul < 0x40 || mul > 0x800)
		return false;
	if (so == 0)
		return byte(a + 0x27) <= 2 && len >= 1 && len <= 0x20;
	return so < d_.size() + 0x100;  // (some rips are short: voodoo's last sample runs past the end)
}

// Where the header's offsets count from: 0 for almost every rip. One cut from a larger block (the
// Fuzzball title: 0x44 bytes before its jump table) counts from before its first byte. Found from the
// data: the first shift (0 first) under which every track entry is a pattern that ends and every
// instrument its patterns select looks like an instrument record.
int64_t Module::find_origin(int64_t ins, int64_t pat) const {
	std::set<uint16_t> entries;
	for (int s = 0; s < nsongs_; s++)
		for (int v = 0; v < 4; v++) {
			int64_t a = track(s, v);
			for (int i = 0; i < 512 && a + 2 <= int64_t(d_.size()); i++, a += 2) {
				const uint16_t w = word(a);
				if (w & 0x8000)
					break;
				entries.insert(w);
			}
		}
	for (int k = 0; k < 0x200; k += 2)
		for (int sign = -1; sign <= 1; sign += 2) {
			if (k == 0 && sign < 0)
				continue;
			const int64_t shift = sign * k;
			bool ok = true;
			for (uint16_t w : entries)
				if (!(ok = pattern_ok(pat + shift + w)))
					break;
			if (!ok)
				continue;
			std::set<int> used;
			for (uint16_t w : entries) {
				int64_t a = pat + shift + w;
				for (int i = 0; i < kMaxRowBytes && byte(a) != 0x80; i++) {
					const uint8_t b = byte(a);
					if (b == 0x83)
						used.insert(byte(a + 1));
					a += b == 0x81 ? 4 : b == 0x82 || b == 0x83 ? 2 : 1;
				}
			}
			for (int i : used)
				if (!(ok = instrument_ok(ins + shift, i)))
					break;
			if (ok && !used.empty())
				return shift;
		}
	return 0;
}

bool Module::load(const uint8_t *data, size_t size) {
	if (!plausible(data, size, periods_))
		return false;
	d_.assign(data, data + size);
	header_ = periods_ + kHeaderGap;
	table_ = header_ + kSongTable;
	nsongs_ = byte(header_ + 1) + 1;
	const int64_t ins = longword(header_ + 0xE), pat = longword(header_ + 0x12);
	origin_ = find_origin(ins, pat);
	instruments_ = ins + origin_;
	patterns_ = pat + origin_;
	// Build 0012 (the Fuzzball rips) scales its volumes by the word at $10.
	if (word(2) == 0x0012 && word(6) == 0x00A2)
		volume_scale_ = word(0x10);
	find_message();
	return true;
}

namespace {

// A line of text: two words of three letters or more, and mostly letters and spaces (sample data that happens to
// be printable isn't).
bool is_text(const std::string &line) {
	size_t letters = 0, words = 0, run = 0;
	for (char c : line) {
		const bool letter = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
		letters += letter || c == ' ';
		if (letter) {
			run++;
		} else {
			words += run >= 3;
			run = 0;
		}
	}
	words += run >= 3;
	return words >= 2 && line.find(' ') != std::string::npos && letters * 4 >= line.size() * 3;
}

std::string trim(const std::string &s) {
	const size_t a = s.find_first_not_of(' '), b = s.find_last_not_of(' ');
	return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

}  // namespace

void Module::find_message() {
	std::vector<std::string> lines;
	auto add = [&lines](int64_t from, int64_t to, const std::vector<uint8_t> &d) {
		// One run of printable text, split at its line feeds.
		std::string line;
		std::vector<std::string> found;
		bool any = false;
		for (int64_t i = from; i <= to; i++) {
			if (i == to || d[size_t(i)] == 0x0A) {
				line = trim(line);
				if (!line.empty())
					found.push_back(line);
				any |= is_text(line);
				line.clear();
			} else {
				line += char(d[size_t(i)]);
			}
		}
		if (any)
			for (const std::string &l : found)
				if (std::find(lines.begin(), lines.end(), l) == lines.end())
					lines.push_back(l);
	};
	// Where the samples the songs play are: text there would be sound.
	std::vector<std::pair<int64_t, int64_t>> samples;
	for (int i : used_instruments(patterns_)) {
		const int64_t a = instruments_ + 64 * int64_t(i);
		if (const uint32_t so = longword(a))
			samples.push_back({so + origin_, so + origin_ + 2 * int64_t(word(a + 6))});
	}
	const int64_t size = int64_t(d_.size());
	for (int64_t i = 0x10; i < size;) {
		if (!((d_[size_t(i)] >= 0x20 && d_[size_t(i)] < 0x7F) || d_[size_t(i)] == 0x0A)) {
			i++;
			continue;
		}
		int64_t j = i;
		while (j < size && ((d_[size_t(j)] >= 0x20 && d_[size_t(j)] < 0x7F) || d_[size_t(j)] == 0x0A))
			j++;
		bool in_sample = false;
		for (const auto &s : samples)
			in_sample |= i < s.second && s.first < j;
		// The replayer's credit just after the jump table; otherwise only from the instruments on (the code and
		// tables before them aren't text).
		if (j - i >= 16 && !in_sample && (i < 0x20 || i >= instruments_))
			add(i, j, d_);
		i = j;
	}
	for (const std::string &l : lines)
		message_ += (message_.empty() ? "" : "\n") + l;
}

// The instruments the songs' patterns select.
std::set<int> Module::used_instruments(int64_t pat) const {
	std::set<int> used;
	for (int s = 0; s < nsongs_; s++)
		for (int v = 0; v < 4; v++) {
			int64_t a = track(s, v);
			for (int i = 0; i < 512 && a + 2 <= int64_t(d_.size()); i++, a += 2) {
				const uint16_t w = word(a);
				if (w & 0x8000)
					break;
				int64_t p = pat + w;
				for (int k = 0; k < kMaxRowBytes && p < int64_t(d_.size()) && byte(p) != 0x80; k++) {
					const uint8_t b = byte(p);
					if (b == 0x83)
						used.insert(byte(p + 1));
					p += b == 0x81 ? 4 : b == 0x82 || b == 0x83 ? 2 : 1;
				}
			}
		}
	return used;
}

double Replayer::tick_seconds() { return 313.0 * 227.0 / amiga::kPaulaClock; }

int Replayer::per(int ins, int note) const {
	return int(m_.period(std::clamp(note, 0, 71))) * (m_.instrument(ins, 8) << 8 | m_.instrument(ins, 9)) >> 10;
}

// The voice's next pattern from its track. False at a $FFFF (the song's end) or in a damaged track.
bool Replayer::next_pattern(Voice &v) {
	for (int i = 0; i < kMaxRowBytes; i++) {
		const uint16_t w = m_.word(v.track + v.tpos);
		if (w == 0xFFFF)
			return false;
		if (w & 0x8000) {
			v.tpos = w & 0x7FFF;
			if (first_return_ < 0)
				first_return_ = t_;
			continue;
		}
		if (v.tpos == v.loop_target)
			at_loop_[v.n] = true;
		if (v.empty_from > 0 && v.tpos == 2 * v.empty_from)
			v.reached_empty = true;
		v.tpos += 2;
		v.pp = m_.patterns() + w;
		return true;
	}
	return false;
}

bool Replayer::start(int song) {
	if (song < 0 || song >= m_.songs())
		return false;
	mem_.assign(kData, 0);
	mem_.insert(mem_.end(), m_.data().begin(), m_.data().end());
	speed_ = m_.speed(song);
	t_ = 0;
	stopped_ = false;
	loop_tick_ = restart_tick_ = first_return_ = end_tick_ = -1;
	std::fill(at_loop_, at_loop_ + 4, false);
	for (int n = 0; n < 4; n++) {
		Voice &v = v_[n];
		v = Voice();
		v.n = n;
		v.track = m_.track(song, n);
		int last = -1;  // the last entry that isn't pattern 0
		for (int i = 0; i < kMaxRowBytes; i++) {
			const uint16_t w = m_.word(v.track + 2 * i);
			if (w & 0x8000) {
				if (w != 0xFFFF)
					v.loop_target = w & 0x7FFF;
				// The editor's tracks have 256 positions. One saved without an end mark plays all of
				// them, the unused ones pattern 0: often voice 3 (left free for a game's sound effects),
				// and a few song slots with a handful of entries at the start.
				if (i == 255 && w == 0x8000)
					v.empty_from = last + 1;
				break;
			}
			if (w)
				last = i;
		}
	}
	// For the song's length: idle voices (blocks of pattern 0) are left out of the loop search, and a
	// song made only of such blocks ends where the last voice reaches its empty positions. (The
	// replayer plays them all the same.)
	bool any_active = false;
	unfinished_ = true;
	for (int n = 0; n < 4; n++) {
		any_active |= v_[n].empty_from != 0;
		unfinished_ &= v_[n].empty_from >= 0;
	}
	for (int n = 0; n < 4; n++)
		idle_[n] = any_active && v_[n].empty_from == 0;
	unfinished_ &= any_active;
	for (int n = 0; n < 4; n++) {
		if (!next_pattern(v_[n]))
			return false;
		v_[n].counter = 1;  // the first row is read on the first tick
	}
	return true;
}

void Replayer::tick(std::vector<Write> &out) {
	if (stopped_)
		return;
	std::vector<Write> w;
	for (int n = 3; n >= 0; n--) {
		w.clear();
		voice_tick(v_[n], w);
		if (stopped_) {
			// A track word $FFFF: the song ends, every voice silenced (this voice's other writes are lost).
			for (uint8_t c = 0; c < 4; c++)
				out.push_back({c, Reg::VOL, 0});
			for (uint8_t c = 0; c < 4; c++)
				out.push_back({c, Reg::DMA_OFF, 0});
			return;
		}
		out.insert(out.end(), w.begin(), w.end());
	}
	bool all = true, empty = unfinished_;
	for (int n = 0; n < 4; n++) {
		all &= at_loop_[n] || idle_[n];
		empty &= v_[n].reached_empty || idle_[n];
	}
	if (empty && end_tick_ < 0)
		end_tick_ = t_;
	if (all) {
		if (loop_tick_ < 0)
			loop_tick_ = t_;
		else if (restart_tick_ < 0)
			restart_tick_ = t_;
	}
	std::fill(at_loop_, at_loop_ + 4, false);
	t_++;
}

void Replayer::voice_tick(Voice &v, std::vector<Write> &w) {
	const uint8_t c = uint8_t(v.n);
	if (v.loop_pending) {
		// The tick after a sample note: the sample's loop (or silence), whatever else happens.
		v.loop_pending = false;
		if (v.loop == 0) {
			w.push_back({c, Reg::LC, kSilence});
			w.push_back({c, Reg::LEN, 0x32});
		} else {
			const int64_t so = int64_t(rec(v, 0)) << 24 | rec(v, 1) << 16 | rec(v, 2) << 8 | rec(v, 3);
			const int64_t a = kData + so + m_.origin() + v.loop;
			w.push_back({c, Reg::LC, a >= 0 && a <= 0xFFFFFFFF ? uint32_t(a) : 0xFFFFFFFFu});
			w.push_back({c, Reg::LEN, uint16_t(v.length - v.loop)});
		}
	}
	const size_t before = w.size();
	v.counter--;
	if (v.counter == 0) {
		read_row(v, w);
		if (stopped_)
			return;
	} else if (v.counter == 1) {
		// The row's last tick: if the next byte as stored is a note from $20, the pattern end, $81, $83
		// or PSE, DMA goes off now and nothing else happens.
		const uint8_t b = m_.byte(v.pp);
		if (b >= 0x20 && b <= 0x84) {
			w.push_back({c, Reg::DMA_OFF, 0});
			v.active = false;
			return;
		}
	}
	bool done = false;  // the row already wrote PER or switched DMA
	for (size_t i = before; i < w.size(); i++)
		if (w[i].reg == Reg::PER || w[i].reg == Reg::DMA_ON || w[i].reg == Reg::DMA_OFF)
			done = true;
	if (v.active && !done)
		effects(v, w);
}

void Replayer::read_row(Voice &v, std::vector<Write> &w) {
	for (int i = 0; i < kMaxRowBytes; i++) {
		const uint8_t b = m_.byte(v.pp++);
		if (b == 0x80) {
			v.new_ins = false;  // a pattern end between $83 and the note: no pulse reset
			if (!next_pattern(v)) {
				stopped_ = true;
				return;
			}
			continue;
		}
		if (b == 0x83) {
			v.ins = m_.byte(v.pp++);
			v.new_ins = true;
			continue;
		}
		if (b == 0x81) {
			v.porta = true;
			v.porta_aa = m_.byte(v.pp);
			v.porta_bb = m_.byte(v.pp + 1);
			const int cc = m_.byte(v.pp + 2);
			v.pp += 3;
			// The target uses the multiplier of the instrument current now; the delay counts from here.
			v.porta_target = per(v.ins, v.porta_bb);
			v.porta_delay = cc * speed_;
			continue;
		}
		if (b == 0x84) {
			v.new_ins = false;
			v.counter = speed_;
			w.push_back({uint8_t(v.n), Reg::DMA_OFF, 0});
			v.active = false;
			return;
		}
		if (b >= 0x85) {
			v.new_ins = false;
			v.counter = speed_ * (0x100 - b);
			if (v.active)
				effects(v, w);
			return;
		}
		v.counter = speed_;
		note_on(v, b, w);
		return;
	}
	stopped_ = true;  // a damaged pattern: no row ends
}

void Replayer::note_on(Voice &v, int note, std::vector<Write> &w) {
	const uint8_t c = uint8_t(v.n);
	v.note = note;
	v.active = true;
	const uint32_t so = uint32_t(rec(v, 0)) << 24 | rec(v, 1) << 16 | rec(v, 2) << 8 | rec(v, 3);
	v.loop = uint16_t(rec(v, 4) << 8 | rec(v, 5));
	v.length = uint16_t(rec(v, 6) << 8 | rec(v, 7));
	v.next_note = -1;
	v.loop_pending = so && v.loop < 0x8000;
	v.env = 0;
	v.phase = 0;
	v.sus = rec(v, 0x13);
	v.vdelay = rec(v, 0xA);
	v.vstep = s8(rec(v, 0xC));
	v.voff = 0;
	v.arp_i = 0;
	v.arp_c = rec(v, 0x26);
	const bool synth = so == 0;
	if (synth && (v.new_ins || rec(v, 0x2E) & 2)) {  // +$2E bit 1: reset on every note
		v.pos = rec(v, 0x2B);
		v.pdir = 1;
		v.pc = rec(v, 0x2A);
		v.pdelay = rec(v, 0x2D);
		v.turns = rec(v, 0x31);
		const int n = std::min(2 * int(v.length), 64);
		uint8_t *buf = &mem_[kWaves + 64 * v.n];
		if (rec(v, 0x27) == 1) {
			const int k = std::min(v.pos, n);
			std::memset(buf, rec(v, 0x28), size_t(k));
			std::memset(buf + k, rec(v, 0x29), size_t(n - k));
		} else if (rec(v, 0x27) == 0) {
			std::memset(buf, 0, size_t(n));
		}
	}
	v.new_ins = false;
	if (v.porta) {  // without one, a running slide carries on over the new note
		v.porta = false;
		v.sliding = true;
		v.slide_delay = v.porta_delay;
		v.slide_n = v.porta_aa * speed_;
		v.slide_k = 0;
		v.slide_start = per(v.ins, note);
		v.slide_target = v.porta_target;
		v.slide_note = v.porta_bb;
	}
	int64_t lc = synth ? kWaves + 64 * v.n : kData + int64_t(so) + m_.origin();
	w.push_back({c, Reg::LC, lc >= 0 && lc <= 0xFFFFFFFF ? uint32_t(lc) : 0xFFFFFFFFu});
	w.push_back({c, Reg::LEN, v.length});
	w.push_back({c, Reg::VOL, 0});
	w.push_back({c, Reg::PER, uint32_t(per(v.ins, note)) & 0xFFFF});
	w.push_back({c, Reg::DMA_ON, 0});
	effects(v, w);
}

// The synth buffer (2 x +6 bytes): pos sweeps between +$2B and +$2C+1, one step every +$2A+1 ticks
// after +$2D ticks, each step writing one byte (+$28 going up, +$29 going down); with +$2E bit 0 set
// it stops after +$31 turns.
void Replayer::pulse(Voice &v) {
	if (rec(v, 0x27) != 1)
		return;
	if (v.pdelay) {
		v.pdelay--;
	} else if (v.pc) {
		v.pc--;
	} else if (rec(v, 0x2E) & 1 && v.turns == 0) {
		// held: checked against the current instrument, the counter stays at 0
	} else {
		v.pc = rec(v, 0x2A);
		if ((v.pdir > 0 && v.pos >= rec(v, 0x2C) + 1) || (v.pdir < 0 && v.pos <= rec(v, 0x2B))) {
			v.pdir = -v.pdir;
			v.turns = (v.turns - 1) & 0xFF;
		}
		uint8_t *buf = &mem_[kWaves + 64 * v.n];
		if (v.pdir > 0) {
			if (v.pos < 64)
				buf[v.pos] = rec(v, 0x28);
			v.pos = (v.pos + 1) & 0xFF;
		} else {
			v.pos = (v.pos - 1) & 0xFF;
			if (v.pos < 64)
				buf[v.pos] = rec(v, 0x29);
		}
	}
}

// Every tick but a row's DMA-off ones: arpeggio, vibrato, slide, synth, envelope. They read the voice's
// current instrument, except what the note copied.
void Replayer::effects(Voice &v, std::vector<Write> &w) {
	if (v.next_note >= 0) {  // a slide ended on the previous tick
		v.note = v.next_note;
		v.next_note = -1;
	}
	// arpeggio: past the table it reads on, into the next records
	const int note = v.note + s8(rec(v, 0x16 + v.arp_i));
	if (--v.arp_c <= 0) {
		v.arp_c = rec(v, 0x26);
		v.arp_i = (v.arp_i + 1) & 0xFF;
		if (v.arp_i == rec(v, 0x33))
			v.arp_i = 0;
	}
	// vibrato: delay and step copied at the note; the step's sign flips at the limit it moves towards
	if (v.vdelay) {
		v.vdelay--;
	} else if (v.vstep) {
		v.voff = s8(v.voff + v.vstep);
		if ((v.vstep > 0 && v.voff == s8(rec(v, 0xD))) || (v.vstep < 0 && v.voff == s8(-rec(v, 0xD))))
			v.vstep = s8(-v.vstep);
	}
	if (v.porta && v.porta_delay)
		v.porta_delay--;
	int off = 0;
	if (v.sliding) {
		if (v.slide_delay) {
			v.slide_delay--;
		} else {
			v.slide_k++;
			const int diff = v.slide_target - v.slide_start;
			const int n = std::max(v.slide_n, 1);  // (a zero length: straight to the target)
			off = int(int64_t(diff < 0 ? -diff : diff) * v.slide_k / n);
			if (diff < 0)
				off = -off;
			if (v.slide_k >= n) {  // last step: the target becomes the voice's note from the next tick
				v.sliding = false;
				v.next_note = v.slide_note;
			}
		}
	}
	const int p = per(v.ins, note) + off + v.voff;
	if (!(rec(v, 0) | rec(v, 1) | rec(v, 2) | rec(v, 3)))  // the current instrument is a synth
		pulse(v);
	// envelope
	switch (v.phase) {
	case 0:
		v.env = std::min(v.env + rec(v, 0xF), int(rec(v, 0x10)));
		if (v.env >= rec(v, 0x10))
			v.phase = 1;
		break;
	case 1: {
		const int t = rec(v, 0x12);
		if (v.env > t)
			v.env = std::max(t, v.env - rec(v, 0x11));
		else if (v.env < t)
			v.env = t;  // rising to the sustain level is immediate
		if (v.env == t)
			v.phase = 2;
		break;
	}
	case 2:
		if (v.sus == 0)
			v.phase = 3;
		else
			v.sus--;
		break;
	default:
		v.env = std::max(int(rec(v, 0x15)), v.env - rec(v, 0x14));
		break;
	}
	const int scale = m_.volume_scale();
	const int e = scale < 0 ? rec(v, 0xE) : rec(v, 0xE) * scale >> 16;
	const uint8_t c = uint8_t(v.n);
	w.push_back({c, Reg::PER, uint32_t(p) & 0xFFFF});
	w.push_back({c, Reg::VOL, uint32_t(v.env * e >> 9)});
}

}  // namespace fred
