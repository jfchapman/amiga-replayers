// MedleyReplay: the replayer (docs/Medley-format.md).
//
// Once a tick it writes each playing voice's Paula registers (LC, LEN, PER, VOL, DMA on), as the
// original does. Type 2 instruments build their sound in a 32-byte buffer per voice, which lives
// in memory() after the module, with a 2-word silent loop for finished samples.
#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

#include "engine.h"
#include "module.h"

namespace medley {

class Replayer : public Engine {
public:
	explicit Replayer(const Module &module);

	// Starts a song (1-based, as the module numbers them). counter: the replayer's tick counter at
	// the song's first tick, which the random choices depend on.
	bool start(int song, uint16_t counter = 0) override;

	// One tick: the register writes it makes, appended to out.
	void tick(std::vector<Write> &out) override;

	// Seconds per tick for the song being played.
	double tick_seconds() const override;

	const std::vector<uint8_t> &memory() const override { return mem_; }
	uint32_t silence_offset() const { return silence_; }
	uint32_t buffer_offset(int voice) const { return buffers_ + 32 * uint32_t(voice); }

	// True while some voice still reads its tracks (false once every voice has ended without a
	// loop: the song holds its last state).
	bool running() const override;

	// Whether a voice has a track, and how many times it has started it again (at its end, in a
	// looping song or after a random wait).
	bool active(int v) const { return voice_[v].active; }
	bool running_voice(int v) const override { return voice_[v].active && !voice_[v].ended; }
	int loops(int v) const { return voice_[v].loops; }

	// A voice's first cycle, once it has come round: the tick it started and its length in ticks;
	// -1 until then. A voice comes round when it starts its track again, or when a repeat at the
	// end of its track (with nothing after it) plays again in a looping song, or is a 255-play or
	// for-ever repeat.
	int cycle_start(int v) const override { return voice_[v].cycle_start; }
	int cycle_length(int v) const override { return voice_[v].cycle_length; }

	// Random numbers drawn since the song's start: 0 if nothing it played was chosen at random.
	int draws() const override { return draws_; }

	// For medleytrace --debug: a voice's instrument, note and generator values.
	struct Debug {
		int instrument, note, level, y[5], targets[5], loops;
	};
	Debug debug(int v) const {
		const Voice &vo = voice_[v];
		Debug d{vo.instrument, vo.note, vo.level, {}, {}, vo.loops};
		for (int k = 0; k < 5; k++) {
			d.y[k] = vo.gen[k].y;
			d.targets[k] = size_t(vo.instrument) < m_.instruments().size() ? m_.instruments()[size_t(vo.instrument)].block[k].target : 0;
		}
		return d;
	}

private:
	struct Frame {
		bool call = false;
		uint32_t pos = 0;    // call: where to return; repeat: where the repeated part starts
		int count = 0;       // repeat: plays left, 0 = for ever
		int plays = 0;       // repeat: the plays it was given
		int tick = 0;        // repeat: the tick it started
		bool ends = false;   // call: a random-wait voice's choice, whose end is the track's end
	};
	struct Gen {
		int y = 0;
		bool rising = true;
		bool stopped = false;  // byte 3: fell back to 0
		int delay = 0;
	};
	struct Voice {
		bool active = false;   // has a track
		bool started = false;  // has played a note (writes registers from then on)
		bool ended = false;    // the track ended without a loop
		uint32_t pos = 0;      // the next pair to read
		uint32_t top = 0;      // the track's start
		std::vector<Frame> stack;
		int random = 0;        // a random-wait voice waiting: 1 draw its wait, 2 choose, 3 end, 4 play
		int wait = 0;          // ticks until the next pair is read
		int pause = 0;         // random wait, in 4-tick units, before the track starts again
		int instrument = 1;    // voices start with instrument 1
		int transpose = 0;     // $88
		int velocity = 0x7F;   // $82
		int loops = 0;         // times the track started again
		int cycle_start = -1;  // the voice's first cycle: where it starts (tick), and its length
		int cycle_length = 0;
		int raw_note = 0;      // the note as the track has it
		int note = 0;          // the effective note playing (transposes added)
		int note_velocity = 0x7F;
		// Instrument state for the note.
		int level = 0;
		int env_phase = 0;     // 0 attack, 1 decay/sustain, 2 release
		int slow = 0;          // song byte 32's count, from the note's start
		int held_phase = 0;    // the phase a note off interrupted (a tie goes back to it)
		Gen gen[5];
		bool rebuild = true;
		int last_offset = -1;
		bool sample_started = false;
		int wave_note = -1;       // types 0 and 1: the note whose octave chose the waveform
		std::vector<Write> last;  // the last tick's writes (a finished voice repeats them)
	};

	void reset_voices();
	void read_track(int v);
	void trigger(int v, int note, bool tie);
	void update(int v, std::vector<Write> &out);
	int effective(const Block &b, const Gen &g) const;
	uint16_t draw();
	bool ends_track(const Voice &vo, uint32_t at) const;
	int random_wait(int v);  // draws a random-wait voice's wait, in 4-tick units
	static int calls(const Voice &vo) {  // calls under way (they nest 8 deep)
		return int(std::count_if(vo.stack.begin(), vo.stack.end(), [](const Frame &f) { return f.call; }));
	}
	static void cycle(Voice &vo, int from, int to) {
		if (vo.cycle_start < 0) {
			vo.cycle_start = from;
			vo.cycle_length = std::max(1, to - from);
		}
	}
	void put(std::vector<Write> &out, int channel, Reg reg, uint32_t value) {
		out.push_back(Write{uint8_t(channel), reg, value});
	}
	uint8_t u8(uint32_t at) const { return at < mem_.size() ? mem_[at] : 0; }

	const Module &m_;
	std::vector<uint8_t> mem_;
	uint32_t silence_ = 0, buffers_ = 0;
	const Song *song_ = nullptr;
	Voice voice_[4];
	uint16_t counter_ = 0;
	uint16_t random_ = 0;
	int ticks_ = 0;  // since the song's start
	int draws_ = 0;  // random numbers drawn since the song's start
};

}  // namespace medley
