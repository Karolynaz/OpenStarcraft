// Adds the voices the desktop client plays to a prepared OBWAUD2 effect bank
// (the 3DS audio/effects-all.bin), read from the player's own MPQs:
// advisor warnings and errors, research/upgrade lines, the SCV's
// construction-complete line, and every unit's ready, select, acknowledge
// and annoyed lines. Existing entries are kept byte for byte.
//
//   build/extend-bank <data root> <bank in> <bank out>
#include "game_screen.h"
#include "mac_audio.h"
#include <fstream>
#include <map>
#include <set>
namespace bwgame { namespace ui {
void log_str(a_string s) { fwrite(s.data(), s.size(), 1, stdout); }
void fatal_error_str(a_string s) { fprintf(stderr, "%s\n", s.c_str()); std::terminate(); }
}}

namespace {
struct Entry { unsigned priority = 0, flags = 0; std::vector<uint8_t> pcm; };
uint32_t get32(const std::vector<uint8_t>& d, size_t o) { return uint32_t(d[o] | d[o + 1] << 8 | d[o + 2] << 16 | uint32_t(d[o + 3]) << 24); }
void put32(std::vector<uint8_t>& d, uint32_t v) { for (int i = 0; i < 4; ++i) d.push_back(uint8_t(v >> (8 * i))); }
}

int main(int argc, char** argv) {
	if (argc != 4) { std::fprintf(stderr, "usage: extend-bank <data root> <bank in> <bank out>\n"); return 2; }
	pc::Assets assets;
	if (!assets.init(argv[1])) { std::fprintf(stderr, "game data: %s\n", assets.error.c_str()); return 1; }
	std::ifstream in(argv[2], std::ios::binary);
	std::vector<uint8_t> raw((std::istreambuf_iterator<char>(in)), {});
	if (raw.size() < 20 || std::memcmp(raw.data(), "OBWAUD2\0", 8) || get32(raw, 16) != 1) { std::fprintf(stderr, "not an 8-bit OBWAUD2 bank\n"); return 1; }
	const uint32_t count = get32(raw, 8), size = get32(raw, 12), start = 20 + count * 20;
	if (raw.size() != start + size) { std::fprintf(stderr, "bank length mismatch\n"); return 1; }
	std::map<unsigned, Entry> bank;
	for (uint32_t i = 0; i < count; ++i) {
		const size_t r = 20 + i * 20;
		const uint32_t id = get32(raw, r), offset = get32(raw, r + 4), samples = get32(raw, r + 8);
		if (offset + samples > size) { std::fprintf(stderr, "bad entry %u\n", id); return 1; }
		Entry e; e.priority = get32(raw, r + 12); e.flags = get32(raw, r + 16);
		e.pcm.assign(raw.begin() + start + offset, raw.begin() + start + offset + samples);
		bank[id] = std::move(e);
	}

	using namespace bwgame;
	a_vector<uint8_t> data;
	assets.load(data, "arr/sfxdata.dat");
	const auto sounds = data_loading::load_sfxdata_dat(data);
	string_table_data tbl; assets.load(tbl.data, "arr/sfxdata.tbl");
	assets.load(data, "arr/units.dat");
	const auto units = data_loading::load_units_dat(data);

	std::set<unsigned> wanted;
	for (unsigned id = 117; id <= 164; ++id) wanted.insert(id); // advisor lines
	auto range = [&](int first, int last) { for (int i = first; i > 0 && i <= last; ++i) wanted.insert(unsigned(i)); };
	for (const auto& t : units.vec) {
		if (t.ready_sound > 0) wanted.insert(unsigned(t.ready_sound));
		range(t.first_what_sound, t.last_what_sound);
		range(t.first_yes_sound, t.last_yes_sound);
		range(t.first_pissed_sound, t.last_pissed_sound);
	}

	unsigned added = 0, skipped = 0; size_t added_bytes = 0;
	for (unsigned id : wanted) {
		if (bank.count(id) || id >= sounds.vec.size() || !sounds.vec[id].filename_index) continue;
		a_vector<uint8_t> wav;
		const std::string name = std::string("sound\\") + tbl[size_t(sounds.vec[id].filename_index)].c_str();
		if (!pc::try_load(assets.load, wav, name.c_str())) { ++skipped; continue; }
		const auto clip = pc::Audio::decode_wav(wav);
		// The 3DS mixer keeps native effects within 256 KiB of 8-bit PCM.
		if (!clip || clip->samples.size() > 256 * 1024) { ++skipped; continue; }
		Entry e; e.priority = unsigned(sounds.vec[id].priority); e.flags = unsigned(sounds.vec[id].flags);
		for (int16_t s : clip->samples) e.pcm.push_back(uint8_t(int8_t(s >> 8)));
		added_bytes += e.pcm.size();
		bank[id] = std::move(e); ++added;
	}
	if (bank.size() > 1200) { std::fprintf(stderr, "too many effects (%zu)\n", bank.size()); return 1; }

	std::vector<uint8_t> records, payload;
	for (const auto& kv : bank) {
		put32(records, kv.first); put32(records, uint32_t(payload.size())); put32(records, uint32_t(kv.second.pcm.size()));
		put32(records, kv.second.priority); put32(records, kv.second.flags);
		payload.insert(payload.end(), kv.second.pcm.begin(), kv.second.pcm.end());
	}
	if (payload.size() > 64u * 1024 * 1024) { std::fprintf(stderr, "bank over 64 MiB\n"); return 1; }
	std::vector<uint8_t> out(raw.begin(), raw.begin() + 8);
	put32(out, uint32_t(bank.size())); put32(out, uint32_t(payload.size())); put32(out, 1);
	out.insert(out.end(), records.begin(), records.end());
	out.insert(out.end(), payload.begin(), payload.end());
	std::ofstream f(argv[3], std::ios::binary);
	f.write(reinterpret_cast<const char*>(out.data()), std::streamsize(out.size()));
	if (!f) { std::fprintf(stderr, "write failed\n"); return 1; }
	std::printf("%u effects before, %u added (%.1f MiB), %u unreadable; %zu effects, %.1f MiB\n",
		count, added, added_bytes / 1048576.0, skipped, bank.size(), out.size() / 1048576.0);
	return 0;
}
