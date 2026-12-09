// MONreplay: what the C API needs from a replayer (Jeroen Tel's, and the Maniacs of Noise's).
//
// Once a tick a replayer writes the voices' Paula registers, as the original does.
#pragma once

#include <cstdint>
#include <vector>

namespace mon {

enum class Reg : uint8_t { LC, LEN, PER, VOL, DMA_ON, DMA_OFF };

struct Write {
	uint8_t channel;
	Reg reg;
	uint32_t value;  // LC: byte offset into memory()
};

class Engine {
public:
	virtual ~Engine() = default;

	// Starts a song (0-based, the file's own numbering).
	virtual bool start(int song) = 0;

	// One tick: the register writes it makes, appended to out.
	virtual void tick(std::vector<Write> &out) = 0;

	// Seconds per tick.
	virtual double tick_seconds() const = 0;

	virtual const std::vector<uint8_t> &memory() const = 0;

	// False once the song has stopped by itself.
	virtual bool running() const = 0;

	// The song's loop: loop_tick is the first tick on which every voice starts the pattern at its
	// loop position, restart_tick the next such tick (where the song repeats). -1 until found.
	virtual int loop_tick() const = 0;
	virtual int restart_tick() const = 0;
	// The first tick on which an order list went back to its loop position, -1 until it has (the
	// loop's end when the voices never start their loop positions together again).
	virtual int first_return_tick() const = 0;
};

}  // namespace mon
