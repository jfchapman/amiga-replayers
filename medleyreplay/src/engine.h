// MedleyReplay: what the C API needs from a replayer (Medley's, or Future Player's).
//
// Once a tick a replayer writes each playing voice's Paula registers, as the original does.
#pragma once

#include <cstdint>
#include <vector>

namespace medley {

enum class Reg : uint8_t { LC, LEN, PER, VOL, DMA_ON, DMA_OFF };

struct Write {
	uint8_t channel;
	Reg reg;
	uint32_t value;  // LC: byte offset into memory()
};

class Engine {
public:
	virtual ~Engine() = default;

	// Starts a song (1-based). counter: Medley's tick counter at the song's first tick, which its
	// random choices depend on (Future Player has none).
	virtual bool start(int song, uint16_t counter = 0) = 0;

	// One tick: the register writes it makes, appended to out.
	virtual void tick(std::vector<Write> &out) = 0;

	// Seconds per tick for the song being played.
	virtual double tick_seconds() const = 0;

	virtual const std::vector<uint8_t> &memory() const = 0;

	// True while some voice still reads its tracks.
	virtual bool running() const = 0;
	virtual bool running_voice(int v) const = 0;

	// A voice's first cycle, once it has come round: the tick it started and its length in ticks;
	// -1 until then.
	virtual int cycle_start(int v) const = 0;
	virtual int cycle_length(int v) const = 0;

	// Random numbers drawn since the song's start: 0 if nothing it played was chosen at random.
	virtual int draws() const = 0;
};

}  // namespace medley
