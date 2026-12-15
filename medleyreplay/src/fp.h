// MedleyReplay: Future Player, the compiled form of Medley songs (Turbo Imploder, Hybris, The Third Wave
// copier), in the files Wanted Team ripped (docs/Future-Player-format.md).
//
// A file is one AmigaDOS code hunk holding the song data and its replayer. The song data is read with
// the hunk's pointers as offsets from its start; the replayer code is never used. Every object is
// addressed by a "handle": its data starts 8 bytes after it.
#pragma once

#include <cstdint>
#include <set>
#include <string>
#include <vector>

#include "engine.h"

namespace medley {

class FPModule {
public:
	// Returns false if it isn't a Future Player file (a hunk with "F.PLAYER" in its header).
	bool load(const uint8_t *data, size_t size);
	static bool probe(const uint8_t *data, size_t size);

	// The hunk, unrelocated: its pointers are offsets into it.
	const std::vector<uint8_t> &data() const { return code_; }

	// The songs' handles, in the hunk's order.
	const std::vector<uint32_t> &songs() const { return songs_; }

	const std::string &title() const { return title_; }
	const std::string &author() const { return author_; }
	const std::string &message() const { return message_; }

	// Which replayer the song was made for: Hybris's differs from the Imploder's in a few details.
	bool hybris() const { return hybris_; }

	uint8_t u8(uint32_t at) const { return at < code_.size() ? code_[at] : 0; }
	uint16_t u16(uint32_t at) const { return uint16_t(u8(at) << 8 | u8(at + 1)); }
	uint32_t u32(uint32_t at) const { return uint32_t(u16(at)) << 16 | u16(at + 2); }

private:
	std::string text(uint32_t at) const;

	std::vector<uint8_t> code_;
	std::set<uint32_t> relocs_;
	std::vector<uint32_t> songs_;
	std::string title_, author_, message_;
	bool hybris_ = false;
};

class FPReplayer : public Engine {
public:
	explicit FPReplayer(const FPModule &module) : m_(module) {}

	bool start(int song, uint16_t counter = 0) override;
	void tick(std::vector<Write> &out) override;
	double tick_seconds() const override { return (tempo_ * 256 + 1) / 709379.0; }
	const std::vector<uint8_t> &memory() const override { return mem_; }
	bool running() const override;
	bool running_voice(int v) const override { return !voice_[v].halted; }
	int cycle_start(int v) const override { return voice_[v].cycle_start; }
	int cycle_length(int v) const override { return voice_[v].cycle_length; }
	int draws() const override { return 0; }

private:
	struct Slot {
		bool on = false;
		uint32_t handle = 0, table = 0;
		int length = 0, delay = 0, shift = 0, flags = 0, index = 0, wait = 0;
		bool invert = false;
	};
	struct Voice {
		uint32_t pos = 0;
		uint32_t start = 0;  // its track's first body
		// One repeat per voice ($88 n ... $89): a nested $88 replaces the one before, but a call keeps the
		// caller's, which its return gives back.
		struct Repeat {
			uint32_t pos = 0;
			int count = 0, plays = 0, tick = 0;
		} rep;
		struct Frame {
			uint32_t ret;
			Repeat rep;
		};
		std::vector<Frame> stack;
		bool halted = false;  // its track is read no more
		bool frozen = false;  // and it writes its last registers again, its tables and envelope still
		int wait = 0;
		uint32_t instr = 0;  // 0 = none yet
		int tr_b = 0, tr_c = 0;
		uint32_t arp = 0;    // 0 = off
		int arp_index = 0;
		int porta = 0;
		int raw = 0, note = 0;
		bool reload = false;
		int base = 0, target = 0;
		int level = 0, stage = 2;  // (a tie as the first note keeps these: the level jumps to stage 2's target)
		int rest_stage = 0;
		bool carried = false;
		bool startup_skip = false;  // Imploder: a song starting with a rest skips a table entry after tick 0  // the note started with the last note's level (above the attack rate)  // the stage a rest interrupted (a tie after the rest goes back to it)
		uint32_t env = 0;    // 0 = no note yet
		uint32_t wave = 0;
		Slot slot[4];
		uint32_t lc = 0;
		int len = 2;
		int oneshot = 0;
		// What was last written: a voice that stops writes it again every tick.
		bool written = false;
		uint32_t last_lc = 0;
		int last_len = 0, last_per = 0, last_vol = 0;
		// Loop analysis: the tick each top-level body was entered, and the voice's first cycle.
		std::vector<std::pair<uint32_t, int>> entered;
		int cycle_start = -1, cycle_length = 0;
	};

	bool events(Voice &vo, int &note, int &duration);
	void sequence(Voice &vo);
	void start_note(Voice &vo, int note, bool tie);
	void rest(Voice &vo);
	void start_wave(Voice &vo, uint32_t wave);
	void load_slots(Voice &vo, uint32_t env, bool at_rest);
	int slot_value(Slot &sl);
	int period_slot(Slot &sl);
	int window_slot(Slot &sl);
	void env_step(Voice &vo);
	void jumped(Voice &vo, uint32_t body);

	const FPModule &m_;
	std::vector<uint8_t> mem_;
	uint32_t silence_ = 0;
	int speed_ = 1, tempo_ = 0x40;
	int shared_detune_ = 0;
	int ticks_ = 0;
	Voice voice_[4];
};

}  // namespace medley
