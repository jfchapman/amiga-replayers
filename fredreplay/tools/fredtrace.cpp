// fredtrace: prints the Paula writes of each tick, for comparison with the original replayer
// (fred-trace's standalone.py and fredmodel.py print the same lines).
//
// Usage: fredtrace <file.fred> <song> [ticks] [--waves]
//        fredtrace <file.fred> --info
//        fredtrace <file.fred> --wav <out.wav> [subsong index] [seconds] [--rate hz] [--unfiltered] [--ramp us]
//
// Output: one line per tick, "N" and then the tick's writes in order: "v LC x" (x a byte offset into
// the file, "W<v>" for the voice's synth buffer, "SILENCE" for the silent block), "v LEN x", "v VOL x",
// "v PER x", "v DMA_ON", "v DMA_OFF" (values in hex). --waves adds a line per tick with the four synth
// buffers (64 bytes each, hex). --wav renders with the default settings; --rate, --unfiltered (no
// Amiga output filter) and --ramp change them, e.g. to match a WinUAE recording (48000, unfiltered,
// ramp 0).
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "fred.h"
#include "fredreplay.h"

static void put32(FILE *f, uint32_t v) { std::fwrite(&v, 4, 1, f); }  // little-endian hosts
static void put16(FILE *f, uint16_t v) { std::fwrite(&v, 2, 1, f); }

static int wav(const std::vector<uint8_t> &data, const char *path, int index, double seconds, const fred_settings &s) {
	fred_error err;
	fred_module *mod = fred_open(data.data(), data.size(), &s, &err);
	if (!mod) {
		std::fprintf(stderr, "%s\n", fred_error_string(err));
		return 1;
	}
	if (fred_select_subsong(mod, index)) {
		std::fprintf(stderr, "no subsong %d\n", index);
		return 1;
	}
	FILE *f = std::fopen(path, "wb");
	if (!f)
		return 1;
	std::fwrite("RIFF\0\0\0\0WAVEfmt ", 1, 16, f);
	put32(f, 16);
	put16(f, 1);
	put16(f, 2);
	put32(f, uint32_t(s.sample_rate));
	put32(f, uint32_t(s.sample_rate * 4));
	put16(f, 4);
	put16(f, 16);
	std::fwrite("data\0\0\0\0", 1, 8, f);
	int16_t buf[2 * 4096];
	size_t total = 0, n;
	const size_t limit = seconds > 0 ? size_t(seconds * s.sample_rate) : size_t(-1);
	while (total < limit && (n = fred_render_s16(mod, buf, std::min<size_t>(4096, limit - total))) > 0) {
		std::fwrite(buf, 4, n, f);
		total += n;
	}
	std::fseek(f, 4, SEEK_SET);
	put32(f, uint32_t(36 + total * 4));
	std::fseek(f, 40, SEEK_SET);
	put32(f, uint32_t(total * 4));
	std::fclose(f);
	fred_close(mod);
	return 0;
}

int main(int argc, char **argv) {
	if (argc < 3) {
		std::fprintf(stderr, "usage: fredtrace <file.fred> <song> [ticks] [--waves]\n"
		                     "       fredtrace <file.fred> --info\n"
		                     "       fredtrace <file.fred> --wav <out.wav> [subsong index] [seconds]\n");
		return 2;
	}
	FILE *f = std::fopen(argv[1], "rb");
	if (!f) {
		std::fprintf(stderr, "can't open %s\n", argv[1]);
		return 1;
	}
	std::vector<uint8_t> data;
	uint8_t buf[65536];
	size_t n;
	while ((n = std::fread(buf, 1, sizeof buf, f)) > 0)
		data.insert(data.end(), buf, buf + n);
	std::fclose(f);

	if (!std::strcmp(argv[2], "--wav") && argc > 3) {
		fred_settings s;
		fred_default_settings(&s);
		int index = 0, k = 0;
		double seconds = 0;
		for (int i = 4; i < argc; i++) {
			if (!std::strcmp(argv[i], "--rate") && i + 1 < argc)
				s.sample_rate = std::atoi(argv[++i]);
			else if (!std::strcmp(argv[i], "--ramp") && i + 1 < argc)
				s.volume_ramping = std::atoi(argv[++i]);
			else if (!std::strcmp(argv[i], "--unfiltered"))
				s.amiga_model = FRED_AMIGA_NONE;
			else if (k++ == 0)
				index = std::atoi(argv[i]);
			else
				seconds = std::atof(argv[i]);
		}
		return wav(data, argv[3], index, seconds, s);
	}
	if (!std::strcmp(argv[2], "--info")) {
		fred_error err;
		fred_module *mod = fred_open(data.data(), data.size(), nullptr, &err);
		if (!mod) {
			std::fprintf(stderr, "%s\n", fred_error_string(err));
			return 1;
		}
		std::printf("%s, default subsong %d\n", fred_format(mod), fred_default_subsong(mod));
		if (*fred_message(mod))
			std::printf("message:\n%s\n", fred_message(mod));
		for (int i = 0; i < fred_subsong_count(mod); i++) {
			fred_subsong_info info;
			fred_get_subsong_info(mod, i, &info);
			std::printf("%2d  song %2d  %8.2f s  loop %7.2f+%7.2f  %s\n", i, info.number, info.duration, info.loop_start,
			            info.loop_length, info.looped ? "looped" : "ends");
		}
		fred_close(mod);
		return 0;
	}

	int ticks = 1000;
	bool waves = false;
	for (int i = 3; i < argc; i++) {
		if (!std::strcmp(argv[i], "--waves"))
			waves = true;
		else
			ticks = std::atoi(argv[i]);
	}
	fred::Module m;
	if (!m.load(data.data(), data.size())) {
		std::fprintf(stderr, "not a Fred Editor rip\n");
		return 1;
	}
	fred::Replayer r(m);
	if (!r.start(std::atoi(argv[2]))) {
		std::fprintf(stderr, "no song %s\n", argv[2]);
		return 1;
	}
	static const char *names[] = {"LC", "LEN", "PER", "VOL", "DMA_ON", "DMA_OFF"};
	std::vector<fred::Write> out;
	for (int t = 0; t < ticks; t++) {
		out.clear();
		r.tick(out);
		std::printf("%d", t);
		for (const fred::Write &w : out) {
			std::printf(" %d %s", w.channel, names[int(w.reg)]);
			if (w.reg == fred::Reg::LC) {
				if (w.value == fred::kSilence)
					std::printf(" SILENCE");
				else if (w.value >= fred::kWaves && w.value < fred::kData)
					std::printf(" W%u", (w.value - fred::kWaves) / 64);
				else
					std::printf(" %X", w.value - fred::kData);
			} else if (w.reg != fred::Reg::DMA_ON && w.reg != fred::Reg::DMA_OFF) {
				std::printf(" %X", w.value);
			}
		}
		std::printf("\n");
		if (waves) {
			std::printf("w");
			for (int v = 0; v < 4; v++) {
				std::printf(" ");
				for (int i = 0; i < 64; i++)
					std::printf("%02X", r.memory()[fred::kWaves + 64 * v + i]);
			}
			std::printf("\n");
		}
	}
	return 0;
}
