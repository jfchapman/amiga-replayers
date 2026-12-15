// MONreplay: Jeroen Tel's replayer (the .jt rips: Onslaught, Unreal, Stormlord, Insects in Space,
// Tusker). docs/Jeroen-Tel-format.md describes the format and the replayer's behaviour.
#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "engine.h"

namespace mon {

// A rip: the replayer's program and its data, as it sat in memory. Pointers in it are absolute
// addresses; org is the address of its first byte.
class JTModule {
public:
	bool load(const uint8_t *data, size_t size);
	static bool probe(const uint8_t *data, size_t size);

	const std::vector<uint8_t> &data() const { return d_; }
	int songs() const { return nsongs_; }
	// A song the replayer can play: its order lists are there and use only patterns that are.
	bool valid_song(int song) const;

	// Reads, 0 outside the data.
	uint8_t byte(int64_t o) const { return o >= 0 && o < int64_t(d_.size()) ? d_[size_t(o)] : 0; }
	uint16_t word(int64_t o) const { return uint16_t(byte(o) << 8 | byte(o + 1)); }
	uint32_t longword(int64_t o) const { return uint32_t(word(o)) << 16 | word(o + 2); }
	// A pointer as an offset into the data.
	int64_t ptr(int64_t o) const { return int64_t(longword(o)) - org_; }

	int64_t song_entry(int song) const { return songs_ + 18 * song; }
	// Voice n's record (the replayer's variables): +$E holds the period it last set.
	int64_t voice_record(int n) const { return records_ + 0x28 * n; }
	int64_t pattern(int n) const { return ptr(patterns_ + 4 * n); }
	int64_t instrument(int n) const { return ptr(instruments_ + 4 * n); }
	int64_t arpeggio_table(int k) const { return ptr(arps_ + k); }
	// Period table word n as the replayer reads it (notes past the table read on into the
	// instrument pointers and records, at the address the rip is played from).
	uint16_t period(int n) const;
	int patterns() const { return npatterns_; }

	// Version differences.
	bool onslaught() const { return onslaught_; }    // Onslaught's build: silent voices still write PER/VOL
	bool immediate() const { return immediate_; }    // PER/VOL written after the notes, with this tick's values
	int loop_position(int voice) const { return loop_[size_t(voice)]; }

	// The address the replayer runs from: the rip's own, or one above $FFFF (see the format doc).
	uint32_t load_address() const { return load_; }
	void set_load_address(uint32_t a) { load_ = a; }
	void set_immediate(bool on) { immediate_ = on; }

private:
	bool locate();
	std::vector<uint8_t> d_;
	int64_t org_ = 0;
	int64_t periods_ = 0, instruments_ = 0, songs_ = 0, patterns_ = 0, arps_ = 0, records_ = 0;
	int ninstr_ = 0, nsongs_ = 0, npatterns_ = 0;
	std::vector<uint8_t> is_pointer_;  // per data offset: a pointer there (instrument table and records)
	bool onslaught_ = false, immediate_ = false;
	std::array<int, 4> loop_{};
	uint32_t load_ = 0;
};

class JTReplayer : public Engine {
public:
	explicit JTReplayer(const JTModule &m) : m_(m) {}

	bool start(int song) override;
	void tick(std::vector<Write> &out) override;
	double tick_seconds() const override;
	const std::vector<uint8_t> &memory() const override { return m_.data(); }
	bool running() const override { return !stopped_; }
	int loop_tick() const override { return loop_tick_; }
	int restart_tick() const override { return restart_tick_; }
	int first_return_tick() const override { return first_return_; }

private:
	struct Instrument {
		int peak = 0, length = 0, replen = 0;
		uint32_t start = 0, repeat = 0;
		int attack = 0, decay = 0, sustain = 0, release = 0;
		int vib_delay = 0, vib_depth = 0, vib_step = 0, gate = 0;
		bool sweep = false;  // word +$20 not 0: the sample start moves on a byte every second tick
		int64_t arp = 0;  // its arpeggio table
	};
	struct Entry {
		int units = 1;
		int note = -1;  // -1: none (a rest byte)
		int instrument = -1;
		bool slide = false;
		int slide_speed = 0, slide_target = 0;
		bool hold = false;
		int64_t arp = -1;  // an entry's own arpeggio table
	};
	struct Voice {
		int64_t list = 0;  // the order list (bytes read from here on, past an $FF too)
		int64_t pos = 0;   // the list byte after the current pattern's
		int64_t pattern_start = -1;
		int64_t pattern = -1;  // the entry being read, -1 = the pattern has ended
		bool has_instrument = false;
		Instrument instr;
		int note = 0;
		int k = 0, dur = 0;
		int level = 0;
		bool attacking = true;
		bool sliding = false;
		int slide_speed = 0, slide_target = 0;
		bool slide_up = false, slide_ended = false;
		int cur = 0;
		int vib_dir = 1, vib_count = 0;
		int arp_pos = 3;
		int age = 0;
		bool resting = false, cont = false, quick_vib = false;
		bool vib_hold = false;  // Onslaught: a slide that didn't happen; its tick leaves the vibrato counter
		int last_vol = 0;
		int64_t arp = 0, arp_sel = -1;
		int transpose = 0;
		uint32_t sweep = 0;  // the sample start sweep's offset
	};

	Instrument read_instrument(int n) const;
	bool read_entry(Voice &v, Entry &e);  // false: a stop
	int per(int note) const { return m_.period(note & 0xFF); }
	bool start_note(Voice &v, bool &stop);
	int volume(Voice &v);
	void envelope_step(Voice &v);
	bool arpeggio_step(Voice &v);
	int vibrato(Voice &v, bool active);
	int period_now(Voice &v);
	void update(std::vector<Write> &out);
	void registers(std::vector<Write> &out) const;

	const JTModule &m_;
	Voice v_[4];
	int speed_ = 2;
	int voices_ = 4;  // the voices played: song entry +16 = 4 x the last
	int t_ = 0;
	bool stopped_ = false;
	bool all_off_ = false;
	// The sweep's toggle, shared by the voices and set by voice 0 (a note sets it, a hold keeps it, any
	// other tick flips it): voices 3-1, before voice 0, sweep when it is clear; voice 0, after, when set.
	bool sweep_toggle_ = true;  // Onslaught's build reached an $FE on this tick: all voices off, the song goes on
	int loop_tick_ = -1, restart_tick_ = -1, first_return_ = -1;
	bool at_loop_[4] = {};  // the voice started the pattern at its loop position on this tick
	int vols_[4] = {}, pers_[4] = {};
	bool started_[4] = {};
};

}  // namespace mon
