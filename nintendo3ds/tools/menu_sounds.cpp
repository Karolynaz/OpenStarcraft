// Extract the four Mac UI cues from the local game archives.
#include "game_screen.h"
#include "mac_audio.h"
#include <fstream>
#include <map>
#include <set>
namespace bwgame { namespace ui {
void log_str(a_string s) { fwrite(s.data(), s.size(), 1, stdout); }
void fatal_error_str(a_string s) { fprintf(stderr, "%s\n", s.c_str()); std::terminate(); }
}}

int main(int argc, char** argv) {
	if (argc != 3) { std::fprintf(stderr, "usage: menu-sounds <data root> <output>\n"); return 2; }
	pc::Assets assets;
	if (!assets.init(argv[1])) { std::fprintf(stderr, "game data: %s\n", assets.error.c_str()); return 1; }
	using namespace bwgame;
	a_vector<uint8_t> data;
	assets.load(data, "arr/sfxdata.dat");
	const auto sounds = data_loading::load_sfxdata_dat(data);
	string_table_data tbl; assets.load(tbl.data, "arr/sfxdata.tbl");
	std::ofstream out(argv[2],std::ios::binary);
	for(unsigned id : {165u,166u,172u,173u}) {
		a_vector<uint8_t> wav;
		const std::string name = std::string("sound\\") + tbl[size_t(sounds.vec[id].filename_index)].c_str();
		std::fprintf(stderr,"%s\n",name.c_str());
		if(!pc::try_load(assets.load,wav,name.c_str()))return 1;
		const auto clip=pc::Audio::decode_wav(wav);
		if(!clip)return 1;
		uint32_t n=clip->samples.size();
		out.write(reinterpret_cast<const char*>(&n),4);
		for(int16_t v:clip->samples)out.put(char(v>>8));
		while(n++%4)out.put(0);
	}
	return out?0:1;
}
