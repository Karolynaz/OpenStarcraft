// Menus and match flow for the desktop client: main menu, campaign episodes,
// custom games, save/load, in-game menu, mission briefing and results.
#pragma once
#include "game_screen.h"
#include "draw2d.h"
#include "title_figures.h"
#include "../../nintendo3ds/art/orbit.h"
asm(".const\n_orbit_font:\n.incbin \"source/Orbitron.ttf\"\n_orbit_end:\n.text");
extern "C" const unsigned char orbit_font[], orbit_end[];
#include "mac_audio.h"
#include <SDL.h>
#include <algorithm>
#include <ctime>
#include <dirent.h>
#include <fstream>
#include <functional>
#include <map>
#include <sstream>
#include <sys/stat.h>

namespace pc {

struct LaunchRequest {
	enum Kind { none, skirmish, campaign, load, replay } kind = none;
	std::string map;
	unsigned race = 1, mission = 0, funds=0, start=0, pace=0;
	int opponents[7] = {0,-1,-1,-1,-1,-1,-1}; // native race, 3 random, -1 closed
	port3ds::AiDifficulty difficulty = port3ds::AiDifficulty::medium;
	unsigned game_type = 0;
	std::array<unsigned,8> teams{{0,1,1,1,1,1,1,1}}, colors{{0,1,2,3,4,5,6,7}};
	std::array<int,8> levels{{-1,1,1,1,1,1,1,1}};
};

struct MenuItem { std::string label; bool enabled = true; std::string value; int x0 = -1, y0 = 0, x1 = 0, y1 = 0, tx = 0, ty = 0; };

// One control of an original glue dialog layout (rez\*.bin).
struct GlueControl { uint32_t flags=0; int x0 = 0, y0 = 0, x1 = 0, y1 = 0, id = 0, type = 0, tx = 0, ty = 0; std::string text; };
inline std::vector<GlueControl> load_glue(const Loader& load, const char* name) {
	std::vector<GlueControl> out;
	a_vector<uint8_t> d;
	if (!try_load(load, d, name) || d.size() < 86) return out;
	auto u32 = [&](size_t o) { return o + 4 <= d.size() ? uint32_t(d[o] | d[o + 1] << 8 | d[o + 2] << 16 | uint32_t(d[o + 3]) << 24) : 0u; };
	auto s16 = [&](size_t o) { return o + 2 <= d.size() ? int(int16_t(d[o] | d[o + 1] << 8)) : 0; };
	auto str = [&](size_t o) { std::string s; while (o && o < d.size() && d[o]) s += char(d[o++]); return s; };
	size_t o = u32(0x42);
	for (int guard = 0; o && o + 86 <= d.size() && guard < 200; ++guard) {
		GlueControl c;
		c.x0 = s16(o + 4); c.y0 = s16(o + 6); c.x1 = s16(o + 8); c.y1 = s16(o + 10);
		c.flags=u32(o+24); c.text = str(u32(o + 0x14)); c.id = s16(o + 0x20); c.type = s16(o + 0x22);
		c.tx = s16(o + 0x46); c.ty = s16(o + 0x48);
		out.push_back(c);
		o = u32(o);
	}
	return out;
}
// Button text without its hotkey prefix and colour codes.
inline std::string glue_label(const GlueControl& c) {
	std::string s = c.text, out;
	if (c.type == 14 && !s.empty()) s.erase(0, 1);
	for (char ch : s) if (ch == '\n' || static_cast<unsigned char>(ch) >= 0x20) out += ch;
	return out;
}

struct App {
	enum class Screen { title, main, missions, skirmish, load, replays, options, loading, briefing, game, pause, save, objectives, end_mission, result, story, location, alliances, confirm };
	Assets& assets;
	std::string root, user_dir;
	Audio& audio;
	bool quit = false;
	Screen screen = Screen::main;
	std::unique_ptr<port3ds::Engine> engine;
	std::unique_ptr<GameScreen> game;
	LaunchRequest current, pending;
	unsigned current_mission = ~0u;
	std::vector<MenuItem> items;
	int hover = -1, selected = 0, scroll = 0;
	std::string title, message;
	Screen back_to = Screen::main;
	unsigned episode = 0;
	std::vector<unsigned> episode_missions;
	std::vector<std::string> maps;
	int skirmish_map = 0, combo=-1;
	LaunchRequest skirmish_setup;
	std::vector<std::string> completed;
	int speed_index = 6; // Fastest
	int music_level = 6, sound_level = 8;
	int scale_mode = 1; // 0 smooth, 1 sharp pixels, 2 sharp at whole multiples
	bool muted = false;
	int language = 0; // 0 English, 1 Lithuanian (see lithuanian.h)
	const char* tr(const char* en, const char* lt) const { return language == 1 ? lt : en; }
	uint32_t elapsed_ms = 0;
	double tick_debt = 0;
	uint32_t result_delay = 0;
	bool victory = false;
	port3ds::Snapshot final_snapshot;
	unsigned next_mission = ~0u;
	std::map<std::string, Pcx> backgrounds;
	int mouse_x = 320, mouse_y = 240;
	std::string error_text;
	struct Briefing {
		struct Motion { std::string key, hover; float x,y,w,h; unsigned flags,widget; };
		std::vector<Motion> motions;
		TitleFigures clips;
		Faces faces;
		uint32_t start=0, lit_since=0;
		bool lit=false;
		std::vector<std::string> pages;
		std::vector<unsigned> voices, portraits, ms;
		std::vector<std::array<unsigned,5>> cast;
		std::string objectives;
		unsigned page = 0;
		uint32_t page_start = 0;
		std::map<unsigned, std::vector<uint16_t>> portrait_cache;
	} brief;
	void load_briefing(unsigned mission) {
		brief = Briefing();
		const std::string stem = root + "/campaign/" + port3ds::campaign::missions[mission].key;
		brief.start=elapsed_ms;
		brief.clips.load_full(clip_path(std::string("room-")+"ztp"[port3ds::campaign::missions[mission].race]));
		brief.clips.load_3ds(stem+"-animations.bin");
		std::ifstream motion(stem+".motion");
		Briefing::Motion m;
		while (motion>>m.key>>m.hover>>m.x>>m.y>>m.w>>m.h>>m.flags>>m.widget)
			brief.motions.push_back(m);
		std::ifstream f(stem + ".brief", std::ios::binary);
		std::string page; char c;
		while (f.get(c)) { if (c == '\f') { brief.pages.push_back(page); page.clear(); } else if (c != '\r') page += c; }
		if (!page.empty()) brief.pages.push_back(page);
		for (auto& p : brief.pages) if (p.find("-")!=0) p = lang::say(p);
		std::ifstream cast(stem+".brief-cast");
		std::ifstream a(stem + ".brief-audio"), info(stem + ".brief-info");
		bool objectives_first=false;
		for (size_t i = 0; i < brief.pages.size(); ++i) {
			unsigned v = 0, type = 0, portrait = 110, ms = 0;
			if (!(a >> v)) v = 0;
			if (!(info >> type >> portrait >> ms)) { portrait = 110; ms = 0; }
			// Briefing action 4 is the objectives panel, 8 is speech.
			if (!i) objectives_first=type==4 || (!type && !v && brief.pages[i].find("-")==0);
			brief.voices.push_back(v >= 1200 && v < 2300 ? v : 0);
			brief.portraits.push_back(portrait);
			brief.ms.push_back(ms);
			std::array<unsigned,5> slots;
			if (!(cast>>slots[0]>>slots[1]>>slots[2]>>slots[3]>>slots[4])) slots={{portrait,110,110,110,0}};
			brief.cast.push_back(slots);
		}
		if (objectives_first) {
			brief.objectives = brief.pages[0];
			brief.cast.erase(brief.cast.begin());
			brief.pages.erase(brief.pages.begin()); brief.voices.erase(brief.voices.begin());
			brief.portraits.erase(brief.portraits.begin()); brief.ms.erase(brief.ms.begin());
		}
		brief.page = 0;
		brief.page_start = elapsed_ms;
		if (!brief.pages.empty() && brief.voices[0]) audio.play(brief.voices[0], 0, 1);
	}
	const std::vector<uint16_t>& portrait_pixels(unsigned id) {
		auto it = brief.portrait_cache.find(id);
		if (it != brief.portrait_cache.end()) return it->second;
		std::vector<uint16_t> px;
		if (FILE* f = std::fopen((root + "/portraits/" + std::to_string(id) + ".bin").c_str(), "rb")) {
			px.resize(60 * 56);
			if (std::fread(px.data(), 2, px.size(), f) != px.size()) px.clear();
			std::fclose(f);
		}
		return brief.portrait_cache.emplace(id, std::move(px)).first->second;
	}
	void next_brief_page() {
		if (brief.page + 1 >= brief.pages.size()) return;
		++brief.page;
		brief.page_start = elapsed_ms;
		audio.stop_effects();
		if (brief.voices[brief.page]) audio.play(brief.voices[brief.page], 0, 1);
	}

	App(Assets& a, std::string r, std::string u, Audio& au) : assets(a), root(std::move(r)), user_dir(std::move(u)), audio(au) {
		mkdir((user_dir + "saves").c_str(), 0755);
		auto data = CFDataCreateWithBytesNoCopy(nullptr, orbit_font, orbit_end - orbit_font, kCFAllocatorNull);
		auto provider = CGDataProviderCreateWithCFData(data);
		auto font = CGFontCreateWithDataProvider(provider);
		if (font) {
			CTFontManagerRegisterGraphicsFont(font, nullptr);
			CGFontRelease(font);
		}
		CGDataProviderRelease(provider);
		CFRelease(data);
		assets.hotkeys_mac.read(user_dir);
		lang::spoken().path = root + "/campaign/lithuanian.txt";
		load_settings();
		load_progress();
		scan_maps();
		skirmish_setup.kind = LaunchRequest::skirmish;
		audio.load_bank(root + "/audio/effects-all.bin", false) || audio.load_bank(root + "/audio/effects.bin", false);
		audio.locate_music(root);
		menu_music();
		show_main();
		screen = Screen::title;
	}

	// ---- Persistence --------------------------------------------------------
	std::string username = "Player", draft;
	bool editing_name = false, auto_replay=false, hd_effects=true, weather_effects=true;
	Gameplay gameplay;
	void load_settings() {
		std::ifstream f(user_dir + "settings.txt");
		std::string k; int v; bool mode_saved=false;
		while (f >> k) {
			if (k == "name") { std::getline(f >> std::ws, username); continue; }
			if (!(f >> v)) break;
			if (k=="keys") key_scroll=std::max(0,std::min(6,v));
			if (k=="mouse") mouse_scroll=std::max(0,std::min(6,v));
			if (k=="gameplay") {
				gameplay.flags=(gameplay.flags&~uint64_t(Gameplay::legacy))|(unsigned(v)&Gameplay::legacy);
				if(!mode_saved)gameplay.movement=gameplay[Gameplay::Traffic];
			}
			if(k=="movement"){gameplay.movement=std::max(0,std::min(2,v));mode_saved=true;}
			if(k=="gameplay_extra")gameplay.flags=(gameplay.flags&Gameplay::legacy)|(uint64_t(unsigned(v)&Gameplay::extra)<<14);
			if(k=="health_bars")gameplay.health=std::max(0,std::min(3,v));
			if (k == "weather_effects") weather_effects=v!=0;
			if (k == "hd_effects") hd_effects=v!=0;
			if (k == "auto_replay") auto_replay=v!=0;
			if (k == "wide") screen_w = v ? wide_w : classic_w;
			if (k == "speed") speed_index = std::max(0, std::min(6, v));
			else if (k == "music") music_level = std::max(0, std::min(10, v));
			else if (k == "sound") sound_level = std::max(0, std::min(10, v));
			else if (k == "scale") scale_mode = std::max(0, std::min(2, v));
			else if (k == "lang") language = std::max(0, std::min(1, v));
		}
		lang::current()=language;
		apply_volume();
	}
	void save_settings() {
		std::ofstream f(user_dir + "settings.txt");
		f << "keys " << key_scroll << "\nmouse " << mouse_scroll << "\nspeed " << speed_index << "\nmusic " << music_level << "\nsound " << sound_level << "\nscale " << scale_mode << "\nlang " << language << "\ngameplay " << (gameplay.flags&Gameplay::legacy) << "\ngameplay_extra " << (gameplay.flags>>14) << "\nmovement " << gameplay.movement << "\nhealth_bars " << gameplay.health << "\nweather_effects " << weather_effects << "\nwide " << (screen_w == wide_w) << "\nauto_replay " << auto_replay << "\nhd_effects " << hd_effects << "\nname " << username << "\n";
	}
	void apply_volume() { audio.music_volume = muted ? 0.f : music_level / 10.f * 0.7f; audio.effects_volume = muted ? 0.f : sound_level / 10.f; }
	void load_progress() {
		std::ifstream f(user_dir + "campaign.txt");
		std::string k;
		while (f >> k) completed.push_back(k);
	}
	bool is_completed(unsigned i) const { return std::find(completed.begin(), completed.end(), port3ds::campaign::missions[i].key) != completed.end(); }
	void mark_completed(unsigned i) {
		if (i >= port3ds::campaign::count || is_completed(i)) return;
		completed.push_back(port3ds::campaign::missions[i].key);
		std::ofstream f(user_dir + "campaign.txt");
		for (auto& k : completed) f << k << "\n";
	}
	std::string showcase_path,movement_map_path;
	static bool showcase(const std::string& map){return map=="HD Effects.chk" || map=="Movement Test.chk";}
	std::string map_file(const std::string& map) const {
		if(showcase(map))return map=="HD Effects.chk"?showcase_path:movement_map_path;
		return map.empty() || map[0]=='/' ? map : root+"/maps/"+map;
	}
	void scan_maps() {
		maps.clear();
		std::function<void(const std::string&, int)> visit = [&](const std::string& rel, int depth) {
			if (depth > 6) return;
			DIR* d = opendir((root + "/maps/" + rel).c_str());
			if (!d) return;
			while (auto* e = readdir(d)) {
				std::string n = e->d_name;
				if (n.empty() || n[0] == '.') continue;
				struct stat s{};
				if (stat((root + "/maps/" + rel + n).c_str(), &s)) continue;
				if (S_ISDIR(s.st_mode)) { visit(rel + n + "/", depth + 1); continue; }
				std::string ext = n.size() > 4 ? n.substr(n.size() - 4) : "";
				for (auto& c : ext) c = char(std::tolower((unsigned char)c));
				if (ext == ".scm" || ext == ".scx") maps.push_back(rel + n);
			}
			closedir(d);
		};
		visit("", 0);
		char* base=SDL_GetBasePath();
		showcase_path=std::string(base?base:"")+"menu-art/HD-Effects.chk";
		movement_map_path=std::string(base?base:"")+"menu-art/Movement-Test.chk";
		SDL_free(base);
		if(std::ifstream(showcase_path))maps.push_back("HD Effects.chk");
		if(std::ifstream(movement_map_path))maps.push_back("Movement Test.chk");
		std::sort(maps.begin(), maps.end());
		for (size_t i = 0; i < maps.size(); ++i) if (maps[i].find("(2)") != std::string::npos || maps[i].find("Lost Temple") != std::string::npos) { skirmish_map = int(i); break; }
	}

	// ---- Music --------------------------------------------------------------
	static std::string music_race(unsigned race) {
		return race==0?"zerg":race==2?"protoss":"terran";
	}
	bool expansion_music=false;
	void race_music(unsigned race, bool briefing=false) {
		const auto name=music_race(race);
		if (audio.score.empty()) {
			// Compatibility with the nine older prepared tracks.
			const unsigned first=race==1?(briefing?2:3):(briefing?1:2);
			audio.set_music({name+std::to_string(first),name+std::to_string(first%3+1),name+std::to_string((first+1)%3+1)});
		} else if (briefing) audio.set_music({name.substr(0,1)+"rdyroom"});
		else audio.set_music({(expansion_music?"bw-":"")+name+"1",name+"2",name+"3"});
	}
	void menu_music() {
		if (audio.score.empty()) audio.set_music({"terran1","terran2","terran3"});
		else audio.set_music({"title"});
	}

