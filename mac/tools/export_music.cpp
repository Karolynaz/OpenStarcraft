// Host-only importer for the player's two original disc containers.
#include "original_archive.h"
#include <fstream>
#include <cstring>

static void save(data_loading::mpq_file<DiscReader>& disc, const std::string& name, bool expansion=false) {
	a_vector<uint8_t> wav;
	if (!extract(disc, a_string("music/")+name.c_str()+".wav", wav))
		throw std::runtime_error("Missing track: "+name);
	// The originals are mixer-native PCM. Skip optional RIFF metadata chunks.
	auto u32 = [&](size_t p) {
		uint32_t n;
		std::memcpy(&n, wav.data()+p, 4);
		return n;
	};
	bool native=false;
	for (size_t p=12; p+8<=wav.size();) {
		const size_t n=u32(p+4);
		if (n>wav.size()-p-8) break;
		if (!std::memcmp(&wav[p],"fmt ",4) && n>=16)
			native=u32(p+8)==0x00020001 && u32(p+12)==22050 && u32(p+20)==0x00100004;
		if (!std::memcmp(&wav[p],"data",4) && native && n && n%4==0) {
			std::ofstream out(std::string("build/music/")+(expansion?"bw-":"")+name+".pcm",std::ios::binary);
			out.write(reinterpret_cast<const char*>(&wav[p+8]),n);
			out.close();
			if (!out) throw std::runtime_error("Cannot write "+name);
			return;
		}
		p+=8+n+(n&1);
	}
	throw std::runtime_error("Expected stereo 16-bit 22050 Hz: "+name);
}

int main(int argc,char** argv) try {
	if (argc!=3) return 2;
	data_loading::mpq_file<DiscReader> sc(argv[1]), bw(argv[2]);
	save(sc,"title");
	for (std::string race : {"terran","zerg","protoss"}) {
		for (auto suffix : {"rdyroom","vict","defeat"}) save(sc,race.substr(0,1)+suffix);
		for (int n=1;n<=3;++n) save(sc,race+std::to_string(n));
		// The other two tracks are identical on the two discs.
		save(bw,race+"1",true);
	}
	save(bw,"radiofreezerg");
} catch (const std::exception& e) {
	std::fprintf(stderr,"Music import: %s\n",e.what());
	return 1;
}
