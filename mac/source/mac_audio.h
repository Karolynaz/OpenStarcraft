// SDL audio for the desktop client. Uses the same prepared OBWAUD banks and
// race music tracks as the 3DS build (from the player's own game files).
#pragma once
#include "pc_assets.h"
#include <SDL.h>
#include <array>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace pc {

struct Audio {
	struct Clip { std::vector<int16_t> samples; unsigned priority = 0; };
	struct Voice { std::shared_ptr<const Clip> clip; size_t pos = 0; float left = 0, right = 0; unsigned id = 0; };
	SDL_AudioDeviceID device = 0;
	std::mutex lock;
	std::vector<std::shared_ptr<const Clip>> effects = std::vector<std::shared_ptr<const Clip>>(2300);
	std::array<Voice, 12> voices{};
	Voice radio;
	std::vector<int16_t> music; // stereo
	size_t music_pos = 0;
	float music_volume = 0.55f, effects_volume = 0.8f;
	std::string score, legacy_audio, now_playing;
	std::vector<std::string> playlist;
	size_t next_index=0;
	bool loop_track=false;
	bool muted = false;

	Loader load;
	Audio(const Loader& loader, bool mute) : load(loader), muted(mute) {
		if (mute) return;
		SDL_AudioSpec want{}, have{};
		want.freq = 22050; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = 1024;
		want.callback = [](void* user, Uint8* stream, int len) { static_cast<Audio*>(user)->mix(reinterpret_cast<int16_t*>(stream), size_t(len) / 4); };
		want.userdata = this;
		device = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
		if (device) SDL_PauseAudioDevice(device, 0);
	}
	~Audio() { if (device) SDL_CloseAudioDevice(device); }

	void mix(int16_t* out, size_t frames) {
		std::lock_guard<std::mutex> g(lock);
		for (size_t i = 0; i < frames; ++i) {
			float l = 0, r = 0;
			if (music_pos*2 < music.size()) {
				l += music[music_pos * 2] * music_volume;
				r += music[music_pos * 2 + 1] * music_volume;
				if (++music_pos * 2 >= music.size()) {
					if (loop_track) music_pos=0;
					else request_next_track=true;
				}
			}
			if(radio.clip){
				const float speech=radio.clip->samples[radio.pos++]*effects_volume;
				l+=speech;r+=speech;
				if(radio.pos>=radio.clip->samples.size())radio.clip.reset();
			}
			for (auto& v : voices) {
				if (!v.clip) continue;
				const float s = v.clip->samples[v.pos] * effects_volume;
				l += s * v.left; r += s * v.right;
				if (++v.pos >= v.clip->samples.size()) v.clip.reset();
			}
			out[i * 2] = int16_t(std::max(-32768.f, std::min(32767.f, l)));
			out[i * 2 + 1] = int16_t(std::max(-32768.f, std::min(32767.f, r)));
		}
	}
	std::atomic<bool> request_next_track{false};

