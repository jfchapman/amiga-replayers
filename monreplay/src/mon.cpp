// MONreplay: the Maniacs of Noise replayer, written from traces of the original (docs/MON-format.md).
#include "mon.h"

#include <algorithm>
#include <cstdlib>
#include <iterator>

#include "output.h"

namespace mon {

namespace {

// The start of the replayer's period table, which every rip holds.
const uint8_t kPeriods[8] = {0x20, 0x00, 0x1E, 0x30, 0x1C, 0x80, 0x1A, 0xE8};

const int kMaxReads = 4096;     // pattern bytes or order-list words read for one event: a damaged file
const int kMaxListWords = 1024;  // an order list's length, at most

int sb(int x) { return x & 0x80 ? x - 256 : x; }

}  // namespace

bool MONModule::probe(const uint8_t *data, size_t size) {
	MONModule m;
	return m.load(data, size);
}

bool MONModule::load(const uint8_t *data, size_t size) {
	if (!data || size < 0x400 || size > (64u << 20))
		return false;
	d_.assign(data, data + size);
	return locate();
}

bool MONModule::locate() {
	// The jump table: three JMP (PC-relative) entries, at +0, +4 and +8.
	for (int o = 0; o < 12; o += 4)
		if (word(o) != 0x4EFA)
			return false;
	const auto at = std::search(d_.begin(), d_.end(), kPeriods, kPeriods + 8);
	if (at == d_.end())
		return false;
	periods_ = at - d_.begin();
	if (periods_ < 0x40)
		return false;
	// The build, from the tick entry's target.
	const int tick = 6 + int16_t(word(6));
	b_ = tick == 0x1AE || tick == 0x162;
	c_ = tick == 0x162;
	base_ = periods_ + (b_ ? 0x90 : 0x410);
	entry_size_ = b_ ? 16 : 12;
	nsongs_ = byte(periods_ - 6);
	inst0_ = base_ + int64_t(entry_size_) * nsongs_;
	if (!nsongs_ || inst0_ >= int64_t(d_.size()))
		return false;
	// Build A synths: only the longer replayers have them, each with its wave table at a fixed place:
	// Mysterious Worlds end's (period table at $9BC) at $1AA4, Musicpack #3's Dragon Wars ($AF4) at $1E06.
	wave_table_ = b_ ? -1 : periods_ == 0x9BC ? 0x1AA4 : periods_ == 0xAF4 ? 0x1E06 : -1;
	// Instrument +0 = 0 plays nothing (no sample writes) in the build A replayers checked for it, whose
	// period tables sit at these offsets; some longer ones have synths there instead.
	const int64_t mutes[] = {0x85E, 0x866, 0x86C, 0x86E, 0x876, 0x880, 0x898};
	a_mutes_ = !b_ && std::find(std::begin(mutes), std::end(mutes), periods_) != std::end(mutes);
	// Arpeggios (instrument +$14, pattern F6): build A has them only in the replayers whose period
	// tables sit at $8C6 and $AF4 (Musicpack #3's Dragon Wars), $8DE (Dragon Wars) and $9BC (Mysterious
	// Worlds end); the others (period tables $85E-$898) play no arpeggio from either.
	const int64_t arps[] = {0x8C6, 0x8DE, 0x9BC, 0xAF4};
	arpeggios_ = b_ || std::find(std::begin(arps), std::end(arps), periods_) != std::end(arps);
	for (int s = 0; s < nsongs_; s++)
		if (valid_song(s))
			return true;
	return false;
}

bool MONModule::valid_song(int song) const {
	if (song < 0 || song >= nsongs_)
		return false;
	const int64_t e = song_entry(song);
	const int64_t len = int64_t(d_.size());
	int voices = 0;
	for (int k = 0; k < 4; k++) {
		const uint16_t list = word(e + 2 * k);
		if (!list)
			continue;
		if (base_ + list >= len)
			return false;
		bool pattern = false, jumped = false;
		for (int i = 0; i < kMaxListWords; i++) {
			const uint16_t x = word(base_ + list + 2 * i);
			if (x >> 8 == 0xF5 && !pattern && !jumped && (x & 0xFF) > i) {  // a list may start with a jump
				jumped = true;
				i = (x & 0xFF) - 1;
				continue;
			}
			if (x >> 8 == 0xF5 || x >> 8 == 0xF6)
				break;
			if (x < 0xF000) {
				if (base_ + x >= len)
					return false;
				pattern = true;
			}
		}
		if (!pattern)
			return false;
		voices++;
	}
	return voices > 0;
}

// --- the replayer

double MONReplayer::tick_seconds() const {
	return 313.0 * 227.0 / amiga::kPaulaClock;  // a PAL frame
}

bool MONReplayer::start(int song) {
	if (!m_.valid_song(song))
		return false;
	const int64_t e = m_.song_entry(song);
	master_ = vol_master_ = m_.byte(e + 8);
	speed_ = m_.byte(e + 10);
	fade_ = fade_speed_ = fade_count_ = 0;
	fade_end_ = false;
	playing_ = true;
	peeking_ = false;
	t_ = 0;
	loop_tick_ = restart_tick_ = first_return_ = -1;
	std::fill(at_loop_, at_loop_ + 4, false);
	for (int k = 0; k < 4; k++) {
		Voice &v = v_[k];
		v = Voice();
		w_[k].clear();
		const uint16_t list = m_.word(e + 2 * k);
		v.on = list != 0;
		v.list = m_.base() + list;
		if (!v.on)
			continue;
		// The loop: the first pattern at or after the position an F5 goes to.
		for (int i = 0; i < kMaxListWords; i++) {
			const uint16_t x = m_.word(v.list + 2 * i);
			if (x >> 8 == 0xF6)
				break;
			if (x >> 8 == 0xF5) {
				for (int j = x & 0xFF; j < kMaxListWords; j++)
					if (m_.word(v.list + 2 * j) < 0xF000) {
						v.loop_index = j;
						break;
					}
				break;
			}
		}
	}
	// The order lists' leading commands are read at the start (a fade-in starts at volume 0).
	for (Voice &v : v_)
		if (v.on && !next_pattern(v))
			v.on = false;
	return true;
}

// B and C's sample instruments keep 14 bits of the period, their synths and all of A's 16.
int MONReplayer::period_mask(int64_t inst) const {
	return !m_.build_a() && m_.byte(inst) == 0 ? 0x3FFF : 0xFFFF;
}

int MONReplayer::period_of(int note, int tr, int base, int mask) const {
	// A byte index, unchecked: notes can reach past the table into what follows it.
	const int t = m_.word(m_.periods() + 2 * ((note + tr) & 0xFF));
	return int((uint32_t(t) * uint32_t(base) >> 10) & uint32_t(mask));
}

// An event's ticks: units x speed, a 16-bit count, so 0 is 65,536.
int MONReplayer::length(int units) const {
	const int n = units * speed_;
	return n ? n : 0x10000;
}

bool MONReplayer::next_pattern(Voice &v) {
	for (int reads = 0; reads < kMaxListWords; reads++) {
		const uint16_t x = m_.word(v.list + 2 * v.pos);
		const int hi = x >> 8;
		if (hi == 0xF5) {
			v.pos = x & 0xFF;
			if (!peeking_ && first_return_ < 0)
				first_return_ = t_;
			continue;
		}
		if (hi == 0xF6) {  // the first voice to reach one stops the song
			playing_ = false;
			return false;
		}
		const int index = v.pos++;
		if (hi == 0xF0) {
			v.tr = sb(x & 0xFF);  // transpose for the following patterns
		} else if (hi == 0xF1) {
			v.rep = x & 0xFF;  // play the next pattern xx times
		} else if (hi == 0xF2 || hi == 0xF3) {  // fade in or out, a step every xx ticks
			fade_ = hi == 0xF2 ? 1 : -1;
			fade_speed_ = (x & 0xFF) ? x & 0xFF : 256;  // 0: a step every 256 ticks
			fade_count_ = 0;
			if (hi == 0xF2)
				vol_master_ = 0;
		} else if (x < 0xF000) {
			v.pat_start = v.pat = m_.base() + x;
			v.reps_left = std::max(v.rep, 1) - 1;
			v.rep = 0;
			if (!peeking_ && index == v.loop_index)
				at_loop_[&v - v_] = true;
			return true;
		}
	}
	playing_ = false;  // a list of commands only: a damaged file
	return false;
}

void MONReplayer::start_note(Voice &v, int note) {
	const int64_t a = m_.instrument(v.inst), base = m_.base();
	v.note = note;
	v.ntr = v.tr;  // the transpose a note started with stays with it
	v.arp_note = note;
	v.arp_ntr = v.tr;
	v.base_period = period_of(note, v.tr, m_.word(a + 2), period_mask(a));
	v.volume = v.vol_override >= 0 ? v.vol_override : m_.byte(a + 0xE);
	// Table offsets are signed; a speed of 0 is a step every 256 ticks.
	v.env = v.env_start = base + int16_t(m_.word(a + 0xC));
	if (!m_.build_a())  // B and C: a code first is obeyed at once
		v.env = table_code(v.env_start, v.env);
	v.env_step = m_.byte(a + 0xF) ? m_.byte(a + 0xF) : 256;
	v.env_count = 0;
	v.env_first = true;
	const uint16_t vib = m_.word(a + 0x10);
	v.vib_delay = m_.byte(a + 0x12);
	v.vib_speed = m_.byte(a + 0x13) ? m_.byte(a + 0x13) : 256;
	v.vib = vib ? base + int16_t(vib) : -1;
	v.vib_pos = v.vib;
	v.vib_count = 0;
	v.ticks_on = 0;
	v.gate = true;
	v.slide_left = v.slide_off = v.arp_val = 0;
	v.inst_base = m_.word(a + 2);
	v.inst_mask = period_mask(a);
	v.dma = Dma::Start;
	const uint8_t type = m_.byte(a);
	v.synth = !m_.build_a() && type != 0;  // B and C: a waveform list at +4
	v.synth_a = m_.build_a() && type == 0 && m_.wave_table() >= 0;
	v.mute = type == 0 && m_.a_mutes();
	if (v.synth_a) {  // build A's: a byte list of wave numbers at +4
		// +1 not 0: the list starts again on every note; 0: it carries on from the last note, until an
		// instrument command. It starts with no step (on the first wave) until an FE nn.
		if (m_.byte(a + 1) != 0 || v.syn_inst != v.inst) {
			v.syn_pos = base + m_.word(a + 4);
			v.syn_step = 0;
			v.syn_count = 0;
			v.syn_inst = v.inst;
			synth_a_next(v);
		}
	} else if (v.synth) {
		// Type 1 starts its waveform list again on every note; type 2 carries on from the last note,
		// until an instrument command (even for the same instrument).
		if (type == 1 || v.syn_inst != v.inst) {
			v.syn_pos = base + m_.word(a + 4);
			v.syn_count = 0;
			v.syn_inst = v.inst;
		}
		v.syn_step = m_.byte(a + 1);  // 0: stays on the first waveform
	} else {
		v.smp_lc = uint32_t(base + m_.longword(a + 4));
		v.smp_len = m_.word(a + 8);
		v.smp_loop = m_.word(a + 0xA);
	}
	const int arp = !m_.arpeggios() ? 0 : v.arp_override >= 0 ? v.arp_override : m_.word(a + 0x14);
	v.arp = arp ? base + int16_t(arp) : -1;
	v.arp_pos = v.arp;
	v.arp_speed = m_.byte(a + 0x16) ? m_.byte(a + 0x16) : 256;
	v.arp_count = 0;
}

// Reads pattern bytes until an event with a length. False when the song stops.
bool MONReplayer::read_event(Voice &v) {
	v.rest = false;
	for (int reads = 0; reads < kMaxReads; reads++) {
		if (v.pat < 0 && !next_pattern(v))
			return false;
		int b = m_.byte(v.pat);
		if (m_.build_c()) {  // build C: FF end, FE xx instrument, any other byte a note nn ll
			if (b == 0xFE) {
				v.inst = m_.byte(v.pat + 1);
				v.vol_override = v.arp_override = -1;
				v.syn_inst = -1;
				v.pat += 2;
				continue;
			}
		} else if (b >= 0x80) {  // A and B: $80-$EF act as $F0-$FF, by the low nibble
			b = 0xF0 | (b & 0xF);
		}
		if (m_.build_c() ? b == 0xFF : b == 0xF0) {  // the pattern's end
			if (v.reps_left) {
				v.reps_left--;
				v.pat = v.pat_start;
			} else {
				v.pat = -1;
			}
			continue;
		}
		if (b < 0x80 || m_.build_c()) {
			if (v.pending_slide >= 0) {  // after F3 nn ss: the note starts here, with the instrument
				start_note(v, v.pending_note);  // current now, at nn's period, sliding to this one
				start_slide(v, b, v.pending_slide);
				v.pending_slide = -1;
				v.arp_note = b;  // its arpeggio is on this note (F4 keeps the old one)
				v.arp_ntr = v.tr;
			} else {
				const int carry_start = v.carry_start, carry_ticks = v.carry_ticks;
				start_note(v, b);
				if (carry_ticks >= 0) {  // a slide still running on the last event's last tick plays
					v.slide_left = carry_ticks;  // again, from its start to this note
					v.slide_wait = true;
					v.slide_i = 0;
					v.slide_start = carry_start;
					v.slide_target = v.base_period;
					v.slide_off = carry_start - v.base_period;
					v.base_period = carry_start;
				}
			}
			v.carry_ticks = -1;
			v.count = length(m_.byte(v.pat + 1));
			v.pat += 2;
			return true;
		}
		const int arg = m_.byte(v.pat + 1);
		switch (b) {
		case 0xF1:  // instrument
			v.inst = arg;
			v.vol_override = v.arp_override = -1;
			v.syn_inst = -1;  // a synth's waveform list starts again
			v.pat += 2;
			continue;
		case 0xF2:  // volume, for the following notes until the next F1
			v.vol_override = arg;
			v.pat += 2;
			continue;
		case 0xF9:  // wait, the note sustaining (released)
			v.gate = false;
			v.count = length(arg);
			v.pat += 2;
			return true;
		case 0xF5:  // rest
			v.gate = false;
			v.volume = 0;
			v.rest = true;
			v.out_volume = 0;
			v.count = length(arg);
			v.pat += 2;
			return true;
		case 0xF3:  // a note that slides to the next note byte
			v.pending_note = arg;
			v.pending_slide = m_.byte(v.pat + 2);
			v.pat += 3;
			continue;
		case 0xF4: {  // slide the playing note
			if (v.vol_override >= 0)
				v.volume = v.vol_override;  // heard at the next envelope step
			{  // the current instrument's vibrato, at the same position
				const int64_t a = m_.instrument(v.inst);
				const int64_t idx = v.vib >= 0 ? v.vib_pos - v.vib : 0;
				const uint16_t vib = m_.word(a + 0x10);
				v.vib_delay = m_.byte(a + 0x12);
				v.vib_speed = m_.byte(a + 0x13) ? m_.byte(a + 0x13) : 256;
				v.vib = vib ? m_.base() + int16_t(vib) : -1;
				v.vib_pos = v.vib >= 0 ? v.vib + idx : 0;
			}
			const int units = m_.byte(v.pat + 2);
			start_slide(v, arg, units);
			v.f4_tick = true;
			if (!units)
				v.dma = Dma::Jump;  // at once: the sample is written again
			else
				v.next = Next::None;  // a sliding F4 cancels a sample write still due
			v.count = length(m_.byte(v.pat + 3));
			v.pat += 4;
			return true;
		}
		case 0xF6:  // the arpeggio table for the following notes, until the next F1
			v.arp_override = m_.word(v.pat + 1);
			v.pat += 3;
			continue;
		default:
			v.pat += 2;
			continue;
		}
	}
	playing_ = false;
	return false;
}

// The voice as it will be after reading its next event, the replayer's state left as it was. False
// if the song stops there.
bool MONReplayer::peek_next(const Voice &v, Voice &after) {
	const bool playing = playing_;
	const int vol = vol_master_, fade = fade_, speed = fade_speed_, count = fade_count_;
	after = v;
	after.dma = Dma::None;
	peeking_ = true;
	const bool ok = read_event(after);
	peeking_ = false;
	playing_ = playing;
	vol_master_ = vol;
	fade_ = fade;
	fade_speed_ = speed;
	fade_count_ = count;
	return ok;
}

// The playing note's period slides linearly to the note's, over units x speed ticks. The slide is
// kept as an offset from the target note's period, so an arpeggio applies on top.
void MONReplayer::start_slide(Voice &v, int note, int units) {
	const int64_t a = m_.instrument(v.inst);
	const int start = period_of(v.note, v.ntr, v.inst_base, v.inst_mask) + v.slide_off;
	v.note = note;
	v.ntr = v.tr;
	v.inst_base = m_.word(a + 2);
	v.inst_mask = period_mask(a);
	const int target = period_of(note, v.tr, v.inst_base, v.inst_mask);
	const int ticks = units * speed_;
	v.slide_left = ticks;
	v.slide_wait = true;  // the first step is on the next tick
	v.slide_start = start;
	v.slide_target = target;
	v.slide_i = 0;
	v.slide_off_prev = v.slide_off;
	v.slide_off = ticks ? start - target : 0;  // 0: at once
	v.base_period = target + v.slide_off;
}

void MONReplayer::slide(Voice &v) {
	if (!v.slide_left)
		return;
	if (v.slide_wait) {
		v.slide_wait = false;
		return;
	}
	v.slide_left--;
	v.slide_i++;
	const int n = v.slide_i + v.slide_left;  // start + (target - start) x i / n, towards zero
	const int d = v.slide_target - v.slide_start;
	const int p = v.slide_start + (d >= 0 ? 1 : -1) * (std::abs(d) * v.slide_i / n);
	v.slide_off = p - v.slide_target;
	v.base_period = p;
}

// The envelope moves before the tick's volume is computed, except on the note's first tick. True
// when the volume is to be computed again.
bool MONReplayer::envelope(Voice &v) {
	if (v.env < 0)
		return false;
	if (v.env_first) {
		v.env_first = false;
		return true;
	}
	if (++v.env_count < v.env_step)
		return false;
	v.env_count = 0;
	const int next = m_.byte(v.env + 1);
	if (!m_.build_a()) {  // $80+i: go to value i (the last value: held)
		v.env = next & 0x80 ? table_code(v.env_start, v.env + 1) : v.env + 1;
		return true;
	}
	if (next == 0x80)  // the end, held
		return true;
	if (next == 0x81) {  // $81 xx: while held, loop back xx values; past it after the release
		if (v.gate) {
			v.env += 1 - m_.byte(v.env + 2);
			return true;
		}
		v.env += 2;
		if (m_.byte(v.env + 1) == 0x80)
			return true;
	}
	v.env++;
	return true;
}

// B and C's envelope and arpeggio tables: $80+i goes to value i, which may be a code again.
int64_t MONReplayer::table_code(int64_t start, int64_t pos) const {
	for (int i = 0; i < 128 && (m_.byte(pos) & 0x80); i++)
		pos = start + (m_.byte(pos) & 0x7F);
	return pos;
}

void MONReplayer::arpeggio(Voice &v) {
	const bool f4_tick = v.f4_tick;
	v.f4_tick = false;
	if (v.arp < 0)
		return;
	int x = m_.byte(v.arp_pos);
	const bool held = v.arp_count != 0;  // this tick holds the value taken earlier
	if (!m_.build_a() && (x & 0x80)) {  // B and C: $80+i goes to value i
		v.arp_pos = table_code(v.arp, v.arp_pos);
		x = m_.byte(v.arp_pos);
	} else if (m_.build_a() && x == 0x80) {  // A: $80 xx loops back xx values (a byte position: it wraps)
		v.arp_pos = v.arp + ((v.arp_pos - v.arp - m_.byte(v.arp_pos + 1)) & 0xFF);
		x = m_.byte(v.arp_pos);
	}
	if (++v.arp_count >= v.arp_speed) {
		v.arp_count = 0;
		v.arp_pos = v.arp + ((v.arp_pos - v.arp + 1) & 0xFF);
	}
	v.arp_val = sb(x);
	// On an F4's own tick the period is recomputed (with the new slide) only if a value is taken.
	const int off = f4_tick && held ? v.slide_off_prev : v.slide_off;
	v.base_period = period_of(v.arp_note + v.arp_val, v.arp_ntr, v.inst_base, v.inst_mask) + off;
}

int MONReplayer::vibrato(Voice &v) {
	if (v.vib < 0 || v.ticks_on < v.vib_delay)
		return 0;
	int x = m_.byte(v.vib_pos);
	if (x == 0x80 && m_.build_a()) {  // $80 xx: A loops back xx values (a byte position: it wraps)
		v.vib_pos = v.vib + ((v.vib_pos - v.vib - m_.byte(v.vib_pos + 1)) & 0xFF);
		x = m_.byte(v.vib_pos);
	}
	for (int i = 0; i < 128 && x == 0x80 && !m_.build_a(); i++) {  // B and C go to value xx (maybe a code)
		v.vib_pos = v.vib + m_.byte(v.vib_pos + 1);
		x = m_.byte(v.vib_pos);
	}
	if (v.vib_count == 0)  // the offset is computed as a value is taken, and held for its ticks
		v.vib_off = sb(x) * ((v.base_period & 0xFFFF) >> 7);  // the period as an unsigned word
	if (++v.vib_count >= v.vib_speed) {
		v.vib_count = 0;
		v.vib_pos = v.vib + ((v.vib_pos - v.vib + 1) & 0xFF);
	}
	return v.vib_off;
}

void MONReplayer::do_fade() {
	if (!fade_)
		return;
	if (++fade_count_ >= fade_speed_) {
		fade_count_ = 0;
		vol_master_ += fade_;
		if (fade_ > 0 && vol_master_ >= master_) {
			vol_master_ = master_;
			fade_ = 0;
			return;
		}
	}
	// A fade-out ends on the tick before the step that would take the volume below 1: this tick is
	// written, then DMA off.
	if (fade_ < 0 && vol_master_ <= 1 && fade_count_ + 1 >= fade_speed_) {
		vol_master_ = std::max(vol_master_, 0);
		fade_ = 0;
		fade_end_ = true;
	}
}

// --- sample and waveform registers

// B and C's waveform lists: FFFD nnnn sets LEN, FFFE nnnn a period, FFFF nnnn loops back nnnn bytes.
uint32_t MONReplayer::synth_word(Voice &v) {
	for (int i = 0; i < 64; i++) {
		const uint16_t x = m_.word(v.syn_pos);
		if (x == 0xFFFD) {
			v.syn_len = m_.word(v.syn_pos + 2);
			v.syn_pos += 4;
		} else if (x == 0xFFFF) {
			v.syn_pos -= m_.word(v.syn_pos + 2);
		} else if (x == 0xFFFE) {  // FFFE nnnn: period nnnn on this step's tick
			v.syn_per = m_.word(v.syn_pos + 2);
			v.syn_pos += 4;
		} else {
			v.syn_pos += 2;
			return uint32_t(m_.base() + int16_t(x));  // a signed offset
		}
	}
	return 0;
}

// Build A's: wave numbers, FE nn ticks per wave, FF nn back nn bytes; wave n is the (LEN, offset)
// word pair n in the wave table.
void MONReplayer::synth_a_next(Voice &v) {
	for (int i = 0; i < 64; i++) {
		const int b = m_.byte(v.syn_pos);
		if (b == 0xFE) {
			v.syn_step = m_.byte(v.syn_pos + 1);
			v.syn_pos += 2;
		} else if (b == 0xFF) {
			v.syn_pos -= m_.byte(v.syn_pos + 1);
		} else {
			v.syn_pos++;
			const int64_t e = m_.wave_table() + 4 * b;
			v.syn_len = m_.word(e);
			v.syn_lc = uint32_t(m_.base() + int16_t(m_.word(e + 2)));  // a signed offset
			return;
		}
	}
}

void MONReplayer::write_loop(const Voice &v, std::vector<Write> &w) {
	const uint8_t n = uint8_t(&v - v_);
	if (v.smp_loop == 0xFFFF) {  // no loop: the replayer's 4-word silence buffer
		w.push_back({n, Reg::LC, uint32_t(m_.periods() - 0xE)});
		w.push_back({n, Reg::LEN, 4});
	} else {
		// The loop start: signed, words in A and B, bytes in C (LEN takes it off as words in all).
		const int32_t loop = (m_.build_c() ? 1 : 2) * int16_t(v.smp_loop);
		w.push_back({n, Reg::LC, uint32_t(v.smp_lc + loop)});
		w.push_back({n, Reg::LEN, uint32_t(uint16_t(v.smp_len - v.smp_loop))});
	}
}

void MONReplayer::registers(Voice &v, std::vector<Write> &w) {
	const uint8_t n = uint8_t(&v - v_);
	if (v.mute) {  // the period and volume only
		v.dma = Dma::None;
		v.next = Next::None;
		return;
	}
	if (v.synth_a) {  // LC and LEN every tick
		if (v.dma != Dma::Start && v.syn_step && ++v.syn_count >= v.syn_step) {
			v.syn_count = 0;
			synth_a_next(v);
		}
		w.push_back({n, Reg::LC, v.syn_lc});
		w.push_back({n, Reg::LEN, uint32_t(v.syn_len)});
		if (v.dma == Dma::Start)
			w.push_back({n, Reg::DMA_ON, 0});
		v.dma = Dma::None;
		return;
	}
	if (v.dma == Dma::Start) {
		if (v.synth) {
			const uint32_t lc = synth_word(v);
			w.push_back({n, Reg::LEN, uint32_t(v.syn_len)});
			w.push_back({n, Reg::LC, lc});
		} else {
			w.push_back({n, Reg::LC, v.smp_lc});
			w.push_back({n, Reg::LEN, uint32_t(v.smp_len)});
			v.next = Next::Loop;
		}
		w.push_back({n, Reg::DMA_ON, 0});
	} else if ((v.dma == Dma::Jump && !v.synth) || v.next == Next::Again) {
		// F4 at once: the sample's start again (no restart: DMA is on), twice, then the loop.
		w.push_back({n, Reg::LC, v.smp_lc});
		w.push_back({n, Reg::LEN, uint32_t(v.smp_len)});
		w.push_back({n, Reg::DMA_ON, 0});
		v.next = v.dma == Dma::Jump && !v.synth ? Next::Again : Next::Loop;
	} else if (v.next == Next::Loop) {
		write_loop(v, w);
		v.next = Next::None;
	} else if (v.synth && v.syn_step && ++v.syn_count >= v.syn_step) {
		v.syn_count = 0;
		const uint32_t lc = synth_word(v);
		w.push_back({n, Reg::LEN, uint32_t(v.syn_len)});
		w.push_back({n, Reg::LC, lc});
	}
	v.dma = Dma::None;
	if (v.syn_per >= 0) {
		v.out_period = v.syn_per;
		v.syn_per = -1;
	}
}

void MONReplayer::tick(std::vector<Write> &out) {
	if (!playing_) {
		t_++;
		return;
	}
	for (auto &w : w_)
		w.clear();
	int saved_period[4], saved_volume[4];
	for (int k = 0; k < 4; k++) {
		saved_period[k] = v_[k].out_period;
		saved_volume[k] = v_[k].out_volume;
	}
	auto stop = [&] {  // the song stops: nothing is written on this tick
		for (int k = 0; k < 4; k++) {
			v_[k].out_period = saved_period[k];
			v_[k].out_volume = saved_volume[k];
		}
		playing_ = false;
	};
	bool stopped = false;
	for (Voice &v : v_)  // first every voice whose event has ended reads the next
		if (v.on && v.count <= 0 && !read_event(v)) {
			stopped = true;
			break;
		}
	if (stopped) {
		stop();
		t_++;
		return;
	}
	do_fade();  // then the fade steps, before any volume is computed
	bool stops = false;  // a look-ahead reaches the song's stop: no look-ahead DMA off on this tick
	for (Voice &v : v_) {
		if (!v.on)
			continue;
		std::vector<Write> &w = w_[&v - v_];
		if (--v.count == 0) {
			// The event's last tick: nothing is written but DMA off before a note, or a rest's volume
			// 0 (a slide still moves on, and if it's still running now, the next note plays it again).
			v.carry_ticks = v.slide_left && !v.slide_wait ? v.slide_i + v.slide_left : -1;
			v.carry_start = v.slide_start;
			slide(v);
			if (!m_.build_a())
				v.next = Next::None;  // B: a sample's loop due now is never written (A: the next tick)
			Voice after;
			if (peek_next(v, after)) {
				if (after.rest)
					v.out_volume = 0;
				if (after.dma == Dma::Start) {
					w.push_back({uint8_t(&v - v_), Reg::DMA_OFF, 0});
					// a build A synth's wave steps on, unwritten (it matters when the list carries on)
					if (v.synth_a && v.syn_step && ++v.syn_count >= v.syn_step) {
						v.syn_count = 0;
						synth_a_next(v);
					}
				}
			} else {
				stops = true;
			}
			continue;
		}
		if (v.rest) {  // a rest writes nothing after its volume 0
			v.dma = Dma::None;
			v.next = Next::None;
			continue;
		}
		slide(v);
		arpeggio(v);
		const int off = vibrato(v);
		v.ticks_on++;
		v.out_period = v.base_period - off;
		if (envelope(v)) {  // only on a note's first tick and envelope steps
			const int env = v.env >= 0 ? m_.byte(v.env) : 0;
			v.out_volume = (((v.volume * env) >> 6) * vol_master_) >> 6;
		}
		registers(v, w);
	}
	if (stops)
		for (int k = 0; k < 4; k++)
			if (v_[k].on && v_[k].count == 0)
				w_[k].clear();  // only a look-ahead DMA off is there
	for (int k = 0; k < 4; k++) {
		Voice &v = v_[k];
		if (!v.on)
			continue;
		const uint8_t n = uint8_t(k);
		bool dma_off = false;
		for (const Write &x : w_[k])
			dma_off |= x.reg == Reg::DMA_OFF;
		if (dma_off)
			out.push_back({n, Reg::DMA_OFF, 0});
		if (v.out_period != v.reg_period) {
			out.push_back({n, Reg::PER, uint32_t(uint16_t(v.out_period))});
			v.reg_period = v.out_period;
		}
		if (v.out_volume != v.reg_volume) {
			out.push_back({n, Reg::VOL, uint32_t(v.out_volume)});
			v.reg_volume = v.out_volume;
		}
		for (const Write &x : w_[k])
			if (x.reg != Reg::DMA_OFF)
				out.push_back(x);
		if (fade_end_)  // faded out: all DMA off after this tick's writes, and the song stops
			out.push_back({n, Reg::DMA_OFF, 0});
	}
	if (fade_end_)
		playing_ = false;
	// The loop: every voice in use starts the pattern at its loop position on the same tick (a voice
	// whose list ends in F6 has none: the song stops instead).
	bool all = true;
	for (int k = 0; k < 4; k++)
		if (v_[k].on)
			all &= at_loop_[k];
	if (all) {
		if (loop_tick_ < 0)
			loop_tick_ = t_;
		else if (restart_tick_ < 0)
			restart_tick_ = t_;
	}
	std::fill(at_loop_, at_loop_ + 4, false);
	t_++;
}

}  // namespace mon
