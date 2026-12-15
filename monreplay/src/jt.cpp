// MONreplay: Jeroen Tel's replayer, written from traces of the original (docs/Jeroen-Tel-format.md).
#include "jt.h"

#include <algorithm>
#include <cstring>

#include "output.h"

namespace mon {

namespace {

// The start of the Protracker period table, which every rip holds (the replayer's notes).
const uint8_t kPeriods[8] = {0x03, 0x58, 0x03, 0x28, 0x02, 0xFA, 0x02, 0xD0};

// Bytes of the replayer build that writes PER/VOL after setting up the notes (Insects in Space and
// Tusker's rips), as found in its program; no other rip holds them.
const uint8_t kImmediateBuild[10] = {0x2A, 0x75, 0x48, 0x00, 0x0C, 0x39, 0x00, 0xFF, 0x00, 0x00};

const int kMaxEmptyPatterns = 256;  // patterns read in a row without an entry: a damaged file

}  // namespace

bool JTModule::probe(const uint8_t *data, size_t size) {
	JTModule m;
	return m.load(data, size);
}

bool JTModule::load(const uint8_t *data, size_t size) {
	if (!data || size < 0x100 || size > (64u << 20))
		return false;
	d_.assign(data, data + size);
	return locate();
}

// The tables, found from the data (docs/Jeroen-Tel-format.md, "Finding the tables").
bool JTModule::locate() {
	const int64_t len = int64_t(d_.size());
	const auto at = std::search(d_.begin(), d_.end(), kPeriods, kPeriods + 8);
	if (at == d_.end())
		return false;
	periods_ = at - d_.begin();
	// The instrument pointers follow the 40-word period table; the first record follows them, which
	// gives the address the rip was saved from.
	instruments_ = periods_ + 0x50;
	const int64_t p0 = longword(instruments_);
	ninstr_ = 0;
	while (instruments_ + 4 * (ninstr_ + 1) <= len) {
		const int64_t v = longword(instruments_ + 4 * ninstr_);
		if (v < p0 - 0x2000 || v > p0 + 0x4000)
			break;
		ninstr_++;
	}
	if (!ninstr_)
		return false;
	org_ = p0 - (instruments_ + 4 * ninstr_);

	// The four voice-record pointers ($28 apart), which point back at the variables $A0 bytes before.
	int64_t voices = -1, var = 0;
	for (int64_t o = 0; o + 16 <= periods_; o += 2) {
		const int64_t a = longword(o), b = longword(o + 4), c = longword(o + 8), e = longword(o + 12);
		if (b - a == 0x28 && c - b == 0x28 && e - c == 0x28 && a - org_ > 0 && a - org_ < o && o - (a - org_) == 0xA0) {
			voices = o;
			var = a - org_;
			break;
		}
	}
	if (voices < 0)
		return false;
	// The songs: 18-byte entries ending 6 bytes before the variables.
	int64_t first = -1;
	for (int64_t s = var - 24; s >= 0; s -= 18) {
		bool ok = true;
		for (int i = 0; i < 4; i++) {
			const int64_t p = ptr(s + 4 * i);
			ok &= p > voices && p < len;
		}
		if (!ok)
			break;
		first = s;
		nsongs_++;
	}
	if (!nsongs_)
		return false;
	songs_ = first;
	int64_t first_list = len;
	for (int s = 0; s < nsongs_; s++)
		for (int i = 0; i < 4; i++)
			first_list = std::min(first_list, ptr(songs_ + 18 * s + 4 * i));
	patterns_ = voices + 16;
	npatterns_ = int(std::max<int64_t>(0, (first_list - patterns_) / 4));

	// The arpeggio table pointers: after the instrument records, a list of pointers whose first table
	// follows it.
	int64_t start = 0;
	for (int k = 0; k < ninstr_; k++)
		start = std::max(start, instrument(k));
	start += 0x22;
	arps_ = -1;
	for (int64_t o = start; o < len - 8; o += 2) {
		int64_t k = 0;
		while (o + 4 * k + 4 <= len) {
			const int64_t v = ptr(o + 4 * k);
			if (v <= o || v >= o + 0x400)
				break;
			k++;
		}
		if (k >= 1 && ptr(o) == o + 4 * k) {
			arps_ = o;
			break;
		}
	}
	if (arps_ < 0)
		return false;

	// Notes past the period table read these as words.
	is_pointer_.clear();
	for (int k = 0; k < ninstr_; k++) {
		const int64_t rec = instrument(k);
		for (int64_t p : {instruments_ + 4 * k, rec + 4, rec + 8})
			if (p >= 0 && p < len) {
				if (is_pointer_.empty())
					is_pointer_.resize(d_.size());
				is_pointer_[size_t(p)] = 1;
			}
	}

	records_ = var;
	// Onslaught's build has table 0 = 00 00 00 00 FE; the later ones 00 00 FE.
	onslaught_ = byte(arpeggio_table(0) + 2) != 0xFE;
	const auto songs_at = d_.begin() + std::ptrdiff_t(songs_);
	immediate_ = std::search(d_.begin(), songs_at, kImmediateBuild, kImmediateBuild + 10) != songs_at;
	// Some builds hold each voice's loop position as four byte constants 8 bytes apart early in the
	// program (stormlord title: 7, 5, 8, 8); the others go back to the lists' starts.
	loop_ = {0, 0, 0, 0};
	for (int64_t j = 3; j < 0x200 && j + 25 < len; j++) {
		bool found = true;
		for (int k = 0; k < 4; k++)
			found &= byte(j + 8 * k - 3) == 0x13 && byte(j + 8 * k - 2) == 0xFC && byte(j + 8 * k - 1) == 0x00;
		if (found) {
			for (int k = 0; k < 4; k++)
				loop_[size_t(k)] = byte(j + 8 * k);
			break;
		}
	}
	// A rip saved from below $10000 (not where a game could have run it) plays as if from $10000 higher:
	// the pointers' high words then read as 1, as from any real load address (docs: Paula).
	load_ = uint32_t(org_ >= 0x10000 ? org_ : org_ + 0x10000);
	return true;
}

bool JTModule::valid_song(int song) const {
	if (song < 0 || song >= nsongs_)
		return false;
	for (int i = 0; i < 4; i++) {
		int64_t o = ptr(song_entry(song) + 4 * i);
		int patterns = 0;
		for (;; o++) {
			if (o < 0 || o >= int64_t(d_.size()))
				return false;
			const uint8_t b = d_[size_t(o)];
			if (b == 0xFF || b == 0xFE)
				break;
			if (b >= 0xA0 && b < 0xE0)
				continue;
			const int64_t p = pattern(b);
			if (b >= npatterns_ || p < 0 || p >= int64_t(d_.size()))
				return false;
			patterns++;
		}
		if (!patterns)
			return false;
	}
	return true;
}

uint16_t JTModule::period(int n) const {
	const int64_t o = periods_ + 2 * n;
	if (!is_pointer_.empty())
		for (int64_t a : {o, o - 2})
			if (a >= 0 && a < int64_t(d_.size()) && is_pointer_[size_t(a)]) {
				const uint32_t v = uint32_t(int64_t(longword(a)) - org_ + load_);
				return uint16_t(a == o ? v >> 16 : v);
			}
	return word(o);
}

// --- the replayer ---

JTReplayer::Instrument JTReplayer::read_instrument(int n) const {
	const int64_t o = m_.instrument(n);
	Instrument i;
	i.peak = m_.word(o);
	i.length = m_.word(o + 2);
	i.start = uint32_t(m_.ptr(o + 4));
	i.repeat = uint32_t(m_.ptr(o + 8));
	i.replen = m_.word(o + 0xC);
	i.attack = m_.word(o + 0xE);
	// Decay, sustain, release and gate are signed words.
	i.decay = int16_t(m_.word(o + 0x10));
	i.sustain = int16_t(m_.word(o + 0x12));
	i.release = int16_t(m_.word(o + 0x14));
	i.vib_delay = m_.word(o + 0x16);
	i.vib_depth = m_.word(o + 0x18);
	i.vib_step = m_.word(o + 0x1A);
	i.gate = int16_t(m_.word(o + 0x1E));
	i.sweep = m_.word(o + 0x20) != 0;
	i.arp = m_.arpeggio_table(m_.byte(o + 0x1C));
	return i;
}

bool JTReplayer::start(int song) {
	if (!m_.valid_song(song))
		return false;
	const int64_t e = m_.song_entry(song);
	speed_ = m_.byte(e + 17) + 2;  // ticks per duration unit
	voices_ = std::min(4, m_.byte(e + 16) / 4 + 1);
	for (int n = 0; n < 4; n++) {
		Voice &v = v_[n];
		v = Voice();
		v.arp = m_.arpeggio_table(0);
		v.list = m_.ptr(e + 4 * n);
		v.cur = m_.word(m_.voice_record(n) + 0xE);  // the period the voice last set
	}
	t_ = 0;
	stopped_ = false;
	sweep_toggle_ = true;
	loop_tick_ = restart_tick_ = first_return_ = -1;
	std::fill(vols_, vols_ + 4, 0);
	std::fill(pers_, pers_ + 4, 0);
	std::fill(started_, started_ + 4, false);
	return true;
}

double JTReplayer::tick_seconds() const {
	return 313.0 * 227.0 / amiga::kPaulaClock;  // a PAL frame
}

// The voice's next entry, from the next pattern in its order list once its pattern has ended.
bool JTReplayer::read_entry(Voice &v, Entry &e) {
	int empty = 0;
	while (v.pattern < 0 || m_.byte(v.pattern) == 0xFF) {
		if (++empty > kMaxEmptyPatterns)
			return false;
		const uint8_t b = m_.byte(v.list + v.pos);
		if (b == 0xFE)
			return false;
		if (b == 0xFF) {
			// Any voice reaching its list's end sends all four lists back to their loop positions,
			// which count bytes from the list's start (past a short list's end, too). A voice in the
			// middle of a pattern carries on at the same offset in the pattern at its loop position.
			if (first_return_ < 0)
				first_return_ = t_;
			for (int n = 0; n < 4; n++) {
				Voice &w = v_[n];
				w.pos = m_.loop_position(n);
				if (&w != &v && w.pattern >= 0 && m_.byte(w.pattern) != 0xFF) {
					while (m_.byte(w.list + w.pos) >= 0xA0 && m_.byte(w.list + w.pos) < 0xE0)
						w.transpose = m_.byte(w.list + w.pos++) - 0xC0;
					const int64_t start = m_.pattern(m_.byte(w.list + w.pos++));
					w.pattern = start + (w.pattern - w.pattern_start);
					w.pattern_start = start;
				}
			}
			continue;
		}
		const int n = int(&v - v_);
		if (v.pos == m_.loop_position(n))
			at_loop_[n] = true;
		while (m_.byte(v.list + v.pos) >= 0xA0 && m_.byte(v.list + v.pos) < 0xE0)
			v.transpose = m_.byte(v.list + v.pos++) - 0xC0;  // $C0 = none
		const uint8_t p = m_.byte(v.list + v.pos);
		if (p >= 0xFE)
			continue;
		v.pos++;
		v.pattern = v.pattern_start = m_.pattern(p);
	}
	int64_t o = v.pattern;
	const uint8_t b = m_.byte(o++);
	e = Entry();
	e.units = (b & 0x1F) + 1;
	if ((b & 0xE0) == 0xE0) {
		// An arpeggio byte (4 x table) and the note: the voice plays that table until an instrument byte.
		e.arp = m_.arpeggio_table(m_.byte(o));
		e.note = m_.byte(o + 1);
		o += 2;
	} else if ((b & 0xC0) == 0xC0) {
		e.hold = true;  // a rest byte: the note carries on
	} else {
		if (b & 0x80)
			e.instrument = m_.byte(o++);
		if (b & 0x40) {
			e.slide = true;
			e.slide_speed = m_.byte(o);
			e.slide_target = m_.byte(o + 1);
			o += 2;
		}
		e.note = m_.byte(o++);
		e.hold = (b & 0x20) != 0;
	}
	v.pattern = o;
	return true;
}

// Reads the next entry. True if it starts a note (false: a hold or rest). stop: the song has ended.
bool JTReplayer::start_note(Voice &v, bool &stop) {
	Entry e;
	if (!read_entry(v, e)) {
		stop = true;
		return false;
	}
	bool quick = false;
	int note = e.note;
	const int8_t note_byte = int8_t(note + v.transpose);  // the slide's direction compares it signed
	if (note >= 0) {
		// The transpose is added to the note byte; bit 7 then starts the vibrato without its delay.
		note = (note + v.transpose) & 0xFF;
		if (note & 0x80) {
			note &= 0x7F;
			quick = true;
		}
	}
	const int target = e.slide_target + v.transpose;
	if (e.instrument >= 0) {
		v.instr = read_instrument(e.instrument);
		v.has_instrument = true;
		v.arp = v.instr.arp;
		v.arp_sel = -1;
	}
	if (e.arp >= 0)
		v.arp_sel = e.arp;
	if (note >= 0)
		v.note = note;
	v.dur = e.units * speed_;
	v.k = 0;
	if (e.hold && note < 0) {
		// A rest byte: the note carries on, fading from the volume it last wrote.
		v.resting = true;
		v.cont = true;
		v.level = v.last_vol;
		return false;
	}
	// A slide's direction is fixed here, from the notes: the period goes up if the target (7 bits) is
	// below the note byte (signed: a quick note's bit 7 makes it negative). The target period is a
	// signed word.
	v.sliding = e.slide && e.slide_speed;
	if (v.sliding) {
		v.slide_speed = e.slide_speed;
		v.slide_target = int16_t(per(target & 0x7F));
		v.slide_up = (target & 0x7F) < note_byte;
	}
	v.slide_ended = false;
	v.cont = false;
	if (e.hold) {
		// A hold: no new note; the volume goes to sustain, then down by the release each tick.
		v.resting = true;
		v.level = v.has_instrument ? v.instr.sustain : 0;
		return false;
	}
	if (!v.has_instrument) {
		v.instr = Instrument();  // the original reads through a null pointer: silent
		v.instr.arp = m_.arpeggio_table(0);
		v.has_instrument = true;
	}
	v.resting = false;
	v.age = 0;
	v.arp = v.arp_sel >= 0 ? v.arp_sel : v.instr.arp;
	v.quick_vib = quick;
	v.level = 0;
	v.attacking = true;
	if (m_.byte(v.arp + 1) != 0xFE)  // a table that starts with $FE: the period stays as it was
		v.cur = per(note);
	v.sweep = 0;
	v.vib_dir = 1;
	v.vib_count = v.instr.vib_depth >> 1;  // the first swing lasts depth/2 + 1 ticks, the others depth + 1
	v.arp_pos = 0;
	// Onslaught's build: a slide whose first step would already end it doesn't happen at all (on the
	// tick it would have taken, the vibrato steps but its counter stays).
	v.vib_hold = false;
	if (m_.onslaught() && v.sliding) {
		const int p = int16_t(v.cur);
		if (v.slide_up ? p + v.slide_speed > v.slide_target : p - v.slide_speed <= v.slide_target) {
			v.sliding = false;
			v.vib_hold = true;
		}
	}
	return true;
}

// The level is a signed word: the attack compares it with the peak as unsigned, the rest as signed.
void JTReplayer::envelope_step(Voice &v) {
	const Instrument &i = v.instr;
	if (v.attacking) {
		v.level = int16_t(v.level + i.attack);
		if (uint16_t(v.level) > uint16_t(i.peak)) {
			v.level = int16_t(i.peak);
			v.attacking = false;
		}
	} else if (v.level < i.sustain) {
		v.level = i.sustain;
	} else if (v.level > i.sustain) {
		v.level = std::max<int>(int16_t(v.level - i.decay), i.sustain);
	}
}

int JTReplayer::volume(Voice &v) {
	if (!v.has_instrument)
		return 0;
	const Instrument &i = v.instr;
	// Released (and no envelope step): a hold or rest, past the gate time, and from the note's last tick
	// (past it only after Onslaught's $FE).
	if (v.resting || (i.gate && v.k > 0 && v.k > i.gate) || v.k >= v.dur - 1) {
		v.level = std::max(0, int(int16_t(v.level - i.release)));  // below 0: 0
		return v.level;
	}
	if (v.k % 2 == 0)
		envelope_step(v);
	return v.level;
}

// One tick of the arpeggio table; true once it has ended ($FE).
bool JTReplayer::arpeggio_step(Voice &v) {
	v.arp_pos++;
	if (m_.byte(v.arp + v.arp_pos) == 0xFE) {
		v.arp_pos--;
		return true;
	}
	if (m_.byte(v.arp + v.arp_pos) == 0xFF)
		v.arp_pos = m_.byte(v.arp);
	const int o = m_.byte(v.arp + v.arp_pos);
	v.cur = per((o & 0x80 ? o : v.note + o) & 0x7F);  // bit 7: a fixed note
	return false;
}

int JTReplayer::vibrato(Voice &v, bool active) {
	const Instrument &i = v.instr;
	const bool hold = v.vib_hold && active;  // only on the first tick that moves
	if (active)
		v.vib_hold = false;
	// Delay 0 = no vibrato, except on a quick note, which has it from tick 1.
	if ((!i.vib_delay && !v.quick_vib) || v.age <= (v.quick_vib ? 0 : i.vib_delay))
		return 0;
	if (v.sliding || v.slide_ended || (v.k == 0 && !v.cont))
		return 0;
	const int step = active ? v.vib_dir * i.vib_step : 0;
	if (hold)
		return step;
	if (v.vib_count == 0) {
		v.vib_dir = -v.vib_dir;
		v.vib_count = i.vib_depth;
	} else {
		v.vib_count--;
	}
	return step;
}

int JTReplayer::period_now(Voice &v) {
	if (!v.has_instrument)
		return v.cur;
	v.slide_ended = false;
	const bool ended = arpeggio_step(v);
	const bool active = ended && (v.k > 0 || v.cont);  // nothing moves on the tick an entry is read
	if (v.sliding && active) {
		// Words, compared as signed.
		const int p0 = int16_t(v.cur);
		int p;
		bool done;
		if (v.slide_up) {
			p = int16_t(p0 + v.slide_speed);
			done = p > v.slide_target;  // landing on it exactly doesn't end it yet
		} else {
			p = int16_t(p0 - v.slide_speed);
			done = p <= v.slide_target;
		}
		if (done) {
			p = v.slide_target;
			v.sliding = false;
			v.slide_ended = true;
		}
		v.cur = p;
	}
	v.cur += vibrato(v, active);
	return v.cur;
}

void JTReplayer::registers(std::vector<Write> &out) const {
	for (int n = 3; n >= 0; n--) {
		if (n >= voices_ && !m_.onslaught())
			continue;  // a voice the song doesn't play: only Onslaught's build writes it
		out.push_back({uint8_t(n), Reg::PER, uint32_t(pers_[n])});
		out.push_back({uint8_t(n), Reg::VOL, uint32_t(vols_[n])});
		out.push_back({uint8_t(n), Reg::DMA_ON, 0});
	}
}

void JTReplayer::update(std::vector<Write> &out) {
	for (int n = 3; n >= 0; n--) {
		Voice &v = v_[n];
		if (n >= voices_) {
			pers_[n] = v.cur & 0xFFFF;
			vols_[n] = 0;
			continue;
		}
		const size_t first = out.size();  // the sweep's write comes before the repeat's
		if (started_[n]) {
			out.push_back({uint8_t(n), Reg::LC, v.instr.repeat});
			out.push_back({uint8_t(n), Reg::LEN, uint32_t(v.instr.replen)});
		}
		const bool ending = t_ == 0 || v.k == v.dur - 1;
		started_[n] = false;
		if (ending) {
			bool stop = false;
			if (start_note(v, stop)) {
				out.push_back({uint8_t(n), Reg::DMA_OFF, 0});
				out.push_back({uint8_t(n), Reg::LC, v.instr.start});
				out.push_back({uint8_t(n), Reg::LEN, uint32_t(v.instr.length)});
				started_[n] = true;
			} else if (stop) {
				if (!m_.onslaught()) {
					stopped_ = true;
					return;
				}
				// Onslaught's build: the rest of the tick is skipped (this voice and the ones after it
				// only count the tick, so the ones whose entry was due never read another); the song goes on.
				all_off_ = true;
				for (int m = n; m >= 0; m--) {
					v_[m].k++;
					v_[m].age++;
				}
				return;
			} else if (v.cont) {
				v.age++;  // a rest byte's first tick counts towards the vibrato delay
			}
		} else {
			v.k++;
			v.age++;
		}
		if (n == 0) {  // voice 0: a note sets the sweep toggle, a hold keeps it, anything else flips it
			if (started_[0])
				sweep_toggle_ = true;
			else if (!ending || v.cont)
				sweep_toggle_ = !sweep_toggle_;
		}
		if (!ending && v.instr.sweep && sweep_toggle_ == (n == 0))
			out.insert(out.begin() + std::ptrdiff_t(first), {uint8_t(n), Reg::LC, v.instr.start + v.sweep++});
		// Written at the start of the next tick (immediate builds: at the end of this one).
		v.last_vol = volume(v);
		vols_[n] = v.last_vol & 0xFFFF;  // written as a word
		pers_[n] = period_now(v) & 0xFFFF;
	}
}

void JTReplayer::tick(std::vector<Write> &out) {
	if (stopped_) {
		t_++;
		return;
	}
	const bool immediate = m_.immediate();
	std::fill(at_loop_, at_loop_ + 4, false);
	if (!immediate)
		registers(out);  // the values computed on the previous tick
	const size_t before = out.size();
	all_off_ = false;
	update(out);
	if (stopped_ || all_off_) {
		// A voice reached an $FE: all four voices off (and, but in Onslaught's build, nothing is written afterwards).
		out.resize(before);
		for (int n = 0; n < 4; n++)
			out.push_back({uint8_t(n), Reg::DMA_OFF, 0});
	} else if (immediate) {
		registers(out);
	}
	if (at_loop_[0] && at_loop_[1] && at_loop_[2] && at_loop_[3]) {
		if (loop_tick_ < 0)
			loop_tick_ = t_;
		else if (restart_tick_ < 0)
			restart_tick_ = t_;
	}
	t_++;
}

}  // namespace mon
