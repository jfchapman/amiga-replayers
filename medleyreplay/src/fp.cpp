// MedleyReplay: Future Player files and their replayer (docs/Future-Player-format.md). Worked out by running the
// original programs' replayers on patched song data and comparing their sound chip writes tick by tick; the
// replayer code was never read.
#include "fp.h"

#include <algorithm>
#include <cstring>

namespace medley {

namespace {

// One period table for every note $01-$60 (after transposes); entry 0 is the start-up value.
const int kOctave[61] = {904, 856, 808, 762, 720, 678, 640, 604, 570, 538, 508, 480,
                         452, 428, 404, 381, 360, 339, 320, 302, 285, 269, 254, 240,
                         226, 214, 202, 190, 180, 170, 160, 151, 143, 135, 127, 120,
                         113, 107, 101, 95,  90,  85,  80,  76,  72,  68,  64,  60,
                         57,  53,  50,  47,  45,  42,  40,  38,  36,  34,  32,  30,  28};

int period_of(int note) {
	if (note < 0)
		return 0;
	if (note < 12)
		return kOctave[note] * 8;
	if (note < 24)
		return kOctave[note - 12] * 4;
	if (note < 36)
		return kOctave[note - 24] * 2;
	if (note < 36 + 61)
		return kOctave[note - 36];
	return 0;
}

int s8(int b) { return b & 0x80 ? b - 256 : b; }
int s16(int w) { return w & 0x8000 ? w - 65536 : w; }

const int kMaxEvents = 10000;  // commands read for one event, at most (a track that never reaches a note)
const size_t kMaxDepth = 64;   // calls and repeats deep, at most

}  // namespace

// --- the file ---

bool FPModule::probe(const uint8_t *p, size_t size) {
	if (!p || size < 32)
		return false;
	auto u32 = [p](size_t at) { return uint32_t(p[at]) << 24 | uint32_t(p[at + 1]) << 16 | uint32_t(p[at + 2]) << 8 | p[at + 3]; };
	if (u32(0) != 0x3F3 || u32(4) != 0)
		return false;
	const uint32_t first = u32(12), last = u32(16);
	if (last < first || last - first > 16)
		return false;
	const size_t hunk = 20 + 4 * size_t(last - first + 1);  // HUNK_CODE / HUNK_DATA, its length, then the hunk
	if (hunk + 8 + 12 > size)
		return false;
	const uint32_t type = u32(hunk) & 0x3FFFFFFF;
	return (type == 0x3E9 || type == 0x3EA) && !std::memcmp(p + hunk + 8 + 4, "F.PLAYER", 8);
}

bool FPModule::load(const uint8_t *p, size_t size) {
	if (!probe(p, size))
		return false;
	auto rd = [p, size](size_t at) {
		return at + 4 <= size ? uint32_t(p[at]) << 24 | uint32_t(p[at + 1]) << 16 | uint32_t(p[at + 2]) << 8 | p[at + 3] : 0u;
	};
	const uint32_t first = rd(12), last = rd(16);
	size_t at = 20 + 4 * size_t(last - first + 1);
	bool have_code = false;
	while (at + 4 <= size) {
		const uint32_t type = rd(at) & 0x3FFFFFFF;
		at += 4;
		if ((type == 0x3E9 || type == 0x3EA) && !have_code) {
			const size_t bytes = size_t(rd(at)) * 4;
			if (at + 4 + bytes > size)
				return false;
			code_.assign(p + at + 4, p + at + 4 + bytes);
			at += 4 + bytes;
			have_code = true;
		} else if (type == 0x3EC) {  // HUNK_RELOC32: groups of (count, hunk, offsets), ending in a count of 0
			for (;;) {
				const uint32_t count = rd(at);
				at += 4;
				if (!count)
					break;
				if (at + 4 + size_t(count) * 4 > size)
					return false;
				for (uint32_t i = 0; i < count; i++)
					relocs_.insert(rd(at + 4 + 4 * size_t(i)));
				at += 4 + size_t(count) * 4;
			}
		} else if (type == 0x3F2) {  // HUNK_END
			if (have_code)
				break;
		} else {
			break;
		}
	}
	if (!have_code || code_.size() < 32 || std::memcmp(code_.data() + 4, "F.PLAYER", 8))
		return false;
	title_ = text(this->u32(12));
	author_ = text(this->u32(16));
	message_ = text(this->u32(20));
	hybris_ = title_.compare(0, 6, "Hybris") == 0;

	// Songs: four track handles at +8 (each with a body pointer at its +8; 0 for an unused voice, as
	// Hybris in-game leaves voice 3 to the game's sounds), the speed at +$18 and the tempo at +$19.
	std::set<uint32_t> seen;
	for (uint32_t o : relocs_) {
		for (int k = 0; k < 4; k++) {  // o may be any of the record's track pointers
			if (o < 8 + 4 * uint32_t(k))
				continue;
			const uint32_t h = o - 8 - 4 * uint32_t(k);
			if (seen.count(h))
				continue;
			int used = 0;
			bool ok = true;
			for (int v = 0; v < 4 && ok; v++) {
				const uint32_t ptr = h + 8 + 4 * uint32_t(v);
				if (relocs_.count(ptr)) {
					ok = relocs_.count(this->u32(ptr) + 8) != 0;
					used++;
				} else {
					ok = this->u32(ptr) == 0;
				}
			}
			if (ok && used >= 2 && u8(h + 0x18) > 0 && u8(h + 0x18) < 32 && u8(h + 0x19) >= 0x20 && u8(h + 0x19) <= 0x80) {
				seen.insert(h);
				songs_.push_back(h);
			}
		}
	}
	std::sort(songs_.begin(), songs_.end());
	return !songs_.empty();
}

std::string FPModule::text(uint32_t at) const {
	std::string s;
	while (at < code_.size() && code_[at] && s.size() < 1024)
		s += char(code_[at++]);
	return s;
}

// --- the replayer ---

bool FPReplayer::running() const {
	for (const Voice &v : voice_)
		if (!v.halted)
			return true;
	return false;
}

bool FPReplayer::start(int song, uint16_t) {
	if (song < 1 || size_t(song) > m_.songs().size())
		return false;
	const uint32_t h = m_.songs()[size_t(song) - 1];
	mem_ = m_.data();
	if (mem_.size() & 1)
		mem_.push_back(0);
	silence_ = uint32_t(mem_.size());
	mem_.resize(mem_.size() + 4, 0);
	speed_ = m_.u8(h + 0x18);
	tempo_ = m_.u8(h + 0x19);
	shared_detune_ = 0;
	ticks_ = 0;
	for (int v = 0; v < 4; v++) {
		Voice &vo = voice_[v];
		vo = Voice();
		const uint32_t track = m_.u32(h + 8 + 4 * uint32_t(v));
		vo.pos = m_.u32(track + 8);
		vo.halted = track == 0;  // an unused voice
		vo.base = vo.target = period_of(0);
		vo.lc = silence_;
		vo.entered.push_back({vo.pos, m_.hybris() ? 0 : -1});  // the Imploder's first step is at start-up
	}
	// The Imploder's replayer runs the sequencer once when the song starts (the first events are read,
	// their waits counted) and steps the modulation tables, without a tick's output. Hybris's only
	// silences the voices.
	if (!m_.hybris())
		for (Voice &vo : voice_) {
			sequence(vo);
			for (Slot &sl : vo.slot)
				slot_value(sl);
		}
	return true;
}

// A top-level jump ($87): the voice has come round once it jumps to a body it entered before.
void FPReplayer::jumped(Voice &vo, uint32_t body) {
	for (const auto &e : vo.entered)
		if (e.first == body) {
			if (vo.cycle_start < 0) {
				vo.cycle_start = std::max(0, e.second);
				vo.cycle_length = std::max(1, ticks_ - e.second);
			}
			return;
		}
	if (vo.entered.size() < 256)
		vo.entered.push_back({body, ticks_});
}

// Reads commands up to the next note or rest. Returns false when the voice stops.
bool FPReplayer::events(Voice &vo, int &note, int &duration) {
	for (int n = 0; n < kMaxEvents; n++) {
		const uint32_t o = vo.pos;
		const int a = m_.u8(o), b = m_.u8(o + 1);
		if (a < 0x80) {
			vo.pos = o + 2;
			note = a;
			duration = b;
			return true;
		}
		switch (a) {
		case 0x80:  // end of a body: back to the caller; at the top level the voice stops
			if (vo.stack.empty()) {
				vo.halted = true;
				return false;
			}
			vo.pos = vo.stack.back();
			vo.stack.pop_back();
			break;
		case 0x81:  // instrument; the next note restarts every table. Hybris keeps one detune (the
		            // instrument's +14 word), set by every voice's instrument command, for voice 0.
			vo.instr = m_.u32(o + 2);
			vo.pos = o + 6;
			vo.reload = true;
			shared_detune_ = s16(m_.u16(m_.u32(vo.instr + 12) + 14)) >> 8;
			break;
		case 0x82:  // arpeggio table
			vo.arp = m_.u32(o + 2) + 8;
			vo.pos = o + 6;
			break;
		case 0x83:  // arpeggio off
			vo.arp = 0;
			vo.pos = o + 2;
			break;
		case 0x84:  // portamento speed (0 = off)
			vo.porta = m_.u16(o + 2);
			vo.pos = o + 4;
			break;
		case 0x86:  // call a track
			if (m_.u8(o + 6) == 0x80) {
				// A call with nothing after it (Hybris in-game's voice 2 calls its own track to loop): as a
				// jump, which sounds the same and doesn't pile up returns; at the top level it's the loop.
				vo.pos = m_.u32(m_.u32(o + 2) + 8);
				if (vo.stack.empty())
					jumped(vo, vo.pos);
				break;
			}
			if (vo.stack.size() >= kMaxDepth) {
				vo.halted = true;
				return false;
			}
			vo.stack.push_back(o + 6);
			vo.pos = m_.u32(m_.u32(o + 2) + 8);
			break;
		case 0x87:  // jump to a track
			vo.pos = m_.u32(m_.u32(o + 2) + 8);
			if (vo.stack.empty())
				jumped(vo, vo.pos);
			break;
		case 0x88:  // repeat n times up to $89
			if (vo.repeats.size() < kMaxDepth)
				vo.repeats.push_back({o + 2, b, b, ticks_});
			vo.pos = o + 2;
			break;
		case 0x89:
			vo.pos = o + 2;
			if (!vo.repeats.empty()) {
				Repeat &r = vo.repeats.back();
				if (--r.count > 0) {
					vo.pos = r.pos;
					// A 255-play repeat at the top level: the voice has come round (as in Medley)
					if (r.plays == 0xFF && vo.stack.empty() && r.count == 0xFE && vo.cycle_start < 0) {
						vo.cycle_start = std::max(0, r.tick);
						vo.cycle_length = std::max(1, ticks_ - r.tick);
					}
				} else {
					vo.repeats.pop_back();
				}
			}
			break;
		case 0x8B:  // the two transposes, each absolute, added together
			vo.tr_b = s8(b);
			vo.pos = o + 2;
			break;
		case 0x8C:
			vo.tr_c = s8(b);
			vo.pos = o + 2;
			break;
		case 0x8D:  // the voice halts (the original programs may release it; the songs' ripped
		            // players don't)
			vo.halted = true;
			vo.pos = o + 4;
			return false;
		default:  // $8E (resets a row counter nothing here reads) and the unused ones
			vo.pos = o + 2;
			break;
		}
	}
	vo.halted = true;
	return false;
}

void FPReplayer::sequence(Voice &vo) {
	if (vo.halted)
		return;
	if (vo.wait <= 0) {
		int note = 0, duration = 0;
		if (events(vo, note, duration)) {
			vo.wait = (duration & 0x7F) * speed_;
			if (note == 0)
				rest(vo);
			else
				start_note(vo, note, (duration & 0x80) != 0);
		}
	}
	vo.wait--;
}

void FPReplayer::load_slots(Voice &vo, uint32_t env, bool at_rest) {
	for (int k = 0; k < 4; k++) {
		const uint32_t so = env + 26 + 8 * uint32_t(k);
		const uint32_t th = m_.u32(so);
		Slot &sl = vo.slot[k];
		// A table keeps running through a rest if it's the same one, and through a note if it's
		// free-running (flag bit 0) and no instrument command came since.
		if (th && sl.on && sl.handle == th && (at_rest || ((m_.u8(so + 6) & 1) && !vo.reload)))
			continue;
		sl = Slot();
		if (!th)
			continue;
		sl.on = true;
		sl.handle = th;
		sl.table = m_.u32(th + 8);
		sl.length = m_.u16(th + 12);
		sl.shift = m_.u8(so + 4) & 15;
		sl.delay = m_.u8(so + 5);
		sl.flags = m_.u8(so + 6);
		sl.invert = m_.u8(so + 7) != 0;
		sl.wait = sl.flags & 1 ? 0 : sl.delay;
	}
}

void FPReplayer::start_note(Voice &vo, int note, bool tie) {
	if (!vo.instr)
		return;
	const uint32_t W = m_.u32(m_.u32(vo.instr + 8) + 10);
	const uint32_t E = m_.u32(vo.instr + 12);
	vo.wave = W;
	vo.raw = note;
	vo.note = note + vo.tr_b + vo.tr_c + s8(m_.u8(W + 17));
	vo.target = period_of(vo.note);
	if (!vo.porta)
		vo.base = vo.target;
	if (tie) {
		vo.reload = false;
		if (m_.hybris())  // Hybris: a tie restarts the tables that aren't free-running, without their delay
			for (Slot &sl : vo.slot)
				if (sl.on && !(sl.flags & 1))
					sl.index = sl.wait = 0;
		return;
	}
	vo.env = E;
	// The level restarts at the attack rate when the release pair's second byte (+25) is non-zero; with
	// 0 a higher level carries on and the attack rises from there.
	vo.level = m_.u8(E + 25) ? m_.u8(E + 18) : std::max(vo.level, int(m_.u8(E + 18)));
	vo.stage = 0;
	load_slots(vo, E, false);
	vo.reload = false;
	vo.arp_index = 0;
	const uint32_t start = m_.u32(W + 8);
	const int length = m_.u16(W + 12), flags = m_.u8(W + 16);
	vo.lc = start;
	vo.len = std::max(1, flags & 1 && !(flags & 2) ? length / 4 : length / 2);
	vo.oneshot = flags & 2 ? 1 : 0;
}

// A rest re-applies the current instrument without sounding it: the envelope releases with this
// instrument's record, the pitch is worked out again from the last note with the current transposes, and
// a one-shot instrument goes over to the silent loop.
void FPReplayer::rest(Voice &vo) {
	const uint32_t W = vo.instr ? m_.u32(m_.u32(vo.instr + 8) + 10) : 0;
	vo.note = vo.raw + vo.tr_b + vo.tr_c + (W ? s8(m_.u8(W + 17)) : 0);
	vo.target = period_of(vo.note);
	if (!vo.porta)
		vo.base = vo.target;
	if (!vo.env || !vo.instr)
		return;
	vo.env = m_.u32(vo.instr + 12);
	load_slots(vo, vo.env, true);
	if (vo.stage != 5)
		vo.stage = 4;
	if (m_.u8(W + 16) & 2) {
		vo.lc = silence_;
		vo.len = 2;
		vo.oneshot = 0;
	}
}

int FPReplayer::slot_value(Slot &sl) {
	if (!sl.on)
		return 0;
	if (sl.wait > 0) {
		sl.wait--;
		return 0;
	}
	if (sl.index >= sl.length) {
		if (sl.flags & 0x80)  // played once
			return 0;
		sl.index = 0;
	}
	const int v = s8(m_.u8(sl.table + uint32_t(sl.index))) * (1 << sl.shift);
	sl.index++;
	return sl.invert ? -v : v;
}

// The envelope: four (rate, target) byte pairs at +18. Stage 0 rises, 1 falls, 2 rises or falls
// (rate bit 7: falls), 3 holds; 4 is the release (falling to 0), 5 its end. Moving the wrong way for a
// target means going there at once.
void FPReplayer::env_step(Voice &vo) {
	const uint32_t E = vo.env;
	auto rate = [&](int k) { return int(m_.u8(E + 18 + 2 * uint32_t(k))); };
	auto target = [&](int k) { return int(m_.u8(E + 19 + 2 * uint32_t(k))); };
	int L = vo.level, st = vo.stage;
	while (st < 3 && L == target(st))
		st++;
	if (st == 3 || st == 5) {
		vo.stage = st;
		return;
	}
	int r = rate(st == 4 ? 3 : st);
	const int T = st == 4 ? 0 : target(st);
	bool up = st == 0 || st == 2;
	if (st == 2 && (r & 0x80)) {
		up = false;
		r &= 0x7F;
	}
	if (up)
		L = L > T ? T : std::min(L + r, T);
	else
		L = L < T ? T : std::max(L - r, T);
	if (L == T)
		st = st == 4 ? 5 : st + 1;
	vo.level = L;
	vo.stage = st;
}

void FPReplayer::tick(std::vector<Write> &out) {
	for (Voice &vo : voice_)  // every voice's sequencer step comes before any voice's output
		sequence(vo);
	for (int v = 0; v < 4; v++) {
		Voice &vo = voice_[v];
		if (!vo.env)
			continue;
		const uint32_t E = vo.env;
		if (vo.porta && vo.base != vo.target)
			vo.base = vo.base > vo.target ? std::max(vo.base - vo.porta, vo.target) : std::min(vo.base + vo.porta, vo.target);
		int per = vo.base;
		if (vo.arp) {
			int a = m_.u8(vo.arp + uint32_t(vo.arp_index));
			if (a == 0x80) {  // back to the start, which plays this tick without moving on
				vo.arp_index = 0;
				a = m_.u8(vo.arp);
			} else {
				vo.arp_index++;
			}
			per = period_of(vo.note + s8(a));
		}
		if (!m_.hybris())
			per += s16(m_.u16(E + 14)) >> 8;  // the instrument's own detune
		else if (v == 0)
			per += shared_detune_;
		per += slot_value(vo.slot[0]) + slot_value(vo.slot[1]);
		const int window = slot_value(vo.slot[2]) + slot_value(vo.slot[3]);
		if (vo.oneshot) {  // the sample on its first tick, then the silent loop (until the next note)
			if (vo.oneshot > 1) {
				vo.lc = silence_;
				vo.len = 2;
			} else {
				vo.oneshot = 2;
			}
		} else if (vo.slot[2].on || vo.slot[3].on) {
			vo.lc = m_.u32(vo.wave + 8) + uint32_t((2 * window) & 0x1FF);
		}
		const int vol = (vo.level * m_.u8(E + 8) * 255) >> 18;
		out.push_back(Write{uint8_t(v), Reg::LC, vo.lc});
		out.push_back(Write{uint8_t(v), Reg::LEN, uint32_t(vo.len)});
		out.push_back(Write{uint8_t(v), Reg::PER, uint32_t(std::clamp(per, 0, 0xFFFF))});
		out.push_back(Write{uint8_t(v), Reg::VOL, uint32_t(vol)});
		out.push_back(Write{uint8_t(v), Reg::DMA_ON, 0});
		env_step(vo);
	}
	ticks_++;
}

}  // namespace medley