	static uint32_t rd32(FILE* f) { unsigned char b[4]; if (std::fread(b, 1, 4, f) != 4) return ~0u; return b[0] | b[1] << 8 | b[2] << 16 | uint32_t(b[3]) << 24; }
	// Load an OBWAUD1/2 bank. `speech_only` keeps mission speech/override ids.
	bool load_bank(const std::string& path, bool override_existing) {
		FILE* f = std::fopen(path.c_str(), "rb");
		if (!f) return false;
		char magic[8];
		bool ok = std::fread(magic, 1, 8, f) == 8;
		const bool v2 = ok && !std::memcmp(magic, "OBWAUD2\0", 8);
		ok = ok && (v2 || !std::memcmp(magic, "OBWAUD1\0", 8));
		const uint32_t count = ok ? rd32(f) : 0, size = ok ? rd32(f) : 0, width = v2 ? rd32(f) : 2;
		struct E { uint32_t id, offset, samples, priority, flags; };
		std::vector<E> entries;
		for (uint32_t i = 0; ok && i < count && i < 4096; ++i) entries.push_back({rd32(f), rd32(f), rd32(f), rd32(f), rd32(f)});
		const long base = std::ftell(f);
		std::vector<uint8_t> blob(size);
		ok = ok && size < 128u * 1024 * 1024 && std::fread(blob.data(), 1, size, f) == size;
		std::fclose(f);
		if (!ok) return false;
		(void)base;
		std::vector<std::shared_ptr<const Clip>> loaded(effects.size());
		for (auto& e : entries) {
			if (e.id >= effects.size() || e.offset > size || e.samples > (size - e.offset) / width) continue;
			if (effects[e.id] && !override_existing) continue;
			auto c = std::make_shared<Clip>();
			c->priority = e.priority;
			c->samples.resize(e.samples);
			const uint8_t* p = blob.data() + e.offset;
			for (uint32_t s = 0; s < e.samples; ++s)
				c->samples[s] = width == 1 ? int16_t(int(int8_t(p[s])) * 256) : int16_t(p[s * 2] | p[s * 2 + 1] << 8);
			loaded[e.id] = std::move(c);
		}
		std::lock_guard<std::mutex> g(lock);
		for (size_t i = 0; i < loaded.size(); ++i) if (loaded[i]) effects[i] = std::move(loaded[i]);
		return true;
	}
	void clear_mission_speech() {
		std::lock_guard<std::mutex> g(lock);
		for (size_t i = 1200; i < effects.size(); ++i) effects[i].reset();
	}
	// Sounds missing from the prepared banks (annoyed lines, advisor) come
	// straight from the WAV files in the player's MPQs.
	std::vector<std::string> sfx_names;
	std::vector<unsigned> sfx_priority;
	std::vector<bool> sfx_tried;
	std::unordered_map<std::string, std::shared_ptr<const Clip>> named;
	void read_sfx_table() {
		if (!sfx_names.empty()) return;
		try {
			a_vector<uint8_t> data; load(data, "arr/sfxdata.dat");
			const auto types = bwgame::data_loading::load_sfxdata_dat(data);
			bwgame::string_table_data tbl; load(tbl.data, "arr/sfxdata.tbl");
			for (const auto& t : types.vec) { sfx_names.push_back(t.filename_index ? std::string(tbl[size_t(t.filename_index)]) : std::string()); sfx_priority.push_back(unsigned(t.priority)); }
		} catch (...) {}
		sfx_tried.assign(sfx_names.size(), false);
		if (sfx_names.empty()) sfx_names.push_back({});
	}
	static std::shared_ptr<const Clip> decode_wav(const a_vector<uint8_t>& d) {
		auto u16 = [&](size_t o) { return unsigned(d[o] | d[o + 1] << 8); };
		auto u32 = [&](size_t o) { return uint32_t(d[o] | d[o + 1] << 8 | d[o + 2] << 16 | uint32_t(d[o + 3]) << 24); };
		if (d.size() < 44 || std::memcmp(d.data(), "RIFF", 4) || std::memcmp(d.data() + 8, "WAVE", 4)) return nullptr;
		unsigned channels = 1, rate = 22050, bits = 16, format = 1; size_t data_at = 0, data_len = 0;
		for (size_t p = 12; p + 8 <= d.size();) {
			const uint32_t len = u32(p + 4);
			if (!std::memcmp(d.data() + p, "fmt ", 4) && p + 24 <= d.size()) { format = u16(p + 8); channels = u16(p + 10); rate = u32(p + 12); bits = u16(p + 22); }
			else if (!std::memcmp(d.data() + p, "data", 4)) { data_at = p + 8; data_len = std::min<size_t>(len, d.size() - data_at); break; }
			p += 8 + len + (len & 1);
		}
		if (!data_at || format != 1 || !channels || !rate || (bits != 8 && bits != 16)) return nullptr;
		const size_t frame_bytes = channels * bits / 8, frames = data_len / frame_bytes;
		auto c = std::make_shared<Clip>();
		const size_t out = size_t(uint64_t(frames) * 22050 / rate);
		c->samples.resize(out);
		for (size_t i = 0; i < out; ++i) {
			const size_t f = std::min(frames - 1, size_t(uint64_t(i) * rate / 22050));
			const size_t o = data_at + f * frame_bytes;
			c->samples[i] = bits == 16 ? int16_t(u16(o)) : int16_t((int(d[o]) - 128) << 8);
		}
		return c->samples.empty() ? nullptr : c;
	}
	std::shared_ptr<const Clip> load_wav(const std::string& name) {
		a_vector<uint8_t> data;
		if (!try_load(load, data, ("sound\\" + name).c_str())) return nullptr;
		return decode_wav(data);
	}
	void ensure(unsigned id) {
		if (id >= effects.size() || effects[id] || id >= 1200) return;
		read_sfx_table();
		if (id >= sfx_names.size() || sfx_tried[id] || sfx_names[id].empty()) return;
		sfx_tried[id] = true;
		if (auto c = load_wav(sfx_names[id])) {
			auto clip = std::make_shared<Clip>(*c); clip->priority = id < sfx_priority.size() ? sfx_priority[id] : 0;
			effects[id] = clip;
		}
	}
	// Play a WAV by its path under sound\ (advisor lines).
	void play_named(const std::string& name, float volume = 1) {
		if (muted || !device) return;
		auto it = named.find(name);
		if (it == named.end()) it = named.emplace(name, load_wav(name)).first;
		if (!it->second) return;
		std::lock_guard<std::mutex> g(lock);
		for (auto& v : voices) if (v.clip == it->second && v.pos < 22050) return;
		Voice* slot = nullptr;
		for (auto& v : voices) if (!v.clip) { slot = &v; break; }
		if (!slot) slot = &voices[0];
		slot->clip = it->second; slot->pos = 0; slot->id = ~0u; slot->left = slot->right = volume;
	}
	// x_rel in [-1, 1], volume in [0, 1].
	void play(unsigned id, float pan, float volume) {
		if (muted || !device || id >= effects.size()) return;
		ensure(id);
		std::lock_guard<std::mutex> g(lock);
		auto clip = effects[id];
		if (!clip) return;
		// The same sound twice at once is louder, not more informative.
		for (auto& v : voices) if (v.clip == clip && v.pos < 2205) return;
		Voice* slot = nullptr;
		for (auto& v : voices) if (!v.clip) { slot = &v; break; }
		if (!slot) {
			for (auto& v : voices) if (!slot || v.clip->priority < slot->clip->priority || (v.clip->priority == slot->clip->priority && v.pos > slot->pos)) slot = &v;
			if (slot->clip->priority > clip->priority) return;
		}
		pan = std::max(-1.f, std::min(1.f, pan));
		slot->clip = clip; slot->pos = 0; slot->id = id;
		slot->left = volume * (pan > 0 ? 1 - pan * 0.7f : 1.f);
		slot->right = volume * (pan < 0 ? 1 + pan * 0.7f : 1.f);
	}
	unsigned play_radio(unsigned id,unsigned fallback){
		std::lock_guard<std::mutex> g(lock);
		if(id>=effects.size() || !effects[id] || effects[id]->samples.empty())return fallback;
		if(device && !muted){radio.clip=effects[id];radio.pos=0;}
		return unsigned(effects[id]->samples.size()*1000/22050);
	}
	void stop_effects() { std::lock_guard<std::mutex> g(lock);radio.clip.reset(); for (auto& v : voices) v.clip.reset(); }