	// ---- Screens ------------------------------------------------------------
	void open(Screen s, std::string t, std::vector<MenuItem> list, Screen back) {
		if (s==Screen::main || s==Screen::missions || s==Screen::load || s==Screen::replays || (s==Screen::options && screen!=s) || s==Screen::skirmish || s==Screen::result) entry=0;
		screen = s; title = std::move(t); items = std::move(list); back_to = back;
		selected = 0; scroll = 0; hover = -1; message.clear();
		while (selected < int(items.size()) && !items[selected].enabled) ++selected;
		layout_game_dialog();
	}
	// ---- Original glue layouts ----------------------------------------------
	std::map<std::string, std::vector<GlueControl>> glues;
	const std::vector<GlueControl>& glue(const char* bin) {
		auto it = glues.find(bin);
		if (it == glues.end()) it = glues.emplace(bin, load_glue(assets.load, bin)).first;
		return it->second;
	}
	const GlueControl* control(const char* bin, int id) {
		for (const auto& c : glue(bin)) if (c.id == id) return &c;
		return nullptr;
	}
	// Put item `i` where the original dialog has control `id`; an empty label
	// takes the original button text.
	void place(int i, const char* bin, int id) {
		if (i < 0 || i >= int(items.size())) return;
		if (const auto* c = control(bin, id)) {
			auto& it = items[size_t(i)];
			it.x0 = c->x0; it.y0 = c->y0; it.x1 = c->x1; it.y1 = c->y1; it.tx = c->tx; it.ty = c->ty;
			if (it.label.empty()) it.label = glue_label(*c);
		}
	}
	// ---- Title menu ---------------------------------------------------------
	// Keep the menu command IDs stable for existing scripts.
	enum TitleItem { t_load = 6, t_custom = 7, t_options = 8, t_exit = 9, t_continue = 10, t_next = 11, t_prev = 12, t_count = 13 };
	int page = 0;          // 0: episodes I-III, 1: IV-VI
	float page_pos = 0;    // follows `page` for the slide
	TitleFigures figures;
	Font title_tab{15, "AvenirNext-DemiBold", true, 1.2f}, title_button{13, "AvenirNext-DemiBold", true, 1.6f};
	Font orbit_label{11, "Orbitron-Regular", true, .35f}, orbit_subtitle{14, "Orbitron-Regular", true, .6f};
	Font title_race{16, "Orbitron-Regular", true, 0.6f}, title_episode{15, "AvenirNext-Regular", true, 0.6f}, title_note{12, "AvenirNext-Medium", true};
	static const char* roman(unsigned e) { static const char* r[] = {"I", "II", "III", "IV", "V", "VI"}; return r[e % 6]; }
	static unsigned episode_race(unsigned e) { static const unsigned r[] = {1, 0, 2, 2, 1, 0}; return r[e % 6]; }
	std::string race_label(unsigned race) const { return race == 0 ? tr("Zerg", "Zergai") : race == 2 ? tr("Protoss", "Protosai") : tr("Terran", "Teranai"); }
	void show_main() {
		const int keep = screen == Screen::main ? selected : -1;
		std::vector<MenuItem> list(t_count);
		for (unsigned e = 0; e < 6; ++e) list[e].label = race_label(episode_race(e));
		list[t_load].label = tr("Load Saved", "Įkelti");
		list[t_custom].label = tr("Play Custom", "Laisvas žaidimas");
		list[t_options].label = tr("Options", "Nustatymai");
		list[t_exit].label = "X";
		list[t_continue] = {tr("Continue", "Tęsti"), can_continue()};
		list[t_next].label = ">"; list[t_prev].label = "<";
		const std::string note = message;
		open(Screen::main, "", list, Screen::main);
		message = note;
		selected = keep >= 0 ? keep : episode < 6 && int(episode / 3) == page ? int(episode) : page * 3;
		layout_main();
	}
	float eased_page() const { const float t = std::max(0.f, std::min(1.f, page_pos)); return t * t * (3 - 2 * t); }
	float figure_x(unsigned e) const {
		const float x = screen_w / 2.f + (int(e%3)-1)*(180.f+extra_width()*.16f);
		return x + (float(e/3)-eased_page())*screen_w;
	}
	bool keyboard_focus = false;
	float entry = 0;
	int departing = -1;
	static constexpr int to_replays=INT_MAX;
	bool picker() const { return screen==Screen::missions || screen==Screen::load; }
	int panel_shift() const {
		const float remaining = 1 - entry;
		return int((440 + inset()) * remaining * remaining * remaining);
	}
	static constexpr int title_lift=18;
	static constexpr int pedestal_y=269-title_lift;
	bool over_button(const MenuItem& b) const {
		return mouse_x>=b.x0 && mouse_x<=b.x1 && mouse_y>=b.y0 && mouse_y<=b.y1;
	}
	void layout_main() {
		if (screen != Screen::main || items.size() < t_count) return;
		for (unsigned e = 0; e < 6; ++e) {
			const int x = int(figure_x(e)), py = pedestal_y;
			auto& it = items[e];
			const int radius=inset()?96:90;
			it.x0 = x - radius; it.x1 = x + radius; it.y0 = py - (e>=3?220:203); it.y1 = py + 65;
			if (e / 3 != unsigned(page)) it.x0 = it.x1 = -1000;
		}
		const int shift = panel_shift();
		auto place_button = [&](int id, int x, int y, int width) {
			auto& b = items[id];
			b.x0 = x;
			b.x1 = x + width;
			b.y0 = y;
			b.y1 = y + 30;
		};
		place_button(t_load, 230+inset()-shift, 360-title_lift, 200);
		items[t_custom]=action_button(items[t_custom].label,false);
		place_button(t_continue, 230+inset()-shift, 438-title_lift, 200);
		items[t_options]=action_button(items[t_options].label,true);
		place_button(t_exit, screen_w-82, 20, 29);
		const int cy = chevron_y();
		auto& n = items[t_next]; auto& pv = items[t_prev];
		n.y0 = pv.y0 = cy - 34; n.y1 = pv.y1 = cy + 34;
		n.x0 = screen_w - 46; n.x1 = screen_w - 4; pv.x0 = 4; pv.x1 = 46;
		if (page == 0) pv.x0 = pv.x1 = -1000; else n.x0 = n.x1 = -1000;
		n.enabled = page == 0; pv.enabled = page == 1;
	}
	int chevron_y() const { return 186; }
	void title_key(SDL_Keycode k) {
		keyboard_focus = true;
		int s = selected;
		if (k == SDLK_RIGHT || k == SDLK_LEFT) {
			const int d = k == SDLK_RIGHT ? 1 : -1;
			if (s < 6) {
				const int next = std::max(0, std::min(5, s + d));
				s = next;
			} else s = d > 0 ? t_options : t_custom;
		} else if (k == SDLK_DOWN) {
			if (s < 6) s = s%3 == 2 ? t_options : t_load;
			else if (s == t_load) s = t_custom;
			else if (s == t_custom && items[t_continue].enabled) s = t_continue;
		} else if (k == SDLK_UP) {
			if (s == t_continue) s = t_custom;
			else if (s == t_custom) s = t_load;
			else if (s >= 6) s = page*3 + (s == t_options ? 2 : 0);
		} else if (k == SDLK_TAB) {
			s = s < 6 ? int(t_load) : s < t_options ? s + 1 : page * 3;
		} else if (k == SDLK_RETURN || k == SDLK_KP_ENTER || k == SDLK_SPACE) { activate(s); return; }
		else if (k == SDLK_PAGEDOWN) { activate(t_next); return; }
		else if (k == SDLK_PAGEUP) { activate(t_prev); return; }
		else return;
		selected = s;
		if (s < 6 && s / 3 != page) { page = s / 3; cue(slide_in); }
		hover = -1;
		layout_main();
	}
	void activate_title(int index) {
		if (index < 6) { show_missions(unsigned(index)); return; }
		switch (index) {
		case t_load: show_slots(false); break;
		case t_custom: show_skirmish(); break;
		case t_continue: { LaunchRequest r; r.kind=LaunchRequest::load; r.map=autosave_path(); launch(r); break; }
		case t_exit: quit = true; break;
		case t_options: show_options(Screen::main); break;
		case t_next: case t_prev:
			cue(slide_in);
			page = index == t_next ? 1 : 0;
			if (selected < 6) selected = page * 3 + selected % 3;
			else if (selected == t_next || selected == t_prev) selected = page * 3 + (page ? 0 : 2);
			layout_main();
			break;
		default: break;
		}
	}
	void update_title(float dt) {

		const float target = float(page);
		const float step = dt / 0.38f;
		page_pos = page_pos < target ? std::min(target, page_pos + step) : std::max(target, page_pos - step);
		layout_main();
	}
	static const char* episode_name(unsigned e) {
		static const char* names[] = {"Episode I: Rebel Yell", "Episode II: Overmind", "Episode III: The Fall",
			"Episode IV: The Stand", "Episode V: The Iron Fist", "Episode VI: The Kerrigan", "Boot Camp"};
		return e < 7 ? names[e] : "";
	}
	static unsigned mission_episode(unsigned i) {
		const auto& m = port3ds::campaign::missions[i];
		if (m.scenario == port3ds::campaign::tutorial_scenario) return 6;
		if (port3ds::campaign::bonus(m)) return 5;
		const unsigned race_order = m.race == 1 ? 0 : m.race == 0 ? 1 : 2;
		if (!m.brood) return race_order;
		return m.race == 2 ? 3 : m.race == 1 ? 4 : 5;
	}
	// Only explicit exports appear in Watch Replays.
	std::vector<std::string> replay_paths;
	void show_replays(Screen parent = Screen::main) {
		std::vector<MenuItem> list;
		replay_paths.clear();
		const auto dir=user_dir+"replays/";
		if(auto* d=opendir(dir.c_str())) {
			while(auto* file=readdir(d)) {
				const std::string name=file->d_name;
				if(name.size()>4 && name.substr(name.size()-4)==".ob3") replay_paths.push_back(dir+name);
			}
			closedir(d);
		}
		std::sort(replay_paths.rbegin(),replay_paths.rend());
		for(const auto& path:replay_paths) {
			auto name=path.substr(dir.size(),path.size()-dir.size()-4);
			list.push_back({fit_text(classic,name,screen_w-2*list_margin()-30)});
		}
		if (list.empty()) list.push_back({"No replays yet", false});
		list.push_back({"Cancel"});
		open(Screen::replays, "Watch Replays", list, parent);
	}
	void show_missions(unsigned e) {
		episode = e;
		episode_missions.clear();
		cards = {};
		std::vector<MenuItem> list;
		const bool unlocked=std::getenv("OPENBW_ALL_MISSIONS") || std::ifstream(user_dir+"unlock-all-missions").good();
		bool previous_done = true;
		std::vector<std::string> chapters;
		for (unsigned pass = 0; pass < 2; ++pass)
		for (unsigned i = 0; i < port3ds::campaign::count; ++i) {
			// Boot Camp opens Episode I, as in the original.
			const unsigned want = pass == 0 ? (e == 0 ? 6u : ~0u) : e;
			if (pass == 1 && i == 0) previous_done = true; // Boot Camp is optional
			if (mission_episode(i) != want) continue;
			// Like the 3DS build, list Boot Camp only when its map was prepared.
			if (want == 6) { FILE* f = std::fopen((root + "/campaign/" + port3ds::campaign::missions[i].key + ".chk").c_str(), "rb"); if (!f) continue; std::fclose(f); }
			const auto chapter = port3ds::campaign::chapter_key(port3ds::campaign::missions[i].key);
			if (std::find(chapters.begin(), chapters.end(), chapter) != chapters.end()) {
				if (is_completed(i)) previous_done = true;
				continue;
			}
			chapters.push_back(chapter);
			const bool done = is_completed(i);
			// Missions open in order, as in the original; finished ones stay open.
			const bool open_mission = previous_done || done || unlocked;
			previous_done = done;
			if (!open_mission) continue;
			episode_missions.push_back(i);
			std::string label = port3ds::campaign::missions[i].title;
			list.push_back({label, open_mission, done ? "Completed" : ""});
		}
		list.push_back({"Back"});
		open(Screen::missions, episode_name(e), list, Screen::main);
	}
	std::vector<std::string> saves;
	std::string save_name;
	bool saving_list=false;
	int save_target=-1;
	// Ten numbered places. slots.txt remembers which save stands where; the
	// others take the free places, newest first. Items past the saves are empty.
	static constexpr int save_places=10;
	std::vector<std::string> places;
	int save_place=0;
	int empty_saves=0;
	bool empty_place(int id) const { return id>=int(saves.size()); }
	void arrange_places(){
		places.assign(save_places,"");
		std::vector<int> left(saves.size());
		for(size_t i=0;i<left.size();++i)left[i]=int(i);
		std::stable_sort(left.begin(),left.end(),[&](int a,int b){return save_info[a].saved_at>save_info[b].saved_at;});
		auto put=[&](size_t at,const std::string& name){
			auto it=std::find_if(left.begin(),left.end(),[&](int i){return saves[i]==name;});
			if(at<places.size() && places[at].empty() && it!=left.end()){places[at]=name;left.erase(it);}
		};
		std::ifstream f(user_dir+"saves/slots.txt");
		size_t n;std::string name;
		while(f>>n && std::getline(f>>std::ws,name))if(n)put(n-1,name);
		for(int i=0;i<save_places;++i)put(i,"slot"+std::to_string(i+1));
		for(int i:left){
			auto free=std::find(places.begin(),places.end(),"");
			if(free!=places.end())*free=saves[i];else places.push_back(saves[i]);
		}
		empty_saves=0;occupied.clear();
		for(auto& p:places)occupied.push_back(p.empty()?int(saves.size())+empty_saves++:int(std::find(saves.begin(),saves.end(),p)-saves.begin()));
	}
	void remember_place(const std::string& name){
		if(save_place<0 || save_place>=int(places.size()))return;
		places[save_place]=name;
		std::ofstream f(user_dir+"saves/slots.txt");
		for(size_t i=0;i<places.size();++i)if(!places[i].empty())f<<i+1<<' '<<places[i]<<'\n';
	}
	void edit_save(int target){
		save_place=int(std::find(occupied.begin(),occupied.end(),target)-occupied.begin());
		if(target>=int(saves.size()))target=-1;
		save_target=target;
		save_name=target<0?"":saves[target];
		open(Screen::save,"Save Game",{{"Save"},{"Cancel"}},Screen::load);
		SDL_StartTextInput();
	}
	void cancel_save(){
		SDL_StopTextInput();
		const int row=cards.first;
		show_slots(true);
		if(!occupied.empty()){
			cards.select(std::min(row,int(occupied.size())-1),int(occupied.size()));
			scroll_slots(std::max(0,cards.first-slot_rows+1));
		}
	}
	bool clear_save_hit(int x,int y) const {
		return x>=screen_w/2+142 && x<screen_w/2+174 && y>=209 && y<242;
	}
	std::string default_name() const {
		return lang::tr(current_mission<port3ds::campaign::count?port3ds::campaign::missions[current_mission].title:"Custom game");
	}
	std::string slot_path(unsigned slot) const {
		return user_dir+"saves/"+(slot<saves.size()?saves[slot]:"slot"+std::to_string(slot+1))+".ob3";
	}
	void save_named(){
		std::string name=save_name;
		if(name.find_first_not_of(" .")==std::string::npos)name=default_name();
		for(char& ch:name)if(ch=='/' || ch==':' || ch=='\\')ch='-';
		while(!name.empty() && (name.front()==' ' || name.front()=='.'))name.erase(0,1);
		if(name.empty())name="Game";
		if(save_target>=0 && name==saves[save_target]){
			if(save_slot(unsigned(save_target)))remember_place(name);
			return;
		}
		std::string unique=name;
		struct stat st{};
		for(unsigned i=2;!stat((user_dir+"saves/"+unique+".ob3").c_str(),&st);++i)
			unique=name+" ("+std::to_string(i)+")";
		saves.push_back(unique);
		// Commit and verify the replacement before retiring the previous name.
		if(!save_slot(unsigned(saves.size()-1)))return;
		remember_place(unique);
		if(save_target>=0){
			const auto old=slot_path(unsigned(save_target));
			if(std::rename(old.c_str(),(old+".bak").c_str())!=0)
				game->say("Saved under the new name. The old save was kept.");
			else std::remove((old+".mini").c_str());
		}
	}
	std::string describe_save(unsigned slot, port3ds::SaveInfo* result = nullptr) const {
		port3ds::SaveInfo info{};
		char err[128] = {};
		if (!port3ds::Engine::inspect_save_header(slot_path(slot).c_str(), info, err, sizeof err)) return "";
		std::string name;
		const auto i = port3ds::campaign::index(info.scenario);
		if (result) *result = info;
		if (i < port3ds::campaign::count) name = port3ds::campaign::missions[i].title;
		else name = "Custom game";
		char when[64] = "";
		if (info.saved_at) { std::time_t t = std::time_t(info.saved_at); std::strftime(when, sizeof when, "%Y-%m-%d %H:%M", std::localtime(&t)); }
		char time_buf[32];
		const unsigned secs = info.frame * 42 / 1000;
		std::snprintf(time_buf, sizeof time_buf, "%u:%02u:%02u", secs / 3600, secs / 60 % 60, secs % 60);
		return name + "  " + time_buf + "  " + when;
	}
	orbit::Carousel cards;
	std::vector<int> occupied;
	std::vector<port3ds::SaveInfo> save_info;
	void show_slots(bool saving) {
		cards = {};
		slot_maps.clear(); occupied.clear();saves.clear();
		saving_list=saving;
		if(auto* dir=opendir((user_dir+"saves").c_str())){
			while(auto* ent=readdir(dir)){
				std::string file=ent->d_name;
				if(file.size()>4 && file.substr(file.size()-4)==".ob3")saves.push_back(file.substr(0,file.size()-4));
			}
			closedir(dir);
		}
		std::sort(saves.begin(),saves.end());
		save_info.assign(saves.size(),{});thumbnails.assign(saves.size(),{});
		grab_offset=-1;
		std::vector<MenuItem> list;
		for (unsigned i = 0; i < saves.size(); ++i) {
			const auto d = describe_save(i, &save_info[i]);
			if (!d.empty()) {
				occupied.push_back(int(i));
				if(!read_preview(slot_path(i),save_info[i],thumbnails[i])) thumbnails[i]={};
				if (!save_info[i].saved_at || save_info[i].saved_at>=4102444800ULL) {
					struct stat st{};
					stat(slot_path(i).c_str(),&st);
					save_info[i].saved_at=st.st_mtime;
				}
			}
			list.push_back({d.empty() ? "Empty slot" : d, saving || !d.empty()});
		}
		if(saving){
			arrange_places();
			for(int i=0;i<empty_saves;++i)list.push_back({"Empty slot"});
		}
		list.push_back({"Cancel"});
		if(!saving)std::stable_sort(occupied.begin(),occupied.end(),[&](int a,int b){return save_info[a].saved_at>save_info[b].saved_at;});
		open(Screen::load,saving?"Save Game":"Load Game",list,game?Screen::pause:Screen::main);
		if(saving){
			// The highlight starts on the latest save.
			int newest=0;
			for(int i=1;i<int(occupied.size());++i){
				const auto stamp=[&](int at){return empty_place(occupied[at])?0:save_info[occupied[at]].saved_at;};
				if(stamp(i)>stamp(newest))newest=i;
			}
			cards.select(newest,int(occupied.size()));
			scroll_slots(std::max(0,newest-slot_rows+1));
		}
	}
	static const char* scale_name(int m) { return m == 0 ? "Smooth" : m == 1 ? "Sharp pixels" : "Sharp, whole multiples"; }
	static const char* speed_name(int s) {
		static const char* n[] = {"Slowest", "Slower", "Slow", "Normal", "Fast", "Faster", "Fastest"};
		return n[std::max(0, std::min(6, s))];
	}
	struct Preferences {
		int speed,keys,mouse,music,sound,lang,scale;
		bool wide,full,auto_replay,hd_effects,weather_effects;
		std::string name;
		Gameplay gameplay;
	} original;
	bool fullscreen_now() { return window() && (SDL_GetWindowFlags(window())&SDL_WINDOW_FULLSCREEN); }
	#include "hotkey_menu.h"
	#include "alliance_menu.h"
	int option_tab=0, slider_drag=-1;
	int key_scroll=3, mouse_scroll=3;
	void show_options(Screen back) {
		if(screen!=Screen::options){pending_keys=assets.hotkeys_mac;game_top=0;key_top=0;binding=-1;}
		if (screen!=Screen::options) original={speed_index,key_scroll,mouse_scroll,music_level,sound_level,language,scale_mode,screen_w==wide_w,fullscreen_now(),auto_replay,hd_effects,weather_effects,username,gameplay};
		const int keep=screen==Screen::options?selected:0;
		if (screen!=Screen::options && screen!=Screen::replays) option_tab=0;
		slider_drag=-1;
		std::vector<MenuItem> list;
		auto add=[&](std::string label,std::string value,int x,int y,int width,int height) {
			list.push_back({label,true,value,x+inset(),y,x+inset()+width,y+height});
		};
		int y=100;
		auto field=[&](std::string label,std::string value="") {
			add(label,value,65-inset(),y,screen_w-130,option_tab<2?74:36);
			y+=option_tab<2?90:option_tab==2?44:54;
		};
		if (option_tab==0) {
			field("Game Speed"); field("Key Scroll Speed"); field("Mouse Scroll Speed");
		} else if (option_tab==1) {
			field("Music"); field("Sound Effects");
		} else if (option_tab==2) {
			field("Fullscreen"); field("Widescreen","16:9"); field("Scaling",scale_name(scale_mode)); field("HD Effects"); field("Weather Effects");
		} else if(option_tab==gameplay_tab){
			game_items(list);
		} else if(option_tab==hotkey_tab)key_items(list);
		else {
			field("Language",language?"Lietuvių":"English");
			field("Username",username);
			field("Auto-save replays");
		}
		const auto footer=list.size();
		list.resize(footer+3);
		// Keep the existing tab IDs while placing Game first in the frame.
		int t=0;
		for (auto label:{"Speed","Sound","Graphics","Hotkeys","Profile","Game"}) {
			list.push_back(top_tab(label,(t+1)%option_tabs,option_tabs,56,74,32));
			++t;
		}
		open(Screen::options,"Options",list,back);
		// Footer coordinates depend on the destination screen.
		items[footer]=load_button("Set default",141,325,false);
		items[footer+1]=action_button("OK",false,false);
		items[footer+2]=action_button("Cancel",true,false);
		selected=keep<int(items.size())-option_tabs-3?keep:0;
	}
	void set_wide(bool wide) {
		int old=screen_w;
		screen_w=wide?wide_w:classic_w;
		if (old==screen_w) return;
		if (game) game->resize(old);
	}
	int& slider(int i) {
		if (option_tab==1) return i==0?music_level:sound_level;
		return i==0?speed_index:i==1?key_scroll:mouse_scroll;
	}
	bool is_slider(int i) const { return i>=0 && option_tab<2 && i<int(items.size())-option_tabs-3; }
	int slider_max() const { return option_tab==0?6:10; }
	void options_action(int index) {
		const int tabs=int(items.size())-option_tabs;
		const auto& label=items[index].label;
		slider_drag=-1;
		if (index>=tabs) {
			option_tab=index-tabs;
			selected=0;
		} else if(option_tab==hotkey_tab && index<tabs-3) {
			binding=key_ids[index];
			return;
		} else if(option_tab==gameplay_tab && index<tabs-3) {
			int id=game_ids[index];
			if(id==Gameplay::Count)gameplay.health=(gameplay.health+1)%4;
			else if(id==Gameplay::Traffic){
				gameplay.movement=(gameplay.movement+1)%3;
				gameplay.flags=(gameplay.flags&~(1ull<<id))|(gameplay.movement?1ull<<id:0);
			}else gameplay.flags^=1ull<<id;
		}
		else if (is_slider(index)) slider(index)=(slider(index)+1)%(slider_max()+1);
		else if (label=="Weather Effects") weather_effects=!weather_effects;
		else if (label=="HD Effects") hd_effects=!hd_effects;
		else if (label=="Fullscreen") toggle_fullscreen();
		else if (label=="Scaling") scale_mode=(scale_mode+1)%3;
		else if (label=="Language") language=1-language;
		else if (label=="Widescreen") set_wide(screen_w!=wide_w);
		else if (label=="Auto-save replays") auto_replay=!auto_replay;
		else if (label=="Username") {
			editing_name=true;
			draft.clear();
			SDL_StartTextInput();
			return;
		} else if (label=="Cancel") {
			speed_index=original.speed; key_scroll=original.keys; mouse_scroll=original.mouse;
			music_level=original.music; sound_level=original.sound; language=original.lang;
			gameplay=original.gameplay; weather_effects=original.weather_effects; hd_effects=original.hd_effects; scale_mode=original.scale; auto_replay=original.auto_replay; username=original.name; set_wide(original.wide);
			if (fullscreen_now()!=original.full) toggle_fullscreen();
			apply_volume(); back(); return;
		}
		else if(label=="OK") {
			assets.hotkeys_mac=pending_keys;
			assets.hotkeys_mac.write(user_dir);
			back();return;
		}
		else if (label=="Set default") {
			if(option_tab==hotkey_tab){pending_keys=MacHotkeys{};show_options(back_to);return;}
			speed_index=6; key_scroll=mouse_scroll=3;
			gameplay={}; weather_effects=true; hd_effects=true; auto_replay=false; music_level=6; sound_level=8; language=0; scale_mode=1;
			set_wide(false);
			if (window() && (SDL_GetWindowFlags(window())&SDL_WINDOW_FULLSCREEN)) toggle_fullscreen();
		} else { back(); return; }
		apply_volume();
		save_settings();
		show_options(back_to);
	}
	bool slider_event(const SDL_Event& e) {
		if (e.type==SDL_MOUSEBUTTONUP || (e.type==SDL_WINDOWEVENT && e.window.event==SDL_WINDOWEVENT_FOCUS_LOST)) {
			if (slider_drag>=0) save_settings();
			slider_drag=-1;
		}
		if (e.type==SDL_KEYDOWN && (e.key.keysym.sym==SDLK_LEFT || e.key.keysym.sym==SDLK_RIGHT)) {
			cue(click_sound);
			int dir=e.key.keysym.sym==SDLK_RIGHT?1:-1;
			if (is_slider(selected)) {
				slider(selected)=std::max(0,std::min(slider_max(),slider(selected)+dir));
				apply_volume(); save_settings();
			} else options_action(int(items.size())-option_tabs+(option_tab+dir+option_tabs)%option_tabs);
			return true;
		}
		if (e.type==SDL_MOUSEBUTTONDOWN && e.button.button==SDL_BUTTON_LEFT) {
			int i=hit_item(mouse_x,mouse_y);
			if (!is_slider(i)) return false;
			cue(click_sound); selected=slider_drag=i;
		} else if (e.type!=SDL_MOUSEMOTION || slider_drag<0) return false;
		const auto& b=items[slider_drag];
		int distance=b.x1-b.x0-24;
		int offset=std::max(0,std::min(distance,mouse_x-b.x0-12));
		slider(slider_drag)=(offset*slider_max()+distance/2)/distance;
		apply_volume();
		return true;
	}
	void show_pause() {
		open(Screen::pause, "Game Menu", {{"Return to Game"}, {"Save Game"}, {"Load Game"}, {"Options"}, {"Mission Objectives", engine && engine->snapshot(false).campaign}, {"End Mission"}}, Screen::game);
	}
	// Match the control centers in tools/menu_frames.py for both aspect ratios.
	void layout_game_dialog() {
		const int cx=screen_w/2;
		auto place=[&](int i,int x,int top,int half,int height) {
			auto& b=items[i];
			b.x0=x-half; b.x1=x+half; b.y0=top; b.y1=top+height;
		};
		if(screen==Screen::pause || screen==Screen::end_mission) {
			// Retain action IDs. Only visible rows occupy space or accept clicks.
			const bool pause=screen==Screen::pause;
			const int footer=pause?0:3, step=pause?34:39;
			int hidden=0;
			for(int i=0;i<int(items.size());++i){
				if(i==footer)continue;
				if(!items[i].enabled){ ++hidden; continue; }
				const int row=i-(pause?1:0)-hidden;
				place(i,cx,(pause?132:166)+row*step,pause?112:126,pause?28:32);
			}
			place(footer,cx,(pause?348:311)-hidden*step,pause?112:126,pause?28:32);
			return;
		}
		for(int i=0;i<int(items.size());++i) {
			switch(screen) {
			case Screen::save: case Screen::confirm:
				place(i,cx+(i?92:-92),290,84,36);
				break;
			case Screen::objectives: place(i,cx,365,92,32); break;
			case Screen::result: {
				auto& b=items[i];
				auto rect=action_button(b.label,i==1,false);
				b.x0=rect.x0; b.x1=rect.x1; b.y0=rect.y0; b.y1=rect.y1;
				break;
			}
			default: return;
			}
		}
	}
	void show_end_mission() {
		const bool campaign = current_mission < port3ds::campaign::count;
		open(Screen::end_mission, "End Mission", {{"Restart Mission", current.kind != LaunchRequest::load}, {campaign ? "Exit to Title" : "Surrender"}, {"Exit Program"}, {"Previous Menu"}}, Screen::pause);
	}

