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
	unsigned race = 1, mission = 0;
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
	enum class Screen { title, main, missions, skirmish, load, replays, options, loading, briefing, game, pause, save, objectives, end_mission, result, story, location };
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
	int language = 0; // 0 English, 1 Lithuanian (only the title menu is translated so far)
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
		uint32_t start=0;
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
		brief.clips.load_3ds(stem+"-animations.bin");
		std::ifstream motion(stem+".motion");
		Briefing::Motion m;
		while (motion>>m.key>>m.hover>>m.x>>m.y>>m.w>>m.h>>m.flags>>m.widget)
			brief.motions.push_back(m);
		std::ifstream f(stem + ".brief", std::ios::binary);
		std::string page; char c;
		while (f.get(c)) { if (c == '\f') { brief.pages.push_back(page); page.clear(); } else if (c != '\r') page += c; }
		if (!page.empty()) brief.pages.push_back(page);
		std::ifstream cast(stem+".brief-cast");
		std::ifstream a(stem + ".brief-audio"), info(stem + ".brief-info");
		for (size_t i = 0; i < brief.pages.size(); ++i) {
			unsigned v = 0, type = 0, portrait = 110, ms = 0;
			if (!(a >> v)) v = 0;
			if (!(info >> type >> portrait >> ms)) { portrait = 110; ms = 0; }
			brief.voices.push_back(v >= 1200 && v < 2300 ? v : 0);
			brief.portraits.push_back(portrait);
			brief.ms.push_back(ms);
			std::array<unsigned,5> slots;
			if (!(cast>>slots[0]>>slots[1]>>slots[2]>>slots[3]>>slots[4])) slots={{portrait,110,110,110,0}};
			brief.cast.push_back(slots);
		}
		if (!brief.pages.empty() && brief.pages[0].find("- ") != std::string::npos && !brief.voices[0]) {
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
	bool editing_name = false;
	void load_settings() {
		std::ifstream f(user_dir + "settings.txt");
		std::string k; int v;
		while (f >> k) {
			if (k == "name") { std::getline(f >> std::ws, username); continue; }
			if (!(f >> v)) break;
			if (k=="keys") key_scroll=std::max(0,std::min(6,v));
			if (k=="mouse") mouse_scroll=std::max(0,std::min(6,v));
			if (k == "wide") screen_w = v ? wide_w : classic_w;
			if (k == "speed") speed_index = std::max(0, std::min(6, v));
			else if (k == "music") music_level = std::max(0, std::min(10, v));
			else if (k == "sound") sound_level = std::max(0, std::min(10, v));
			else if (k == "scale") scale_mode = std::max(0, std::min(2, v));
			else if (k == "lang") language = std::max(0, std::min(1, v));
		}
		apply_volume();
	}
	void save_settings() {
		std::ofstream f(user_dir + "settings.txt");
		f << "keys " << key_scroll << "\nmouse " << mouse_scroll << "\nspeed " << speed_index << "\nmusic " << music_level << "\nsound " << sound_level << "\nscale " << scale_mode << "\nlang " << language << "\nwide " << (screen_w == wide_w) << "\nname " << username << "\n";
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
		if (s==Screen::main || s==Screen::missions || s==Screen::load || (s==Screen::options && screen!=s) || s==Screen::skirmish) entry=0;
		screen = s; title = std::move(t); items = std::move(list); back_to = back;
		selected = 0; scroll = 0; hover = -1; message.clear();
		while (selected < int(items.size()) && !items[selected].enabled) ++selected;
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
	enum TitleItem { t_load = 6, t_custom = 7, t_options = 8, t_exit = 9, t_multi = 10, t_next = 11, t_prev = 12, t_count = 13 };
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
		list[t_custom].label = tr("Play Custom", "Pasirinktinis žaidimas");
		list[t_options].label = tr("Options", "Nustatymai");
		list[t_exit].label = "X";
		list[t_multi] = {tr("Multiplayer", "Keli žaidėjai"), false};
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
	static constexpr int submenu_drop=8;
	int jaw_drop() const { return screen==Screen::main?0:submenu_drop; }
	bool picker() const { return screen==Screen::missions || screen==Screen::load; }
	int panel_shift() const {
		const float remaining = 1 - entry;
		return int((440 + inset()) * remaining * remaining * remaining);
	}
	static constexpr int pedestal_y = 259;
	// The right jaw has two fixed sockets in the campaign panel.
	MenuItem jaw_button(std::string label, bool right, int shift=0, int drop=submenu_drop) const {
		MenuItem b{std::move(label)};
		b.x0=inset()+shift+(right?466:218);
		b.x1=b.x0+(right?162:216);
		b.y0=398+drop; b.y1=b.y0+30;
		return b;
	}
	bool over_button(const MenuItem& b) const {
		return mouse_x>=b.x0 && mouse_x<=b.x1 && mouse_y>=b.y0 && mouse_y<=b.y1;
	}
	void layout_main() {
		if (screen != Screen::main || items.size() < t_count) return;
		for (unsigned e = 0; e < 6; ++e) {
			const int x = int(figure_x(e)), py = pedestal_y;
			auto& it = items[e];
			it.x0 = x - 96; it.x1 = x + 96; it.y0 = py - 203; it.y1 = py + 65;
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
		place_button(t_load, 239+inset()-shift, 362, 194);
		items[t_custom]=jaw_button(items[t_custom].label,false,shift,0);
		place_button(t_multi, 236+inset()-shift, 437, 197);
		items[t_options]=jaw_button(items[t_options].label,true,shift,0);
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
		} else if (k == SDLK_UP) {
			if (s == t_custom) s = t_load;
			else if (s >= 6) s = page*3 + (s == t_options ? 2 : 0);
		} else if (k == SDLK_TAB) {
			s = s < 6 ? int(t_load) : s < t_options ? s + 1 : page * 3;
		} else if (k == SDLK_RETURN || k == SDLK_KP_ENTER || k == SDLK_SPACE) { activate(s); return; }
		else if (k == SDLK_PAGEDOWN) { activate(t_next); return; }
		else if (k == SDLK_PAGEUP) { activate(t_prev); return; }
		else return;
		selected = s;
		if (s < 6 && s / 3 != page) page = s / 3;
		hover = -1;
		layout_main();
	}
	void activate_title(int index) {
		if (index < 6) { show_missions(unsigned(index)); return; }
		switch (index) {
		case t_load: show_slots(false); break;
		case t_custom: show_skirmish(); break;
		case t_exit: quit = true; break;
		case t_options: show_options(Screen::main); break;
		case t_next: case t_prev:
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
	// Replays: every save and the recording of the last game hold the whole
	// match from its start, so any of them can be watched.
	std::vector<std::string> replay_paths;
	void show_replays(Screen parent = Screen::main) {
		std::vector<MenuItem> list;
		replay_paths.clear();
		const std::string last = user_dir + "session.ob3";
		port3ds::SaveInfo info{}; char err[128] = {};
		if (port3ds::Engine::inspect_save_header(last.c_str(), info, err, sizeof err)) { list.push_back({"Last game"}); replay_paths.push_back(last); }
		for (unsigned i = 0; i < 8; ++i) {
			const auto d = describe_save(i);
			if (d.empty()) continue;
			list.push_back({"Slot " + std::to_string(i + 1) + ": " + d}); replay_paths.push_back(slot_path(i));
		}
		if (list.empty()) list.push_back({"No replays yet", false});
		list.push_back({"Cancel"});
		open(Screen::replays, "Load Replay", list, parent);
	}
	void show_missions(unsigned e) {
		episode = e;
		episode_missions.clear();
		cards = {};
		std::vector<MenuItem> list;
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
			const bool open_mission = previous_done || done || std::getenv("OPENBW_ALL_MISSIONS");
			previous_done = done;
			if (!open_mission) continue;
			episode_missions.push_back(i);
			std::string label = port3ds::campaign::missions[i].title;
			list.push_back({label, open_mission, done ? "Completed" : ""});
		}
		list.push_back({"Back"});
		open(Screen::missions, episode_name(e), list, Screen::main);
	}
	std::string slot_path(unsigned slot) const { return user_dir + "saves/slot" + std::to_string(slot + 1) + ".ob3"; }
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
	std::array<port3ds::SaveInfo, 8> save_info{};
	void show_slots(bool saving) {
		cards = {};
		occupied.clear(); thumbnails.assign(8,{});
		grab_offset=-1;
		std::vector<MenuItem> list;
		for (unsigned i = 0; i < 8; ++i) {
			const auto d = describe_save(i, &save_info[i]);
			if (!saving && !d.empty()) {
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
		list.push_back({"Cancel"});
		open(saving ? Screen::save : Screen::load, saving ? "Save Game" : "Load Game", list, saving ? Screen::pause : (game ? Screen::pause : Screen::main));
	}
	static const char* scale_name(int m) { return m == 0 ? "Smooth" : m == 1 ? "Sharp pixels" : "Sharp, whole multiples"; }
	static const char* speed_name(int s) {
		static const char* n[] = {"Slowest", "Slower", "Slow", "Normal", "Fast", "Faster", "Fastest"};
		return n[std::max(0, std::min(6, s))];
	}
	struct Preferences {
		int speed,keys,mouse,music,sound,lang,scale;
		bool wide,full;
		std::string name;
	} original;
	bool fullscreen_now() { return window() && (SDL_GetWindowFlags(window())&SDL_WINDOW_FULLSCREEN); }
	int option_tab=0, slider_drag=-1;
	int key_scroll=3, mouse_scroll=3;
	void show_options(Screen back) {
		if (screen!=Screen::options) original={speed_index,key_scroll,mouse_scroll,music_level,sound_level,language,scale_mode,screen_w==wide_w,fullscreen_now(),username};
		const int keep=screen==Screen::options?selected:0;
		if (screen!=Screen::options && screen!=Screen::replays) option_tab=0;
		slider_drag=-1;
		std::vector<MenuItem> list;
		auto add=[&](std::string label,std::string value,int x,int y,int width,int height) {
			list.push_back({label,true,value,x+inset(),y,x+inset()+width,y+height});
		};
		int y=100;
		auto field=[&](std::string label,std::string value="") {
			add(label,value,196,y,382,option_tab<2?74:36);
			y+=option_tab<2?90:54;
		};
		if (option_tab==0) {
			field("Game Speed"); field("Key Scroll Speed"); field("Mouse Scroll Speed");
		} else if (option_tab==1) {
			field("Music"); field("Sound Effects");
		} else if (option_tab==2) {
			field("Fullscreen"); field("Widescreen","16:9"); field("Scaling",scale_name(scale_mode));
		} else {
			field("Language",language?"Lietuvių":"English");
			field("Username",username);
		}
		list.push_back(left_button("Set default"));
		list.push_back(jaw_button("OK",false));
		list.push_back(jaw_button("Cancel",true));
		int t=0;
		for (auto label:{"Speed","Sound","Video","Profile"}) {
			add(label,"",32,100+t*44,132,38);
			++t;
		}
		open(Screen::options,"Options",list,back);
		selected=keep<int(items.size())-7?keep:0;
	}
	void set_wide(bool wide) {
		int old=screen_w;
		screen_w=wide?wide_w:classic_w;
		if (old==screen_w) return;
		campaign_border.clear();
		if (game) game->resize(old);
	}
	int& slider(int i) {
		if (option_tab==1) return i==0?music_level:sound_level;
		return i==0?speed_index:i==1?key_scroll:mouse_scroll;
	}
	bool is_slider(int i) const { return i>=0 && option_tab<2 && i<int(items.size())-7; }
	int slider_max() const { return option_tab==0?6:10; }
	void options_action(int index) {
		const int tabs=int(items.size())-4;
		const auto& label=items[index].label;
		slider_drag=-1;
		if (index>=tabs) {
			option_tab=index-tabs;
			selected=0;
		} else if (is_slider(index)) slider(index)=(slider(index)+1)%(slider_max()+1);
		else if (label=="Fullscreen") toggle_fullscreen();
		else if (label=="Scaling") scale_mode=(scale_mode+1)%3;
		else if (label=="Language") language=1-language;
		else if (label=="Widescreen") set_wide(screen_w!=wide_w);
		else if (label=="Username") {
			editing_name=true;
			draft.clear();
			SDL_StartTextInput();
			return;
		} else if (label=="Cancel") {
			speed_index=original.speed; key_scroll=original.keys; mouse_scroll=original.mouse;
			music_level=original.music; sound_level=original.sound; language=original.lang;
			scale_mode=original.scale; username=original.name; set_wide(original.wide);
			if (fullscreen_now()!=original.full) toggle_fullscreen();
			apply_volume(); back(); return;
		}
		else if (label=="Set default") {
			speed_index=6; key_scroll=mouse_scroll=3;
			music_level=6; sound_level=8; language=0; scale_mode=1;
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
			int dir=e.key.keysym.sym==SDLK_RIGHT?1:-1;
			if (is_slider(selected)) {
				slider(selected)=std::max(0,std::min(slider_max(),slider(selected)+dir));
				apply_volume(); save_settings();
			} else options_action(int(items.size())-4+(option_tab+dir+4)%4);
			return true;
		}
		if (e.type==SDL_MOUSEBUTTONDOWN && e.button.button==SDL_BUTTON_LEFT) {
			int i=hit_item(mouse_x,mouse_y);
			if (!is_slider(i)) return false;
			selected=slider_drag=i;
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
		for (int i=0; i<int(items.size()); ++i) {
			auto& b = items[i];
			b.x0=screen_w/2-112; b.x1=screen_w/2+112;
			b.y0=i ? 132+(i-1)*34 : 348; b.y1=b.y0+28;
		}
	}
	void show_end_mission() {
		const bool campaign = current_mission < port3ds::campaign::count;
		open(Screen::end_mission, "End Mission", {{"Restart Mission", current.kind != LaunchRequest::load}, {campaign ? "Quit Mission" : "Surrender"}, {"Exit Program"}, {"Previous Menu"}}, Screen::pause);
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
		if (story.find("CAMPAIGN:")==std::string::npos)
			story=orbit::number(current_mission)+"   /   "+m.title+"\n\n"+story;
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
		for (std::string line;std::getline(loc,line);) location_lines.push_back(line);
		if (location_lines.empty()) location_lines.push_back(m.title);
		location_image=location_background(m.key);
		screen=Screen::location;
		story_duration=std::max(9000u, unsigned(story.size())*65u);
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
	void draw_story(uint32_t* out) {
		Canvas cv{out,screen_w,screen_h};
		cv.clear(0xff000000u);
		const int spacing=std::min(23,400/int(story_lines.size()));
		int y=(screen_h-spacing*int(story_lines.size()))/2;
		for (const auto& line:story_lines) {
			if (!line.empty()) plain_text(cv,story_font,line,60,y,0xffa4de64u);
			y+=spacing;
		}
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
		const std::string session = user_dir + "session.ob3";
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
			setup.game_type = r.game_type;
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
			const std::string map = r.map.empty() || r.map[0] == '/' ? r.map : root + "/maps/" + r.map;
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
		if (r.kind != LaunchRequest::load && r.kind != LaunchRequest::replay) engine->start_recording(session.c_str());
		current = r;
		game.reset(new GameScreen(assets, *engine));
		game->play_named = [this](const std::string& n) { audio.play_named(n); };
		game->watching = r.kind == LaunchRequest::replay;
		replay_paused = false;
		game->attach();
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
	void save_slot(unsigned slot) {
		port3ds::SaveView v{};
		v.camera_x = float(game->cam_x); v.camera_y = float(game->cam_y);
		const auto stamp=uint64_t(std::time(nullptr));
		const bool ok = engine->save_game(slot_path(slot).c_str(), v, stamp);
		if(ok && !write_preview(slot,stamp)) { screen=Screen::game; game->say("Game saved without map preview."); return; }
		screen = Screen::game;
		game->say(ok ? "Game saved." : std::string("Save failed: ") + engine->error());
	}

	// ---- Input --------------------------------------------------------------
	SDL_Window* window() const { return SDL_GetMouseFocus() ? SDL_GetMouseFocus() : SDL_GetKeyboardFocus(); }
	void activate(int index) {
		if (screen==Screen::location) { reveal_story(); return; }
		if (screen==Screen::story) { begin_briefing(); return; }
		if (index < 0 || index >= int(items.size()) || !items[index].enabled) return;
		if (departing>=0) return;
		if ((screen==Screen::options && (items[index].label=="OK" || items[index].label=="Cancel")) || (screen==Screen::skirmish && index<2) || picker() || (screen==Screen::main && index!=t_exit && index!=t_next && index!=t_prev)) {
			departing=index;
			return;
		}
		activate_now(index);
	}
	void activate_now(int index) {
		selected = index;
		const std::string label = items[index].label;
		switch (screen) {
		case Screen::main: activate_title(index); break;
		case Screen::missions:
			if (index >= int(episode_missions.size())) { show_main(); break; }
			{ LaunchRequest r; r.kind = LaunchRequest::campaign; r.mission = episode_missions[index]; launch(r); }
			break;
		case Screen::skirmish: custom_action(index); break;
		case Screen::load:
			if (index >= 8) { if (game) show_pause(); else show_main(); break; }
			{ LaunchRequest r; r.kind = LaunchRequest::load; r.map = slot_path(unsigned(index)); launch(r); }
			break;
		case Screen::replays:
			if (index >= int(replay_paths.size())) { back(); break; }
			{ LaunchRequest r; r.kind = LaunchRequest::replay; r.map = replay_paths[size_t(index)]; launch(r); }
			break;
		case Screen::save:
			if (index >= 8) show_pause(); else save_slot(unsigned(index));
			break;
		case Screen::options: options_action(index); break;
		case Screen::pause:
			if (index == 0) screen = Screen::game;
			else if (index == 1) show_slots(true);
			else if (index == 2) show_slots(false);
			else if (index == 3) show_options(Screen::pause);
			else if (index == 4) { screen = Screen::objectives; title = "Mission Objectives"; items = {{"OK"}}; selected = 0; }
			else show_end_mission();
			break;
		case Screen::end_mission:
			if (index == 0) launch(current);
			else if (index == 1) { if (items[1].label == "Surrender" && engine->surrender()) screen = Screen::game; else leave_game(); }
			else if (index == 2) quit = true;
			else show_pause();
			break;
		case Screen::objectives: show_pause(); break;
		case Screen::briefing:
			if (index == 0) { audio.stop_effects(); race_music(game->race); screen = Screen::game; }
			else leave_game();
			break;
		case Screen::result:
			if (label == "Continue" && next_mission < port3ds::campaign::count) { LaunchRequest r; r.kind = LaunchRequest::campaign; r.mission = next_mission; launch(r); }
			else if (label == "Replay Mission") launch(current);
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
		case Screen::replays: if (back_to == Screen::options) show_options(Screen::main); else show_main(); break;
		case Screen::save: show_pause(); break;
		case Screen::options: save_settings(); if (back_to == Screen::pause) show_pause(); else show_main(); break;
		case Screen::pause: screen = Screen::game; break;
		case Screen::end_mission: case Screen::objectives: show_pause(); break;
		default: break;
		}
	}
	// Menu layout: a centred column (the in-game menu is a smaller dialog).
	int item_y(int i) const { return menu_top() + (i - scroll) * row_h(); }
	int row_h() const { return 26; }
	int menu_top() const { return screen == Screen::main ? 210 : 120; }
	int visible_rows() const { return screen == Screen::main ? 8 : 12; }
	int hit_item(int x, int y) const {
		if (screen == Screen::main) {
			const int arrow = page ? t_prev : t_next;
			const auto& b = items[arrow];
			if (x >= b.x0 && x <= b.x1 && y >= b.y0 && y <= b.y1) return arrow;
		}
		for (int i = 0; i < int(items.size()); ++i) {
			const auto& it = items[size_t(i)];
			int offset=screen==Screen::options ? -option_shift(it) : 0;
			if (it.x0 >= 0 && x+offset >= it.x0 && x+offset <= it.x1 && y >= it.y0 && y <= it.y1) return i;
		}
		for (const auto& it : items) if (it.x0 >= 0) return -1;
		if (screen == Screen::briefing || screen == Screen::result || screen == Screen::objectives) {
			for (int i = 0; i < int(items.size()); ++i) { const int bx = 200 + inset() + i * 130; if (x >= bx && x < bx + 110 && y >= 420 && y < 446) return i; }
			return -1;
		}
		for (int i = scroll; i < int(items.size()) && i < scroll + visible_rows(); ++i) {
			const int top = item_y(i) - 3;
			if (y >= top && y < top + row_h() && x > 96 && x < screen_w-96) return i;
		}
		return -1;
	}
	bool in_menu() const { return screen != Screen::game && screen != Screen::loading; }
	void event(const SDL_Event& e, uint64_t now) {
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
		if (e.type == SDL_KEYDOWN && (e.key.keysym.sym == SDLK_RETURN || e.key.keysym.sym == SDLK_KP_ENTER) && (e.key.keysym.mod & (KMOD_ALT | KMOD_GUI))) {
			if (auto* w = SDL_GetKeyboardFocus()) SDL_SetWindowFullscreen(w, (SDL_GetWindowFlags(w) & SDL_WINDOW_FULLSCREEN_DESKTOP) ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
			return;
		}
		if (screen == Screen::game && game && e.type == SDL_KEYDOWN && (e.key.keysym.sym == SDLK_EQUALS || e.key.keysym.sym == SDLK_PLUS || e.key.keysym.sym == SDLK_KP_PLUS || e.key.keysym.sym == SDLK_MINUS || e.key.keysym.sym == SDLK_KP_MINUS)) {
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
			case SDL_MOUSEBUTTONDOWN: game->mouse_down(e.button.button, e.button.x, e.button.y, now, SDL_GetModState() & KMOD_SHIFT); break;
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
				if (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) focused = false;
				if (e.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) focused = true;
				if (e.window.event == SDL_WINDOWEVENT_LEAVE) game->mouse_x = game->mouse_y = 200;
				break;
			}
			return;
		}
		if (screen==Screen::location) {
			if ((e.type==SDL_KEYDOWN && !e.key.repeat) || e.type==SDL_MOUSEBUTTONDOWN) reveal_story();
			return;
		}
		if (screen==Screen::story) {
			if ((e.type==SDL_KEYDOWN && !e.key.repeat) || e.type==SDL_MOUSEBUTTONDOWN) begin_briefing();
			return;
		}
		if (screen == Screen::title) {
			if (e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_KEYDOWN) screen = Screen::main;
			return;
		}
		if (!in_menu()) return;
		if (screen==Screen::options) {
			if(slider_event(e)) return;
			if(e.type==SDL_KEYDOWN && (e.key.keysym.sym==SDLK_ESCAPE || e.key.keysym.sym==SDLK_F10)) {
				activate(int(items.size())-6);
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
		case SDL_MOUSEMOTION: keyboard_focus = false; hover = hit_item(e.motion.x, e.motion.y); break;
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
			switch (e.key.keysym.sym) {
			case SDLK_UP: do { selected = (selected + int(items.size()) - 1) % int(items.size()); } while (!items[selected].enabled); break;
			case SDLK_DOWN: case SDLK_TAB: do { selected = (selected + 1) % int(items.size()); } while (!items[selected].enabled); break;
			case SDLK_LEFT: if (screen==Screen::briefing) selected=1; else if (screen == Screen::result) selected = std::max(0, selected - 1); break;
			case SDLK_RIGHT: if (screen==Screen::briefing) selected=0; else if (screen == Screen::result) selected = std::min(int(items.size()) - 1, selected + 1); break;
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
		if (departing>=0 || editing_name || screen==Screen::location || screen==Screen::story) return;
		if (screen==Screen::main && (code==4 || code==8)) {
			activate(code==4?t_load:t_options);
			return;
		}
		const bool playing = screen == Screen::game && game;
		const bool in_game_menu = game && (screen == Screen::pause || screen == Screen::save || screen == Screen::load || screen == Screen::options || screen == Screen::end_mission || screen == Screen::objectives);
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
		elapsed_ms += headless && screen==Screen::title ? 16u : uint32_t(dt * 1000);
		audio.poll();
		if (screen==Screen::location) {
			location_time+=headless?1.f/60:dt;
			if (location_time>=10.65f) reveal_story();
			return;
		}
		if (screen==Screen::story) {
			if (elapsed_ms-story_start>=story_duration) begin_briefing();
			return;
		}
		if (screen == Screen::loading) { if (++load_frames >= 2) finish_launch(); return; }
		if (screen == Screen::title && elapsed_ms > 4000) screen = Screen::main;
		if (screen==Screen::main || picker() || screen==Screen::options || screen==Screen::skirmish) {
			// Script frames use a fixed clock for repeatable panel positions.
			const float step=headless?1.f/60:dt;
			if (departing>=0) {
				entry=std::max(0.f,entry-step/.25f);
				if (entry==0) {
					const int index=departing;
					departing=-1;
					activate_now(index);
					return;
				}
			} else entry=std::min(1.f,entry+step/.46f);
		}
		if (screen == Screen::main) update_title(dt);
		cards.advance(dt);
		if (screen == Screen::briefing && brief.page < brief.ms.size()) {
			const uint32_t ms = brief.ms[brief.page] ? brief.ms[brief.page] + 900 : 6000;
			if (elapsed_ms - brief.page_start > ms) next_brief_page();
		}
				if (!game || !engine) return;
		game->anim_ms = elapsed_ms;
		if (screen != Screen::game) return;
		const uint8_t* keys = SDL_GetKeyboardState(nullptr);
		game->scroll(dt, keys, focused && !headless,key_scroll,mouse_scroll);
		static const int speed_ms[] = {167, 111, 83, 67, 56, 48, 42};
		tick_debt += dt * 1000.0 / speed_ms[speed_index];
		if (headless) tick_debt = std::max(tick_debt, 1.0);
		int ticks = 0;
		if (replay_paused || (game->watching && engine->replay_finished())) tick_debt = 0;
		while (tick_debt >= 1 && ticks < 8) {
			engine->tick();
			tick_debt -= 1; ++ticks;
		}
		if (tick_debt > 4) tick_debt = 4;
		if (ticks) game->refresh_card_if_needed();
		play_sounds();
		follow_cinematic();
		if (!game->watching) check_result(now);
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
			audio.play(ev.id, pan, vol);
		}
	}
	void check_result(uint64_t) {
		const auto snap = engine->snapshot(false, false);
		if (snap.winner < 0) return;
		if (!result_delay) { result_delay = engine->frame() + 60; return; }
		if (engine->frame() < result_delay) return;
		victory = snap.winner == 0;
		if (!audio.score.empty()) audio.set_music({music_race(game->race).substr(0,1)+(victory?"vict":"defeat")});
		final_snapshot = engine->snapshot(true, false);
		next_mission = ~0u;
		std::vector<MenuItem> list;
		if (victory && current_mission < port3ds::campaign::count) {
			mark_completed(current_mission);
			next_mission = port3ds::campaign::next_after(current_mission, engine->snapshot(false, true).next_scenario);
			if (next_mission < port3ds::campaign::count) list.push_back({"Continue"});
		}
		if (!victory && current_mission < port3ds::campaign::count) list.push_back({"Replay Mission"});
		list.push_back({"Main Menu"});
		open(Screen::result, victory ? "Victory!" : "Defeat", list, Screen::result);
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
	static void frame_rect(uint32_t* out, int x0, int y0, int x1, int y1, uint32_t c) {
		for (int x = x0; x < x1; ++x) { if (x >= 0 && x < screen_w) { if (y0 >= 0 && y0 < screen_h) out[y0 * screen_w + x] = c; if (y1 - 1 >= 0 && y1 - 1 < screen_h) out[(y1 - 1) * screen_w + x] = c; } }
		for (int y = y0; y < y1; ++y) { if (y >= 0 && y < screen_h) { if (x0 >= 0 && x0 < screen_w) out[y * screen_w + x0] = c; if (x1 - 1 >= 0 && x1 - 1 < screen_w) out[y * screen_w + x1 - 1] = c; } }
	}
	void text(uint32_t* out, const Font& f, const std::string& s, int x, int y, uint32_t color) {
		draw_text(out, screen_w, screen_h, f, s, x, y, color);
	}
	void text_center(uint32_t* out, const Font& f, const std::string& s, int cx, int y, uint32_t color) { text(out, f, s, cx - f.width(s) / 2, y, color); }
	void wrapped(uint32_t* out, const std::string& s, int x, int y, int width, uint32_t color) {
		std::string line, word;
		auto flush = [&]() { if (!line.empty()) { text(out, assets.font10, line, x, y, color); y += 14; line.clear(); } };
		for (size_t i = 0; i <= s.size(); ++i) {
			const char c = i < s.size() ? s[i] : ' ';
			if (c == '\n' || c == '\r') { if (!word.empty()) { line += (line.empty() ? "" : " ") + word; word.clear(); } flush(); continue; }
			if (c != ' ') { if (static_cast<unsigned char>(c) >= 0x20) word += c; continue; }
			if (word.empty()) continue;
			const std::string next = line.empty() ? word : line + " " + word;
			if (assets.font10.width(next) > width) { flush(); line = word; } else line = next;
			word.clear();
		}
		flush();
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
	void dialog_box(uint32_t* out, int l, int t, int r, int b, bool blue, bool hot, bool panel=false) {
		// Stepped bevel with a recessed inner keyline.
		for (int y=t; y<=b; ++y) {
			const int cut=std::max(0,(panel?10:4)-std::min(y-t,b-y));
			int n=(b-y)*(panel?18:32)/(b-t);
			uint32_t fill=blue ? 0xff020c24u + n*0x010205u : 0xff020303u;
			if (hot) fill+=blue?0x0b2540u:0x0b1605u;
			std::fill(out+y*screen_w+l+cut,out+y*screen_w+r-cut+1,fill);
			for (int x=l+cut;x<=r-cut;++x) {
				const int light=std::min(x-l-cut,y-t), dark=std::min(r-cut-x,b-y);
				const int d=std::min(light,dark);
				uint32_t c=0;
				if (d==0) c=0xff000008u;
				if (d==1) c=blue?(light<dark?0xff86acf0u:0xff25418eu):(light<dark?0xff83858au:0xff323337u);
				if (d==2) c=blue?0xff284887u:0xff47474bu;
				if (d==4) c=blue?(hot?0xffa3e6ffu:0xff466eb2u):(hot?0xffeb3919u:0xff790e08u);
				if (c) out[y*screen_w+x]=c;
			}
		}
	}
	void options_outline(Canvas& cv) {
		for (int d:{0,3}) {
			float l=inset()+32+d,r=inset()+608-d,t=43+d,b=390-d,j=inset()+164+d,y=94-d;
			cv.polyline({{l,t+4},{l+4,t},{r,t},{r,b-4},{r-4,b},{j,b},{j,y},{l,y}},d?0xff890907u:0xff433538u,d?1:2,1,true);
		}
	}
	MenuItem left_button(std::string label,int shift=0) const {
		auto b=jaw_button(std::move(label),true);
		b.x0=12+inset()-shift; b.x1=b.x0+178;
		return b;
	}
	int option_shift(const MenuItem& b) const {
		if(b.label=="Set default") return -panel_shift();
		return b.label=="OK" || b.label=="Cancel" ? panel_shift() : 0;
	}
	void draw_left_jaw(uint32_t* out) {
		// Keep the outer arm and pivot, then finish the single socket with
		// the straight edge and end cap from the opposite end of the panel.
		int origin=inset()-panel_shift();
		if(origin+190<=0) return;
		const auto& p=background("glue\\campaign\\pBotR.pcx");
		if(!p.valid()) return;
		const auto& bg=background("glue\\PalCs\\backgnd.pcx");
		const auto& palette=bg.valid()?bg.palette:p.palette;
		draw_title_rail(out,origin,false,true);
		for(int x=std::max(0,-origin);x<190;++x) {
			int src=x<100?422-x:189-x;
			if(src>=p.width) continue;
			for(int y=0;y<p.height && 370+jaw_drop()+y<screen_h;++y) {
				auto i=p.at(src,y);
				if(!i) continue;
				auto c=palette[i];
				out[(370+jaw_drop()+y)*screen_w+origin+x]=rgb(c.r,c.g,c.b);
			}
		}
	}
	void draw_options(uint32_t* out) {
		Canvas cv{out,screen_w,screen_h};
		const int left=inset(),cx=screen_w/2;
		const auto light=0xffadbdecU, red=0xff890907u, bright=0xffff160bu;
		auto panel=[&](int x,int y,int r,int b,bool hot=false,bool active=false) {
			cv.fill_poly(chamfer_rect(x,y,r,b,4),active?0xff270807u:0xff000002u,.91f);
			cv.polyline(chamfer_rect(x,y,r,b,4),0xff433538u,2,1,true);
			cv.polyline(chamfer_rect(x+3,y+3,r-3,b-3,2),hot?bright:red,1,1,true);
		};
		options_outline(cv);
		draw_left_jaw(out);
		draw_right_jaw(out,panel_shift());
		plain_text(cv,title_race,"Options",left+53,57,0xffecefffu);
		const int tabs=int(items.size())-4;
		for (int i=0;i<int(items.size());++i) {
			auto& b=items[i];
			const int x=b.x0,y=b.y0,r=b.x1;
			bool hot=hover==i || (hover<0 && selected==i);
			if (i>=tabs-3 && i<tabs) {
				auto moving=b; moving.x0+=option_shift(b); moving.x1+=option_shift(b); draw_classic_label(cv,moving,hot);
			} else if (i>=tabs) {
				bool active=i==tabs+option_tab;
				panel(x,y,r,b.y1,hot,active);
				draw_classic_label(cv,b,hot||active);
			} else if (is_slider(i)) {
				const int level=slider(i), n=slider_max(), cy=y+38;
				auto value=option_tab?std::to_string(level*10)+"%":i==0?std::string(speed_name(level)):"";
				plain_text(cv,title_episode,b.label,x,y,0xffe6edffu);
				plain_text(cv,title_episode,value,r-title_episode.width(value),y,light);
				cv.fill_rect(x,cy-1,r,cy+1,hot?bright:red);
				for (int j=0;j<=n;++j) {
					const int px=x+12+j*(r-x-24)/n, radius=j==level?9:6;
					const int dx=mouse_x-px,dy=mouse_y-cy;
					const auto outline=dx*dx+dy*dy<=(radius+2)*(radius+2)?bright:red;
					for (int v=-radius;v<=radius;++v) for (int u=-radius;u<=radius;++u) {
						int d=u*u+v*v;
						if (d<=radius*radius) cv.blend(px+u,cy+v,d>(radius-2)*(radius-2)?outline:j==level && d<24?0xfffffa52u:0xff171934u,1);
					}
				}
				plain_text(cv,field_font,option_tab?"off":"slow",x,y+52,light);
				plain_text(cv,field_font,option_tab?"max":"fast",r-26,y+52,light);
			} else {
				bool check=b.label=="Fullscreen" || b.label=="Widescreen";
				if (check) {
					bool on=b.label=="Fullscreen"?window() && (SDL_GetWindowFlags(window())&SDL_WINDOW_FULLSCREEN):screen_w==wide_w;
					cv.polyline(chamfer_rect(x,y+9,x+18,y+27,2),hot?bright:red,2,1,true);
					if (on) cv.fill_rect(x+4,y+13,x+14,y+23,0xfffff34cu);
				} else panel(x,y,r,b.y1,hot);
				plain_text(cv,title_episode,b.label,x+(check?30:14),y+7,0xffe6edffu);
				plain_text(cv,title_episode,b.value,r-title_episode.width(b.value)-14,y+7,check?light:0xff9adb57u);
			}
		}
		if (editing_name) {
			shade_rect(out,0,0,screen_w,screen_h,.45f);
			panel(cx-196,136,cx+196,344,true);
			plain_text(cv,title_episode,"Enter new character name:",cx-177,156,light);
			panel(cx-176,208,cx+176,242,true);
			plain_text(cv,title_episode,draft+((elapsed_ms/400)%2?"_":""),cx-162,215,light);
			for (int side:{-1,1}) {
				int x=cx+side*92;
				panel(x-84,290,x+84,326,mouse_y>=290 && mouse_y<=326 && std::abs(mouse_x-x)<=84);
				MenuItem button{side<0?"OK":"Cancel",true,"",x-84,290,x+84,326};
				if(side<0 && draft.find_first_not_of(" ")==std::string::npos) plain_center(cv,classic,"OK",x,298,0xff656565u);
				else draw_classic_label(cv,button,over_button(button));
			}
		}
	}
	void draw_pause(uint32_t* out) {
		const int cx=screen_w/2;
		dialog_box(out,cx-132,96,cx+132,384,true,false,true);
		text_center(out,assets.font16,title,cx,105,0xffffe389u);
		for (int i=0;i<int(items.size());++i) {
			const auto& b=items[i];
			bool hot=b.enabled && (hover>=0?hover:selected)==i;
			dialog_box(out,b.x0,b.y0,b.x1,b.y1,true,hot);
			if(!b.enabled) text_center(out,assets.font16,b.label,cx,b.y0+5,0xff657694u);
			else { Canvas cv{out,screen_w,screen_h}; draw_classic_label(cv,b,hot); }
		}
		text_center(out,assets.font10,username,cx,318,0xff9abaefu);
	}
	void draw_menu_panel(uint32_t* out, const std::string& heading, int x0, int y0, int x1, int y1) {
		Canvas cv{out, screen_w, screen_h};
		const auto shape = chamfer_rect(float(x0), float(y0), float(x1), float(y1), 14);
		cv.fill_poly(shape, t_bg, 0.9f);
		cv.polyline(shape, t_line, 1.4f, 1, true);
		const int tw = title_tab.width(heading) + 48, tx = (x0 + x1) / 2 - tw / 2;
		const float ty = float(y0) + 34;
		cv.fill_poly({{float(tx) + 4, float(y0) + 4}, {float(tx + tw) - 4, float(y0) + 4}, {float(tx + tw), ty}, {float(tx), ty}}, [&](int y) { return mix(t_bg, 0xff0c5a40u, (y - y0 - 4) / 30.f); });
		const std::vector<Pt> bar = {{float(tx) - 2, ty - 3}, {float(tx + tw) + 2, ty - 3}, {float(tx + tw) - 5, ty + 3}, {float(tx) + 5, ty + 3}};
		cv.glow(bar, t_green, 1.f, 7);
		cv.fill_poly(bar, t_green);
		cv.line(float(x0) + 18, ty, float(tx) - 8, ty, t_line, 1);
		cv.line(float(tx + tw) + 8, ty, float(x1) - 18, ty, t_line, 1);
		plain_center(cv, title_tab, heading, (x0 + x1) / 2, y0 + 10, 0xffffffffu);
	}
	int panel_bottom() const {
		if (screen == Screen::objectives) return screen_h - 40;
		const int rows = std::min(int(items.size()), visible_rows());
		return std::min(screen_h - 40, menu_top() + rows * row_h() + 24);
	}
	void draw_list(uint32_t* out) {
		Canvas cv{out, screen_w, screen_h};
		for (int i = scroll; i < int(items.size()) && i < scroll + visible_rows(); ++i) {
			const auto& it = items[size_t(i)];
			const int y = item_y(i);
			const bool active = (i == selected || i == hover) && it.enabled;
			const float x0 = 96, x1 = float(screen_w) - 96, y0 = float(y) - 4, y1 = float(y + row_h()) - 6;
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
	// An original glue panel (PCX with its own palette; index 0 is clear).
	void draw_panel(uint32_t* out, const std::string& name, int x, int y, const Pcx* screen_palette,bool glass=false) {
		const auto& p = background(name.c_str());
		if (!p.valid()) return;
		const auto& pal = screen_palette && screen_palette->valid() ? screen_palette->palette : p.palette;
		for (int yy = 0; yy < p.height; ++yy) for (int xx = 0; xx < p.width; ++xx) {
			const uint8_t i = p.at(xx, yy);
			const int dx = x + xx, dy = y + yy;
			if (!i || dx < 0 || dy < 0 || dx >= screen_w || dy >= screen_h) continue;
			const auto c = pal[i];
			if(glass && c.r<10 && c.g<10 && c.b<10) {
				out[dy*screen_w+dx]=mix(out[dy*screen_w+dx],0xff000000u,.64f);
				continue;
			}
			out[dy * screen_w + dx] = 0xff000000u | uint32_t(c.r) << 16 | uint32_t(c.g) << 8 | c.b;
		}
	}
	void draw_buttons(uint32_t* out) {
		for (int i = 0; i < int(items.size()); ++i) {
			MenuItem it = items[size_t(i)];
			it.x0 = 200 + inset() + i * 130; it.x1 = it.x0 + 110; it.y0 = 420; it.y1 = 446;
			Canvas cv{out, screen_w, screen_h};
			draw_button(cv, it, i == selected || i == hover);
		}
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
		const int left = std::max(0, int(cx - half)), right = std::min(screen_w, int(cx + half));
		figures.draw(root, e, active, elapsed_ms, cx, foot, e%3==0?182:200, active ? 1.f : .53f, [&](int x, int y, uint32_t c, float a) {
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
		plain_text(cv, f, b.label, x, y, hot ? 0xff91ce69u : t_text);
		if (!hot) plain_text(cv, f, b.label.substr(0, (unsigned char)b.label[0] < 128 ? 1 : 2), x, y, 0xff91ce69u);
	}
	void arrow(Canvas& cv, bool right, float cy, float alpha, bool active) {
		float x = right ? screen_w-39 : 39, d = right ? 1 : -1;
		cv.polyline({{x-5*d,cy-12},{x+6*d,cy},{x-5*d,cy+12}}, active ? 0xffb7f36bu : 0xff62ac30u, 3, alpha);
	}
	// Some installations ship the campaign border only in the prepared UI atlas.
	std::vector<uint32_t> campaign_border;
	void load_campaign_border() {
		campaign_border.assign(screen_w*screen_h, 0xff000000u);
		std::ifstream file(root + "/ui/menu.bin", std::ios::binary);
		char magic[8];
		uint32_t width, height, pages, count;
		auto read = [&](uint32_t& v) { file.read(reinterpret_cast<char*>(&v),4); };
		file.read(magic,8);
		read(width); read(height); read(pages); read(count);
		if (!file || std::memcmp(magic,"OB3UI001",8) || width!=512 || height!=512 || count>256 || pages>9) return;
		for (unsigned i=0; i<count; ++i) {
			char name[40];
			uint32_t page, x0, y0, w, h;
			file.read(name,40);
			read(page); read(x0); read(y0); read(w); read(h);
			if (!file || std::strncmp(name,"frame_top",40)) continue;
			if (page>=pages || w!=400 || h!=240 || x0>width-w || y0>height-h) return;
			file.seekg(24+60*count+page*width*height*2);
			std::vector<uint16_t> pixels(width*height);
			if (!file.read(reinterpret_cast<char*>(pixels.data()),pixels.size()*2)) return;
			for (int y=0; y<screen_h; ++y) for (int x=0; x<screen_w; ++x)
				campaign_border[y*screen_w+x] = atlas_pixel(pixels.data(),x0+extend_x(x,320,extra_width())*w/classic_w,y0+y*h/screen_h);
			return;
		}
	}
	Font classic{15, "Orbitron-Regular", true, .5f};
	// Steel rails run from the outer frame to the upper pivots.
	// Pixel profiles describe the raised lip, face and recessed underside.
	void draw_title_rail(uint32_t* out, int offset, bool right, bool straight=false) {
		static constexpr int steel[] = {99,64,43,50,45,43,39,36,32,55,26,12,17,14,8,4};
		for (int x=0; x<offset+16 && inset(); ++x) {
			const int gap=offset-x;
			const int dx=right ? screen_w-1-x : x;
			const int step=right || straight ? 0 : std::max(0,std::min({6, gap-19, 70-gap}));
			const int top=(right || straight ? 370 : 359)+step+jaw_drop();
			for (int y=0;y<16;++y) {
				const int grain=((gap*71+y*137+gap*y*31)&15)-7;
				int v=steel[y]+grain;
				if (y>=4 && y<10 && gap>12 && (right || gap<32 || gap>77))
					v=((gap+(right ? -y : y))%10)<4 ? 12 : 49+grain;
				if (y==2 && (gap&31)<17) v+=27;
				if (gap==10 || gap==11) v/=2;
				out[(top+y)*screen_w+dx]=rgb(std::max(0,v-2),std::max(0,v),std::max(0,v+3));
			}
		}
	}
	void draw_classic_label(Canvas& cv, const MenuItem& b, bool hot) {
		const Font& font = classic.width(b.label) < b.x1-b.x0-8 ? classic : title_episode;
		const int x = (b.x0+b.x1-font.width(b.label))/2, y = (b.y0+b.y1-font.height())/2;
		plain_text(cv,font,b.label,x,y,hot ? 0xffb7f36bu : 0xff62ac30u);
		if (!hot && !b.label.empty()) plain_text(cv,font,b.label.substr(0,(unsigned char)b.label[0]<128?1:2),x,y,0xffa4de64u);
	}
	void draw_right_jaw(uint32_t* out, int shift) {
		draw_title_rail(out,inset()-shift,true);
		draw_panel(out,"glue\\campaign\\pBotR.pcx",217+inset()+shift,370+jaw_drop(),&background("glue\\PalCs\\backgnd.pcx"));
	}
	const Pcx& draw_campaign_frame(uint32_t* out) {
		const char* bg = "glue\\PalCs\\backgnd.pcx";
		const auto& palette = background(bg);
		if (campaign_border.empty()) {
			if (palette.valid()) {
				campaign_border.resize(screen_w*screen_h);
				draw_background(campaign_border.data(),bg);
			} else load_campaign_border();
		}
		std::fill_n(out,screen_w*screen_h,0xff000000u);
		return palette;
	}
	void draw_title(uint32_t* out) {
		Canvas cv{out, screen_w, screen_h};
		const int act = hover >= 0 ? hover : keyboard_focus ? selected : -1;
		const auto& palette=draw_campaign_frame(out);
		const int shift = panel_shift();
		// Move each jaw and its rail together. The original joints stay
		// next to their buttons in both aspect ratios.
		const int offset = inset() - shift;
		draw_title_rail(out, offset, false);
		draw_panel(out,"glue\\campaign\\pBotL.pcx",offset,352,&palette);
		// Close the left edge with the same red as the horizontal trim.
		const int edge=offset+237;
		if (edge>=0) {
			const auto red=out[440*screen_w+edge+2];
			for (int y=441;y<463;++y) out[y*screen_w+edge]=red;
		}
		draw_right_jaw(out,shift);
		figures.init(root);
		for (unsigned e=0; e<6; ++e) {
			const int x = int(figure_x(e)), y = pedestal_y;
			if (x < -160 || x > screen_w+160) continue;
			const bool active = int(e) == act;
			draw_pedestal(cv,x,y,active);
			draw_figure(cv,e,x,y+4,active);
			draw_classic_label(cv,{items[e].label,true,"",x-80,y+24,x+80,y+24+classic.height()},active);
			plain_center(cv,orbit_subtitle,std::string(tr("Episode ","Epizodas "))+roman(e),x,y+45,0xffb8c2f8u);
		}
		const auto& close = items[t_exit];
		const float cx = (close.x0+close.x1)/2.f, cy = (close.y0+close.y1)/2.f;
		for (float d : {-1.f,1.f})
			cv.polyline({{cx-7,cy-7*d},{cx+7,cy+7*d}},act==t_exit?0xffbcff79u:0xff62ac30u,act==t_exit?4:3,1);
		const float pos = eased_page();
		arrow(cv,true,chevron_y(),1-pos,act==t_next);
		arrow(cv,false,chevron_y(),pos,act==t_prev);
		for (int id : {t_load,t_custom,t_multi,t_options}) draw_classic_label(cv,items[id],id==act);
		if (act==t_multi) plain_center(cv,title_note,tr("Coming later","Bus vėliau"),screen_w/2,333,0xffb8d1f8u);
		if (!message.empty()) plain_center(cv,title_note,message,screen_w/2,333,0xffff7070u);
	}
	int card_count() const { return int(screen == Screen::load ? occupied.size() : episode_missions.size()); }
	static constexpr int list_top=98, slot_height=60, slot_rows=5;
	static constexpr int list_end=list_top+slot_height*slot_rows;
	int bar_x() const { return screen_w-240; }
	int max_scroll() const { return std::max(0,int(occupied.size())-slot_rows); }
	struct ScrollBar {
		int x,top,end,rows,limit;
		int height() const { return 13; }
		int travel() const { return end-top-40-height(); }
		int thumb(int pos) const { return top+20+pos*travel()/std::max(1,limit); }
	};
	ScrollBar load_bar() const { return {bar_x(),list_top,list_end,slot_rows,max_scroll()}; }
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
			mouse_y<list_top || mouse_y>=list_end) return;
		if (mouse_x>=63 && mouse_x<bar_x()-6) {
			const int row=scroll+(mouse_y-list_top)/slot_height;
			if (row<count && (mouse_y-list_top)%slot_height<49) {
				cards.select(row,count);
				if (e.button.clicks>=2) activate(occupied[row]);
			}
		}
	}
	MenuItem picker_button(bool right) const {
		return jaw_button(right?"Cancel":screen==Screen::load?"Load":"Start",right,panel_shift());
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
			if (mouse_x<60) cards.select(cards.first-1,count);
			else if (mouse_x>=screen_w-60) cards.select(cards.first+1,count);
			else for (int j=0;j<count;++j) {
				const int dx=mouse_x-mission_card_x(j);
				if (dx>=0 && dx<mission_stride()-10) { cards.select(j,count); break; }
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
	int mission_stride() const { return (screen_w-116)/(extra_width()?3:2); }
	static constexpr int card_top=88, card_bottom=304;
	int mission_card_x(int j) const { return 63+int((j-cards.position)*mission_stride()); }
	void draw_missions(uint32_t* out) {
		draw_campaign_frame(out);
		Canvas cv{out,screen_w,screen_h};
		const auto light=0xffb8d1f8u, lime=0xff91ce69u;
		plain_center(cv,title_race,race_label(episode_race(episode))+" - Episode "+roman(episode),screen_w/2,44,light);
		const int count=card_count(), at=cards.first, w=mission_stride()-10;
		// Draw into a strip so the frame and arrows stay intact while scrolling.
		constexpr int strip_h=card_bottom-card_top+6;
		std::vector<uint32_t> strip(screen_w*strip_h,0xff000000u);
		Canvas row{strip.data(),screen_w,strip_h};
		for (int j=0;j<count;++j) {
			const int x=mission_card_x(j);
			if (x+w<60 || x>=screen_w-60) continue;
			const auto id=episode_missions[j];
			const auto& art=mission_art(id);
			const auto* shot=art.empty()?&mission_shot(id):nullptr;
			const int h=strip_h-56;
			const int crop=port3ds::campaign::missions[id].scenario==port3ds::campaign::tutorial_scenario?0:(250-(w-6)*150/h)/2;
			if (j==at) row.fill_rect(std::max(0,x+2),h+6,std::min(screen_w,x+w-2),strip_h-4,0xff270807u);
			if (shot && shot->empty()) atlas(row,orbit::planet(id),x+3,6,w-6,h);
			else for (int y=0;y<h;++y) for (int u=0;u<w-6;++u) {
				const int dx=x+3+u;
				if (dx>=60 && dx<screen_w-60)
					strip[(6+y)*screen_w+dx]=shot
						? atlas_pixel(shot->data(),(256-(w-6)*128/h)/2+u*128/h,y*128/h,256)
						: art[(y*150/h)*250+crop+u*150/h];
			}
			const bool over=mouse_x>=x && mouse_x<x+w && mouse_y>=card_top && mouse_y<=card_bottom;
			plain_center(row,classic,orbit::number(id),x+w/2,(h+strip_h-classic.height())/2,j==at?lime:light);
			card_edge(row,x,3,x+w,strip_h-3,j==at,over);
		}
		for (int y=0;y<strip_h;++y)
			std::copy_n(strip.data()+y*screen_w+60,screen_w-120,out+(card_top-3+y)*screen_w+60);
		if (at) arrow(cv,false,(card_top+card_bottom)/2,1,mouse_x<60);
		if (at+1<count) arrow(cv,true,(card_top+card_bottom)/2,1,mouse_x>=screen_w-60);
		if (count) {
			const auto id=episode_missions[at];
			const auto& m=port3ds::campaign::missions[id];
			plain_text(cv,title_race,m.title,63,317,lime);
			std::string details=m.scenario==port3ds::campaign::tutorial_scenario
				? "Learn how to gather resources, build a base and train units. As you complete missions, more will unlock here."
				: orbit::synopsis(id);
			std::istringstream words(details);
			std::string line,word;
			int y=342;
			while (words>>word) {
				if (title_tab.width(line+" "+word)>screen_w-130) {
					plain_text(cv,title_tab,line,63,y,light);
					line.clear(); y+=21;
				}
				if (!line.empty()) line+=" ";
				line+=word;
			}
			plain_text(cv,title_tab,line,63,y,light);
		}
		draw_picker_buttons(out,cv);
	}
	void draw_picker_buttons(uint32_t* out,Canvas& cv) {
		draw_right_jaw(out,panel_shift());
		for (bool right : {false,true}) {
			const auto b=picker_button(right);
			if (!right && !card_count()) plain_center(cv,classic,b.label,(b.x0+b.x1)/2,403+jaw_drop(),0xff59604eu);
			else draw_classic_label(cv,b,over_button(b));
		}
	}
	Font slot_font{14,"AvenirNext-Bold",true,.3f};
	void card_edge(Canvas& cv,int x,int y,int r,int b,bool active,bool hot) {
		cv.polyline(chamfer_rect(x,y,r,b,3),active?0xffff160bu:hot?0xffc51008u:0xff720806u,1,1,true);
	}
	void draw_picker(uint32_t* out) {
		draw_campaign_frame(out);
		Canvas cv{out,screen_w,screen_h};
		const auto light=0xffb8d1f8u, lime=0xff91ce69u;
		plain_center(cv,title_race,"Load Game",screen_w/2,44,light);
		const int count=card_count(), x=bar_x();
		if (!count) plain_center(cv,title_episode,"No saved games",screen_w/2,204,light);
		for (int j=scroll;j<std::min(count,scroll+slot_rows);++j) {
			const int id=occupied[j], y=list_top+(j-scroll)*slot_height;
			const bool active=j==cards.first;
			const bool hot=mouse_y>=y && mouse_y<y+49 && mouse_x>=63 && mouse_x<x-6;
			const auto& info=save_info[id];
			cv.fill_rect(66,y+3,x-9,y+47,active?0xff270807u:0xff000000u);
			card_edge(cv,63,y,x-6,y+48,active,hot);
			plain_text(cv,classic,fit_text(classic,port3ds::SaveSlots::mission(info),x-96),79,y+4,active?lime:light);
			plain_text(cv,slot_font,"Slot "+std::to_string(id+1),79,y+26,0xffd5e4ffu);
			char date[32]{},played[40]{};
			const std::time_t stamp=std::time_t(info.saved_at);
			if (stamp>0) if (const auto* local=std::localtime(&stamp))
				std::strftime(date,sizeof date,"%Y-%m-%d %H:%M",local);
			const unsigned sec=uint64_t(info.frame)*42/1000;
			std::snprintf(played,sizeof played,"%u:%02u:%02u",sec/3600,sec/60%60,sec%60);
			plain_text(cv,title_episode,date,163,y+25,light);
			if(active) {
				const int mx=x+42;
				const auto& thumb=thumbnails[id];
				card_edge(cv,mx-2,list_top-2,mx+151,list_top+151,false,false);
				if(thumb.stamp) for(int v=0;v<150;++v) for(int u=0;u<150;++u)
					out[(list_top+v)*screen_w+mx+u]=thumb.pixels[v*128/150*128+u*128/150]|0xff000000u;
				else plain_center(cv,field_font,"No preview",mx+75,list_top+66,light);
				plain_text(cv,title_episode,"Played:",mx,260,light);
				plain_text(cv,title_episode,played,mx+66,260,0xffffffffu);
			}
		}
		if (count) draw_scroll(cv,load_bar(),scroll);
		draw_left_jaw(out);
		auto replay=left_button("Load Replay",panel_shift());
		draw_classic_label(cv,replay,over_button(replay));
		draw_picker_buttons(out,cv);
	}
	static uint32_t pixel555(unsigned c) {
		return rgb(c>>11<<3,(c>>6&31)<<3,(c>>1&31)<<3);
	}
	Font speech_font{12,"AvenirNext-Regular",false,.2f};
	void brief_text(uint32_t* out, const std::string& msg, int x, int y, int width, int rows, bool speech) {
		const auto& font=speech?speech_font:assets.font10;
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
		uint32_t duration=speech && brief.page<brief.ms.size()?brief.ms[brief.page]:0;
		uint32_t elapsed=elapsed_ms-brief.page_start;
		int first=speech ? std::min(last,int(elapsed*(last+1.0)/(duration?duration:6000))) :
			int((elapsed_ms/2500)%(last+1));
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
		auto animate=[&](std::string key, int left,int top,int width,int height,float opacity) {
			auto* a=brief.clips.find(key);
			if (!a || !brief.clips.decode(*a,(elapsed_ms-brief.start)/125)) return false;
			for (int y=0;y<height;++y) for (int x=0;x<width;++x) {
				const auto color=a->px[(y*a->h/height)*a->w+x*a->w/width];
				if (color) canvas.blend(left+x,top+y,color,opacity);
			}
			return true;
		};
		for (const auto& layer:brief.motions) {
			const bool over=hover==0 && layer.widget==13;
			if ((layer.flags&8) && !over) continue;
			animate(over && layer.hover!="-"?layer.hover:layer.key,inset()+int(layer.x*2),int(layer.y*2),
				int(layer.w*2),int(layer.h*2),((layer.flags&2) && !over)?.65f:1.f);
		}
		for (const auto& c:glue(bin.c_str())) if (c.type==5 && (c.flags&8) && c.id!=7)
			draw_panel(out,c.text,c.x0+inset(),c.y0,nullptr,true);
		if (brief.page<brief.cast.size()) {
			const auto& slots=brief.cast[brief.page];
			for (int i=0;i<4;++i) {
				auto* c=control(bin.c_str(),15+i);
				if (!c || slots[i]>=110) continue;
				const bool speaking=slots[4]==unsigned(i);
				const auto& px=portrait_pixels(slots[i]);
				const int x0=inset()+c->x0, y0=c->y0;
				if (x0<0 || x0+128>screen_w || y0<0 || y0+118>screen_h) continue;
				const bool animated=animate("p"+std::to_string(slots[i])+(speaking?"_talk":"_idle"),x0+7,y0+7,114,104,1);
				if (!animated && !px.empty()) for (int y=4;y<108;++y) for (int x=3;x<117;++x) {
					auto p=px[y/2*60+x/2];
					if (p&1) out[(y0+3+y)*screen_w+x0+4+x]=pixel555(p);
				}
				for (int y=7;y<111;y+=2) canvas.fill_rect(x0+7,y0+y,x0+121,y0+y+1,0xff000000u,.28f);
				if (speaking)
					draw_panel(out,"glue\\ready"+race+"\\"+race+"frameh"+std::to_string(i+1)+".pcx",x0,y0,nullptr);
			}
			brief_text(out,brief.pages[brief.page],196,181,258,6,true);
		}
		text(out,title_episode,"Objectives",inset()+47,306,0xffb8c2f8u);
		brief_text(out,brief.objectives.empty()?engine->campaign_objectives():brief.objectives,47,336,222,9,false);
		for (int i=0;i<int(items.size());++i) {
			auto& b=items[i];
			bool hot=(hover>=0?hover:selected)==i;
			const int x=(b.x0+b.x1)/2, y=i==0?379:408;
			text_center(out,classic,b.label,x+1,y+1,0xff000000u);
			auto label=b;
			label.y0=y; label.y1=y+classic.height();
			draw_classic_label(canvas,label,hot);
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
		const uint32_t gold = 0xffe8c860u;
		switch (screen) {
		case Screen::game:
			game->render(out);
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
			text_center(out, assets.font16, "Loading...", screen_w/2, 230, gold);
			return;
		case Screen::missions: draw_missions(out); break;
		case Screen::load: draw_picker(out); break;
		case Screen::pause: case Screen::save: case Screen::replays: case Screen::options: case Screen::end_mission: case Screen::objectives:
			if (screen==Screen::options) {
				draw_campaign_frame(out);
				draw_options(out);
				break;
			}
			if (game) {
				game->render(out, false);
				shade_rect(out, 0, 0, screen_w, screen_h, 0.35f);
			} else draw_background(out,"glue\\PalCs\\backgnd.pcx");
			if (screen==Screen::pause) { draw_pause(out); break; }
			draw_menu_panel(out, title, 70, 62, screen_w - 70, panel_bottom());
			if (screen == Screen::objectives) {
				wrapped(out, engine ? engine->campaign_objectives() : "", 100, 120, 440, 0xffffffffu);
				draw_buttons(out);
			} else draw_list(out);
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
			draw_background(out, "glue\\palmm\\backgnd.pcx", 0.3f,true);
			text_center(out, assets.font16, title, screen_w/2, 150, victory ? 0xff60ff60u : 0xffff5050u);
			if (current_mission < port3ds::campaign::count) text_center(out, assets.font10, port3ds::campaign::missions[current_mission].title, screen_w/2, 190, gold);
			{
				const auto& f = final_snapshot;
				const unsigned secs = f.frame * 42 / 1000;
				char line[96];
				shade_rect(out, 170+inset(), 220, 470+inset(), 380, 0.4f);
				frame_rect(out, 170+inset(), 220, 470+inset(), 380, 0xff408040u);
				const std::pair<const char*, long> rows[] = {
					{"Units produced", long(f.units_completed)}, {"Structures constructed", long(f.buildings_completed)},
					{"Minerals mined", long(f.minerals_gathered)}, {"Vespene gas harvested", long(f.gas_gathered)}};
				int y = 236;
				std::snprintf(line, sizeof line, "%u:%02u:%02u", secs / 3600, secs / 60 % 60, secs % 60);
				text(out, assets.font10, "Game time", 190+inset(), y, gold); text(out, assets.font10, line, 450+inset() - assets.font10.width(line), y, 0xffffffffu); y += 26;
				for (auto& r : rows) {
					std::snprintf(line, sizeof line, "%ld", r.second);
					text(out, assets.font10, r.first, 190+inset(), y, gold); text(out, assets.font10, line, 450+inset() - assets.font10.width(line), y, 0xffffffffu); y += 26;
				}
			}
			draw_buttons(out);
			break;
		default:
			Canvas{out, screen_w, screen_h}.clear(t_bg);
			draw_menu_panel(out, title, 70, 62, screen_w - 70, panel_bottom());
			draw_list(out);
			if (!message.empty()) wrapped(out, message, 80, 440, 480, 0xffff7070u);
			break;
		}
		// The campaign PCX uses black for the open center. Composite the metal
		// after the moving rails and before the cursor.
		if (screen==Screen::main || picker() || screen==Screen::options || screen==Screen::skirmish)
			for (size_t i=0;i<campaign_border.size();++i)
				if (campaign_border[i]&0xffffff) out[i]=campaign_border[i];
		draw_cursor(out);
	}
};

}