	void locate_music(const std::string& root) {
		legacy_audio=root+"/audio/";
		char* base=SDL_GetBasePath();
		const std::string dir=base?base:"";
		SDL_free(base);
		// CLI, private bundled app, local development app, external data.
		for (auto path : {dir+"music/",dir+"../../../music/",root+"/music/"}) {
			if (FILE* f=std::fopen((path+"title.pcm").c_str(),"rb")) {
				std::fclose(f);
				score=path;
				break;
			}
		}
	}
	bool load_track(const std::string& name, bool loop) {
		std::string path=score+name+".pcm";
		if (score.empty()) {
			std::string sub;
			if (name.find("protoss")==0) sub="protoss/";
			if (name.find("zerg")==0) sub="zerg/";
			path=legacy_audio+sub+name+".pcm";
		}
		std::vector<int16_t> data;
		if (FILE* f=std::fopen(path.c_str(),"rb")) {
			std::fseek(f,0,SEEK_END);
			const long n=std::ftell(f);
			std::rewind(f);
			if (n>0 && n%4==0) {
				data.resize(size_t(n)/2);
				if (std::fread(data.data(),1,n,f)!=size_t(n)) data.clear();
			}
			std::fclose(f);
		}
		if (data.empty()) return false;
		std::lock_guard<std::mutex> g(lock);
		music.swap(data);
		music_pos=0;
		now_playing=name;
		loop_track=loop;
		request_next_track=false;
		return true;
	}
	void set_music(std::vector<std::string> tracks) {
		if (muted || !device) return;
		playlist=std::move(tracks);
		next_index=0;
		next_track();
	}
	void next_track() {
		for (size_t i=0;i<playlist.size();++i) {
			const auto& track=playlist[next_index];
			next_index=(next_index+1)%playlist.size();
			if (load_track(track,playlist.size()==1)) return;
		}
		std::lock_guard<std::mutex> g(lock);
		music.clear();
		now_playing.clear();
		request_next_track=false;
	}
	bool radio_free_zerg() {
		return !muted && device && !score.empty() && load_track("radiofreezerg",false);
	}
	void poll() { if (request_next_track) next_track(); }

};

}
