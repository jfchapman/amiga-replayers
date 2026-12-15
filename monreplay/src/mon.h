// MONreplay: the Maniacs of Noise replayer (the .mon rips: Mazemania, Unreal's levels, Flimbo's
// Quest, Lord of the Rings, Mysterious Worlds, Dragon Wars, Rubicon, Chinese Chess, Death Trap and
// others). docs/MON-format.md describes the format and the replayer's behaviour.
#pragma once

#include <cstdint>
#include <vector>

#include "engine.h"

namespace mon {

// A rip: the replayer's program (position-independent) followed by its data. Offsets in the data
// are from the song table; LC values are offsets from the rip's first byte.
class MONModule {
public:
	bool load(const uint8_t *data, size_t size);
	static bool probe(const uint8_t *data, size_t size);

	const std::vector<uint8_t> &data() const { return d_; }
	int songs() const { return nsongs_; }
	// A song with at least one voice whose order list is there.
	bool valid_song(int song) const;

	uint8_t byte(int64_t o) const { return o >= 0 && o < int64_t(d_.size()) ? d_[size_t(o)] : 0; }
	uint16_t word(int64_t o) const { return uint16_t(byte(o) << 8 | byte(o + 1)); }
	uint32_t longword(int64_t o) const { return uint32_t(word(o)) << 16 | word(o + 2); }

	// Builds: A, B or C (docs/MON-format.md, "Builds"). B and C share the table end codes and the
	// synth instruments; C's patterns use FE and FF for instruments and pattern ends.
	bool build_a() const { return !b_; }
	bool build_c() const { return c_; }

	int64_t periods() const { return periods_; }
	int64_t base() const { return base_; }  // the song table: data offsets count from here
	int64_t song_entry(int song) const { return base_ + int64_t(entry_size_) * song; }
	int64_t instrument(int n) const { return inst0_ + 0x40 * int64_t(n); }
	// Build A synths' wave table, -1 if none (only two replayers have one).
	int64_t wave_table() const { return wave_table_; }
	bool a_mutes() const { return a_mutes_; }
	// Instrument arpeggios (+$14) and F6: every B and C replayer, and only some build A ones.
	bool arpeggios() const { return arpeggios_; }

private:
	bool locate();
	std::vector<uint8_t> d_;
	bool b_ = false, c_ = false;
	int64_t periods_ = 0, base_ = 0, inst0_ = 0, wave_table_ = -1;
	bool a_mutes_ = false, arpeggios_ = true;
	int entry_size_ = 12, nsongs_ = 0;
};

class MONReplayer : public Engine {
public:
	explicit MONReplayer(const MONModule &m) : m_(m) {}

	bool start(int song) override;
	void tick(std::vector<Write> &out) override;
	double tick_seconds() const override;
	const std::vector<uint8_t> &memory() const override { return m_.data(); }
	bool running() const override { return playing_; }
	int loop_tick() const override { return loop_tick_; }
	int restart_tick() const override { return restart_tick_; }
	int first_return_tick() const override { return first_return_; }

private:
	enum class Dma : uint8_t { None, Start, Jump };   // this tick's note start, or an F4 jump
	enum class Next : uint8_t { None, Loop, Again };  // a sample's write due on the next tick

	struct Voice {
		bool on = false;
		int64_t list = 0;
		int pos = 0, rep = 0, tr = 0;
		int64_t loop_index = -1;  // the list index of the pattern at the loop position, -1: none
		int64_t pat = -1, pat_start = 0;
		int reps_left = 0;
		int count = 0;
		bool gate = false, rest = false;
		int inst = 0, note = 0, ntr = 0, inst_base = 0;
		int inst_mask = 0xFFFF;  // the period's bits kept, for the instrument inst_base is from
		int arp_note = 0, arp_ntr = 0;  // an arpeggio stays on the note started, through F4 slides
		int vol_override = -1;
		int32_t arp_override = -1;
		int base_period = 0, volume = 0;
		int64_t env = -1, env_start = 0;
		int env_step = 1, env_count = 0;
		bool env_first = false;
		int64_t vib = -1, vib_pos = 0;
		int vib_delay = 0, vib_speed = 0, vib_count = 0, vib_off = 0;
		int64_t arp = -1, arp_pos = 0;
		int arp_speed = 1, arp_count = 0, arp_val = 0;
		int ticks_on = 0;
		int pending_note = -1, pending_slide = -1;     // after F3 nn ss: nn and ss
		int carry_start = 0, carry_ticks = -1;          // a slide still running at an event's last tick
		int slide_left = 0, slide_i = 0, slide_start = 0, slide_target = 0, slide_off = 0;
		bool slide_wait = false;
		int slide_off_prev = 0;  // an arpeggio may use this on an F4's own tick
		bool f4_tick = false;
		int out_period = 0, out_volume = 0;
		int reg_period = -1, reg_volume = -1;  // as last written
		Dma dma = Dma::None;
		Next next = Next::None;
		bool synth = false, synth_a = false;
		bool mute = false;  // build A, instrument +0 = 0 (no wave table): no sample writes
		int syn_per = -1;   // a waveform list's FFFE nnnn: the period for this tick
		int64_t syn_pos = 0;
		int syn_step = 0, syn_count = 0, syn_len = 0x10, syn_inst = -1;
		uint32_t syn_lc = 0;
		uint32_t smp_lc = 0;
		int smp_len = 0, smp_loop = 0;
	};

	int period_of(int note, int tr, int base, int mask) const;
	int period_mask(int64_t inst) const;
	int length(int units) const;
	bool next_pattern(Voice &v);
	void start_note(Voice &v, int note);
	bool read_event(Voice &v);
	bool peek_next(const Voice &v, Voice &after);
	void start_slide(Voice &v, int note, int units);
	void slide(Voice &v);
	bool envelope(Voice &v);
	int64_t table_code(int64_t start, int64_t pos) const;
	void arpeggio(Voice &v);
	int vibrato(Voice &v);
	void do_fade();
	uint32_t synth_word(Voice &v);
	void synth_a_next(Voice &v);
	void registers(Voice &v, std::vector<Write> &w);
	void write_loop(const Voice &v, std::vector<Write> &w);

	const MONModule &m_;
	Voice v_[4];
	std::vector<Write> w_[4];  // this tick's LC, LEN and DMA writes per voice
	int speed_ = 1, master_ = 64, vol_master_ = 64;
	int fade_ = 0, fade_speed_ = 0, fade_count_ = 0;
	bool fade_end_ = false;
	bool playing_ = false;
	bool peeking_ = false;
	int t_ = 0;
	int loop_tick_ = -1, restart_tick_ = -1, first_return_ = -1;
	bool at_loop_[4] = {};
};

}  // namespace mon
