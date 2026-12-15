// MedleyReplay: a Medley module (docs/Medley-format.md: file, header, tables, records).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace medley {

// One of the four sections' records: where it starts in data(), and its name.
struct Record {
	uint32_t offset = 0;  // 0 = no record
	std::string name;
};

struct Song {
	std::string name;
	uint8_t track[4] = {};    // per voice, 0 = unused
	uint8_t tempo = 0x40;     // CIA timer high byte
	uint8_t voice_instrument[4] = {};  // bytes 26-29: each voice's instrument until a track sets one
	uint8_t instrument = 0;   // byte 30: the same for voices without one (both 0: instrument 1)
	int8_t transpose = 0;     // byte 31
	uint8_t slow = 0;         // byte 32: the envelope and generators move every (slow + 1)th tick of a note
	bool loop = false;        // byte 33
	uint8_t detune = 0;       // byte 34: detune pattern 1-5 (0 = none)
	uint8_t detune_ticks = 0; // byte 35: ticks per step
	uint8_t master = 0x3F;    // byte 36
	uint8_t wait_min[4] = {};    // bytes 38-41 (random waits)
	uint8_t wait_range[4] = {};  // bytes 42-45
	uint8_t volume[4] = {0x3F, 0x3F, 0x3F, 0x3F};  // bytes 46-49
};

struct Block {
	uint8_t target = 0;
	uint8_t square = 0;   // byte 1
	uint8_t hold = 0;     // byte 2
	uint8_t once = 0;     // byte 3: not 0 = the generator stops when it falls back to 0
	uint8_t invert = 0;   // byte 5
	uint8_t delay = 0;    // byte 6
	uint8_t start = 0;    // byte 7: some values start the generator at D, falling (Replayer::starts_high)
	uint16_t w[5] = {};   // words at 8, 10, 12, 14, 16
};

struct Instrument {
	std::string name;
	uint8_t type = 0;      // osc byte 0 (0-3; 4-255 read as 3)
	uint8_t window = 0;    // osc byte 1 (type 1: added to the window position, x 256)
	uint8_t offset = 0;    // osc byte 2 (type 2: read A's offset)
	int8_t transpose = 0;  // osc byte 3
	uint8_t wave[8] = {};  // osc bytes 4-11: byte 4, then one per band from $1A-$25 up
	uint8_t steps = 0x22;  // osc byte 12 (type 2: the two reads' steps)
	Block block[5];
	bool present = false;
};

struct Wave {
	std::string name;   // "Unnamed" for most synth waveforms (the editor's default)
	uint32_t data = 0;  // offset of the samples in data()
	uint16_t length = 0;         // bytes in the file (the header's, cut at the file's end)
	uint16_t header_length = 0;  // the header's: type 2's reads are masked with it
	uint8_t size_class = 0;  // byte 20: 256 >> class bytes (0 for samples); types 0 and 1 tune by it
	bool present = false;
};

class Module {
public:
	// Accepts modland's files ("MSOB" first) and Paul van der Valk's 1998 releases (a 40-byte
	// HUNK_UNIT header first). Returns false if it isn't a Medley module.
	bool load(const uint8_t *data, size_t size);

	// The module from "MSOB" on: the memory the replayer plays from.
	const std::vector<uint8_t> &data() const { return data_; }

	const std::vector<Song> &songs() const { return songs_; }          // index 0 unused
	const std::vector<uint32_t> &tracks() const { return tracks_; }    // track body offsets, 0 = none
	uint32_t track_table() const { return track_table_; }               // the track table's entry 0
	const std::vector<std::string> &track_names() const { return track_names_; }
	const std::vector<Instrument> &instruments() const { return instruments_; }
	const std::vector<Wave> &waves() const { return waves_; }

private:
	bool table(uint32_t at, std::vector<uint32_t> &out) const;
	std::string name(uint32_t at) const;
	uint8_t u8(uint32_t at) const { return at < data_.size() ? data_[at] : 0; }
	uint16_t u16(uint32_t at) const { return uint16_t(u8(at) << 8 | u8(at + 1)); }
	uint32_t u32(uint32_t at) const { return uint32_t(u16(at)) << 16 | u16(at + 2); }

	std::vector<uint8_t> data_;
	std::vector<Song> songs_;
	std::vector<uint32_t> tracks_;
	uint32_t track_table_ = 0;
	std::vector<std::string> track_names_;
	std::vector<Instrument> instruments_;
	std::vector<Wave> waves_;
};

}  // namespace medley
