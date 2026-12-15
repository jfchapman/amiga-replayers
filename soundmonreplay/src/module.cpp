// SoundMonReplay: loading a song (docs/SoundMon-format.md, section 2).
#include "module.h"

#include <algorithm>
#include <cstring>

namespace smon {

namespace {

uint16_t be16(const uint8_t *p) { return uint16_t(p[0] << 8 | p[1]); }

// The songs of Taipan's SoundMon music disk (1991), all Zzzax's V.2 songs, which its own player plays
// (Player::TaipanDisk): FNV-1a checksums of the files, modland's names. Each is byte for byte the
// disk's copy. (The disk's tylon differs from modland's tylon - reset part, so that one isn't here.)
const uint64_t kTaipanDiskSongs[] = {
	0xDDB085A7CB53A98Aull,  // soundfx
	0x56EA59020C58A06Eull,  // flash - loading tune
	0xA144A9EE9B7BDE9Full,  // circularium
	0x14A2D3BB47893AF5ull,  // crisis
	0x8BF6D9C0AA73E123ull,  // crystals
	0x956D3F32F6A3C627ull,  // dark angel
	0xE6243BD782BB9A40ull,  // dig this
	0x3A1B18EB637CDC43ull,  // dimension five
	0x110DAF00310C4B66ull,  // dreamscape
	0x9DC4F349D7FCDDE4ull,  // exclusive
	0xBE54314D23C8B36Eull,  // funtune
	0xF7B845BB3A96AF36ull,  // heavens devil
	0x83687D7E08400114ull,  // lightstorm
	0x36BFE1284B278BFFull,  // marching doves
	0x0463130F78BFD393ull,  // rain forest
	0xDDF676634D5415FCull,  // rasta blasta
	0xD71CE95524ED1AEBull,  // sensibility
	0xEB2A50984883FCD5ull,  // sing sing sing
	0x11DEC735AB87D59Dull,  // spectral
	0x15E7F07CBE3A4709ull,  // spooky
	0x22641E5457693E02ull,  // stellarium
	0x1FEAB0F50D20454Dull,  // teflon
	0x802F3C4D41147BEEull,  // the wall
	0x1DEAA2A7887E3B28ull,  // vendetta
	0xDCAA1DD878F0AC94ull,  // wonder world
	0x5A25D88FA7C56668ull,  // zyrotrom
};

// The songs of The Time Circle's Expressions music disk (1989), which its own player plays
// (Player::Expressions): FNV-1a checksums, modland's names. Each is byte for byte the disk's copy;
// the disk's commando, frontier, ghosts'n goblins, green beret, new dimension, no mercy and
// spaceship 505 differ from modland's, so they aren't here.
const uint64_t kExpressionsSongs[] = {
	0x05CC5A0EE9F67FB6ull,  // ascension - theme of brian
	0x560B1BC73DA0404Cull,  // astra
	0x3CE8A5907239573Full,  // black and white
	0x4A3EF7447EF16E91ull,  // chase
	0x676D5926F811E2A2ull,  // eternity
	0x2DE16717AFCD51B7ull,  // expressions
	0x1F4FB6F1D1D88226ull,  // light circles
	0x063EAD24F97A323Eull,  // neverending story
	0xDF81610AAF4FF473ull,  // new edition
	0xEC965B4B7B910D4Bull,  // newmod3
	0xD7236201086F7E99ull,  // no surrender
	0x71005770CCDD3FEFull,  // ocean loader
	0x2301E3FB32AD13FCull,  // qume
	0x4272A38FF255F544ull,  // rocking chair
	0x418682C430E8288Full,  // sanctuary - brian's song
	0xC283DF29C36BA544ull,  // selector
	0x3BA1FF20AA49509Bull,  // skybird
	0xE0A9410167190938ull,  // soulmachine
	0xC5B4C8AA4DE19F4Cull,  // stealth
	0x8B39FD5FC9A9DDB4ull,  // synthdrum
	0xF9648D26FAB251E0ull,  // terra cresta
	0x671995A07E710E37ull,  // the timecircle - theme
	0x9B016A4A40BB9F64ull,  // the timecircle - trial
	0x886E51D4C29877EFull,  // traxx
	0x72BEB62A2A0BB978ull,  // visor
	0x48904F3CBBCF6965ull,  // voyage
	0x57A86ED2747E12D1ull,  // weird dream
};

}  // namespace

Rules Rules::of(Player p) {
	Rules r;
	if (p == Player::V3 || p == Player::TaipanDisk) {
		r.jump_at_row_end = r.sample_restart = r.sample_attack = r.synth_one_loops = true;
		r.option6_vibrato = r.tick_order = r.speed0_256 = r.late_copy = true;
		r.synth_volume_late = r.option9_adsr = r.lfo_full = r.fx = true;
	}
	if (p == Player::TaipanDisk) {
		r.synth_volume_late = false;
		r.vibrato_free = true;
		r.keep_sound_stops = true;
		r.no_options_bd = true;
	}
	if (p == Player::Expressions) {
		r.fx = r.no_options_bd = r.keep_sound_stops = r.option9_adsr = true;
		r.late_copy = r.copy_always = true;
	}
	return r;
}

bool Module::probe(const uint8_t *data, size_t size) {
	if (!data || size < 512)
		return false;
	return std::memcmp(data + 26, "BPSM", 4) == 0 || std::memcmp(data + 26, "V.2", 3) == 0 ||
	       std::memcmp(data + 26, "V.3", 3) == 0;
}

bool Module::load(const uint8_t *data, size_t size) {
	if (!probe(data, size))
		return false;
	file.assign(data, data + size);
	if (std::memcmp(data + 26, "BPSM", 4) == 0) {
		version = Version::BPSM;
		wave_count = 0;
	} else {
		version = data[28] == '3' ? Version::V3 : Version::V2;
		wave_count = data[29];
	}
	player = version == Version::BPSM ? Player::SoundMon1 : version == Version::V3 ? Player::V3 : Player::V2;
	if (version == Version::V2) {
		uint64_t sum = 14695981039346656037ull;  // FNV-1a
		for (size_t i = 0; i < size; i++)
			sum = (sum ^ data[i]) * 1099511628211ull;
		for (const uint64_t song : kTaipanDiskSongs)
			if (song == sum)
				player = Player::TaipanDisk;
		for (const uint64_t song : kExpressionsSongs)
			if (song == sum)
				player = Player::Expressions;
	}
	rules = Rules::of(player);
	title.assign(reinterpret_cast<const char *>(data), 26);
	title = title.substr(0, title.find('\0'));
	while (!title.empty() && title.back() == ' ')
		title.pop_back();

	step_count = be16(data + 30);
	if (step_count == 0 || 512 + size_t(step_count) * 16 > size)
		return false;
	steps.resize(size_t(step_count) * 4);
	track_count = 0;
	for (int s = 0; s < step_count; s++) {
		for (int v = 0; v < 4; v++) {
			const uint8_t *p = data + 512 + 16 * s + 4 * v;
			Entry &e = steps[size_t(s) * 4 + size_t(v)];
			e.track = be16(p);
			e.sound_transpose = int8_t(p[2]);
			e.transpose = int8_t(p[3]);
			track_count = std::max<int>(track_count, e.track);
		}
	}
	track_base = 512 + uint32_t(step_count) * 16;
	wave_base = track_base + uint32_t(track_count) * 48;
	if (wave_base > size)
		return false;

	uint32_t sample_at = wave_base + uint32_t(wave_count) * 64;
	for (int i = 1; i <= 15; i++) {
		const uint8_t *p = data + 32 + 32 * (i - 1);
		Instrument &ins = instruments[i];
		ins = Instrument();
		if (p[0] == 0xFF && version != Version::BPSM) {
			ins.synth = true;
			Synth &s = ins.syn;
			s.wave = p[1];
			s.words = be16(p + 2);
			s.adsr_ctl = p[4];
			s.adsr_table = p[5];
			s.adsr_len = be16(p + 6);
			s.adsr_speed = p[8];
			s.lfo_ctl = p[9];
			s.lfo_table = p[10];
			s.lfo_depth = p[11];
			s.lfo_len = be16(p + 12);
			if (version == Version::V3) {
				s.lfo_delay = p[14];
				s.lfo_speed = p[15];
				s.eg_ctl = p[16];
				s.eg_table = p[17];
				s.eg_len = be16(p + 18);
				s.eg_delay = p[20];
				s.eg_speed = p[21];
				s.fx = p[22];
				s.fx_speed = p[23];
				s.fx_delay = p[24];
				s.mod_ctl = p[25];
				s.mod_table = p[26];
				s.mod_speed = p[27];
				s.mod_delay = p[28];
				s.volume = p[29];
				s.mod_len = be16(p + 30);
			} else {
				s.lfo_delay = be16(p + 14);
				s.lfo_speed = p[16];
				s.eg_ctl = p[17];
				s.eg_table = p[18];
				s.eg_b19 = p[19];
				s.eg_len = be16(p + 20);
				s.eg_delay = be16(p + 22);
				s.eg_speed = p[24];
				s.volume = p[25];
			}
			// A table length of 0 doesn't stop the table: it runs on through the following
			// waveforms (traced for ADSR and EG), as 65536 would.
			for (int *len : {&s.adsr_len, &s.lfo_len, &s.eg_len, &s.mod_len})
				if (*len == 0)
					*len = 65536;
		} else {
			Sample &s = ins.sample;
			s.name.assign(reinterpret_cast<const char *>(p), 24);
			s.name = s.name.substr(0, s.name.find('\0'));
			while (!s.name.empty() && s.name.back() == ' ')
				s.name.pop_back();
			s.words = be16(p + 24);
			s.loop_bytes = be16(p + 26);
			s.loop_words = be16(p + 28);
			s.volume = be16(p + 30);
			s.offset = sample_at;
			// V.3 steps past each sample by its length in bytes as a 16-bit value: a sample of
			// 32,768 words or more puts the next one 65,536 bytes too early.
			sample_at += version == Version::V3 ? (uint32_t(s.words) * 2) & 0xFFFF : uint32_t(s.words) * 2;
		}
	}
	return true;
}

Row Module::row(int track, int r) const {
	Row out;
	if (track < 1 || track > track_count)
		return out;
	const uint32_t at = track_base + uint32_t(track - 1) * 48 + uint32_t(r) * 3;
	if (at + 3 > file.size())
		return out;
	out.note = int8_t(file[at]);
	out.instrument = file[at + 1] >> 4;
	out.option = file[at + 1] & 15;
	out.data = file[at + 2];
	return out;
}

}  // namespace smon