	void show_leave() {
		open(Screen::confirm, "Exit to Title?", {{"Exit"}, {"Cancel"}}, Screen::end_mission);
		selected=1;
	}

	// ---- Launching ----------------------------------------------------------
	// Original interludes are in the campaign data. Bridge the chapters
	// that only had a short objective summary, without revealing their endings.
	static const char* chapter_story(const std::string& key) {
		static const std::map<std::string,const char*> scenes={
			{"terran02","The last trucks have reached the wasteland. Marshal Jim Raynor rides back along the convoy, counting the families who made it out.\n\nThen the radio breaks its silence. Backwater Station is calling for help. The Confederacy has ordered the militia to stand down."},
			{"terran03","For destroying an infested command center, Jim Raynor sits in a Confederate prison. The officers who arrested him have already left Mar Sara.\n\nAs the Zerg close in on the colony, a transmission comes through on a rebel frequency. Arcturus Mengsk is offering a way off the planet."},
			{"terran04","The dropships lift clear of Mar Sara with the last refugees aboard. Raynor, freed by the Sons of Korhal, has a question for the men who left his colony to die.\n\nMengsk believes the answer lies in a sealed Confederate laboratory. Its records are still intact."},
			{"terran06","The revolt on Antiga Prime has given the Sons of Korhal a foothold. Now a Confederate distress call reaches the rebel command post.\n\nThe Norad II has gone down in Zerg territory. At the other end of the line is General Edmund Duke, the man who put Raynor behind bars."},
			{"terran08","Duke has brought Alpha Squadron over to the rebels, but the Confederate blockade still holds. The fleet cannot break through by force.\n\nIn the files stolen from Jacobs Installation, Mengsk has found a way to call in reinforcements. Kerrigan recognizes the device. It broadcasts a signal the Zerg can hear."},
			{"terran12","Raynor keeps the channel open long after Kerrigan's last call from New Gettysburg. Mengsk has ordered the fleet to leave without her.\n\nThe rebels who refuse that order have one route out of Tarsonis. A single orbital cannon covers it."},
			{"zerg01","ZERG CAMPAIGN: OVERMIND\n\nTo bring down the Confederacy, Arcturus Mengsk drew the Zerg to Tarsonis. He left Sarah Kerrigan there as the Swarm overran the capital. Jim Raynor broke with Mengsk, who crowned himself Emperor of the new Terran Dominion.\n\nBeneath the ruins of Tarsonis, the Overmind has sealed a captive inside a chrysalis. A new Cerebrate awakens with a single duty. Nothing must reach it."},
			{"zerg02","The chrysalis pulses with a second heartbeat. The creature within is ready to leave Tarsonis, but a Protoss fleet still guards the path to the stars.\n\nAcross the hive, the broods turn toward the same stretch of sky. The Overmind has chosen a passage through the blockade."},
			{"zerg04","The Terran fleet has fallen back. Yet a voice still reaches out from the chrysalis, calling to someone who knew its occupant before the Swarm took her.\n\nAnother ship has answered. Jim Raynor has come to Char."},
			{"zerg06","The locks placed on Kerrigan's mind by her Ghost training are gone. On the ash plains of Char, she senses another presence testing the limits of her new powers.\n\nHigh Templar Tassadar has come within reach. He seems almost eager to be found."},
			{"zerg07","While Kerrigan pursued Tassadar, a Dark Templar slipped into Zasz's hive. Many times the Overmind has raised its slain Cerebrates. This time Zasz does not answer.\n\nWithout a mind to guide them, the warriors of the Garm Brood turn on their own kind."},
			{"zerg08","The last of the Garm Brood have fallen silent. Now Kerrigan can turn her attention to the warriors who killed Zasz.\n\nSomewhere among the volcanic ridges of Char, Tassadar and the Dark Templar are gathering their remaining forces."},
			{"zerg10","The Khaydarin crystal has been torn from its cavern. Through it the Overmind can sense the place where the Xel'Naga first set foot on Aiur.\n\nAn ancient temple marks the site. The Protoss have gathered to defend it."},
			{"protoss01","PROTOSS CAMPAIGN: THE FALL\n\nOn Char, the Dark Templar Zeratul struck down the Cerebrate Zasz. For an instant his mind touched the Overmind. In that instant, the Swarm learned the location of Aiur.\n\nThe Zerg crossed the stars and tore down an ancient temple to make a home for the Overmind. Across Aiur, the defenders are falling back. From the besieged province of Antioch, Praetor Fenix calls for aid."},
			{"protoss02","Antioch still stands. From its walls Fenix can see fresh broods taking the places of the fallen.\n\nA message from Tassadar offers another way to fight. If the Templar can draw the defenders away from the hive, Fenix can strike at the mind that commands them."},
			{"protoss03","The Cerebrate has returned. Every warrior who saw it die knows what that means, but the Conclave has already issued new orders.\n\nFenix will remain behind to defend Antioch. The rest of the army marches on the high ground above Scion."},
			{"protoss05","On Char, the Executor has found the fugitive Tassadar and his unlikely ally, Jim Raynor. The Judicators expect their prisoner to be on the next ship home.\n\nTassadar will not leave. The Dark Templar who know how to kill a Cerebrate are trapped beneath the surface."},
			{"protoss06","The entrance to the Terran installation stands open. Below ground, the signal from Zeratul fades into static.\n\nTassadar leads a small party down into the dark. Behind them, the doors close."},
			{"protoss07","Tassadar returns to Aiur with Zeratul and the survivors of Char. They bring the knowledge that could end the invasion.\n\nThe Conclave has sent an army to meet them. Its orders are to arrest Tassadar and destroy the Dark Templar."},
			{"protoss09","Tassadar is free. For the first time since the invasion, the warriors of Aiur and the exiled Dark Templar stand together.\n\nTwo Cerebrates guard the approach to the Overmind. The army can open a path, but only Zeratul can finish the task."},
			{"protoss10","The broods guarding the Overmind have lost their masters. In the brief silence that follows, a Terran voice comes over the command channel.\n\nRaynor's ships are in position. Beyond them, Tassadar and Zeratul wait for the signal to begin the final assault."}
		};
		auto it=scenes.find(key);
		return it==scenes.end()?nullptr:it->second;
	}
	Font story_font{14,"Orbitron-Regular",false,.2f};
	std::vector<std::string> story_lines;
	uint32_t story_start=0, story_duration=0;
	void begin_briefing() {
		screen=Screen::briefing;
		keyboard_focus=false;
		hover=-1;
		load_briefing(current_mission);
	}
	void begin_story() {
		const auto& m=port3ds::campaign::missions[current_mission];
		if (m.scenario==port3ds::campaign::tutorial_scenario) { begin_briefing(); return; }
		std::ifstream f(root+"/campaign/"+m.key+".intro");
		std::string story((std::istreambuf_iterator<char>(f)),{});
		if (auto* replacement=chapter_story(m.key)) story=replacement;
		if (story.empty()) story=orbit::synopsis(current_mission);
		const bool opening=story.find("CAMPAIGN:")!=std::string::npos;
		story=lang::say(story);
		if (!opening) story=lang::tr(orbit::number(current_mission))+"   /   "+lang::tr(m.title)+"\n\n"+lang::tr(story);
		story_lines.clear();
		std::istringstream input(story);
		std::string paragraph;
		while (std::getline(input,paragraph)) {
			std::istringstream words(paragraph);
			std::string word,line;
			while (words>>word) {
				if (!line.empty() && story_font.width(line+" "+word)>screen_w-120) {
					story_lines.push_back(line);
					line.clear();
				}
				if (!line.empty()) line+=" ";
				line+=word;
			}
			story_lines.push_back(line);
		}
		if (story_lines.empty()) { begin_briefing(); return; }
		location_time=0;
		location_lines.clear();
		std::ifstream loc(root+"/campaign/"+m.key+".location");
		for (std::string line;std::getline(loc,line);) location_lines.push_back(lang::say(line));
		if (location_lines.empty()) location_lines.push_back(lang::tr(m.title));
		location_image=location_background(m.key);
		reveal_story();
		story_duration=unsigned(1000*(story_enter()+story_rest(story)+(story_height()+story_area-story_end())/story_leave()));
		story_wait=story_rest(story);
	}
	std::string location_image;
	std::vector<std::string> location_lines;
	float location_time=0;
	static std::string location_background(std::string key) {
		// Read the last non-blank establishing shot from the mission script.
		const bool expansion=key.find("exp")==0;
		if (expansion) key.erase(0,3);
		const auto number=key.find_first_of("0123456789");
		if (number==std::string::npos && key!="bonus") return {};
		std::string code=key=="bonus"?"z09b":key.substr(0,1)+key.substr(number,2);
		if (key=="terran05a" || key=="terran05b") code+=key.back();
		if (expansion) code+="x";
		char* base=SDL_GetBasePath();
		std::ifstream script(std::string(base?base:"")+"menu-art/rez_est"+code+".txt");
		SDL_free(base);
		std::string image;
		for (std::string line;std::getline(script,line);) {
			for (char& ch:line) if (ch>='A' && ch<='Z') ch+='a'-'A';
			const auto i=line.find("background "), end=line.find(".pcx");
			if (i!=std::string::npos && end>i+11 && end!=std::string::npos && line.find("blank.pcx")==std::string::npos)
				image=line.substr(i+11,end+4-i-11);
		}
		return image;
	}
	void reveal_story() {
		screen=Screen::story;
		story_start=elapsed_ms;
	}
	void draw_location(uint32_t* out) {
		if (!location_image.empty() && background(location_image.c_str()).valid())
			draw_background(out,location_image.c_str(),1,true);
		else {
			const auto& shot=mission_shot(current_mission);
			for (int y=0;y<screen_h;++y) for (int x=0;x<screen_w;++x)
				out[y*screen_w+x]=shot.empty()?0xff000000u:atlas_pixel(shot.data(),x*256/screen_w,y*128/screen_h,256);
		}
		Canvas cv{out,screen_w,screen_h};
		int y=screen_h-18-int(location_lines.size())*21;
		for (const auto& line:location_lines) {
			plain_text(cv,story_font,line,18,y+1,0xff080503u);
			plain_text(cv,story_font,line,17,y,0xffade66au);
			y+=21;
		}
		if (location_time>10) shade_rect(out,0,0,screen_w,screen_h,1-(location_time-10)/.65f);
	}
	// Lines rise from below. A short story rests in the middle, a long one keeps
	// moving; both leave at the top.
	static constexpr int story_step=24, story_area=400;
	static constexpr float story_speed=34;
	float story_wait=0;
	float story_height() const { return float(story_lines.size()*story_step); }
	bool story_short() const { return story_height()<=story_area; }
	float story_end() const { return story_short()?(story_area+story_height())/2:story_height(); }
	float story_enter() const { return (story_end()-story_step)/story_speed; } // The first line is there at once.
	float story_leave() const { return story_short()?64:story_speed; }
	float story_rest(const std::string& text) const {
		const auto words=std::count(text.begin(),text.end(),' ');
		return story_short()?std::max(2.f,words*.27f-story_enter()):0;
	}
	void draw_story(uint32_t* out) {
		Canvas cv{out,screen_w,screen_h};
		cv.clear(0xff000000u);
		const float t=(elapsed_ms-story_start)/1000.f, late=t-story_enter();
		const float risen=late<0?story_step+story_speed*t:story_end()+std::max(0.f,late-story_wait)*story_leave();
		rising_lines(cv,story_font,story_lines,60,(screen_h-story_area)/2,story_area,story_step,risen,0xffa4de64u,false);
	}
	void launch(const LaunchRequest& r) {
		pending = r;
		screen = Screen::loading;
		title = "Loading...";
		load_frames = 0;
	}
	unsigned load_frames = 0;
	void finish_launch() {
		const auto r = pending;
		game.reset();
		engine.reset(new port3ds::Engine);
		engine->set_desktop_voices(true);
		audio.stop_effects();
		audio.clear_mission_speech();
		bool ok = false;
		port3ds::SaveView view{};
		const std::string session; // Anonymous journal, also needed by Save Game.
		current_mission = ~0u;
		expansion_music = r.map.find("BroodWar/")!=std::string::npos;
		error_text.clear();
		if (r.kind == LaunchRequest::campaign && r.mission < port3ds::campaign::count) {
			const auto& m = port3ds::campaign::missions[r.mission];
			const std::string map = root + "/campaign/" + m.key + ".chk";
			ok = engine->load(root.c_str(), map.c_str(), port3ds::Scenario(m.scenario));
			current_mission = r.mission;
			if (ok) audio.load_bank(root + "/campaign/" + m.key + "-effects.bin", true);
		} else if (r.kind == LaunchRequest::skirmish) {
			port3ds::MatchSetup setup;
			setup.enabled = true;
			setup.difficulty = r.difficulty;
			setup.game_type = showcase(r.map)?2:r.game_type;
			if(setup.game_type!=2){
				static const unsigned amounts[]={50,200,500,1000};
				setup.minerals=amounts[r.funds];setup.start_slot=r.start;setup.pace=r.pace;
			}
			if (r.game_type == 0) setup.teams=r.teams;
			setup.side_difficulty=r.levels;
			setup.colors=r.colors;
			setup.races[0] = int(r.race);
			uint32_t seed = uint32_t(std::time(nullptr));
			for (int i = 0; i < 7; ++i) {
				seed = seed * 1664525u + 1013904223u;
				setup.races[i + 1] = r.opponents[i] == 3 ? int((seed >> 16) % 3) : r.opponents[i];
			}
			const auto scenario = r.race == 0 ? port3ds::Scenario::zerg_versus_ai : r.race == 2 ? port3ds::Scenario::protoss_versus_ai : port3ds::Scenario::versus_ai;
			const std::string map = map_file(r.map);
			ok = engine->load(root.c_str(), map.c_str(), scenario, &setup);
		} else if (r.kind == LaunchRequest::load) {
			port3ds::SaveInfo info{};
			char err[128] = {};
			const std::string extracted = user_dir + "restore-map";
			if (port3ds::Engine::inspect_save(r.map.c_str(), info, err, sizeof err)) {
				ok = engine->load_save(root.c_str(), r.map.c_str(), session.c_str(), extracted.c_str(), view);
				const auto i = port3ds::campaign::index(info.scenario);
				if (ok && i < port3ds::campaign::count) {
					current_mission = i;
					audio.load_bank(root + "/campaign/" + port3ds::campaign::missions[i].key + "-effects.bin", true);
				}
			} else error_text = err;
		} else if (r.kind == LaunchRequest::replay) {
			port3ds::SaveInfo info{};
			char err[128] = {};
			const std::string extracted = user_dir + "replay-map";
			if (port3ds::Engine::inspect_save(r.map.c_str(), info, err, sizeof err)) {
				ok = engine->watch_save(root.c_str(), r.map.c_str(), extracted.c_str());
				const auto i = port3ds::campaign::index(info.scenario);
				if (ok && i < port3ds::campaign::count) {
					expansion_music=port3ds::campaign::missions[i].brood;
					audio.load_bank(root + "/campaign/" + port3ds::campaign::missions[i].key + "-effects.bin", true);
				}
			} else error_text = err;
		}
		if (!ok || !engine->ready()) {
			if (error_text.empty()) error_text = engine->error() && *engine->error() ? engine->error() : "The game could not be started.";
			engine.reset();
			show_main();
			message = error_text;
			std::fprintf(stderr, "launch failed: %s\n", error_text.c_str());
			return;
		}
		if (r.kind != LaunchRequest::load && r.kind != LaunchRequest::replay) { engine->start_recording(session.c_str());engine->enable_desktop_orders(); }
		current = r;
		history.clear();show_chart=false;
		game.reset(new GameScreen(assets, *engine));
		game->radio_frame = [this](uint32_t* out,int dx) { overlay_radio(out,dx); };
		game->open_menu = [this] { show_pause(); };
		game->play_named = [this](const std::string& n) { audio.play_named(n); };
		game->watching = r.kind == LaunchRequest::replay;
		replay_paused = false;
		game->attach();
		autosave_in=1;
		if(game->showcase())game->center_on(512,512);
		if(r.kind==LaunchRequest::load || r.kind==LaunchRequest::replay) {
			port3ds::SaveInfo info{}; char err[128]{}; SavePreview data;
			if(port3ds::Engine::inspect_save_header(r.map.c_str(),info,err,sizeof err) && read_preview(r.map,info,data))
				for(int i=0;i<3;++i) if(data.colors[i]<16) game->st().players[i].color=data.colors[i];
		}
		if (r.kind == LaunchRequest::load) { game->cam_x = int(view.camera_x); game->cam_y = int(view.camera_y); game->clamp_camera(); }
		if (current_mission<port3ds::campaign::count)
			expansion_music=port3ds::campaign::missions[current_mission].brood;
		race_music(game->race, r.kind==LaunchRequest::campaign);
		tick_debt = 0;
		result_delay = 0;
		if (current_mission < port3ds::campaign::count && r.kind == LaunchRequest::campaign) {
			screen = Screen::briefing;
			title = port3ds::campaign::missions[current_mission].title;
			// Start sits on the planet/crystal. Cancel uses the room's
			// original central socket, leaving the old lower right slot empty.
			items = {{"Start",true,"",inset()+483,273,inset()+601,406},
			         {"Cancel",true,"",inset()+300,404,inset()+449,433}};
			selected = 0;
			begin_story();
		} else screen = Screen::game;
	}
	void leave_game() {
		autosave(); // Continue returns here; a finished match leaves nothing.
		game.reset();
		engine.reset();
		audio.stop_effects();
		menu_music();
		show_main();
	}
	// Keep the portable recording independent of the Mac presentation data.
	struct SavePreview {
		uint64_t stamp=0;
		uint32_t frame=0;
		uint32_t colors[3]{};
		uint32_t pixels[128*128]{};
	};
	std::vector<SavePreview> thumbnails;
	bool read_preview(const std::string& path,const port3ds::SaveInfo& info,SavePreview& data) {
		std::ifstream f(path+".mini",std::ios::binary);
		return f.read(reinterpret_cast<char*>(&data),sizeof data) && data.stamp==info.saved_at && data.frame==info.frame;
	}
	bool write_preview(unsigned slot,uint64_t stamp) {
		std::vector<uint32_t> pixels(screen_w*screen_h);
		game->render(pixels.data(),false);
		auto area=game->minimap_area();
		SavePreview data;
		data.stamp=stamp; data.frame=engine->frame();
		for(int i=0;i<3;++i) data.colors[i]=game->st().players[i].color;
		int w=std::min(128,area.to.x-area.from.x),h=std::min(128,area.to.y-area.from.y);
		if(w<=0 || h<=0) return false;
		for(int y=0;y<h;++y) std::copy_n(&pixels[(area.from.y+y)*screen_w+area.from.x],w,
			data.pixels+(y+(128-h)/2)*128+(128-w)/2);
		std::ofstream f(slot_path(slot)+".mini",std::ios::binary);
		f.write(reinterpret_cast<const char*>(&data),sizeof data);
		f.close(); return bool(f);
	}
	// ---- Continue: the running match is kept every few minutes and on exit.
	static constexpr float autosave_period=180;
	float autosave_in=1;
	std::string continue_note;
	std::string autosave_path() const { return user_dir+"autosave.ob3"; }
	void autosave() {
		autosave_in=autosave_period;
		if(!game || !engine || !engine->ready() || game->watching || result_delay || !engine->frame()) return;
		port3ds::SaveView v{};
		v.camera_x=float(game->cam_x); v.camera_y=float(game->cam_y);
		if(!engine->save_game(autosave_path().c_str(),v,uint64_t(std::time(nullptr))))
			std::fprintf(stderr,"Autosave failed: %s\n",engine->error());
	}
	void forget_autosave() {
		for(auto end:{"",".bak"}) std::remove((autosave_path()+end).c_str());
	}
	bool can_continue() {
		port3ds::SaveInfo info{}; char err[128]{};
		continue_note.clear();
		if(!port3ds::Engine::inspect_save_header(autosave_path().c_str(),info,err,sizeof err)) return false;
		const auto i=port3ds::campaign::index(info.scenario);
		const unsigned sec=uint64_t(info.frame)*42/1000;
		char time[32]; std::snprintf(time,sizeof time,"%u:%02u:%02u",sec/3600,sec/60%60,sec%60);
		continue_note=lang::tr(i<port3ds::campaign::count?port3ds::campaign::missions[i].title:"Custom game")+"   "+time;
		return true;
	}
	// Leaving the window in the middle of a battle pauses it.
	void focus_lost() {
		focused=false;
		if(screen!=Screen::game || !game) return;
		if(game->watching) replay_paused=true;
		else if(!result_delay) { if(game->typing){game->typing=false;SDL_StopTextInput();} show_pause(); }
	}
	bool save_slot(unsigned slot) {
		port3ds::SaveView v{};
		v.camera_x = float(game->cam_x); v.camera_y = float(game->cam_y);
		const auto stamp=uint64_t(std::time(nullptr));
		const bool ok = engine->save_game(slot_path(slot).c_str(), v, stamp);
		if(ok && !write_preview(slot,stamp)) { screen=Screen::game; game->say("Game saved without map preview."); return true; }
		screen = Screen::game;
		game->say(ok ? "Game saved." : std::string("Save failed: ") + engine->error());
		return ok;
	}

