// MedleyReplay: the replayer (docs/Medley-format.md).
#include "replayer.h"

#include <algorithm>

namespace medley {

namespace {

// Notes $30-$3B (the base octave, 32-byte synth buffer).
const int kPeriods[12] = {480, 452, 428, 404, 381, 360, 339, 320, 302, 285, 269, 254};

// Type 3 (samples): periods for effective notes $01-$3D.
const int kSamplePeriods[61] = {
	904, 856, 808, 762, 720, 678, 640, 604, 570, 538, 508, 480,
	452, 428, 404, 381, 360, 339, 320, 302, 285, 269, 254, 240,
	226, 214, 202, 190, 180, 170, 160, 151, 143, 135, 127, 120,
	113, 107, 101, 95,  90,  85,  80,  76,  72,  68,  64,  60,
	57,  53,  50,  47,  45,  42,  40,  38,  36,  34,  32,  30,
	28};

const uint32_t kBufferBytes = 32;

// The table types 0, 1 and 3 use, for an index k (type 3: the note; types 0 and 1: the note moved
// down two octaves, and an octave more per halving of the waveform's length below 64 bytes): k 1-61
// from kSamplePeriods, each octave below doubling. (Above 61 the original reads past its table:
// garbage, on notes the songs don't play; here the octave above halves.)
int table_period(int k) {
	int shift = 0;
	while (k < 1) {
		k += 12;
		shift++;
	}
	int down = 0;
	while (k > 61) {
		k -= 12;
		down++;
	}
	return (kSamplePeriods[k - 1] << shift) >> down;
}

// Song byte 34's detune patterns 1-5 (period offsets), per voice, one step per byte 35 ticks from
// the song's start (byte 35 = 0: the first step for ever). Measured in the harness.
const int kDetune[5][4][4] = {
	{{1, 0, 1, 0}, {1, 0, 1, 0}, {0, 1, 0, 1}, {0, 1, 0, 1}},
	{{0, 1, 0, 1}, {1, 0, 1, 0}, {2, -1, 2, -1}, {-1, 2, -1, 2}},
	{{0, 1, 2, -1}, {1, 2, -1, 0}, {2, -1, 0, 1}, {-1, 0, 1, 2}},
	{{0, 1, 2, 1}, {0, -1, -2, -1}, {-2, -1, 0, -1}, {2, 1, 0, 1}},
	{{-2, -1, 0, 1}, {-1, 0, 1, 2}, {0, 1, 2, -1}, {1, 2, -1, -2}},
};

// Arithmetic shift right, rounding down (as the 68000's ASR does) whatever the compiler does.
inline int asr(int x, int n) { return x >= 0 ? x >> n : -((-x + (1 << n) - 1) >> n); }

// The volume scalings: velocity, voice and master volume (V 0-63, 63 = unchanged).
inline int scale(int l6, int v) {
	if (l6 <= 0)
		return 0;
	v &= 63;  // the settings wrap: $40 is 0 (the quietest), not 64
	return std::min(l6, l6 * v / 63 + 1);
}

// Generator byte 7: the values that start a generator at D, falling, instead of at 0, rising.
// Measured for all 256 values (the same for every note, type and depth tried); no rule found.
bool starts_high(int b) {
	return (b >= 7 && b <= 9) || b == 13 || (b >= 15 && b <= 78) || (b >= 190 && b <= 192) ||
	       (b >= 194 && b <= 196) || b == 228;
}

inline int log2_of(int n) {
	int k = 0;
	while ((1 << (k + 1)) <= n)
		k++;
	return k;
}

}  // namespace

Replayer::Replayer(const Module &module) : m_(module) {}

double Replayer::tick_seconds() const {
	const int tempo = song_ ? song_->tempo : 0x40;
	return (tempo * 256 + 1) / 709379.0;
}

bool Replayer::running() const {
	for (const Voice &v : voice_)
		if (v.active && !v.ended)
			return true;
	return false;
}

bool Replayer::start(int song, uint16_t counter) {
	if (song < 1 || size_t(song) >= m_.songs().size())
		return false;
	song_ = &m_.songs()[size_t(song)];
	mem_ = m_.data();
	if (mem_.size() & 1)
		mem_.push_back(0);
	silence_ = uint32_t(mem_.size());
	mem_.resize(mem_.size() + 4, 0);
	buffers_ = uint32_t(mem_.size());
	mem_.resize(mem_.size() + 4 * kBufferBytes, 0);
	counter_ = uint16_t(counter - 1);  // the first tick counts it up
	random_ = 0;
	draws_ = 0;
	reset_voices();
	return true;
}

// The song's voices as at its start.
void Replayer::reset_voices() {
	ticks_ = 0;
	for (int v = 0; v < 4; v++) {
		Voice &vo = voice_[v];
		vo = Voice();
		const int t = song_->track[v];
		if (t > 0 && size_t(t) < m_.tracks().size() && m_.tracks()[size_t(t)]) {
			vo.active = true;
			vo.top = vo.pos = m_.tracks()[size_t(t)];
			vo.instrument = song_->voice_instrument[v] ? song_->voice_instrument[v] : song_->instrument ? song_->instrument : 1;
			vo.random = song_->wait_min[v] ? 1 : 0;  // the song's first tick is as 3 ticks after an end
		}
	}
}

// Whether nothing but repeat ends and the end of the voice's own track comes after 'at' (so a
// repeat that ends there is how the voice goes on: in a looping song, or one of 255 plays).
bool Replayer::ends_track(const Voice &vo, uint32_t at) const {
	for (const Frame &f : vo.stack)
		if (f.call)
			return false;
	for (int guard = 0; guard < 64; guard++, at += 2) {
		const uint8_t a = u8(at);
		if ((a & 0x8F) == 0x80)
			return true;
		if ((a & 0x8F) != 0x87)
			return false;
	}
	return false;
}

// Song bytes 38-45: the minimum and range of a random wait (range 0: no limit).
int Replayer::random_wait(int v) {
	return song_->wait_min[v] + ((draw() >> 4) & ((song_->wait_range[v] - 1) & 0xFF));
}

uint16_t Replayer::draw() {
	draws_++;
	random_ = uint16_t(random_ + counter_);
	return random_;
}

void Replayer::read_track(int v) {
	Voice &vo = voice_[v];
	for (int guard = 0; guard < 4096; guard++) {
		// A random-wait voice (song bytes 38-45, with a minimum) moves on only every 4th tick: on the
		// first after its track ends (or the song's first tick) it draws a wait of W units; 4W - 4
		// ticks later it chooses: its track's first pair, whatever its command, gives n, and one of
		// the next n pairs, at random, names a track b, which is called, its first note read on the
		// next tick. The called track's end is the voice track's end (the pairs after the n are never
		// read); without a track b, the voice's track ends on that next tick. From its track's end to
		// that note the voice holds its sound (see update).
		if (vo.random == 1) {
			const int off = ticks_ & 3;  // every 4th tick from the song's start (msplay starts songs on them)
			if (off) {
				vo.wait = 4 - off;
				return;
			}
			vo.random = 2;
			vo.wait = random_wait(v) * 4 - 4;
			if (vo.wait > 0)
				return;
		}
		if (vo.random == 2) {
			vo.pos = vo.top;
			const uint8_t n = u8(vo.pos + 1);
			const uint32_t k = (draw() >> 4) & ((n - 1) & 0xFF);
			const uint8_t b = u8(vo.pos + 2 + 2 * k + 1);
			vo.random = 3;
			if (b && size_t(b) < m_.tracks().size() && m_.tracks()[b]) {
				Frame f;
				f.call = f.ends = true;
				vo.stack.push_back(f);
				vo.pos = m_.tracks()[b];
				vo.random = 4;
			}
			vo.wait = 1;
			return;
		}
		const bool empty = vo.random == 3;
		if (vo.random == 4)
			vo.random = 0;  // the chosen track's first note
		const uint8_t a = empty ? 0x80 : u8(vo.pos), b = empty ? 0 : u8(vo.pos + 1);
		vo.pos += 2;
		if (a >= 0x80) {
			switch (a & 0x8F) {  // only the low nibble counts: $90-$FF are $80-$8F
			case 0x80: {
				// End of a track: back to the caller, else the end of the voice's track.
				bool returned = false;
				while (!vo.stack.empty()) {
					const Frame f = vo.stack.back();
					vo.stack.pop_back();
					if (f.call) {
						vo.pos = f.pos;
						returned = !f.ends;
						break;
					}
				}
				if (returned)
					break;
				if (song_->wait_min[v]) {  // random waits (a range alone does nothing)
					vo.random = 1;
					vo.wait = 1;
					vo.loops++;
					cycle(vo, 0, ticks_ + 3);
					return;
				}
				if (song_->loop) {
					vo.pos = vo.top;
					vo.loops++;
					cycle(vo, 0, ticks_);
					break;
				}
				vo.ended = true;
				return;
			}
			case 0x82:
				vo.velocity = b;
				break;
			case 0x83:
				if (b)  // instrument 0 leaves the current one; numbers are 7 bits ($81 is 1)
					vo.instrument = b & 0x7F;
				break;
			case 0x84:
				// Random choice: one of the next b pairs, whatever it holds, is a call to the track
				// named by its second byte, and the voice then goes on after the b pairs. The call goes
				// to the track table's start plus that track's entry (its offset from the entry
				// itself), 4 bytes per track number short of the track: into the record before, whose
				// zero name padding reads as nothing. An entry of 0 (a missing track) makes no call: the
				// voice plays on from the b pairs themselves.
				if (b && calls(vo) < 8) {
					const uint32_t k = (draw() >> 4) & uint32_t(b - 1);
					const uint8_t t = u8(vo.pos + 2 * k + 1);
					const uint32_t end = vo.pos + 2 * uint32_t(b);
					const uint32_t at = m_.track_table() + 4 * uint32_t(t);
					const uint32_t offset = uint32_t(u8(at) << 24 | u8(at + 1) << 16 | u8(at + 2) << 8 | u8(at + 3));
					if (offset) {
						vo.stack.push_back(Frame{true, end, 0});
						vo.pos = m_.track_table() + offset;
					}
				}
				continue;
			case 0x85:
				// Calls nest 8 deep; a call past that is skipped.
				if (b && size_t(b) < m_.tracks().size() && m_.tracks()[b] && calls(vo) < 8) {
					vo.stack.push_back(Frame{true, vo.pos, 0});
					vo.pos = m_.tracks()[b];
				}
				continue;
			case 0x86:
				vo.stack.push_back(Frame{false, vo.pos, b, b, ticks_});
				break;
			case 0x87:
				if (!vo.stack.empty() && !vo.stack.back().call) {
					Frame &f = vo.stack.back();
					const uint32_t next = vo.pos;
					const bool again = f.count == 0 || --f.count > 0;
					if (again) {
						vo.pos = f.pos;
						if ((f.plays == 0 || f.plays == 0xFF || song_->loop) && ends_track(vo, next))
							cycle(vo, f.tick, ticks_);  // for the song's length: see cycle_start()
					} else {
						vo.stack.pop_back();
					}
				}
				break;
			case 0x88:
				vo.transpose = int8_t(b);
				break;
			default:
				break;
			}
			continue;
		}
		// A note (0 = note off) and its length.
		int len = b & 0x7F;
		const bool tie = (b & 0x80) != 0;
		if (len == 0) {
			if (!tie)
				continue;
			len = 256;
		}
		trigger(v, a, tie);
		vo.wait = len;
		return;
	}
	vo.ended = true;  // a track that never reaches a note
}

void Replayer::trigger(int v, int note, bool tie) {
	Voice &vo = voice_[v];
	vo.started = true;
	vo.slow = 0;  // song byte 32's count starts again at every note, note off and tie
	if (note == 0) {
		if (vo.env_phase != 2)
			vo.held_phase = vo.env_phase;
		vo.env_phase = 2;
		vo.rebuild = true;  // a note off rebuilds the synth buffer too
		return;
	}
	const Instrument *in = size_t(vo.instrument) < m_.instruments().size() ? &m_.instruments()[size_t(vo.instrument)] : nullptr;
	vo.raw_note = note;  // the transposes are added every tick (update)
	if (tie) {
		// A tie carries the note on; after a note off it goes back to the attack, from the
		// level the release has reached.
		if (vo.env_phase == 2)
			vo.env_phase = vo.held_phase;
		vo.rebuild = true;  // the new pitch may need another buffer length
		return;
	}
	vo.note_velocity = vo.velocity;
	vo.wave_note = -1;
	vo.level = 0;
	vo.env_phase = 0;
	vo.rebuild = true;
	vo.last_offset = -1;
	vo.sample_started = false;
	for (int k = 1; k < 5; k++) {
		Gen &g = vo.gen[k];
		const Block &bl = in ? in->block[k] : Block();
		if (bl.hold) {
			// Free-running from the song's start: notes don't restart it, whatever played in this
			// slot before; it only takes this instrument's delay.
			g.delay = bl.delay;
			continue;
		}
		if (bl.target == 0)
			continue;  // an unused slot keeps (and freezes) whatever ran in it before, direction too
		g.rising = true;
		g.stopped = false;
		g.delay = bl.delay;
		// A delayed vibrato waits at its centre (no offset); everything else waits at 0.
		g.y = (bl.delay && bl.target == 1) ? bl.w[2] / 2 : 0;
		if (starts_high(bl.start)) {  // falling, from D (a delayed vibrato from its centre)
			if (!(bl.delay && bl.target == 1))
				g.y = bl.w[2];
			g.rising = false;
		}
	}
}

// What a generator's target sees this tick.
int Replayer::effective(const Block &b, const Gen &g) const {
	const int d = b.w[2];
	int e = g.y;
	if (b.square)
		e = g.rising ? 0 : d;
	if (b.invert)
		e = d - e;
	return e;
}

void Replayer::update(int v, std::vector<Write> &out) {
	Voice &vo = voice_[v];
	if (!vo.started || size_t(vo.instrument) >= m_.instruments().size())
		return;
	if (vo.ended || vo.random) {
		// A finished voice freezes: its last registers, written again every tick. So does a
		// random-wait voice from its track's end to its next note.
		for (const Write &w : vo.last)
			out.push_back(w);
		return;
	}
	const Instrument &in = m_.instruments()[size_t(vo.instrument)];
	if (!in.present)
		return;

	// Song byte 32 slows the envelope and the generators: they move on the note's first tick and
	// then every (byte 32 + 1)th tick.
	const bool moves = vo.slow == 0;
	vo.slow = vo.slow >= (song_->slow > 0x80 ? 0 : song_->slow) ? 0 : vo.slow + 1;  // above $80: as 0

	// The volume envelope (block 0).
	const Block &env = in.block[0];
	const int l1 = env.w[0], l2 = env.w[1];
	if (!moves) {
	} else if (vo.env_phase == 0) {
		vo.level += env.w[2];
		if (vo.level >= l1) {
			vo.level = l1;
			vo.env_phase = 1;
		}
	} else if (vo.env_phase == 1) {
		vo.level = std::max(l2, vo.level - env.w[3]);  // below the sustain level: straight to it
	} else {
		vo.level = std::max(0, vo.level - env.w[4]);
	}

	// The generators.
	for (int k = 1; k < 5; k++) {
		const Block &b = in.block[k];
		Gen &g = vo.gen[k];
		if (b.target == 0 || !moves)
			continue;
		if (g.delay > 0) {
			g.delay--;
			continue;
		}
		if (g.stopped)
			continue;
		const int d = b.w[2];
		if (g.rising) {
			g.y += b.w[3];
			if (g.y >= d) {
				g.y = d;
				g.rising = false;
			}
		} else {
			g.y -= b.w[4];
			if (g.y <= 0) {
				g.y = 0;
				g.rising = true;
				g.stopped = b.once != 0;
			}
		}
	}

	// Pitch. The transposes apply to the sounding note at once (a $88 before a note off moves it).
	// Notes are bytes, so transposes wrap (a note past $6B reads past the period tables in the
	// original, which a library can't copy; it only happens on inaudible notes in the songs seen).
	vo.note = (vo.raw_note + vo.transpose + in.transpose + song_->transpose) & 0xFF;
	const int n = vo.note;
	const int rel = n - 0x30;
	const int q = rel >= 0 ? rel / 12 : -((-rel + 11) / 12);
	const int p = kPeriods[((rel % 12) + 12) % 12];
	const int s = std::max(0, -q), up = std::max(0, q);
	int period = 0;
	uint32_t lc = silence_;
	int len_words = 2;
	int wave_len = 0, wave_class = 0;
	uint32_t wave_at = 0;

	auto pick_wave = [&]() {
		// Types 0, 1 and 3: the waveform for the note's band (osc bytes 5-11), else byte 4.
		vo.wave_note = n;
		// The bands start at $26: $26-$31 byte 6, $32-$3D byte 7, and so on (the period stays
		// above 226).
		const int wr = vo.wave_note - 0x26;
		const int wq = wr >= 0 ? wr / 12 : -((-wr + 11) / 12);
		int w = in.wave[0];
		for (int j = 1; j <= 7 && j <= wq + 2; j++)
			if (in.wave[j])
				w = in.wave[j];
		if (size_t(w) < m_.waves().size() && m_.waves()[size_t(w)].present) {
			wave_at = m_.waves()[size_t(w)].data;
			wave_len = m_.waves()[size_t(w)].length;
			wave_class = m_.waves()[size_t(w)].size_class;
		}
	};

	switch (in.type) {
	case 2: {
		period = p << s;
		break;
	}
	case 0:
	case 1:
	case 3: {  // type 3 (a sample, played once) picks and tunes its waveform as type 0 does
		pick_wave();
		// Tuned by the waveform's size class, not its length: class c is an octave below c - 1, and
		// type 1 (half the wave sounds) an octave lower again. Classes above 7 read outside the period
		// table in the original (no waveform has one); the table is extended by octaves here.
		if (wave_len > 0)
			period = table_period(n - 12 * (wave_class + (in.type == 1 ? 1 : 0)));
		break;
	}
	default:
		break;
	}

	if (song_->detune >= 1 && song_->detune <= 5) {
		const int step = song_->detune_ticks ? (ticks_ / song_->detune_ticks) & 3 : 0;
		period += kDetune[song_->detune - 1][v][step];
	}

	// Pitch offsets scale with the note's octave for type 2, and as for the lowest octave (shift 4)
	// for the other types, whatever the note and waveform.
	const int so = in.type == 2 ? s : 4;
	int volume_level = vo.level;
	int offset4 = in.offset, steps7 = in.steps, window = 0, pitch = 0;
	// Type 1's window: osc byte 1 and the target 3 generators' high bytes, added up (a 16-bit word, x 256).
	int position = in.window << 8;
	const int window_shift = 9 + wave_class;  // by the size class too
	for (int k = 1; k < 5; k++) {
		const Block &b = in.block[k];
		if (b.target == 0)
			continue;
		const int e = effective(b, vo.gen[k]);
		switch (b.target >= 7 ? 7 : b.target) {  // targets 8-255 act as 7
		case 1:
			pitch += asr(b.w[2] / 2 - e, 8);
			break;
		case 2:
			volume_level -= e;
			break;
		case 3:
			position += e & 0xFF00;  // only the high byte counts
			break;
		case 4:
			offset4 += e >> 8;
			break;
		case 5:
			pitch += asr(e, 5);
			break;
		case 6:
			pitch -= asr(e, 5);
			break;
		case 7:
			steps7 += e >> 8;
			break;
		default:
			break;
		}
	}
	// The vibratos and slides, each cut to 1/16 of a period unit, added up, shifted by the octave
	// and rounded once.
	period += asr(pitch << so, 4);

	int vol = std::clamp(volume_level, 0, 0xFFFF) >> 10;
	vol = scale(vol, vo.note_velocity >> 1);
	vol = scale(vol, song_->volume[v]);
	vol = scale(vol, song_->master);

	switch (in.type) {
	case 2: {
		const int w = in.wave[0];
		const int o = offset4 & 63;
		if (vo.rebuild || o != vo.last_offset) {
			vo.rebuild = false;
			vo.last_offset = o;
			if (size_t(w) < m_.waves().size() && m_.waves()[size_t(w)].present) {
				const Wave &wv = m_.waves()[size_t(w)];
				// The two read positions step on, masked by the header's length - 1 at every step (for a
				// power of two, as every real waveform is, that is a plain wrap; 48 gets stuck in 0-15).
				const int mask = (wv.header_length - 1) & 0xFFFF;
				const int m = steps7 & 0xFF;
				const int hi = (m >> 4) ? (m >> 4) : 16, lo = (m & 15) ? (m & 15) : 16;
				const int bytes = int(kBufferBytes) >> std::min(up, 4);
				uint8_t *buf = &mem_[buffer_offset(v)];
				int pa = 0, pc = 0;
				for (int i = 0; i < bytes; i++) {
					const int a = int8_t(u8(wv.data + uint32_t((pa + o) & mask)));
					const int c = int8_t(u8(wv.data + uint32_t(pc)));
					buf[i] = uint8_t(a + c);
					pa = (pa + (hi << up)) & mask;
					pc = (pc + (lo << up)) & mask;
				}
			}
		}
		lc = buffer_offset(v);
		len_words = std::max(1, 16 >> up);
		break;
	}
	case 0:
		lc = wave_at;
		len_words = std::max(1, wave_len / 2);
		break;
	case 1:
		window = 2 * (int16_t(uint16_t(position)) >> window_shift);
		lc = wave_at + uint32_t(window & std::max(0, wave_len / 2 - 1));
		len_words = std::max(1, wave_len / 4);
		break;
	case 3:
		if (!vo.sample_started) {
			vo.sample_started = true;
			lc = wave_at;
			len_words = std::max(1, wave_len / 2);
		} else {
			lc = silence_;
			len_words = 2;
		}
		break;
	default:
		break;
	}

	const size_t first = out.size();
	put(out, v, Reg::LC, lc);
	put(out, v, Reg::LEN, uint32_t(len_words));
	put(out, v, Reg::PER, uint32_t(period & 0xFFFF));
	put(out, v, Reg::VOL, uint32_t(vol));
	put(out, v, Reg::DMA_ON, 0);
	vo.last.assign(out.begin() + std::ptrdiff_t(first), out.end());
}

void Replayer::tick(std::vector<Write> &out) {
	if (!song_)
		return;
	counter_++;
	for (int v = 0; v < 4; v++) {
		Voice &vo = voice_[v];
		if (vo.active && !vo.ended && vo.wait <= 0)
			read_track(v);
	}
	for (int v = 0; v < 4; v++) {
		Voice &vo = voice_[v];
		if (!vo.active)
			continue;
		update(v, out);
		if (vo.wait > 0)
			vo.wait--;
	}
	ticks_++;
}

}  // namespace medley
