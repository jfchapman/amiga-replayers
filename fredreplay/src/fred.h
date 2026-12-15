// FredReplay: the Fred Editor replayer (the FredMon rips). docs/Fred-format.md describes the format
// and the replayer's behaviour.
#pragma once

#include <cstddef>
#include <set>
#include <cstdint>
#include <string>
#include <vector>

namespace fred {

enum class Reg : uint8_t { LC, LEN, PER, VOL, DMA_ON, DMA_OFF };

struct Write {
	uint8_t channel;
	Reg reg;
	uint32_t value;  // LC: byte offset into Replayer::memory()
};

// Where things are in the replayer's memory: a silent block, the voices' synth buffers, then the file.
const uint32_t kSilence = 0;
const uint32_t kWaves = 0x80;  // 64 bytes per voice
const uint32_t kData = 0x200;

// A rip: the replayer's program, its variables and the song data, as one block. Offsets are from the
// start of the file.
class Module {
public:
	bool load(const uint8_t *data, size_t size);
	static bool probe(const uint8_t *data, size_t size);

	const std::vector<uint8_t> &data() const { return d_; }
	int songs() const { return nsongs_; }

	// Reads, 0 outside the data.
	uint8_t byte(int64_t o) const { return o >= 0 && o < int64_t(d_.size()) ? d_[size_t(o)] : 0; }
	uint16_t word(int64_t o) const { return uint16_t(byte(o) << 8 | byte(o + 1)); }
	uint32_t longword(int64_t o) const { return uint32_t(word(o)) << 16 | word(o + 2); }

	uint16_t period(int n) const { return word(periods_ + 2 * n); }
	int speed(int song) const { return byte(header_ + 3 + song); }
	int64_t track(int song, int voice) const { return table_ + word(table_ + 8 * song + 2 * voice); }
	int64_t patterns() const { return patterns_; }
	// Where voice v's synth buffer is in the file's variables (a memory-dump rip holds what it had).
	int64_t buffer(int v) const { return header_ + 0x7A + 0x80 * v + 0x40; }
	// Byte off of instrument i's record; i = -1 is "no instrument" (see the format doc).
	uint8_t instrument(int i, int off) const;
	// Where the header's offsets count from, relative to the file's start (0 but in one rip).
	int64_t origin() const { return origin_; }
	// Build 0012's volume scale ($FFFF = full), -1 in the other builds.
	int volume_scale() const { return volume_scale_; }
	// Text in the file: the replayer's credit (two builds have one after the jump table), and messages left in
	// unused instrument space. Lines separated by "\n"; empty if there are none. (Rips keep no names: the
	// editor's packer leaves out its instrument names.)
	const std::string &message() const { return message_; }

private:
	bool pattern_ok(int64_t a) const;
	bool instrument_ok(int64_t base, int i) const;
	int64_t find_origin(int64_t ins, int64_t pat) const;
	std::set<int> used_instruments(int64_t ins_shift_pat) const;
	void find_message();

	std::vector<uint8_t> d_;
	int64_t periods_ = 0, header_ = 0, table_ = 0, patterns_ = 0, instruments_ = 0, origin_ = 0;
	int nsongs_ = 0;
	int volume_scale_ = -1;
	std::string message_;
};

class Replayer {
public:
	explicit Replayer(const Module &m) : m_(m) {}

	// Starts a song (0-based, the file's own numbering). False if it can't play.
	bool start(int song);
	// One tick: the register writes it makes, appended to out.
	void tick(std::vector<Write> &out);
	// Seconds per tick: a PAL frame.
	static double tick_seconds();

	const std::vector<uint8_t> &memory() const { return mem_; }
	bool running() const { return !stopped_; }
	// The song's loop: loop_tick is the first tick on which every voice starts the track entry its
	// track loops to, restart_tick the next such tick (where the song repeats). -1 until found.
	int loop_tick() const { return loop_tick_; }
	int restart_tick() const { return restart_tick_; }
	// The first tick on which a track went back to its loop point, -1 until one has.
	int first_return_tick() const { return first_return_; }
	// A song left unfinished in the editor (every voice an untouched track block, see start()): the
	// tick on which the last voice reached the block's empty positions, -1 until then (or never).
	int end_tick() const { return end_tick_; }

private:
	struct Voice {
		int n = 0;
		int64_t track = 0;
		int tpos = 0;          // byte offset in the track of the next entry
		int loop_target = -1;  // where the track loops to, -1 = it doesn't
		// An editor track block saved without an end mark (255 entries, then a loop to the start):
		// the entry from which the rest are all pattern 0, -1 if the track isn't one. 0 = an idle voice.
		int empty_from = -1;
		bool reached_empty = false;
		int64_t pp = 0;        // the next pattern byte
		int counter = 0;
		int ins = -1;  // current instrument, -1 = none yet
		bool active = false;
		bool new_ins = false;  // $83 in the row being read
		// $81 read since the last note, and its target period
		bool porta = false;
		int porta_target = 0;
		// a running slide
		bool sliding = false;
		// (The step counter starts the song at -1: a slide started by an $81 with no note after it, before
		// any slide has started at a note, takes one step more.)
		int slide_delay = 0, slide_n = 0, slide_k = -1, slide_start = 0, slide_target = 0, slide_note = 0;
		int note = 0, next_note = -1;
		bool loop_pending = false;
		uint16_t loop = 0, length = 0;
		int env = 0, phase = 0, sus = 0;
		// vibrato: delay, step (a byte) and limit copied at the note; a byte counter, stepping back
		// after the limit, and the offset's sign
		int vdelay = 0, vstep = 0, vlimit = 0, vcount = 0, voff = 0;
		bool vback = false, vneg = false;
		int arp_i = 0, arp_c = 0;
		// pulse synth state, reset only by a note with $83 in its row (or with +$2E bit 1)
		int pos = 0, pdir = 1, pc = 0, pdelay = 0, turns = 0;
		// blend (type 2) state, reset by a note with $83 in its row (or with +$2E bit 3)
		int bpos = 0;  // (before any reset: 0, as the original's variables start)
		int bdir = 1, bdelay = 0, bturns = 0;
	};

	bool next_pattern(Voice &v);
	void voice_tick(Voice &v, std::vector<Write> &w);
	void read_row(Voice &v, std::vector<Write> &w);
	void note_on(Voice &v, int note, std::vector<Write> &w);
	void effects(Voice &v, std::vector<Write> &w);
	void pulse(Voice &v);
	void blend(Voice &v);
	int per(int ins, int note) const;
	uint8_t rec(const Voice &v, int off) const { return m_.instrument(v.ins, off); }

	const Module &m_;
	std::vector<uint8_t> mem_;
	Voice v_[4];
	int speed_ = 6;
	int t_ = 0;
	bool stopped_ = false;
	bool at_loop_[4] = {};
	int loop_tick_ = -1, restart_tick_ = -1, first_return_ = -1, end_tick_ = -1;
	bool idle_[4] = {};    // voices left out of the loop search (see start())
	bool unfinished_ = false;
};

}  // namespace fred
