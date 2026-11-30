// medleytrace: prints each voice's Paula state per tick, for comparison with the original replayer
// (medley-trace's reference.py prints the same format).
//
// Usage: medleytrace <module.mso | file.fp> <song> [ticks] [--counter hex] [--debug]
//        medleytrace <module.mso> --info
//
// Output: "tick N" lines, each followed by " v LC <where> LEN x PER x VOL x [DATA hex]" for every
// voice written so far. <where> is a byte offset into the module (hex), BUF for the voice's synth
// buffer (DATA gives the LEN words Paula plays from it) or SIL for the silent loop. --counter sets
// the tick counter at the song's first tick (the random choices depend on it).
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "medleyreplay.h"
#include "module.h"
#include "fp.h"
#include "replayer.h"

int main(int argc, char **argv) {
	if (argc < 3) {
		std::fprintf(stderr, "usage: medleytrace <module.mso> <song> [ticks] [--counter hex] [--debug]\n"
		                     "       medleytrace <module.mso> --info\n");
		return 2;
	}
	int ticks = 1000;
	unsigned counter = 0;
	bool debug = false;
	for (int i = 3; i < argc; i++) {
		if (!std::strcmp(argv[i], "--debug"))
			debug = true;
		else if (!std::strcmp(argv[i], "--counter") && i + 1 < argc)
			counter = unsigned(std::strtoul(argv[++i], nullptr, 16));
		else
			ticks = std::atoi(argv[i]);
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

	if (!std::strcmp(argv[2], "--info")) {
		// The library's subsongs, as its C API gives them.
		medley_error err;
		medley_module *mod = medley_open(data.data(), data.size(), nullptr, &err);
		if (!mod) {
			std::fprintf(stderr, "%s\n", medley_error_string(err));
			return 1;
		}
		if (!std::strcmp(medley_format(mod), "Future Player"))
			std::printf("Future Player: %s / %s\n", medley_title(mod), medley_artist(mod));
		std::printf("default subsong %d\n", medley_default_subsong(mod));
		for (int i = 0; i < medley_subsong_count(mod); i++) {
			medley_subsong_info info;
			medley_get_subsong_info(mod, i, &info);
			std::printf("%2d  song %2d  %-16s  %8.2f s  loop %7.2f+%7.2f  %s%s\n", i, info.number,
			            medley_subsong_name(mod, i), info.duration, info.loop_start, info.loop_length,
			            info.looped ? "looped" : "ends", info.random ? " random" : "");
		}
		medley_close(mod);
		return 0;
	}
	if (medley::FPModule::probe(data.data(), data.size())) {
		// Future Player: LC as an offset into the file's hunk (SIL: the silent loop).
		medley::FPModule fm;
		if (!fm.load(data.data(), data.size())) {
			std::fprintf(stderr, "not a Future Player file\n");
			return 1;
		}
		medley::FPReplayer r(fm);
		if (!r.start(std::atoi(argv[2]))) {
			std::fprintf(stderr, "no song %s\n", argv[2]);
			return 1;
		}
		const uint32_t silence = uint32_t(r.memory().size() - 4);
		uint32_t reg[4][4] = {};
		bool seen[4] = {};
		std::vector<medley::Write> out;
		for (int t = 0; t < ticks; t++) {
			out.clear();
			r.tick(out);
			for (const medley::Write &w : out)
				if (w.reg <= medley::Reg::VOL) {
					reg[w.channel][int(w.reg)] = w.value;
					seen[w.channel] = true;
				}
			std::printf("tick %d\n", t);
			for (int v = 0; v < 4; v++) {
				if (!seen[v])
					continue;
				if (reg[v][0] == silence)
					std::printf(" %d LC SIL", v);
				else
					std::printf(" %d LC %X", v, unsigned(reg[v][0]));
				std::printf(" LEN %X PER %X VOL %X\n", unsigned(reg[v][1]), unsigned(reg[v][2]), unsigned(reg[v][3]));
			}
		}
		return 0;
	}
	medley::Module m;
	if (!m.load(data.data(), data.size())) {
		std::fprintf(stderr, "not a Medley module\n");
		return 1;
	}
	medley::Replayer r(m);
	if (!r.start(std::atoi(argv[2]), uint16_t(counter))) {
		std::fprintf(stderr, "no song %s\n", argv[2]);
		return 1;
	}
	struct State {
		bool seen = false;
		uint32_t lc = 0, len = 0, per = 0, vol = 0;
	} st[4];
	std::vector<medley::Write> out;
	std::printf("# counter %04X\n", counter);
	for (int t = 0; t < ticks; t++) {
		out.clear();
		r.tick(out);
		for (const medley::Write &w : out) {
			State &s = st[w.channel];
			switch (w.reg) {
			case medley::Reg::LC: s.lc = w.value; s.seen = true; break;
			case medley::Reg::LEN: s.len = w.value; break;
			case medley::Reg::PER: s.per = w.value; break;
			case medley::Reg::VOL: s.vol = w.value; break;
			default: break;
			}
		}
		std::printf("tick %d\n", t);
		for (int v = 0; v < 4; v++) {
			const State &s = st[v];
			if (!s.seen)
				continue;
			std::printf(" %d LC ", v);
			const bool in_buf = s.lc >= r.buffer_offset(0) && s.lc < r.buffer_offset(0) + 128;
			if (in_buf)
				std::printf("BUF");
			else if (s.lc == r.silence_offset())
				std::printf("SIL");
			else
				std::printf("%X", unsigned(s.lc));
			std::printf(" LEN %X PER %X VOL %X", unsigned(s.len), unsigned(s.per), unsigned(s.vol));
			if (in_buf && s.len) {
				std::printf(" DATA ");
				for (uint32_t i = 0; i < 2 * s.len; i++)
					std::printf("%02X", r.memory()[s.lc + i]);
			}
			if (debug) {
				const medley::Replayer::Debug d = r.debug(v);
				std::printf("  # loops %d instr %X note %X level %X", d.loops, unsigned(d.instrument), unsigned(d.note), unsigned(d.level));
				for (int k = 1; k < 5; k++)
					std::printf(" k%d t%d:%X", k, d.targets[k], unsigned(d.y[k]));
			}
			std::printf("\n");
		}
	}
	return 0;
}