	// Original UI cues from the local sound table, mixed at the effects volume.
	enum MenuSound : unsigned { click_sound=165, hover_sound=166, lock_sound=171, slide_in=172, slide_out=173 };
	void cue(MenuSound sound) {
		audio.play(sound,0,sound==hover_sound?.28f:sound==click_sound?.75f:.55f);
	}
	// ---- Input --------------------------------------------------------------
	SDL_Window* window() const { return SDL_GetMouseFocus() ? SDL_GetMouseFocus() : SDL_GetKeyboardFocus(); }
	void activate(int index) {
		if (screen==Screen::location) { begin_briefing(); return; }
		if (screen==Screen::story) { screen=Screen::location; return; }
		if (index < 0 || index >= int(items.size()) || !items[index].enabled) return;
		if (departing>=0) return;
		if(screen==Screen::main || picker() || screen==Screen::options || screen==Screen::skirmish || screen==Screen::replays || screen==Screen::result) cue(click_sound);
		if ((screen==Screen::result && index==1) || (screen==Screen::options && (items[index].label=="OK" || items[index].label=="Cancel")) || (screen==Screen::skirmish && index<2) || picker() || screen==Screen::replays || (screen==Screen::main && index!=t_exit && index!=t_next && index!=t_prev)) {
			cue(slide_out);
			departing=index;
			return;
		}
		activate_now(index);
	}
	void activate_now(int index) {
		selected = index;
		switch (screen) {
		case Screen::main: activate_title(index); break;
		case Screen::missions:
			if (index >= int(episode_missions.size())) { show_main(); break; }
			{ LaunchRequest r; r.kind = LaunchRequest::campaign; r.mission = episode_missions[index]; launch(r); }
			break;
		case Screen::skirmish: custom_action(index); break;
		case Screen::load:
			if(saving_list && index<int(saves.size())+empty_saves){
				edit_save(index);
				break;
			}
			if (index >= int(saves.size())) { if (game) show_pause(); else show_main(); break; }
			{ LaunchRequest r; r.kind = LaunchRequest::load; r.map = slot_path(unsigned(index)); launch(r); }
			break;
		case Screen::replays:
			if (index >= int(replay_paths.size())) {
				if(back_to==Screen::load) show_slots(false);
				else if(back_to==Screen::options) show_options(Screen::main);
				else show_main();
				break;
			}
			{ LaunchRequest r; r.kind = LaunchRequest::replay; r.map = replay_paths[size_t(index)]; launch(r); }
			break;
		case Screen::save:
			if(index)cancel_save();else {SDL_StopTextInput();save_named();}
			break;
		case Screen::options: options_action(index); break;
		case Screen::pause:
			if (index == 0) screen = Screen::game;
			else if (index == 1) show_slots(true);
			else if (index == 2) show_slots(false);
			else if (index == 3) show_options(Screen::pause);
			else if (index == 4) open(Screen::objectives,"Mission Objectives",{{"OK"}},Screen::pause);
			else show_end_mission();
			break;
		case Screen::end_mission:
			if (index == 0) launch(current);
			else if (index == 1) {
				if (current_mission < port3ds::campaign::count) show_leave();
				else if (!engine->surrender()) leave_game();
				else show_result(false);
			}
			else if (index == 2) quit = true;
			else show_pause();
			break;
		case Screen::confirm: if (index) show_end_mission(); else leave_game(); break;
		case Screen::objectives: show_pause(); break;
		case Screen::briefing:
			if (index == 0) { audio.stop_effects(); race_music(game->race); screen = Screen::game; }
			else leave_game();
			break;
		case Screen::result:
			if(index==0) { save_replay(); break; }
			if (next_mission < port3ds::campaign::count) { LaunchRequest r; r.kind = LaunchRequest::campaign; r.mission = next_mission; launch(r); }
			else leave_game();
			break;
		default: break;
		}
	}
	void back() {
		if (picker()) { activate(int(items.size())-1); return; }
		switch (screen) {
		case Screen::main: break;
		case Screen::briefing: leave_game(); break;
		case Screen::skirmish: activate(1); break;
		case Screen::replays: activate(int(items.size())-1); break;
		case Screen::save: cancel_save(); break;
		case Screen::options: save_settings(); if (back_to == Screen::pause) show_pause(); else show_main(); break;
		case Screen::pause: screen = Screen::game; break;
		case Screen::end_mission: case Screen::objectives: show_pause(); break;
		case Screen::confirm: show_end_mission(); break;
		default: break;
		}
	}
	// Menu layout: a centred column (the in-game menu is a smaller dialog).
	int item_y(int i) const { return menu_top() + (i - scroll) * row_h(); }
	int row_h() const { return 26; }
	int menu_top() const { return screen == Screen::main ? 210 : screen==Screen::replays?96:120; }
	int visible_rows() const { return screen == Screen::main ? 8 : 12; }
	int list_margin() const { return screen==Screen::replays ? inset()+66 : 96; }
	int list_item_count() const { return int(items.size())-(screen==Screen::replays?1:0); }
	int hit_item(int x, int y) const {
		if(screen==Screen::replays) {
			for(bool right:{false,true}) {
				auto b=action_button("",right);
				if(x>=b.x0 && x<=b.x1 && y>=b.y0 && y<=b.y1)
					return right?int(items.size())-1:selected<int(replay_paths.size())?selected:-1;
			}
		}
		if (screen == Screen::main) {
			const int arrow = page ? t_prev : t_next;
			const auto& b = items[arrow];
			if (x >= b.x0 && x <= b.x1 && y >= b.y0 && y <= b.y1) return arrow;
		}
		for (int i = 0; i < int(items.size()); ++i) {
			const auto& it = items[size_t(i)];
			int offset=screen==Screen::options ? -option_shift(it) : 0;
			int local_y=y+(screen==Screen::options && it.y0<370?dialog_lift():0);
			if (it.x0 >= 0 && x+offset >= it.x0 && x+offset <= it.x1 && local_y >= it.y0 && local_y <= it.y1) return i;
		}
		for (const auto& it : items) if (it.x0 >= 0) return -1;
		if (screen == Screen::briefing) {
			for (int i = 0; i < int(items.size()); ++i) { const int bx = 200 + inset() + i * 130; if (x >= bx && x < bx + 110 && y >= 420 && y < 446) return i; }
			return -1;
		}
		for (int i = scroll; i < list_item_count() && i < scroll + visible_rows(); ++i) {
			const int top = item_y(i) - 4;
			if (y >= top && y < top + row_h() && x > list_margin() && x < screen_w-list_margin()) return i;
		}
		return -1;
	}
	bool in_menu() const { return screen != Screen::game && screen != Screen::loading; }
	void event(SDL_Event e, uint64_t now) {
		// The pause menu or the message line may be open when the window changes.
		if(e.type==SDL_WINDOWEVENT && e.window.event==SDL_WINDOWEVENT_FOCUS_GAINED)focused=true;
		if(e.type==SDL_WINDOWEVENT && e.window.event==SDL_WINDOWEVENT_FOCUS_LOST){focused=false;if(screen==Screen::game && game && game->typing)focus_lost();}
		if(screen==Screen::save){
			if(e.type==SDL_MOUSEBUTTONDOWN && e.button.button==SDL_BUTTON_LEFT && clear_save_hit(e.button.x,e.button.y)){
				save_name.clear();
				cue(click_sound);
				return;
			}
			if(e.type==SDL_TEXTINPUT){
				std::string candidate=save_name+e.text.text;
				if(candidate.size()<=100)save_name=candidate;
				return;
			}
			if(e.type==SDL_KEYDOWN){
				auto key=e.key.keysym.sym;
				if(key==SDLK_BACKSPACE && !save_name.empty()){
					size_t i=save_name.size()-1;
					while(i && (save_name[i]&192)==128)--i;
					save_name.resize(i);
				}
				if(key==SDLK_RETURN || key==SDLK_KP_ENTER || key==SDLK_ESCAPE)activate(key==SDLK_ESCAPE?1:0);
				return;
			}
		}
		if (departing>=0) return;
		if (editing_name) {
			if (e.type == SDL_TEXTINPUT) {
				std::string next = draft + e.text.text;
				if (next.size() <= 48 && assets.font10.width(next) <= 135 && title_episode.width(next)<=174) draft = next;
			}
			const auto key = e.type == SDL_KEYDOWN ? e.key.keysym.sym : SDLK_UNKNOWN;
			if (key == SDLK_BACKSPACE && !draft.empty()) {
				size_t i = draft.size()-1;
				while (i && (draft[i] & 0xc0) == 0x80) --i;
				draft.erase(i);
			}
			bool cancel=key==SDLK_ESCAPE, accept=key==SDLK_RETURN || key==SDLK_KP_ENTER;
			if (e.type==SDL_MOUSEMOTION) { mouse_x=e.motion.x; mouse_y=e.motion.y; }
			if (e.type==SDL_MOUSEBUTTONDOWN && e.button.button==SDL_BUTTON_LEFT && e.button.y>=290 && e.button.y<=326) {
				accept=std::abs(e.button.x-screen_w/2+92)<=84;
				cancel=std::abs(e.button.x-screen_w/2-92)<=84;
			}
			if (cancel || (accept && draft.find_first_not_of(" ")!=std::string::npos)) {
				cue(click_sound);
				if (accept) username=draft;
				editing_name = false;
				SDL_StopTextInput();
				save_settings();
				show_options(back_to);
			}
			return;
		}
		if (e.type == SDL_MOUSEMOTION) { mouse_x = e.motion.x; mouse_y = e.motion.y; }
		if (e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP) { mouse_x = e.button.x; mouse_y = e.button.y; }
		if(screen==Screen::options && option_tab==gameplay_tab && game_scroll(e))return;
		if(screen==Screen::options && option_tab==hotkey_tab && key_editor(e))return;
		if (e.type == SDL_KEYDOWN && (e.key.keysym.sym == SDLK_RETURN || e.key.keysym.sym == SDLK_KP_ENTER) && (screen==Screen::game ? assets.hotkeys_mac.held(SDLK_LALT,e.key.keysym.mod) : (e.key.keysym.mod & (KMOD_ALT | KMOD_GUI)))) {
			if (auto* w = SDL_GetKeyboardFocus()) SDL_SetWindowFullscreen(w, (SDL_GetWindowFlags(w) & SDL_WINDOW_FULLSCREEN_DESKTOP) ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
			return;
		}
		if(screen==Screen::game && game && !game->typing && alliance_event(e))return;
		if(screen==Screen::game && game && !game->typing && e.type==SDL_KEYDOWN){
			e.key.keysym.sym=assets.hotkeys_mac.translate(e.key.keysym.sym);
			if(!e.key.keysym.sym)return;
		}
		if (screen == Screen::game && game && !game->typing && e.type == SDL_KEYDOWN && (e.key.keysym.sym == SDLK_EQUALS || e.key.keysym.sym == SDLK_PLUS || e.key.keysym.sym == SDLK_KP_PLUS || e.key.keysym.sym == SDLK_MINUS || e.key.keysym.sym == SDLK_KP_MINUS)) {
			const bool faster = e.key.keysym.sym != SDLK_MINUS && e.key.keysym.sym != SDLK_KP_MINUS;
			speed_index = std::max(0, std::min(6, speed_index + (faster ? 1 : -1)));
			save_settings();
			game->say(std::string("Game speed: ") + speed_name(speed_index));
			return;
		}
		if (screen == Screen::game && game && !game->watching && game->typing) {
			// Message line: the original single-player cheat codes work here.
			if (e.type == SDL_TEXTINPUT) { if (game->typed.size() < 60) game->typed += e.text.text; return; }
			if (e.type != SDL_KEYDOWN) { if (e.type == SDL_MOUSEMOTION) game->mouse_move(e.motion.x, e.motion.y); return; }
			const auto k = e.key.keysym.sym;
			if (k == SDLK_BACKSPACE) { if (!game->typed.empty()) game->typed.pop_back(); }
			else if (k == SDLK_ESCAPE) { game->typing = false; SDL_StopTextInput(); }
			else if (k == SDLK_RETURN || k == SDLK_KP_ENTER) { game->typing = false; SDL_StopTextInput(); enter_message(game->typed); }
			return;
		}
		if (screen == Screen::game && game && !game->watching && e.type == SDL_KEYDOWN && (e.key.keysym.sym == SDLK_RETURN || e.key.keysym.sym == SDLK_KP_ENTER)) {
			game->typing = true; game->typed.clear(); SDL_StartTextInput(); return;
		}
		if (screen == Screen::game && game) {
			switch (e.type) {
			case SDL_MOUSEBUTTONDOWN: game->mouse_down(e.button.button, e.button.x, e.button.y, now, assets.hotkeys_mac.held(SDLK_LSHIFT,SDL_GetModState())); break;
			case SDL_MOUSEBUTTONUP: game->mouse_up(e.button.button, e.button.x, e.button.y, now); break;
			case SDL_MOUSEMOTION: game->mouse_move(e.motion.x, e.motion.y); break;
			case SDL_KEYDOWN:
				if (game->watching) {
					// Replay controls: P/Space pause, +/- speed (above), Esc leaves.
					if (e.key.keysym.sym == SDLK_ESCAPE || e.key.keysym.sym == SDLK_F10) { leave_game(); break; }
					if (e.key.keysym.sym == SDLK_p || e.key.keysym.sym == SDLK_SPACE) { replay_paused = !replay_paused; game->say(replay_paused ? "Paused" : "Playing"); break; }
					game->key_down(e.key.keysym.sym, e.key.keysym.mod, now);
					break;
				}
				if (replay_paused && e.key.keysym.sym != SDLK_TAB) { replay_paused = false; game->say("Playing"); break; }
				if (e.key.keysym.sym == SDLK_F10 || (e.key.keysym.sym == SDLK_ESCAPE && !game->placing && !game->targeting && !game->sub_page)) { show_pause(); break; }
				if (e.key.keysym.sym == SDLK_PAUSE) { show_pause(); break; }
				game->key_down(e.key.keysym.sym, e.key.keysym.mod, now);
				break;
			case SDL_WINDOWEVENT:
				if (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) focus_lost();
				if (e.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) focused = true;
				if (e.window.event == SDL_WINDOWEVENT_LEAVE) game->mouse_x = game->mouse_y = 200;
				break;
			}
			return;
		}
		if (screen==Screen::location) {
			if ((e.type==SDL_KEYDOWN && !e.key.repeat) || e.type==SDL_MOUSEBUTTONDOWN) begin_briefing();
			return;
		}
		if (screen==Screen::story) {
			if ((e.type==SDL_KEYDOWN && !e.key.repeat) || e.type==SDL_MOUSEBUTTONDOWN) screen=Screen::location;
			return;
		}
		if (screen == Screen::title) {
			if (e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_KEYDOWN) screen = Screen::main;
			return;
		}
		if (!in_menu()) return;
		if(screen==Screen::result) {
			if(entry<1) return;
			if(history.size()>1 && ((e.type==SDL_KEYDOWN && !e.key.repeat && e.key.keysym.sym==SDLK_g) ||
			   (e.type==SDL_MOUSEBUTTONDOWN && e.button.button==SDL_BUTTON_LEFT && mouse_x>=39 && mouse_x<=171 && mouse_y>=414 && mouse_y<434))){
				show_chart=!show_chart;cue(click_sound);return;
			}
			const auto bar=score_bar();
			if(scroll_event(e,bar,score_top)) return;
			if(e.type==SDL_MOUSEWHEEL) {
				score_top=std::max(0,std::min(bar.limit,score_top-e.wheel.y));
				return;
			}
			if(e.type==SDL_MOUSEBUTTONDOWN && e.button.button==SDL_BUTTON_LEFT)
				for(int i=0;i<4;++i) if(over_button(score_tab(i))) {
					select_score_tab(i); cue(click_sound); return;
				}
			if(e.type==SDL_KEYDOWN && e.key.keysym.sym==SDLK_TAB) {
				select_score_tab((result_tab+1)%4); return;
			}
		}
		if (screen==Screen::options) {
			if(slider_event(e)) return;
			if(e.type==SDL_KEYDOWN && (e.key.keysym.sym==SDLK_ESCAPE || e.key.keysym.sym==SDLK_F10)) {
				activate(int(items.size())-option_tabs-1);
				return;
			}
		}
		if (screen == Screen::missions || screen == Screen::load) {
			picker_event(e);
			return;
		}
		if (screen==Screen::skirmish) { custom_event(e); return; }
		if (screen == Screen::main && e.type == SDL_KEYDOWN) { title_key(e.key.keysym.sym); return; }
		switch (e.type) {
		case SDL_MOUSEMOTION: {
			keyboard_focus=false;
			int next=hit_item(e.motion.x,e.motion.y);
			if(next>=0 && next!=hover && items[next].enabled && (screen==Screen::main || screen==Screen::options || screen==Screen::replays)) cue(hover_sound);
			hover=next;
			break;
		}
		case SDL_MOUSEBUTTONDOWN:
			if (screen==Screen::briefing && e.button.button==SDL_BUTTON_LEFT &&
				mouse_x>=inset()+190 && mouse_x<=inset()+457 && mouse_y>=175 && mouse_y<=304) {
				next_brief_page();
				break;
			}
			if (e.button.button == SDL_BUTTON_LEFT) activate(hit_item(e.button.x, e.button.y));
			else if (e.button.button == SDL_BUTTON_RIGHT) back();
			break;
		case SDL_MOUSEWHEEL:
			scroll = std::max(0, std::min(scroll - e.wheel.y, std::max(0, int(items.size()) - visible_rows())));
			break;
		case SDL_KEYDOWN:
			if(screen==Screen::briefing) keyboard_focus=true;
			switch (e.key.keysym.sym) {
			case SDLK_UP: do { selected = (selected + int(items.size()) - 1) % int(items.size()); } while (!items[selected].enabled); break;
			case SDLK_DOWN: case SDLK_TAB: do { selected = (selected + 1) % int(items.size()); } while (!items[selected].enabled); break;
			case SDLK_LEFT: if (screen==Screen::briefing) selected=1; else if (screen == Screen::result || screen == Screen::confirm) selected = std::max(0, selected - 1); break;
			case SDLK_RIGHT: if (screen==Screen::briefing) selected=0; else if (screen == Screen::result || screen == Screen::confirm) selected = std::min(int(items.size()) - 1, selected + 1); break;
			case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: activate(selected); break;
			case SDLK_ESCAPE: case SDLK_F10: back(); break;
			}
			if (selected < scroll) scroll = selected;
			if (selected >= scroll + visible_rows()) scroll = selected - visible_rows() + 1;
			break;
		}
	}
	bool focused = true, replay_paused = false;
	void toggle_fullscreen() {
		if (auto* w = window() ? window() : SDL_GetWindowFromID(1)) SDL_SetWindowFullscreen(w, (SDL_GetWindowFlags(w) & SDL_WINDOW_FULLSCREEN_DESKTOP) ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
	}
	// Mac menu bar commands (mac_menu.h codes).
	void menu_command(int code) {
		if(screen==Screen::save && (code==1 || code==4 || code==8 || code==9))SDL_StopTextInput();
		if (departing>=0 || editing_name || screen==Screen::location || screen==Screen::story) return;
		if (screen==Screen::main && (code==4 || code==8)) {
			activate(code==4?t_load:t_options);
			return;
		}
		const bool playing = screen == Screen::game && game;
		const bool in_game_menu = game && (screen == Screen::pause || screen == Screen::save || screen == Screen::load || screen == Screen::options || screen == Screen::end_mission || screen == Screen::confirm || screen == Screen::objectives);
		switch (code) {
		case 1: if (playing && !game->watching) show_pause(); else if (in_game_menu) screen = Screen::game; break;
		case 2: if (playing) { replay_paused = !replay_paused; game->say(replay_paused ? "Paused" : "Playing"); } break;
		case 3: if (playing && !game->watching) show_slots(true); break;
		case 4: if (!game || !game->watching) show_slots(false); break;
		case 5: if (!game) show_replays(); break;
		case 6: case 7:
			speed_index = std::max(0, std::min(6, speed_index + (code == 6 ? 1 : -1))); save_settings();
			if (game) game->say(std::string("Game speed: ") + speed_name(speed_index));
			break;
		case 8: if (game && !game->watching) { show_options(Screen::pause); } else if (!game) show_options(Screen::main); break;
		case 9: if (game && !game->watching) show_end_mission(); else if (game) leave_game(); break;
		case 10: toggle_fullscreen(); break;
		case 11: case 12: case 13: scale_mode = code - 11; save_settings(); break;
		case 14: muted = !muted; apply_volume(); break;
		}
	}
	void enter_message(std::string m) {
		for (auto& c : m) c = char(std::tolower(static_cast<unsigned char>(c)));
		while (!m.empty() && m.back() == ' ') m.pop_back();
		if (m=="radio free zerg" && audio.radio_free_zerg()) {
			game->say("Radio Free Zerg");
			return;
		}
		port3ds::Engine::Cheat c;
		if (port3ds::Engine::parse_cheat(m.c_str(), c)) {
			const bool ok = engine->cheat(c);
			if (c == port3ds::Engine::Cheat::reveal) game->view->fog_player = engine->fog_enabled() ? 0 : -1;
			game->say(ok ? "Cheat enabled." : "Cheat failed.");
			return;
		}
		if (!m.empty()) game->say(m);
	}

	// ---- Simulation ---------------------------------------------------------
	void update(float dt, uint64_t now, bool headless) {
		overlay_step=headless?1.f/60:dt;
		lang::current()=language;
		elapsed_ms += headless && screen==Screen::title ? 16u : uint32_t(dt * 1000);
		audio.poll();
		if (screen==Screen::location) {
			location_time+=headless?1.f/60:dt;
			if (location_time>=10.65f) begin_briefing();
			return;
		}
		if (screen==Screen::story) {
			if (elapsed_ms-story_start>=story_duration) screen=Screen::location;
			return;
		}
		if (screen == Screen::loading) { if (++load_frames >= 2) finish_launch(); return; }
		if (screen == Screen::title && elapsed_ms > 4000) screen = Screen::main;
		if (screen==Screen::main || picker() || screen==Screen::replays || screen==Screen::options || screen==Screen::skirmish || screen==Screen::result) {
			// Script frames use a fixed clock for repeatable panel positions.
			const float step=headless?1.f/60:dt;
			if(screen==Screen::result && entry>.45f) bar_progress=std::min(1.f,bar_progress+step/.38f);
			if (departing>=0) {
				entry=std::max(0.f,entry-step/.25f);
				if (entry==0) {
					const int index=departing;
					departing=-1;
					if(index==to_replays) show_replays(Screen::load);
					else activate_now(index);
					return;
				}
			} else if(entry<1) {
				if(entry==0) cue(slide_in);
				entry=std::min(1.f,entry+step/.46f);
				if(entry==1) cue(lock_sound);
			}
		}
		if (screen == Screen::main) update_title(dt);
		cards.advance(dt);
		if (screen == Screen::briefing && brief.page < brief.ms.size()) {
			const uint32_t ms = brief.ms[brief.page] ? brief.ms[brief.page] + 900 : 6000;
			if (elapsed_ms - brief.page_start > ms) next_brief_page();
		}
				if (!game || !engine) return;
		game->hd_effects=hd_effects;
		game->weather_effects=weather_effects;
		if(screen!=Screen::options)game->apply_gameplay(gameplay);
		game->anim_ms = elapsed_ms;
		if (screen != Screen::game) return;
		const uint8_t* keys = SDL_GetKeyboardState(nullptr);
		if(!game->typing && !game->alliances_open)game->scroll(dt, keys, focused && !headless,key_scroll,mouse_scroll);
		static const int speed_ms[] = {167, 111, 83, 67, 56, 48, 42};
		game->step_ms=speed_ms[speed_index];
		const double held=tick_debt;
		tick_debt += dt * 1000.0 / speed_ms[speed_index];
		if (headless) tick_debt = std::max(tick_debt, 1.0);
		int ticks = 0;
		if (replay_paused || (game->watching && engine->replay_finished())) tick_debt = std::min(held,.999);
		while (tick_debt >= 1 && ticks < 8) {
			game->view->begin_step();
			if(!engine->tick() || !engine->ready()){
				std::string error=engine->error() && *engine->error()?engine->error():"Session ended unexpectedly";
				leave_game();message=error;
				std::fprintf(stderr,"Session stopped: %s\n",error.c_str());
				return;
			}
			game->event_tick();
			tick_debt -= 1; ++ticks;
		}
		if (tick_debt > 4) tick_debt = 4;
		game->view->step_part=headless?1.f:float(std::min(1.,tick_debt));
		if (ticks) {game->refresh_card_if_needed();record_scores();}
		play_sounds();
		follow_cinematic();
		if (!game->watching) check_result();
		if (screen==Screen::game && (autosave_in-=dt)<=0) autosave();
	}
	void follow_cinematic() {
		const auto snap = engine->snapshot(false, false);
		if (snap.mission_camera_serial != camera_serial) {
			camera_serial = snap.mission_camera_serial;
			if (camera_serial) game->center_on(snap.mission_camera_x, snap.mission_camera_y);
		}
	}
	unsigned camera_serial = 0;
	void play_sounds() {
		port3ds::SoundEvent events[256];
		const auto n = engine->drain_sounds(events, 256);
		const int cx = game->cam_x + screen_w / 2, cy = game->cam_y + 186;
		for (size_t i = 0; i < n; ++i) {
			const auto& ev = events[i];
			float pan = 0, vol = 1;
			if (ev.x > 0 || ev.y > 0) {
				pan = float(ev.x - cx) / 400.f;
				const float dx = std::max(0.f, std::abs(float(ev.x - cx)) - 320.f), dy = std::max(0.f, std::abs(float(ev.y - cy)) - 200.f);
				const float d = std::sqrt(dx * dx + dy * dy);
				vol = std::max(0.f, 1.f - d / 512.f);
				if (vol <= 0.02f) continue;
			}
			if (std::getenv("OPENBW_SOUND_LOG")) std::printf("sound %u\n", ev.id);
			if(ev.line)game->transmissions.push_back(ev);
			else audio.play(ev.id,pan,vol);
		}
		if(!game->transmissions.empty() && elapsed_ms>=game->radio_until){
			auto& line=game->speaking;
			line=game->transmissions.front();game->transmissions.pop_front();
			line.duration=audio.play_radio(line.id,line.duration);
			game->spoken=engine->campaign_line(line.line);
			game->radio_until=elapsed_ms+line.duration;
		}
	}
	void check_result() {
		const auto snap = engine->snapshot(false, false);
		if (snap.winner < 0) return;
		if (!result_delay) { result_delay = engine->frame() + 60; return; }
		if (engine->frame() < result_delay) return;
		show_result(snap.winner == 0);
	}
	void show_result(bool won) {
		victory = won;
		forget_autosave();
		if (!audio.score.empty()) audio.set_music({music_race(game->race).substr(0,1)+(victory?"vict":"defeat")});
		record_scores(true);
		final_snapshot = engine->snapshot(true, false);
		next_mission = ~0u;
		if (current_mission < port3ds::campaign::count) {
			if (victory) mark_completed(current_mission);
			next_mission = port3ds::campaign::next_after(current_mission, engine->snapshot(false, true).next_scenario);
		}
		if(faction_names.data.empty()) try_load(assets.load,faction_names.data,"rez\\network.tbl");
		select_score_tab(0);
		result_actions=engine->action_count();
		score_top=0;
		grab_offset=-1;
		score_count=int(score_rows().size());
		replay_failed=false;
		open(Screen::result, victory ? "Victory!" : "Defeat", {{"Save replay"},{"OK"}}, Screen::result);
		selected=1;
		if(auto_replay) save_replay();
		audio.stop_effects();
	}

	// ---- Drawing ------------------------------------------------------------
	const Pcx& background(const char* name) {
		auto it = backgrounds.find(name);
		if (it == backgrounds.end()) {
			auto pic = load_pcx(assets.load, name);
			if (!pic.valid() && !std::strstr(name, "..")) {
				std::string file(name);
				std::replace(file.begin(), file.end(), '\\', '_');
				char* base = SDL_GetBasePath();
				std::string path = std::string(base ? base : "") + "menu-art/" + file;
				SDL_free(base);
				pic = load_pcx([&](a_vector<uint8_t>& data, a_string) {
					std::ifstream f(path, std::ios::binary);
					data.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
				}, name);
			}
			it = backgrounds.emplace(name, std::move(pic)).first;
		}
		return it->second;
	}
	void draw_background(uint32_t* out, const char* name, float dim = 1, bool cover = false, bool centered = false) {
		const auto& b = background(name);
		if (!b.valid()) { std::fill(out, out + screen_w * screen_h, 0xff000000u); return; }
		for (int y = 0; y < screen_h; ++y) for (int x = 0; x < screen_w; ++x) {
			// Briefing movies share the 640-pixel background's coordinates.
			// Keep that area intact and reflect the edges into dark side wings.
			int src = cover ? x*classic_w/screen_w : extend_x(x,320,extra_width());
			float light=dim;
			if (centered) {
				src=x-inset();
				const int d=std::max(-src,src-classic_w+1);
				if (d>0) {
					src=src<0 ? -src-1 : 2*classic_w-1-src;
					light*=.12f+.88f*std::exp(-d/22.f);
				}
			}
			const int sy = cover ? 240+(y-240)*classic_w/screen_w : y;
			const auto c = (src < b.width && sy < b.height) ? b.palette[b.at(src, sy)] : Rgb{};
			out[y * screen_w + x] = 0xff000000u | uint32_t(c.r * light) << 16 | uint32_t(c.g * light) << 8 | uint32_t(c.b * light);
		}
	}
	static void shade_rect(uint32_t* out, int x0, int y0, int x1, int y1, float k) {
		for (int y = std::max(0, y0); y < std::min(screen_h, y1); ++y) for (int x = std::max(0, x0); x < std::min(screen_w, x1); ++x) {
			uint32_t& p = out[y * screen_w + x];
			p = 0xff000000u | uint32_t(((p >> 16) & 255) * k) << 16 | uint32_t(((p >> 8) & 255) * k) << 8 | uint32_t((p & 255) * k);
		}
	}
	void text(uint32_t* out, const Font& f, const std::string& s, int x, int y, uint32_t color) {
		draw_text(out, screen_w, screen_h, f, s, x, y, color);
	}
	void text_center(uint32_t* out, const Font& f, const std::string& s, int cx, int y, uint32_t color) { text(out, f, s, cx - f.width(s) / 2, y, color); }
	void draw_objectives(Canvas& cv,const std::string& content) {
		// Respect explicit mission line breaks. Compact unusually long objectives.
		auto wrap=[&](const Font& font) {
			std::vector<std::string> lines;
			std::string line,word;
			auto flush=[&]() { if(!line.empty()) lines.push_back(line); line.clear(); };
			for(unsigned char c:content+"\n") {
				if(c>32) { word+=c; continue; }
				if(!word.empty()) {
					if(font.width(line+" "+word)>430) flush();
					if(!line.empty()) line+=" ";
					line+=word;
					word.clear();
				}
				if(c=='\n' || c=='\r') flush();
			}
			return lines;
		};
		auto lines=wrap(title_episode);
		bool compact=lines.size()>10;
		const Font& font=compact?field_font:title_episode;
		if(compact) lines=wrap(font);
		int y=123;
		const int step=std::min(22,236/std::max(1,int(lines.size())));
		for(auto& line:lines) {
			plain_text(cv,font,fit_text(font,line,430),screen_w/2-215,y,y==123?0xffb7f36bu:0xffe6edffu);
			y+=step;
		}
	}
	void draw_cursor(uint32_t* out) {
		const auto& arrow = assets.menu_arrow;
		Canvas cv{out,screen_w,screen_h};
		if (arrow.frames.empty()) {
			const float x=mouse_x, y=mouse_y;
			cv.polyline({{x,y},{x,y+18},{x+6,y+12},{x+19,y+19},{x,y}},0xff00b638u,2);
			return;
		}
		const size_t index = elapsed_ms/100 % arrow.frames.size();
		const auto& frame = arrow.frames[index];
		const int w=frame.size.x, h=frame.size.y;
		std::vector<uint8_t> pixels(w*h);
		blit_grp(arrow,index,-int(frame.offset.x),-int(frame.offset.y),pixels.data(),w,w,h,
			[](uint8_t c){ return c; });
		const auto& pal=assets.tilesets[0].wpe;
		for (int y=0;y<h;++y) for (int x=0;x<w;++x) {
			const int i=pixels[y*w+x]*4;
			if (i) cv.blend(mouse_x+int(frame.offset.x)-64+x,mouse_y+int(frame.offset.y)-64+y,
				rgb(pal[i],pal[i+1],pal[i+2]),1);
		}
	}
	static constexpr int dialog_gap=4;
	void dialog_line(Canvas& cv,const std::vector<Pt>& rim,int inset_px) {
		cv.polyline(rim,inset_px?0xff880907u:0xff494345u,inset_px?1:2,1,true);
	}
	int dialog_lift() const { return int((screen==Screen::result?screen_h:385)*(1-entry)*(1-entry)*(1-entry)); }
	int option_shift(const MenuItem& b) const {
		if(b.label=="Set default") return -panel_shift();
		return b.label=="OK" || b.label=="Cancel" ? panel_shift() : 0;
	}
	void draw_stop(Canvas& cv,int px,int cy,bool active) {
		const int radius=active?9:6,dx=mouse_x-px,dy=mouse_y-cy;
		const auto outline=dx*dx+dy*dy<=(radius+2)*(radius+2)?0xffff160bu:0xff890907u;
		for(int v=-radius;v<=radius;++v) for(int u=-radius;u<=radius;++u) {
			int d=u*u+v*v;
			if(d<=radius*radius) cv.blend(px+u,cy+v,d>(radius-2)*(radius-2)?outline:active && d<24?0xfffffa52u:0xff171934u,1);
		}
	}
	// In-game windows and the profile editor float over a live background.
	// Keep the previous window for its exit without delaying any game commands.
	std::vector<uint32_t> overlay,previous_overlay,dialog_pixels;
	Screen overlay_screen=Screen::game;
	float overlay_time=1,overlay_step=0;
	void update_overlay(float dt) {
		Screen next=screen==Screen::game && game && game->alliances_open?Screen::alliances:Screen::game;
		switch(screen) {
		case Screen::pause: case Screen::save: case Screen::objectives:
		case Screen::end_mission: next=screen; break;
		case Screen::options: if(editing_name) next=screen; break;
		default: break;
		}
		if(next!=overlay_screen || (!overlay.empty() && overlay.size()!=size_t(screen_w*screen_h))) {
			if(overlay_screen!=Screen::game)cue(slide_out);
			if(next!=Screen::game)cue(slide_in);
			previous_overlay.swap(overlay);
			overlay.clear();
			overlay_screen=next;
			overlay_time=0;
		}
		bool moving=overlay_time<1;
		overlay_time=std::min(1.f,overlay_time+dt/.24f);
		if(moving && overlay_time==1 && next!=Screen::game)cue(lock_sound);
		if(overlay_time==1 || previous_overlay.size()!=size_t(screen_w*screen_h)) previous_overlay.clear();
	}
	void draw_overlays(uint32_t* out) {
		float t=overlay_time;
		if(!previous_overlay.empty()) {
			// Keep one screen height between the panels during a direct switch.
			t=t*t*(3-2*t);
			overlay_art(out,previous_overlay,-int(screen_h*t));
		} else t=1-(1-t)*(1-t)*(1-t);
		if(!overlay.empty()) overlay_art(out,overlay,screen_h-int(screen_h*t));
	}
	// Keep the tab openings in sync with tabbed() in tools/menu_frames.py.
	MenuItem top_tab(const char* label,int i,int count,int first,int top,int margin) const {
		const int pitch=(screen_w-margin-7-first)/count;
		const int x=first+i*pitch;
		return {label,true,"",x,top-30,x+pitch-16,top};
	}
	void draw_tab_face(Canvas& cv,const MenuItem& b,bool active) {
		cv.fill_rect(b.x0,b.y0,b.x1,b.y1,active?0xff310807u:0xff02030au);
	}
	void draw_settings_panel(uint32_t* out,Canvas& cv,bool custom) {
		cv.clear(game && !custom?0u:0xff000000u);
		cv.fill_rect(32,74,screen_w-32,365,0xff02030au);
		if(custom)plain_center(cv,title_race,title,148,47,0xffecefffu);
		const int count=custom?3:option_tabs;
		auto tab=[&](int i){return custom?custom_tab(i):items[items.size()-option_tabs+i];};
		// One face for the whole row, even when only one label is too wide.
		bool small=false;
		for(int i=0;i<count;++i)small|=classic.width(tab(i).label)>=tab(i).x1-tab(i).x0-8;
		for(int i=0;i<count;++i) {
			auto b=tab(i);
			const bool active=i==(custom?lobby_tab:option_tab);
			draw_tab_face(cv,b,active);
			draw_classic_label(cv,b,active || over_button(b),small);
		}
		overlay_art(out,menu_scene(custom?"lobby":"options"));
	}
	void draw_options(uint32_t* out) {
		Canvas cv{out,screen_w,screen_h};
		const int cx=screen_w/2;
		const auto light=0xffadbdecU, red=0xff890907u, bright=0xffff160bu;
		auto panel=[&](int x,int y,int r,int b,bool hot=false,bool active=false) {
			auto inner=chamfer_rect(x+dialog_gap,y+dialog_gap,r-dialog_gap,b-dialog_gap,2);
			if(active) cv.fill_poly(inner,0xff270807u);
			dialog_line(cv,chamfer_rect(x,y,r,b,4),0);
			cv.polyline(inner,hot?bright:red,1,1,true);
		};
		draw_settings_panel(out,cv,false);
		const int tabs=int(items.size())-option_tabs;
		if(option_tab==gameplay_tab)draw_game_items(cv);
		else if(option_tab==hotkey_tab)draw_key_editor(cv,tabs-3);
		else for (int i=0;i<tabs-3;++i) {
			auto& b=items[i];
			const int x=b.x0,y=b.y0,r=b.x1;
			bool hot=hover==i || (hover<0 && selected==i);
			if (is_slider(i)) {
				const int level=slider(i), n=slider_max(), cy=y+38;
				auto value=option_tab?std::to_string(level*10)+"%":i==0?std::string(speed_name(level)):"";
				plain_text(cv,title_episode,b.label,x,y,0xffe6edffu);
				plain_text(cv,title_episode,value,r-title_episode.width(value),y,light);
				cv.fill_rect(x,cy-1,r,cy+1,hot?bright:red);
				for(int j=0;j<=n;++j) draw_stop(cv,x+12+j*(r-x-24)/n,cy,j==level);
				plain_text(cv,field_font,option_tab?"off":"slow",x,y+52,light);
				plain_text(cv,field_font,option_tab?"max":"fast",r-26,y+52,light);
			} else {
				bool check=b.label=="Weather Effects" || b.label=="HD Effects" || b.label=="Auto-save replays" || b.label=="Fullscreen" || b.label=="Widescreen";
				if (check) {
					bool on=b.label=="Weather Effects"?weather_effects:b.label=="HD Effects"?hd_effects:b.label=="Auto-save replays"?auto_replay:b.label=="Fullscreen"?window() && (SDL_GetWindowFlags(window())&SDL_WINDOW_FULLSCREEN):screen_w==wide_w;
					cv.polyline(chamfer_rect(x,y+9,x+18,y+27,2),hot?bright:red,2,1,true);
					if (on) cv.fill_rect(x+4,y+13,x+14,y+23,0xfffff34cu);
				} else panel(x,y,r,b.y1,hot);
				plain_text(cv,title_episode,b.label,x+(check?30:14),y+7,0xffe6edffu);
				plain_text(cv,title_episode,b.value,r-title_episode.width(b.value)-14,y+7,check?light:0xff9adb57u);
			}
		}
		finish_dialog(out,true);
		for(int i=tabs-3;i<tabs;++i) {
			auto b=items[i];
			const int dx=option_shift(b);
			b.x0+=dx; b.x1+=dx;
			draw_classic_label(cv,b,hover==i || (hover<0 && selected==i));
		}
		if (editing_name) {
			shade_rect(out,0,0,screen_w,screen_h,.45f);
			overlay=menu_scene("profile");
			cv.px=overlay.data();
			plain_text(cv,title_episode,"Enter new character name:",cx-177,156,light);
			panel(cx-176,208,cx+176,242,true);
			plain_text(cv,title_episode,draft+((elapsed_ms/400)%2?"_":""),cx-162,215,light);
			for (int side:{-1,1}) {
				int x=cx+side*92;
				MenuItem button{side<0?"OK":"Cancel",true,"",x-84,290,x+84,326};
				if(side<0 && draft.find_first_not_of(" ")==std::string::npos) plain_center(cv,classic,"OK",x,(button.y0+button.y1-classic.height())/2,0xff656565u);
				else draw_classic_label(cv,button,over_button(button));
			}
		}
	}
	void draw_replays(uint32_t* out) {
		draw_menu_art(out,"dialog");
		Canvas cv{out,screen_w,screen_h};
		plain_center(cv,title_race,title,screen_w/2,55,0xffecefffu);
		draw_list(out);
		finish_dialog(out);
		for(bool right:{false,true}) {
			auto b=action_button(right?"Cancel":"Watch",right);
			if(right || selected<int(replay_paths.size()))
				draw_classic_label(cv,b,over_button(b) || (right && selected==int(items.size())-1));
			else plain_center(cv,classic,b.label,(b.x0+b.x1)/2,(b.y0+b.y1-classic.height())/2,0xff59604eu);
		}
	}
	void draw_game_dialog() {
		const int cx=screen_w/2;
		Canvas cv{nullptr,screen_w,screen_h};
		auto panel=[&](const char* layer,int y,uint32_t color=0xffecefffu) {
			const auto& scene=menu_scene(layer);
			overlay.assign(scene.size(),0);
			overlay_art(overlay.data(),scene);
			cv.px=overlay.data();
			plain_center(cv,title_race,title,cx,y,color);
		};
		switch(screen) {
		case Screen::pause: panel("game-pause",100); break;
		case Screen::save:{
			panel("profile",155);
			cv.fill_rect(cx-175,208,cx+175,242,0xff08080c);
			cv.polyline(chamfer_rect(cx-175,208,cx+175,242,4),0xff8a1010,1,1,true);
			std::string visible=save_name;
			while(!visible.empty() && field_font.width(visible)>295){
				size_t n=1;
				while(n<visible.size() && (visible[n]&192)==128)++n;
				visible.erase(0,n);
			}
			const int start=cx-162;
			if(visible.empty())plain_text(cv,field_font,fit_text(field_font,default_name(),288),start+4,216,0xff8089aa);
			else plain_text(cv,field_font,visible,start,216,t_lavender);
			const int caret=start+field_font.width(visible)+1;
			if((elapsed_ms/450)%2==0)cv.fill_rect(caret,217,caret+1,233,0xffedf1ff);
			const auto color=clear_save_hit(mouse_x,mouse_y)?0xffb7f36bu:0xff98a6c4u;
			cv.line(cx+154,221,cx+162,229,color,1.6f);
			cv.line(cx+154,229,cx+162,221,color,1.6f);
			break;
		}
		case Screen::confirm:
			panel("profile",155);
			plain_center(cv,title_episode,"Continue on the title brings you back here.",cx,216,0xffb8c5f7u);
			break;
		case Screen::objectives: panel("game-objectives",80); break;
		case Screen::end_mission: panel("game-end",132); break;
		default: return;
		}
		if(screen==Screen::objectives && engine)
			draw_objectives(cv,lang::say(engine->campaign_objectives()));
		for(int i=0;i<int(items.size());++i) {
			const auto& b=items[i];
			if(!b.enabled)continue;
			if(screen==Screen::pause || screen==Screen::end_mission){
				const auto& controls=menu_scene("game-controls");
				const auto* art=fine_of(controls);
				const int src=screen==Screen::pause?132:205;
				// Include bevels and side caps in the strip around the button.
				for(int y=-4;y<b.y1-b.y0+4;++y)
					for(int x=b.x0-8;x<b.x1+8;++x)
						lay(cv.px,(b.y0+y)*screen_w+x,controls,(src+y)*screen_w+x,art);
			}
			draw_classic_label(cv,b,(hover>=0?hover:selected)==i);
		}
	}
	void draw_list(uint32_t* out) {
		Canvas cv{out, screen_w, screen_h};
		for (int i = scroll; i < list_item_count() && i < scroll + visible_rows(); ++i) {
			const auto& it = items[size_t(i)];
			const int y = item_y(i);
			const bool active = (i == selected || i == hover) && it.enabled;
			const float x0 = list_margin(), x1 = screen_w-x0, y0 = float(y) - 4, y1 = float(y + row_h()) - 6;
			if (active) {
				const auto shape = chamfer_rect(x0, y0, x1, y1, 6);
				if (i==selected) cv.fill_poly(shape,0xff250908u);
				cv.polyline(shape, 0xffff2115u, 1.4f, 1, true);
			}
			const uint32_t c = !it.enabled ? 0xff4a5a56u : active ? 0xffffffffu : 0xff7ab4a4u;
			const int ty = int(y0) + (int(y1 - y0) - title_button.height()) / 2 + 1;
			if (it.value.empty() && it.enabled) draw_classic_label(cv,{it.label,true,"",int(x0),int(y0),int(x1),int(y1)},active);
			else if (it.value.empty()) plain_center(cv, title_episode, it.label, screen_w / 2, ty - 2, c);
			else {
				plain_text(cv, title_episode, it.label, int(x0) + 14, ty - 2, c);
				std::string v = it.value;
				while (title_note.width(v) > 260 && v.size() > 4) v = "..." + v.substr(4);
				plain_text(cv, title_note, v, int(x1) - 14 - title_note.width(v), ty, !it.enabled ? 0xff4a5a56u : active ? 0xffd4d4ffu : t_lavender);
			}
		}
		if (scroll > 0) plain_center(cv, title_note, "▲", screen_w / 2, menu_top() - 20, t_dim);
		if (scroll + visible_rows() < int(items.size())) plain_center(cv, title_note, "▼", screen_w / 2, item_y(scroll + visible_rows()) - 2, t_dim);
	}
	// ---- Title menu drawing -------------------------------------------------
	static constexpr uint32_t t_bg = 0xff030407u, t_line = 0xff1c3c3au, t_green = 0xff2cf0aau, t_text = 0xff559b39u,
		t_dim = 0xff4c7a6cu, t_lavender = 0xffaaaae6u, t_purple = 0xffa046ffu;
	void plain_text(Canvas& cv, const Font& f, const std::string& s, int x, int y, uint32_t c, float a = 1) {
		f.draw(s, x, y, [&](int px, int py, uint8_t al) { cv.blend(px, py, c, al / 255.f * a); });
	}
	void plain_center(Canvas& cv, const Font& f, const std::string& s, int cx, int y, uint32_t c, float a = 1) { plain_text(cv, f, s, cx - f.width(s) / 2, y, c, a); }
	void draw_pedestal(Canvas& cv, int cx, int cy, bool active) {
		auto* disk = figures.find("disk");
		if (!disk || !figures.decode(*disk, elapsed_ms/125)) {
			cv.ring(cx,cy,66,21,6,t_purple,.8f,{},true);
			return;
		}
		for (int y=0; y<52; ++y) for (int x=0; x<138; ++x) {
			const auto color = disk->px[(y*disk->h/52)*disk->w+x*disk->w/138];
			if (color) cv.blend(cx+x-69, cy+y-26, color, active ? 1.f : .84f);
		}
	}
	void draw_figure(Canvas& cv, unsigned e, float cx, float foot, bool active) {
		// The hover videos reach past the figure; keep them inside its column
		// so they never spill onto a neighbour or the screen edge.
		const float half = 106.f;
		const int left = e%3==0?8:int(cx-half), right = e%3==2?screen_w-8:int(cx+(e==0?(inset()?152:132):half));
		static constexpr float heights[]={182,200,200,218,216,220};
		figures.draw(root, e, active, elapsed_ms, cx, foot, heights[e], active ? 1.f : .53f, [&](int x, int y, uint32_t c, float a) {
			if (x < left || x >= right) return;
			const float edge = std::min(x - left, right - 1 - x) / 12.f; // soft fade at the column edge
			cv.blend(x, y, c, edge < 1 ? a * edge : a);
		});
	}
	void draw_button(Canvas& cv, const MenuItem& it, bool active) {
		const float x0 = float(it.x0), y0 = float(it.y0), x1 = float(it.x1), y1 = float(it.y1);
		const auto shape = chamfer_rect(x0, y0, x1, y1, 7);
		cv.polyline(shape,active?0xffff2010u:0xff750904u,1,1,true);
		draw_classic_label(cv,it,active);
	}
	Font field_font{13,"AvenirNext-Regular",true,.25f};
	std::string fit_text(const Font& font,std::string name,int width) {
		name=lang::tr(name);
		if(font.width(name)<=width) return name;
		while(!name.empty() && font.width(name+"...")>width) {
			size_t i=name.size()-1;
			while(i && (name[i]&0xc0)==0x80) --i;
			name.erase(i);
		}
		return name+"...";
	}

	static uint32_t atlas_pixel(const uint16_t* pixels, int x, int y, int stride=512) {
		const int tile = (y / 8 * (stride/8) + x / 8) * 64;
		const int m = (x&1) | ((y&1)<<1) | ((x&2)<<1) | ((y&2)<<2) | ((x&4)<<2) | ((y&4)<<3);
		const unsigned c = pixels[tile + m];
		return rgb(c >> 11 << 3, (c >> 6 & 31) << 3, (c >> 1 & 31) << 3);
	}
	void atlas(Canvas& cv, orbit::Region region, int left, int top, int width, int height) {
		for (int dy = 0; dy < height; ++dy) {
			if (top + dy < 0 || top + dy >= cv.h) continue;
			int y = region.y + dy * region.h / height;
			for (int dx = std::max(0, -left); dx < width && left + dx < cv.w; ++dx) {
				int x = region.x + dx * region.w / width;
				cv.px[(top + dy) * cv.w + left + dx] = atlas_pixel(orbit_pixels,x,y);
			}
		}
	}
	void orbit_button(Canvas& cv, const MenuItem& b, bool hot) {
		atlas(cv, orbit::button, b.x0, b.y0, b.x1-b.x0, b.y1-b.y0);
		const Font& f = orbit_label.width(b.label) > b.x1-b.x0-12 ? title_note : orbit_label;
		int x = (b.x0+b.x1-f.width(b.label))/2, y = (b.y0+b.y1-f.height())/2;
		const auto label = lang::tr(b.label);
		plain_text(cv, f, label, x, y, hot ? 0xff91ce69u : t_text);
		if (!hot) plain_text(cv, f, label.substr(0, (unsigned char)label[0] < 128 ? 1 : 2), x, y, 0xff91ce69u);
	}
	void arrow(Canvas& cv, bool right, float cy, float alpha, bool active) {
		const int edge=screen==Screen::missions?mission_arrow_x:39;
		float x = right ? screen_w-edge : edge, d = right ? 1 : -1;
		cv.polyline({{x-5*d,cy-12},{x+6*d,cy},{x-5*d,cy+12}}, active ? 0xffb7f36bu : 0xff62ac30u, 3, alpha);
	}
	Font classic{15, "Orbitron-Regular", true, .5f};
	Font classic_small{13, "Orbitron-Regular", true, 0};
	void draw_classic_label(Canvas& cv, const MenuItem& b, bool hot, bool small=false) {
		const Font& face = small ? classic_small : classic;
		const Font& font = face.width(b.label) < b.x1-b.x0-(small?2:8) ? face : title_episode;
		const int x = (b.x0+b.x1-font.width(b.label))/2, y = (b.y0+b.y1-font.height())/2;
		const auto label = lang::tr(b.label);
		plain_text(cv,font,label,x,y,hot ? 0xffb7f36bu : 0xff62ac30u);
		if (!hot && !label.empty()) plain_text(cv,font,label.substr(0,(unsigned char)label[0]<128?1:2),x,y,0xffa4de64u);
	}
	void draw_title(uint32_t* out) {
		Canvas cv{out, screen_w, screen_h};
		const int act = hover >= 0 ? hover : keyboard_focus ? selected : -1;
		draw_menu_art(out,"title");
		figures.init(root);
		for (unsigned e=0; e<6; ++e) {
			const int x = int(figure_x(e)), y = pedestal_y;
			if (x < -160 || x > screen_w+160) continue;
			const bool active = int(e) == act;
			draw_pedestal(cv,x,y,active);
			draw_figure(cv,e,x,y+4,active);
			draw_classic_label(cv,{items[e].label,true,"",x-80,y+24,x+80,y+24+classic.height()},active);
			plain_center(cv,orbit_subtitle,std::string("Episode ")+roman(e),x,y+45,0xffb8c2f8u);
		}
		const auto& close = items[t_exit];
		const float cx = (close.x0+close.x1)/2.f, cy = (close.y0+close.y1)/2.f;
		for (float d : {-1.f,1.f})
			cv.polyline({{cx-7,cy-7*d},{cx+7,cy+7*d}},act==t_exit?0xffbcff79u:0xff62ac30u,act==t_exit?4:3,1);
		const float pos = eased_page();
		arrow(cv,true,chevron_y(),1-pos,act==t_next);
		arrow(cv,false,chevron_y(),pos,act==t_prev);
		for (int id : {t_load,t_custom,t_continue,t_options}) {
			const auto& b=items[id];
			if (b.enabled) draw_classic_label(cv,b,id==act);
			else plain_center(cv,classic,b.label,(b.x0+b.x1)/2,(b.y0+b.y1-classic.height())/2,0xff59604eu);
		}
		if (act==t_continue && items[t_continue].enabled) plain_center(cv,title_note,continue_note,screen_w/2,333-title_lift,0xffb8d1f8u);
		if (!message.empty()) plain_center(cv,title_note,message,screen_w/2,333-title_lift,0xffff7070u);
	}
	int card_count() const { return int(screen == Screen::load ? occupied.size() : episode_missions.size()); }
	// V8 Blender camera spans 854x480, or a centred 736x552 in classic mode.
	static constexpr int slot_rows=5;
	int load_x(int x) const { return inset()?x:((x-59)*20+11)/23; }
	int load_y(int y) const { return inset()?y:((y+36)*20+11)/23; }
	int list_top() const { return load_y(144); }
	int slot_height() const { return inset()?37:32; }
	int list_end() const { return list_top()+slot_height()*slot_rows; }
	int bar_x() const { return load_x(428)-10; }
	int max_scroll() const { return std::max(0,int(occupied.size())-slot_rows); }
	struct ScrollBar {
		int x,top,end,rows,limit;
		int height() const { return 26; }
		int travel() const { return end-top-40-height(); }
		int thumb(int pos) const { return top+20+pos*travel()/std::max(1,limit); }
	};
	ScrollBar load_bar() const { return {bar_x(),list_top(),list_end(),slot_rows,max_scroll()}; }
	int grab_offset=-1;
	bool scroll_event(const SDL_Event& e, ScrollBar bar, int& pos) {
		if (e.type==SDL_MOUSEBUTTONUP || (e.type==SDL_WINDOWEVENT && e.window.event==SDL_WINDOWEVENT_FOCUS_LOST)) grab_offset=-1;
		if (!bar.limit) return false;
		if (e.type==SDL_MOUSEMOTION && grab_offset>=0) {
			int y=mouse_y-bar.top-20-grab_offset;
			pos=(y*bar.limit+bar.travel()/2)/bar.travel();
		} else if (e.type==SDL_MOUSEBUTTONDOWN && e.button.button==SDL_BUTTON_LEFT &&
			mouse_x>=bar.x && mouse_x<bar.x+20 && mouse_y>=bar.top && mouse_y<bar.end) {
			const int thumb=bar.thumb(pos);
			if (mouse_y<bar.top+20) --pos;
			else if (mouse_y>=bar.end-20) ++pos;
			else if (mouse_y<thumb) pos-=bar.rows;
			else if (mouse_y>=thumb+bar.height()) pos+=bar.rows;
			else grab_offset=mouse_y-thumb;
		} else return false;
		pos=std::max(0,std::min(pos,bar.limit));
		return true;
	}
	void draw_scroll(Canvas& cv,ScrollBar bar,int pos) {
		float x=bar.x+10.f;
		bool hot=grab_offset>=0 || (std::abs(mouse_x-x)<10 && mouse_y>=bar.top && mouse_y<bar.end);
		auto red=hot?0xffff5030u:0xffff1006u;
		for (int side:{-1,1}) {
			float y=side<0?bar.top+10:bar.end-10;
			cv.polyline({{x-7,y-side*6},{x,y+side*7},{x+7,y-side*6}},red,1.3f,1,true);
		}
		cv.polyline(chamfer_rect(x-7,bar.top+19,x+7,bar.end-19,0),0xff780805u,1,1,true);
		int y=bar.thumb(pos);
		cv.polyline(chamfer_rect(x-6,y,x+6,y+bar.height(),3),red,1.4f,1,true);
	}
#include "custom_menu.h"
	void scroll_slots(int top) {
		scroll=std::max(0,std::min(top,max_scroll()));
		cards.select(std::max(scroll,std::min(cards.first,scroll+slot_rows-1)),card_count());
	}
	void load_event(const SDL_Event& e) {
		const int count=card_count();
		if (scroll_event(e,load_bar(),scroll)) { scroll_slots(scroll); return; }
		if (e.type==SDL_MOUSEWHEEL) scroll_slots(scroll-e.wheel.y);
		if (e.type==SDL_KEYDOWN) {
			int next=cards.first;
			switch (e.key.keysym.sym) {
			case SDLK_UP: --next; break;
			case SDLK_DOWN: ++next; break;
			case SDLK_HOME: next=0; break;
			case SDLK_END: next=count-1; break;
			case SDLK_PAGEUP: next-=slot_rows; break;
			case SDLK_PAGEDOWN: next+=slot_rows; break;
			default: return;
			}
			cards.select(next,count);
			scroll_slots(std::min(cards.first,std::max(scroll,cards.first-slot_rows+1)));
		}
		if (e.type!=SDL_MOUSEBUTTONDOWN || e.button.button!=SDL_BUTTON_LEFT ||
			mouse_y<list_top() || mouse_y>=list_end()) return;
		if (mouse_x>=load_x(158) && mouse_x<bar_x()-6) {
			const int row=scroll+(mouse_y-list_top())/slot_height();
			if (row<count) {
				cue(click_sound);
				cards.select(row,count);
				if (e.button.clicks>=2) activate(occupied[row]);
			}
		}
	}
	MenuItem picker_button(bool right) const {
		if (screen==Screen::load) return right?load_button("Cancel",557,713):load_button(saving_list?"Save":"Load",348,534);
		return action_button(right?"Cancel":"Start",right);
	}
	void picker_event(const SDL_Event& e) {
		const int count=card_count();
		if (e.type==SDL_KEYDOWN) {
			switch (e.key.keysym.sym) {
			case SDLK_ESCAPE: case SDLK_F10: back(); return;
			case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE:
				if (count) activate(screen==Screen::load?occupied[cards.first]:cards.first);
				return;
			}
		}
		if (e.type==SDL_MOUSEBUTTONDOWN) {
			if (e.button.button==SDL_BUTTON_RIGHT) { back(); return; }
			if (e.button.button!=SDL_BUTTON_LEFT) return;
			if (screen==Screen::load && !saving_list && over_button(picker_left_button())) {
				cue(click_sound); cue(slide_out); departing=to_replays;
				return;
			}
			if (over_button(picker_button(true))) { back(); return; }
			if (count && over_button(picker_button(false))) {
				activate(screen==Screen::load?occupied[cards.first]:cards.first);
				return;
			}
		}
		if (screen==Screen::load) { load_event(e); return; }
		if (e.type==SDL_MOUSEWHEEL) cards.select(cards.first-e.wheel.y+e.wheel.x,count);
		if (e.type==SDL_KEYDOWN && e.key.keysym.sym==SDLK_LEFT) cards.select(cards.first-1,count);
		if (e.type==SDL_KEYDOWN && e.key.keysym.sym==SDLK_RIGHT) cards.select(cards.first+1,count);
		if (e.type==SDL_MOUSEBUTTONDOWN && mouse_y>=card_top && mouse_y<=card_bottom) {
			if (mission_arrow(false) || mission_arrow(true)) cue(click_sound);
			if (mission_arrow(false)) cards.select(cards.first-1,count);
			else if (mission_arrow(true)) cards.select(cards.first+1,count);
			else if(mouse_x>=mission_margin && mouse_x<screen_w-mission_margin) for (int j=0;j<count;++j) {
				const int dx=mouse_x-mission_card_x(j);
				if (dx>=0 && dx<mission_stride()-10) { cue(click_sound); cards.select(j,count); break; }
			}
		}
	}
	// Only repeated campaign scenes have a Mac-specific replacement.
	std::map<std::string,std::vector<uint32_t>> card_art;
	const std::vector<uint32_t>& mission_art(unsigned id) {
		std::string key=port3ds::campaign::missions[id].key;
		if (key.compare(0,9,"expzerg04")==0) key="expzerg04";
		auto entry=card_art.emplace(key,std::vector<uint32_t>{});
		auto& pixels=entry.first->second;
		if (entry.second) {
			char* base=SDL_GetBasePath();
			std::ifstream f(std::string(base?base:"")+"menu-art/"+key+".bgra",std::ios::binary);
			SDL_free(base);
			if (f) {
				pixels.resize(250*150);
				if (!f.read(reinterpret_cast<char*>(pixels.data()),pixels.size()*sizeof(uint32_t))) pixels.clear();
			}
		}
		return pixels;
	}
	// Each prepared campaign shot is a single tiled 256x128 RGBA5551
	// texture. Restore the original 400:240 composition in the carousel.
	std::map<unsigned,std::vector<uint16_t>> mission_shots;
	const std::vector<uint16_t>& mission_shot(unsigned id) {
		auto cached=mission_shots.emplace(id,std::vector<uint16_t>{});
		auto& pixels=cached.first->second;
		if (cached.second) {
			std::ifstream f(root+"/campaign/"+port3ds::campaign::missions[id].key+"-shot.bin",std::ios::binary);
			// OB3UI001, one page, one named region, then the pixel data.
			char magic[8],region[60];
			uint32_t dims[4];
			if (f.read(magic,8) && !std::memcmp(magic,"OB3UI001",8) &&
				f.read(reinterpret_cast<char*>(dims),sizeof dims) &&
				dims[0]==256 && dims[1]==128 && dims[2]==1 && dims[3]==1 &&
				f.read(region,sizeof region) && !std::strncmp(region,"shot",sizeof region)) {
				pixels.resize(256*128);
				if (!f.read(reinterpret_cast<char*>(pixels.data()),pixels.size()*2)) pixels.clear();
			}
		}
		return pixels;
	}
	static constexpr int mission_arrow_x=72, mission_margin=94;
	int mission_stride() const { return (screen_w-2*mission_margin+10)/(extra_width()?3:2); }
	bool mission_arrow(bool right) const {
		return std::abs(mouse_x-(right?screen_w-mission_arrow_x:mission_arrow_x))<=18 &&
			std::abs(mouse_y-(card_top+card_bottom)/2)<=25;
	}
	static constexpr int card_top=88, card_bottom=286;
	int mission_card_x(int j) const { return mission_margin+int((j-cards.position)*mission_stride()); }
	void draw_missions(uint32_t* out) {
		draw_menu_art(out,"missions");
		Canvas cv{out,screen_w,screen_h};
		const auto light=0xffb8d1f8u, lime=0xff91ce69u;
		plain_center(cv,title_race,race_label(episode_race(episode))+" – "+lang::tr(std::string("Episode ")+roman(episode)).c_str(),screen_w/2,28,light);
		const int count=card_count(), at=cards.first, w=mission_stride()-10;
		// Draw into a strip so the frame and arrows stay intact while scrolling.
		constexpr int strip_h=card_bottom-card_top+6;
		auto start=out+(card_top-3)*screen_w;
		std::vector<uint32_t> strip(start,start+screen_w*strip_h);
		Canvas row{strip.data(),screen_w,strip_h};
		for (int j=0;j<count;++j) {
			const int x=mission_card_x(j);
			if (x+w<mission_margin || x>=screen_w-mission_margin) continue;
			const auto id=episode_missions[j];
			const auto& art=mission_art(id);
			const auto* shot=art.empty()?&mission_shot(id):nullptr;
			const int h=strip_h-38;
			const int crop=port3ds::campaign::missions[id].scenario==port3ds::campaign::tutorial_scenario?0:(250-(w-6)*150/h)/2;
			if (j==at) row.fill_rect(std::max(0,x+2),h+6,std::min(screen_w,x+w-2),strip_h-4,0xff270807u);
			if (shot && shot->empty()) atlas(row,orbit::planet(id),x+3,6,w-6,h);
			else for (int y=0;y<h;++y) for (int u=0;u<w-6;++u) {
				const int dx=x+3+u;
				if (dx>=mission_margin && dx<screen_w-mission_margin)
					strip[(6+y)*screen_w+dx]=shot
						? atlas_pixel(shot->data(),(256-(w-6)*128/h)/2+u*128/h,y*128/h,256)
						: art[(y*150/h)*250+crop+u*150/h];
			}
			const bool over=mouse_x>=x && mouse_x<x+w && mouse_y>=card_top && mouse_y<=card_bottom;
			plain_center(row,classic,orbit::number(id),x+w/2,(h+strip_h-classic.height())/2,j==at?lime:light);
			card_edge(row,x,3,x+w,strip_h-3,j==at,over);
		}
		for (int y=0;y<strip_h;++y)
			std::copy_n(strip.data()+y*screen_w+mission_margin,screen_w-2*mission_margin,start+y*screen_w+mission_margin);
		if (at) arrow(cv,false,(card_top+card_bottom)/2,1,mission_arrow(false));
		if (at+1<count) arrow(cv,true,(card_top+card_bottom)/2,1,mission_arrow(true));
		if (count) {
			const auto id=episode_missions[at];
			const auto& m=port3ds::campaign::missions[id];
			plain_text(cv,title_race,m.title,63,302,lime);
			std::string details=m.scenario==port3ds::campaign::tutorial_scenario
				? "Learn how to gather resources, build a base and train units. As you complete missions, more will unlock here."
				: orbit::synopsis(id);
			details=lang::tr(details);
			std::istringstream words(details);
			std::string line,word;
			int y=326;
			while (words>>word) {
				const int available=screen_w-(y>=343?194:130);
				if (field_font.width(line+" "+word)>available) {
					if(y>=343) { line=fit_text(field_font,line+" "+word,available); break; }
					plain_text(cv,field_font,line,63,y,light);
					line.clear(); y+=17;
				}
				if (!line.empty()) line+=" ";
				line+=word;
			}
			plain_text(cv,field_font,line,63,y,light);
		}
		finish_dialog(out);
		draw_picker_buttons(cv);
	}
	void draw_picker_buttons(Canvas& cv) {
		for (bool right : {false,true}) {
			const auto b=picker_button(right);
			if (!right && !card_count()) plain_center(cv,classic,b.label,(b.x0+b.x1)/2,(b.y0+b.y1-classic.height())/2,0xff59604eu);
			else draw_classic_label(cv,b,over_button(b));
		}
	}

	void card_edge(Canvas& cv,int x,int y,int r,int b,bool active,bool hot) {
		cv.polyline(chamfer_rect(x,y,r,b,3),active?0xffff160bu:hot?0xffc51008u:0xff720806u,1,1,true);
	}
#include "load_panels.h"
#include "results.h"
	static uint32_t pixel555(unsigned c) {
		return rgb(c>>11<<3,(c>>6&31)<<3,(c>>1&31)<<3);
	}
	Font speech_font{12,"AvenirNext-Regular",false,.2f};
	void brief_text(uint32_t* out, const std::string& msg, int x, int y, int width, int rows, bool speech) {
		if(speech){
			Canvas cv{out,screen_w,screen_h};
			unsigned duration=brief.page<brief.ms.size()?brief.ms[brief.page]:0;
			pc::crawl(cv,speech_font,msg,x+inset(),y,width,rows,18,elapsed_ms-brief.page_start,duration?duration:6000);
			return;
		}
		const auto& font=assets.font10;
		std::istringstream input(msg);
		std::vector<std::string> lines;
		std::string paragraph;
		while (std::getline(input,paragraph)) {
			std::istringstream words(paragraph);
			std::string word, line;
			while (words>>word) {
				if (!line.empty() && font.width(line+" "+word)>width) {
					lines.push_back(line);
					line.clear();
				}
				if (!line.empty()) line+=" ";
				line+=word;
			}
			if (!line.empty()) lines.push_back(line);
		}
		int last=std::max(0,int(lines.size())-rows);
		int first=int((elapsed_ms/2500)%(last+1));
		for (int i=first;i<int(lines.size()) && i<first+rows;++i)
			text(out,font,lines[i],x+inset(),y+(i-first)*(speech?18:14),0xffb8c2f8u);
	}
	void draw_briefing(uint32_t* out) {
		const auto& m=port3ds::campaign::missions[current_mission];
		const std::string race(1,"ztp"[m.race]);
		const std::string bin="rez\\glurdy"+race+".bin";
		const std::string bg="glue\\palr"+race+"\\backgnd.pcx";
		draw_background(out,bg.c_str(),1,false,true);
		Canvas canvas{out,screen_w,screen_h};
		auto animate=[&](std::string key, int left,int top,int width,int height,float opacity,bool still=false,uint32_t since=0) {
			auto* a=brief.clips.find(key);
			if (!a || !brief.clips.decode(*a,still?0:int(uint64_t(elapsed_ms-(since?since:brief.start))*a->fps/1000))) return false;
			for (int y=0;y<height;++y) for (int x=0;x<width;++x) {
				const auto color=a->px[(y*a->h/height)*a->w+x*a->w/width];
				if (color) canvas.blend(left+x,top+y,color,opacity);
			}
			return true;
		};
		// The planet and the crystal belong to Start: they move only under the
		// highlight. The rest of the room is never still.
		const bool lit=!items.empty() && (keyboard_focus?selected:hover)==0;
		if(lit!=brief.lit){brief.lit=lit;brief.lit_since=std::max(1u,elapsed_ms);}
		for (const auto& layer:brief.motions) {
			const bool start=layer.widget==13, hot=start && lit;
			if(start && !hot && ((layer.flags&8) || !(layer.flags&4))) continue;
			animate(hot && layer.hover!="-"?layer.hover:layer.key,inset()+int(layer.x*2),int(layer.y*2),
				int(layer.w*2),int(layer.h*2),(layer.flags&2) && !lit?.65f:1.f,start && !hot,hot?brief.lit_since:0);
		}
		// New surrounds share the original portrait apertures and movie coordinates.
		const bool terran=race=="t", protoss=race=="p";
		const uint32_t accent=terran?0xffff2115u:protoss?0xffffed62u:0xfff076ffu;
		const uint32_t heading=terran?0xffecefffu:protoss?0xffffda84u:0xffffb48au;
		overlay_art(out,menu_scene("brief-"+race));
		if (brief.page<brief.cast.size()) {
			const auto& slots=brief.cast[brief.page];
			for (int i=0;i<4;++i) {
				auto* c=control(bin.c_str(),15+i);
				if (!c || slots[i]>=110) continue;
				const bool speaking=slots[4]==unsigned(i);
				const auto& px=portrait_pixels(slots[i]);
				const int x0=inset()+c->x0, y0=c->y0;
				if (x0<0 || x0+128>screen_w || y0<0 || y0+118>screen_h) continue;
				const bool animated=brief.faces.draw(canvas,slots[i],speaking,elapsed_ms-brief.page_start,x0+7,y0+7,114,104) || animate("p"+std::to_string(slots[i])+(speaking?"_talk":"_idle"),x0+7,y0+7,114,104,1);
				if (!animated && !px.empty()) for (int y=4;y<108;++y) for (int x=3;x<117;++x) {
					auto p=px[y/2*60+x/2];
					if (p&1) out[(y0+3+y)*screen_w+x0+4+x]=pixel555(p);
				}
				for (int y=7;y<111;y+=2) canvas.fill_rect(x0+7,y0+y,x0+121,y0+y+1,0xff000000u,.28f);
				if(speaking) canvas.polyline(chamfer_rect(x0+5,y0+5,x0+123,y0+113,4),accent,2,1,true);
			}
			brief_text(out,brief.pages[brief.page],196,181,258,6,true);
		}
		text(out,title_episode,"Objectives",inset()+47,306,heading);
		brief_text(out,lang::say(brief.objectives.empty()?engine->campaign_objectives():brief.objectives),47,336,222,9,false);
		for(int i=0;i<int(items.size());++i) {
			auto label=items[i];
			label.y0=i==0?(terran?322:protoss?353:358)-classic.height()/2:408;
			label.y1=label.y0+classic.height();
			if(i==0) {
				const int x=(label.x0+label.x1)/2;
				for(int dy=-1;dy<=1;++dy) for(int dx=-1;dx<=1;++dx)
					if(dx || dy) plain_center(canvas,classic,label.label,x+dx,label.y0+dy,0xff000000u);
			}
			draw_classic_label(canvas,label,(keyboard_focus?selected:hover)==i);
		}
		// Fade the complete composition, including the animated layers.
		if (inset()>0) {
			constexpr int fade=12;
			for (int y=0;y<screen_h;++y) {
				auto* line=out+y*screen_w;
				std::fill(line,line+inset(),0xff000000u);
				std::fill(line+inset()+classic_w,line+screen_w,0xff000000u);
			}
			for (int d=0;d<fade;++d) {
				const float t=float(d)/fade;
				const float opacity=t*t*(3-2*t);
				const int left=inset()+d, right=inset()+classic_w-1-d;
				shade_rect(out,left,0,left+1,screen_h,opacity);
				shade_rect(out,right,0,right+1,screen_h,opacity);
			}
		}
	}
	void render(uint32_t* out) {
		lang::current()=language;
		sharp().begin(out,screen_w,screen_h);
		update_overlay(overlay_step);
		const uint32_t gold = 0xffe8c860u;
		switch (screen) {
		case Screen::alliances: // overlay only
		case Screen::game:
			game->render(out,!game->alliances_open);
			if(game->alliances_open)draw_alliance_menu();
			draw_overlays(out);
			if(game->alliances_open)draw_cursor(out);
			return;
		case Screen::title:
			// Fallback for installations missing the HD startup texture.
			draw_background(out, "glue\\title\\title.pcx", std::min(1.f, elapsed_ms / 600.f), false, true);
			for (int y=0;y<screen_h && inset();++y) {
				std::fill_n(out+y*screen_w,inset(),0xff000000u);
				std::fill_n(out+y*screen_w+inset()+classic_w,inset(),0xff000000u);
			}
			return;
		case Screen::loading:
			draw_background(out, "glue\\palmm\\backgnd.pcx", 0.35f,true);
			overlay_art(out,menu_scene("game-loading"));
			draw_overlays(out);
			overlay_art(out,load_art.rim);
			text_center(out, assets.font16, "Loading...", screen_w/2, 230, gold);
			return;
		case Screen::missions: draw_missions(out); break;
		case Screen::load: case Screen::options: case Screen::replays: {
			// Animate the menu on its own layer so the paused battlefield stays still.
			auto* background=out;
			if(game) {
				game->render(background,false);
				shade_rect(background,0,0,screen_w,screen_h,0.35f);
				dialog_pixels.resize(screen_w*screen_h);
				out=dialog_pixels.data();
			}
			if(screen==Screen::load) draw_picker(out);
			else if(screen==Screen::options) draw_options(out);
			else draw_replays(out);
			if(game) overlay_art(background,dialog_pixels);
			out=background;
			break;
		}
		case Screen::pause: case Screen::save: case Screen::end_mission: case Screen::confirm: case Screen::objectives:
			if (game) {
				game->render(out, false);
				shade_rect(out, 0, 0, screen_w, screen_h, 0.35f);
			} else draw_background(out,"glue\\PalCs\\backgnd.pcx");
			draw_game_dialog();
			break;
		case Screen::location: draw_location(out); return;
		case Screen::story: draw_story(out); return;
		case Screen::briefing: draw_briefing(out); break;
		case Screen::skirmish:
			draw_create_game(out);
			break;
		case Screen::main:
			draw_title(out);
			break;
		case Screen::result:
			draw_results(out);
			break;
		}
		draw_overlays(out);
		if(!game && screen!=Screen::briefing && screen!=Screen::load && screen!=Screen::result) overlay_art(out,load_art.rim);
		draw_cursor(out);
	}
};

}
