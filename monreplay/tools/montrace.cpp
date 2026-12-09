// montrace: prints the Paula writes of each tick, for comparison with the original replayer
// (mon-trace's traces and jtmodel.py print the same lines).
//
// Usage: montrace <file.jt> <song> [ticks] [--load hex] [--immediate]
//        montrace <file.mon> <subsong from 1> [ticks]
//        montrace <file.jt> --info
//        montrace <file.jt> --wav <out.wav> [subsong index] [seconds] [--rate hz] [--unfiltered] [--ramp us]
//
// Output: "tick N" lines, each followed by the tick's writes in order: " v PER x", " v VOL x",
// " v DMA_ON 0", " v DMA_OFF 0", " v LC x" (a byte offset into the file), " v LEN x". --load plays the
// rip from that address (pointers read past the period table depend on it); --immediate writes
// PER/VOL after the notes, as a host that calls the update before the register writes does. --wav
// renders with the default settings; --rate, --unfiltered (no Amiga output filter) and --ramp change
// them, e.g. to match a WinUAE recording (48000, unfiltered, ramp 0).
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "jt.h"
#include "mon.h"
#include "monreplay.h"

static void put32(FILE *f, uint32_t v) { std::fwrite(&v, 4, 1, f); }  // little-endian hosts
static void put16(FILE *f, uint16_t v) { std::fwrite(&v, 2, 1, f); }

static int wav(const std::vector<uint8_t> &data, const char *path, int index, double seconds, const mon_settings &s) {
	mon_error err;
	mon_module *mod = mon_open(data.data(), data.size(), &s, &err);
	if (!mod) {
		std::fprintf(stderr, "%s\n", mon_error_string(err));
		return 1;
	}
	if (mon_select_subsong(mod, index)) {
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
	while (total < limit && (n = mon_render_s16(mod, buf, std::min<size_t>(4096, limit - total))) > 0) {
		std::fwrite(buf, 4, n, f);
		total += n;
	}
	std::fseek(f, 4, SEEK_SET);
	put32(f, uint32_t(36 + total * 4));
	std::fseek(f, 40, SEEK_SET);
	put32(f, uint32_t(total * 4));
	std::fclose(f);
	mon_close(mod);
	return 0;
}

int main(int argc, char **argv) {
	if (argc < 3) {
		std::fprintf(stderr, "usage: montrace <file.jt> <song> [ticks] [--load hex] [--immediate]\n"
		                     "       montrace <file.jt> --info\n"
		                     "       montrace <file.jt> --wav <out.wav> [subsong index] [seconds]\n");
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
		mon_settings s;
		mon_default_settings(&s);
		int index = 0, k = 0;
		double seconds = 0;
		for (int i = 4; i < argc; i++) {
			if (!std::strcmp(argv[i], "--rate") && i + 1 < argc)
				s.sample_rate = std::atoi(argv[++i]);
			else if (!std::strcmp(argv[i], "--ramp") && i + 1 < argc)
				s.volume_ramping = std::atoi(argv[++i]);
			else if (!std::strcmp(argv[i], "--unfiltered"))
				s.amiga_model = MON_AMIGA_NONE;
			else if (k++ == 0)
				index = std::atoi(argv[i]);
			else
				seconds = std::atof(argv[i]);
		}
		return wav(data, argv[3], index, seconds, s);
	}
	if (!std::strcmp(argv[2], "--info")) {
		mon_error err;
		mon_module *mod = mon_open(data.data(), data.size(), nullptr, &err);
		if (!mod) {
			std::fprintf(stderr, "%s\n", mon_error_string(err));
			return 1;
		}
		std::printf("%s, default subsong %d\n", mon_format(mod), mon_default_subsong(mod));
		for (int i = 0; i < mon_subsong_count(mod); i++) {
			mon_subsong_info info;
			mon_get_subsong_info(mod, i, &info);
			std::printf("%2d  song %2d  %8.2f s  loop %7.2f+%7.2f  %s\n", i, info.number, info.duration, info.loop_start,
			            info.loop_length, info.looped ? "looped" : "ends");
		}
		mon_close(mod);
		return 0;
	}

	int ticks = 1000;
	static const char *names[] = {"LC", "LEN", "PER", "VOL", "DMA_ON", "DMA_OFF"};
	mon::MONModule mm;
	if (mm.load(data.data(), data.size())) {
		// A .mon rip: song is the file's own subsong number, from 1 as the replayer's d0.
		if (argc > 3)
			ticks = std::atoi(argv[3]);
		mon::MONReplayer r(mm);
		if (!r.start(std::atoi(argv[2]) - 1)) {
			std::fprintf(stderr, "no song %s\n", argv[2]);
			return 1;
		}
		std::vector<mon::Write> out;
		for (int t = 0; t < ticks; t++) {
			out.clear();
			r.tick(out);
			std::printf("tick %d\n", t);
			for (const mon::Write &w : out)
				std::printf(" %d %s %X\n", w.channel, names[int(w.reg)], unsigned(w.value));
		}
		return 0;
	}
	mon::JTModule m;
	if (!m.load(data.data(), data.size())) {
		std::fprintf(stderr, "not a Jeroen Tel rip\n");
		return 1;
	}
	for (int i = 3; i < argc; i++) {
		if (!std::strcmp(argv[i], "--load") && i + 1 < argc)
			m.set_load_address(uint32_t(std::strtoul(argv[++i], nullptr, 16)));
		else if (!std::strcmp(argv[i], "--immediate"))
			m.set_immediate(true);
		else
			ticks = std::atoi(argv[i]);
	}
	mon::JTReplayer r(m);
	if (!r.start(std::atoi(argv[2]))) {
		std::fprintf(stderr, "no song %s\n", argv[2]);
		return 1;
	}
	std::vector<mon::Write> out;
	for (int t = 0; t < ticks; t++) {
		out.clear();
		r.tick(out);
		std::printf("tick %d\n", t);
		for (const mon::Write &w : out)
			std::printf(" %d %s %X\n", w.channel, names[int(w.reg)], unsigned(w.value));
	}
	return 0;
}
