// SoundMonReplay: a SoundMon song file (docs/SoundMon-format.md, section 2).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace smon {

enum class Version { BPSM, V2, V3 };

// The replayer a song is played with. The file's tag gives V.2 or V.3. TaipanDisk is the player on
// Taipan's SoundMon music disk (coded by Exodus, 1991), which plays V.2 files in a way of its own:
// V.3's rules, with V.2's option 1 on synths and byte 19, a vibrato that runs free, no options B
// and D, and E and F that can stop a sound (docs/SoundMon-format.md, section 10.1). Its songs are
// known by their checksums (module.cpp). Expressions is the player on The Time Circle's Expressions
// music disk (1989): V.2's rules, with V.3's options 9, E and F (E and F can stop a sound), no
// options B and D, and V.2's waveform copy taken once every voice has read the row (section 10.2).
enum class Player { SoundMon1, V2, TaipanDisk, Expressions, V3 };

// Where the players differ, each a behaviour of V.3's (docs/SoundMon-format.md, section 10.1).
struct Rules {
	bool jump_at_row_end = false;   // option 7 jumps every time, after the row, to row 0
	bool sample_restart = false;    // a note restarts a looped sample already playing
	bool sample_attack = false;     // a looped sample plays from its start to the loop's end first
	bool synth_one_loops = false;   // a synth of length 1 counts as looping (no restart)
	bool option6_vibrato = false;   // option 6 is a vibrato, not V.2's repeat count
	bool tick_order = false;        // V.3's order within a tick: slide, writes, vibrato, arpeggio, synth
	bool speed0_256 = false;        // a table speed of 0 is 256 ticks per entry, not never
	bool late_copy = false;         // a synth note's waveform copy after the row, only with an effect
	bool copy_always = false;       // with late_copy: the copy for every synth, as V.2 takes it
	bool synth_volume_late = false; // option 1 reaches a synth on the next tick
	bool option9_adsr = false;      // option 9 without a note restarts the ADSR
	bool lfo_full = false;          // an LFO played once runs through its last entry
	bool fx = false;                // options B, D, E, F and the FX and Mod effects
	bool keep_sound_stops = false;  // D, E, F stop a sound a note would restart (no new start)
	bool no_options_bd = false;     // options B and D do nothing
	bool vibrato_free = false;      // the vibrato runs whatever the notes, on an unplayed voice too

	static Rules of(Player p);
};

struct Sample {
	std::string name;
	uint32_t offset = 0;  // byte offset of the sample data in the file
	uint16_t words = 0;
	uint16_t loop_bytes = 0;  // loop start, in bytes
	uint16_t loop_words = 1;  // 1 = no loop
	uint16_t volume = 0;
};

struct Synth {
	uint8_t wave = 0;
	uint16_t words = 0;
	uint8_t adsr_ctl = 0, adsr_table = 0, adsr_speed = 0;
	int adsr_len = 0;  // table lengths in bytes; 0 in the file means 65536 (the table runs on)
	uint8_t lfo_ctl = 0, lfo_table = 0, lfo_depth = 0, lfo_speed = 0;
	int lfo_len = 0;
	uint16_t lfo_delay = 0;
	uint8_t eg_ctl = 0, eg_table = 0, eg_speed = 0, eg_b19 = 0;
	int eg_len = 0;
	uint16_t eg_delay = 0;
	uint8_t fx = 0, fx_speed = 0, fx_delay = 0;  // V.3
	uint8_t mod_ctl = 0, mod_table = 0, mod_speed = 0, mod_delay = 0;
	int mod_len = 0;
	uint8_t volume = 0;
};

struct Instrument {
	bool synth = false;
	Sample sample;
	Synth syn;
};

struct Entry {  // one voice of a step
	uint16_t track = 0;
	int8_t sound_transpose = 0;  // added to the instrument number
	int8_t transpose = 0;        // added to the note
};

struct Row {
	int8_t note = 0;
	uint8_t instrument = 0;
	uint8_t option = 0;
	uint8_t data = 0;
};

class Module {
public:
	// Returns false if the data isn't a SoundMon song.
	bool load(const uint8_t *data, size_t size);
	static bool probe(const uint8_t *data, size_t size);

	Version version = Version::V2;
	Player player = Player::V2;
	Rules rules;
	std::string title;
	std::vector<uint8_t> file;  // the song as loaded (the replayer works on a copy)
	Instrument instruments[16];  // 1-15
	std::vector<Entry> steps;    // 4 per step
	int step_count = 0;
	int track_count = 0;
	uint32_t track_base = 0;
	uint32_t wave_base = 0;
	int wave_count = 0;

	Row row(int track, int row) const;
};

}  // namespace smon
