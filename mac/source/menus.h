// Menus and match flow for the desktop client: main menu, campaign episodes,
// custom games, save/load, in-game menu, mission briefing and results.
#pragma once
#include "game_screen.h"
#include "draw2d.h"
#include "title_figures.h"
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
	int opponents[2] = {0, -1}; // native race, 3 random, -1 closed
	port3ds::AiDifficulty difficulty = port3ds::AiDifficulty::medium;
	unsigned game_type = 0;
};

struct MenuItem { std::string label; bool enabled = true; std::string value; int x0 = -1, y0 = 0, x1 = 0, y1 = 0, tx = 0, ty = 0; };

// One control of an original glue dialog layout (rez\*.bin).
struct GlueControl { int x0 = 0, y0 = 0, x1 = 0, y1 = 0, id = 0, type = 0, tx = 0, ty = 0; std::string text; };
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
		c.text = str(u32(o + 0x14)); c.id = s16(o + 0x20); c.type = s16(o + 0x22);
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
	enum class Screen { title, main, missions, skirmish, load, replays, options, loading, briefing, game, pause, save, objectives, end_mission, result };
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
	int skirmish_map = 0;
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
		std::vector<std::string> pages;
		std::vector<unsigned> voices, portraits, ms;
		std::string objectives;
		unsigned page = 0;
		uint32_t page_start = 0;
		std::map<unsigned, std::vector<uint16_t>> portrait_cache;
	} brief;
	void load_briefing(unsigned mission) {
		brief = Briefing();
		const std::string stem = root + "/campaign/" + port3ds::campaign::missions[mission].key;
		std::ifstream f(stem + ".brief", std::ios::binary);
		std::string page; char c;
		while (f.get(c)) { if (c == '\f') { brief.pages.push_back(page); page.clear(); } else if (c != '\r') page += c; }
		if (!page.empty()) brief.pages.push_back(page);
		std::ifstream a(stem + ".brief-audio"), info(stem + ".brief-info");
		for (size_t i = 0; i < brief.pages.size(); ++i) {
			unsigned v = 0, type = 0, portrait = 110, ms = 0;
			if (!(a >> v)) v = 0;
			if (!(info >> type >> portrait >> ms)) { portrait = 110; ms = 0; }
			brief.voices.push_back(v >= 1200 && v < 2300 ? v : 0);
			brief.portraits.push_back(portrait);
			brief.ms.push_back(ms);
		}
		if (!brief.pages.empty() && brief.pages[0].find("- ") != std::string::npos && !brief.voices[0]) {
			brief.objectives = brief.pages[0];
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
		load_settings();
		load_progress();
		scan_maps();
		skirmish_setup.kind = LaunchRequest::skirmish;
		audio.load_bank(root + "/audio/effects-all.bin", false) || audio.load_bank(root + "/audio/effects.bin", false);
		menu_music();
		show_main();
		screen = Screen::title;
	}

	// ---- Persistence --------------------------------------------------------
	void load_settings() {
		std::ifstream f(user_dir + "settings.txt");
		std::string k; int v;
		while (f >> k >> v) {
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
		f << "speed " << speed_index << "\nmusic " << music_level << "\nsound " << sound_level << "\nscale " << scale_mode << "\nlang " << language << "\n";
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
	void race_music(unsigned race) {
		if (race == 0) audio.set_music(root + "/audio/zerg", "zerg");
		else if (race == 2) audio.set_music(root + "/audio/protoss", "protoss");
		else audio.set_music(root + "/audio", "terran");
	}
	void menu_music() { audio.set_music(root + "/audio", "terran"); }

	// ---- Screens ------------------------------------------------------------
	void open(Screen s, std::string t, std::vector<MenuItem> list, Screen back) {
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
	// One screen for everything: Singleplayer/Multiplayer tabs on top, the six
	// campaign episodes as figurines in a row (three at a time; the chevrons
	// slide to the other three), Load / Play Custom / Options below. It is all
	// drawn by code (draw2d.h) and laid out from the canvas size.
	enum TitleItem { t_load = 6, t_custom = 7, t_options = 8, t_single = 9, t_multi = 10, t_next = 11, t_prev = 12, t_count = 13 };
	int page = 0;          // 0: episodes I-III, 1: IV-VI
	float page_pos = 0;    // follows `page` for the slide
	TitleFigures figures;
	Font title_tab{15, "AvenirNext-DemiBold", true, 1.2f}, title_button{13, "AvenirNext-DemiBold", true, 1.6f};
	Font title_race{22, "AvenirNext-Medium", true, 0.6f}, title_episode{15, "AvenirNext-Regular", true, 0.6f}, title_note{12, "AvenirNext-Medium", true};
	static const char* roman(unsigned e) { static const char* r[] = {"I", "II", "III", "IV", "V", "VI"}; return r[e % 6]; }
	static unsigned episode_race(unsigned e) { static const unsigned r[] = {1, 0, 2, 2, 1, 0}; return r[e % 6]; }
	std::string race_label(unsigned race) const { return race == 0 ? tr("Zerg", "Zergai") : race == 2 ? tr("Protoss", "Protosai") : tr("Terran", "Teranai"); }
	void show_main() {
		const int keep = screen == Screen::main ? selected : -1;
		std::vector<MenuItem> list(t_count);
		for (unsigned e = 0; e < 6; ++e) list[e].label = race_label(episode_race(e));
		list[t_load].label = tr("LOAD", "ĮKELTI");
		list[t_custom].label = tr("PLAY CUSTOM", "PASIRINKTINIS ŽAIDIMAS");
		list[t_options].label = tr("OPTIONS", "NUSTATYMAI");
		list[t_single].label = tr("SINGLEPLAYER", "VIENAS ŽAIDĖJAS");
		list[t_multi] = {tr("MULTIPLAYER", "KELI ŽAIDĖJAI"), false};
		list[t_next].label = ">"; list[t_prev].label = "<";
		const std::string note = message;
		open(Screen::main, "", list, Screen::main);
		message = note;
		selected = keep >= 0 ? keep : episode < 6 && int(episode / 3) == page ? int(episode) : page * 3 + 1;
		layout_main();
	}
	float eased_page() const { const float t = std::max(0.f, std::min(1.f, page_pos)); return t * t * (3 - 2 * t); }
	float figure_x(unsigned e) const {
		const float spacing = std::min(200.f, screen_w * 0.31f);
		return screen_w / 2.f + float(int(e % 3) - 1) * spacing + (float(e / 3) - eased_page()) * float(screen_w);
	}
	int pedestal_y() const { return screen_h - 158; }
	int buttons_y() const { return screen_h - 56; }
	static constexpr int button_h = 28, tab_line_y = 52;
	int button_width(int i) const { return std::max(150, title_button.width(items[size_t(i)].label) + 46); }
	// Hit rectangles for the mouse, from the current layout.
	void layout_main() {
		if (screen != Screen::main || items.size() < t_count) return;
		for (unsigned e = 0; e < 6; ++e) {
			const int x = int(figure_x(e)), py = pedestal_y();
			auto& it = items[e];
			it.x0 = x - 80; it.x1 = x + 80; it.y0 = py - 170; it.y1 = py + 72;
			if (it.x1 < 0 || it.x0 >= screen_w || e / 3 != unsigned(page)) it.x0 = it.x1 = -1000;
		}
		int total = 2 * 22;
		for (int i = t_load; i <= t_options; ++i) total += button_width(i);
		int x = screen_w / 2 - total / 2;
		for (int i = t_load; i <= t_options; ++i) {
			auto& it = items[size_t(i)];
			it.x0 = x; it.x1 = x + button_width(i); it.y0 = buttons_y(); it.y1 = buttons_y() + button_h;
			x = it.x1 + 22;
		}
		const int w0 = title_tab.width(items[t_single].label) + 40, w1 = title_tab.width(items[t_multi].label) + 40;
		const int tx = screen_w / 2 - (w0 + w1 + 8) / 2;
		items[t_single].x0 = tx; items[t_single].x1 = tx + w0; items[t_multi].x0 = tx + w0 + 8; items[t_multi].x1 = tx + w0 + 8 + w1;
		for (int i : {int(t_single), int(t_multi)}) { items[size_t(i)].y0 = tab_line_y - 34; items[size_t(i)].y1 = tab_line_y + 3; }
		const int cy = chevron_y();
		auto& n = items[t_next]; auto& pv = items[t_prev];
		n.y0 = pv.y0 = cy - 34; n.y1 = pv.y1 = cy + 34;
		n.x0 = screen_w - 46; n.x1 = screen_w - 4; pv.x0 = 4; pv.x1 = 46;
		if (page == 0) pv.x0 = pv.x1 = -1000; else n.x0 = n.x1 = -1000;
		n.enabled = page == 0; pv.enabled = page == 1;
	}
	int chevron_y() const { return pedestal_y() - 82; }
	void title_key(SDL_Keycode k) {
		int s = selected;
		if (k == SDLK_RIGHT || k == SDLK_LEFT) {
			const int d = k == SDLK_RIGHT ? 1 : -1;
			if (s < 6) s = std::max(0, std::min(5, s + d));
			else if (s >= t_load && s <= t_options) s = std::max(int(t_load), std::min(int(t_options), s + d));
			else s = t_single;
		} else if (k == SDLK_DOWN) {
			if (s >= t_single) s = page * 3 + 1;
			else if (s < 6) s = t_load + s % 3;
		} else if (k == SDLK_UP) {
			if (s >= t_load && s <= t_options) s = page * 3 + (s - t_load);
			else if (s < 6) s = t_single;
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
		case t_custom: selected = 0; show_skirmish(); selected = 6; break;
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
	void show_replays() {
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
		open(Screen::replays, "Load Replay", list, Screen::main);
	}
	void show_missions(unsigned e) {
		episode = e;
		episode_missions.clear();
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
			episode_missions.push_back(i);
			std::string label = port3ds::campaign::missions[i].title;
			list.push_back({label, open_mission, done ? "Completed" : ""});
			previous_done = done;
		}
		list.push_back({"Back"});
		open(Screen::missions, episode_name(e), list, Screen::main);
	}
	static const char* race_name(int r) { return r == 0 ? "Zerg" : r == 1 ? "Terran" : r == 2 ? "Protoss" : r == 3 ? "Random" : "Closed"; }
	void show_skirmish() {
		auto& s = skirmish_setup;
		std::vector<MenuItem> list;
		std::string map = maps.empty() ? "No maps found" : maps[size_t(skirmish_map) % maps.size()];
		list.push_back({"Map", !maps.empty(), map});
		list.push_back({"Your race", true, race_name(int(s.race))});
		list.push_back({"Computer 1", true, race_name(s.opponents[0])});
		list.push_back({"Computer 2", true, race_name(s.opponents[1])});
		list.push_back({"Difficulty", true, s.difficulty == port3ds::AiDifficulty::easy ? "Easy" : "Normal"});
		list.push_back({"Game type", true, s.game_type == 0 ? "Melee" : s.game_type == 1 ? "Free For All" : "Use Map Settings"});
		list.push_back({"Start Game", !maps.empty()});
		list.push_back({"Back"});
		const int keep = selected;
		open(Screen::skirmish, "Custom Game", list, Screen::main);
		selected = keep;
		// Create Game screen (rez\glucustm.bin): slot races on the right
		// column, game type and difficulty in the two combo boxes.
		const char* bin = "rez\\glucustm.bin";
		place(1, bin, 28); place(2, bin, 29); place(3, bin, 30); place(4, bin, 18); place(5, bin, 17); place(6, bin, 12); place(7, bin, 13);
		items[6].label = "Ok"; items[7].label = "Cancel";
	}
	std::string slot_path(unsigned slot) const { return user_dir + "saves/slot" + std::to_string(slot + 1) + ".ob3"; }
	std::string describe_save(unsigned slot) const {
		port3ds::SaveInfo info{};
		char err[128] = {};
		if (!port3ds::Engine::inspect_save_header(slot_path(slot).c_str(), info, err, sizeof err)) return "";
		std::string name;
		const auto i = port3ds::campaign::index(info.scenario);
		if (i < port3ds::campaign::count) name = port3ds::campaign::missions[i].title;
		else name = "Custom game";
		char when[64] = "";
		if (info.saved_at) { std::time_t t = std::time_t(info.saved_at); std::strftime(when, sizeof when, "%Y-%m-%d %H:%M", std::localtime(&t)); }
		char time_buf[32];
		const unsigned secs = info.frame * 42 / 1000;
		std::snprintf(time_buf, sizeof time_buf, "%u:%02u:%02u", secs / 3600, secs / 60 % 60, secs % 60);
		return name + "  " + time_buf + "  " + when;
	}
	void show_slots(bool saving) {
		std::vector<MenuItem> list;
		for (unsigned i = 0; i < 8; ++i) {
			const auto d = describe_save(i);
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
	void show_options(Screen back) {
		std::vector<MenuItem> list;
		list.push_back({"Game speed", true, speed_name(speed_index)});
		list.push_back({"Music", true, std::to_string(music_level * 10) + "%"});
		list.push_back({"Sound effects", true, std::to_string(sound_level * 10) + "%"});
		list.push_back({"Toggle fullscreen", true});
		list.push_back({"Scaling", true, scale_name(scale_mode)});
		list.push_back({"Language", true, language == 1 ? "Lietuvių" : "English"});
		list.push_back({"Back"});
		const int keep = selected;
		open(Screen::options, "Options", list, back);
		if (back_to == back) selected = std::min(keep, int(items.size()) - 1);
	}
	void show_pause() {
		open(Screen::pause, "Game Menu", {{"Return to Game"}, {"Save Game"}, {"Load Game"}, {"Options"}, {"Mission Objectives", engine && engine->snapshot(false).campaign}, {"End Mission"}}, Screen::game);
	}
	void show_end_mission() {
		const bool campaign = current_mission < port3ds::campaign::count;
		open(Screen::end_mission, "End Mission", {{"Restart Mission", current.kind != LaunchRequest::load}, {campaign ? "Quit Mission" : "Surrender"}, {"Exit Program"}, {"Previous Menu"}}, Screen::pause);
	}

	// ---- Launching ----------------------------------------------------------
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
			if (r.game_type == 0) setup.teams = {{0, 1, 1}};
			setup.races[0] = int(r.race);
			uint32_t seed = uint32_t(std::time(nullptr));
			for (int i = 0; i < 2; ++i) {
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
				if (ok && i < port3ds::campaign::count) audio.load_bank(root + "/campaign/" + port3ds::campaign::missions[i].key + "-effects.bin", true);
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
		if (r.kind == LaunchRequest::load) { game->cam_x = int(view.camera_x); game->cam_y = int(view.camera_y); game->clamp_camera(); }
		race_music(game->race);
		tick_debt = 0;
		result_delay = 0;
		if (current_mission < port3ds::campaign::count && r.kind == LaunchRequest::campaign) {
			screen = Screen::briefing;
			title = port3ds::campaign::missions[current_mission].title;
			items = {{"Start"}, {"Next"}, {"Cancel"}};
			selected = 0;
			load_briefing(current_mission);
		} else screen = Screen::game;
	}
	void leave_game() {
		game.reset();
		engine.reset();
		audio.stop_effects();
		menu_music();
		show_main();
	}
	void save_slot(unsigned slot) {
		port3ds::SaveView v{};
		v.camera_x = float(game->cam_x); v.camera_y = float(game->cam_y);
		const bool ok = engine->save_game(slot_path(slot).c_str(), v, uint64_t(std::time(nullptr)));
		screen = Screen::game;
		game->say(ok ? "Game saved." : std::string("Save failed: ") + engine->error());
	}

	// ---- Input --------------------------------------------------------------
	SDL_Window* window() const { return SDL_GetMouseFocus() ? SDL_GetMouseFocus() : SDL_GetKeyboardFocus(); }
	void activate(int index) {
		if (index < 0 || index >= int(items.size()) || !items[index].enabled) return;
		selected = index;
		const std::string label = items[index].label;
		switch (screen) {
		case Screen::main: activate_title(index); break;
		case Screen::missions:
			if (index >= int(episode_missions.size())) { show_main(); break; }
			{ LaunchRequest r; r.kind = LaunchRequest::campaign; r.mission = episode_missions[index]; launch(r); }
			break;
		case Screen::skirmish: {
			auto& s = skirmish_setup;
			if (index == 0 && !maps.empty()) skirmish_map = (skirmish_map + 1) % int(maps.size());
			else if (index == 1) s.race = (s.race + 1) % 3;
			else if (index == 2) s.opponents[0] = (s.opponents[0] + 1) % 4;
			else if (index == 3) s.opponents[1] = s.opponents[1] >= 3 ? -1 : s.opponents[1] + 1;
			else if (index == 4) s.difficulty = s.difficulty == port3ds::AiDifficulty::easy ? port3ds::AiDifficulty::medium : port3ds::AiDifficulty::easy;
			else if (index == 5) s.game_type = (s.game_type + 1) % 3;
			else if (index == 6) { s.map = maps[size_t(skirmish_map) % maps.size()]; launch(s); return; }
			else { show_main(); return; }
			show_skirmish();
			break;
		}
		case Screen::load:
			if (index >= 8) { if (game) show_pause(); else show_main(); break; }
			{ LaunchRequest r; r.kind = LaunchRequest::load; r.map = slot_path(unsigned(index)); launch(r); }
			break;
		case Screen::replays:
			if (index >= int(replay_paths.size())) { show_main(); break; }
			{ LaunchRequest r; r.kind = LaunchRequest::replay; r.map = replay_paths[size_t(index)]; launch(r); }
			break;
		case Screen::save:
			if (index >= 8) show_pause(); else save_slot(unsigned(index));
			break;
		case Screen::options:
			if (index == 0) speed_index = (speed_index + 1) % 7;
			else if (index == 1) music_level = (music_level + 1) % 11;
			else if (index == 2) sound_level = (sound_level + 1) % 11;
			else if (index == 3) toggle_fullscreen();
			else if (index == 4) scale_mode = (scale_mode + 1) % 3;
			else if (index == 5) language = 1 - language;
			else { save_settings(); if (back_to == Screen::pause) show_pause(); else show_main(); return; }
			apply_volume(); save_settings();
			show_options(back_to);
			selected = index;
			break;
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
			if (index == 0) { audio.stop_effects(); screen = Screen::game; }
			else if (index == 1) next_brief_page();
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
		switch (screen) {
		case Screen::main: break;
		case Screen::missions: show_main(); break;
		case Screen::skirmish: show_main(); break;
		case Screen::load: if (game) show_pause(); else show_main(); break;
		case Screen::replays: show_main(); break;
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
		for (int i = 0; i < int(items.size()); ++i) {
			const auto& it = items[size_t(i)];
			if (it.x0 >= 0 && x >= it.x0 && x <= it.x1 && y >= it.y0 && y <= it.y1) return i;
		}
		for (const auto& it : items) if (it.x0 >= 0) return -1;
		if (screen == Screen::briefing || screen == Screen::result || screen == Screen::objectives) {
			for (int i = 0; i < int(items.size()); ++i) { const int bx = 200 + i * 130; if (x >= bx && x < bx + 110 && y >= 420 && y < 446) return i; }
			return -1;
		}
		for (int i = scroll; i < int(items.size()) && i < scroll + visible_rows(); ++i) {
			const int top = item_y(i) - 3;
			if (y >= top && y < top + row_h() && x > 60 && x < 580) return i;
		}
		return -1;
	}
	// Map list of the Create Game screen.
	static constexpr int map_list_x0 = 60, map_list_y0 = 130, map_list_x1 = 347, map_list_y1 = 247, map_row_h = 13;
	int map_list_top = 0;
	int map_rows() const { return (map_list_y1 - map_list_y0) / map_row_h; }
	bool in_map_list(int x, int y) const { return x >= map_list_x0 && x <= map_list_x1 && y >= map_list_y0 && y < map_list_y0 + map_rows() * map_row_h; }
	bool in_menu() const { return screen != Screen::game && screen != Screen::loading; }
	void event(const SDL_Event& e, uint64_t now) {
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
		if (screen == Screen::title) {
			if (e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_KEYDOWN) screen = Screen::main;
			return;
		}
		if (!in_menu()) return;
		if (screen == Screen::main && e.type == SDL_KEYDOWN) { title_key(e.key.keysym.sym); return; }
		switch (e.type) {
		case SDL_MOUSEMOTION: hover = hit_item(e.motion.x, e.motion.y); break;
		case SDL_MOUSEBUTTONDOWN:
			if (screen == Screen::skirmish && e.button.button == SDL_BUTTON_LEFT && in_map_list(e.button.x, e.button.y)) {
				const int row = map_list_top + (e.button.y - map_list_y0) / map_row_h;
				if (row < int(maps.size())) { skirmish_map = row; show_skirmish(); }
				break;
			}
			if (e.button.button == SDL_BUTTON_LEFT) activate(hit_item(e.button.x, e.button.y));
			else if (e.button.button == SDL_BUTTON_RIGHT) back();
			break;
		case SDL_MOUSEWHEEL:
			if (screen == Screen::skirmish) { map_list_top = std::max(0, std::min(map_list_top - e.wheel.y, std::max(0, int(maps.size()) - map_rows()))); break; }
			scroll = std::max(0, std::min(scroll - e.wheel.y, std::max(0, int(items.size()) - visible_rows())));
			break;
		case SDL_KEYDOWN:
			switch (e.key.keysym.sym) {
			case SDLK_UP: do { selected = (selected + int(items.size()) - 1) % int(items.size()); } while (!items[selected].enabled); break;
			case SDLK_DOWN: case SDLK_TAB: do { selected = (selected + 1) % int(items.size()); } while (!items[selected].enabled); break;
			case SDLK_LEFT: if (screen == Screen::briefing || screen == Screen::result) selected = std::max(0, selected - 1); break;
			case SDLK_RIGHT: if (screen == Screen::briefing || screen == Screen::result) selected = std::min(int(items.size()) - 1, selected + 1); break;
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
		elapsed_ms += uint32_t(dt * 1000);
		audio.poll();
		if (screen == Screen::loading) { if (++load_frames >= 2) finish_launch(); return; }
		if (screen == Screen::title && elapsed_ms > 4000) screen = Screen::main;
		if (screen == Screen::main) update_title(dt);
		if (screen == Screen::briefing && brief.page < brief.ms.size()) {
			const uint32_t ms = brief.ms[brief.page] ? brief.ms[brief.page] + 900 : 6000;
			if (elapsed_ms - brief.page_start > ms) next_brief_page();
		}
				if (!game || !engine) return;
		game->anim_ms = elapsed_ms;
		if (screen != Screen::game) return;
		const uint8_t* keys = SDL_GetKeyboardState(nullptr);
		game->scroll(dt, keys, focused && !headless);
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
		if (it == backgrounds.end()) it = backgrounds.emplace(name, load_pcx(assets.load, name)).first;
		return it->second;
	}
	void draw_background(uint32_t* out, const char* name, float dim = 1) {
		const auto& b = background(name);
		if (!b.valid()) { std::fill(out, out + screen_w * screen_h, 0xff000000u); return; }
		for (int y = 0; y < screen_h; ++y) for (int x = 0; x < screen_w; ++x) {
			const auto c = (x < b.width && y < b.height) ? b.palette[b.at(x, y)] : Rgb{};
			out[y * screen_w + x] = 0xff000000u | uint32_t(c.r * dim) << 16 | uint32_t(c.g * dim) << 8 | uint32_t(c.b * dim);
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
		// The arrow cursor from the game's own cursor graphics, if a match is loaded;
		// otherwise a plain arrow.
		for (int i = 0; i < 12; ++i) for (int j = 0; j <= i / 2 + (i < 8 ? i / 2 : 0) && j < 8; ++j) {
			const int x = mouse_x + j, y = mouse_y + i;
			if (x < screen_w && y < screen_h) out[y * screen_w + x] = (j == 0 || j == i / 2 + (i < 8 ? i / 2 : 0)) ? 0xff10a010u : 0xff40ff40u;
		}
	}
	// Lists in the title menu's style: a framed panel with its heading on a
	// lit tab, rows that light up green under the mouse or keyboard.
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
				cv.fill_poly(shape, [&](int yy) { return mix(0xff12704eu, 0xff083a2au, (yy - y0) / (y1 - y0)); });
				cv.polyline(shape, 0xff40ffbau, 1.4f, 1, true);
			}
			const uint32_t c = !it.enabled ? 0xff4a5a56u : active ? 0xffffffffu : 0xff7ab4a4u;
			const int ty = int(y0) + (int(y1 - y0) - title_button.height()) / 2 + 1;
			if (it.value.empty()) plain_center(cv, title_episode, it.label, screen_w / 2, ty - 2, c);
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
	void draw_panel(uint32_t* out, const std::string& name, int x, int y, const Pcx* screen_palette) {
		const auto& p = background(name.c_str());
		if (!p.valid()) return;
		const auto& pal = screen_palette && screen_palette->valid() ? screen_palette->palette : p.palette;
		for (int yy = 0; yy < p.height; ++yy) for (int xx = 0; xx < p.width; ++xx) {
			const uint8_t i = p.at(xx, yy);
			const int dx = x + xx, dy = y + yy;
			if (!i || dx < 0 || dy < 0 || dx >= screen_w || dy >= screen_h) continue;
			const auto c = pal[i];
			out[dy * screen_w + dx] = 0xff000000u | uint32_t(c.r) << 16 | uint32_t(c.g) << 8 | c.b;
		}
	}
	// Panels use the screen's palette, as glue screens share one. A panel
	// missing from the MPQs becomes a dark framed area of the same size.
	void draw_glue_panels(uint32_t* out, const char* bin, const char* screen_bg, std::initializer_list<int> skip = {}) {
		const auto& bg = background(screen_bg);
		for (const auto& c : glue(bin)) {
			if (c.type != 5 || std::find(skip.begin(), skip.end(), c.id) != skip.end()) continue;
			if (background(c.text.c_str()).valid()) draw_panel(out, c.text, c.x0, c.y0, &bg);
			else {
				shade_rect(out, c.x0 + 20, c.y0 + 40, c.x1 - 12, c.y1 - 8, 0.35f);
				frame_rect(out, c.x0 + 20, c.y0 + 40, c.x1 - 12, c.y1 - 8, 0xff3c6c3cu);
			}
		}
	}
	// Buttons placed on original layouts: light-up text, highlighted under the
	// mouse; combo boxes show their value.
	void draw_glue_items(uint32_t* out) {
		const uint32_t normal = 0xffd8c060u, light = 0xffffffffu, off = 0xff707070u, value = 0xffd0f0d0u;
		for (int i = 0; i < int(items.size()); ++i) {
			const auto& it = items[size_t(i)];
			if (it.x0 < 0) continue;
			const bool active = (i == hover || i == selected) && it.enabled;
			const uint32_t c = !it.enabled ? off : active ? light : normal;
			if (!it.value.empty()) {
				shade_rect(out, it.x0, it.y0, it.x1 + 1, it.y1 + 1, 0.45f);
				frame_rect(out, it.x0, it.y0, it.x1 + 1, it.y1 + 1, active ? 0xff60a060u : 0xff305830u);
				text(out, assets.font10, it.value, it.x0 + 5, it.y0 + (it.y1 - it.y0 - 12) / 2, active ? light : value);
				continue;
			}
			std::vector<std::string> lines;
			{ std::string l; for (char ch : it.label) { if (ch == '\n') { lines.push_back(l); l.clear(); } else l += ch; } lines.push_back(l); }
			const bool big = it.y1 - it.y0 > 30;
			const Font& f1 = big ? assets.font16 : assets.font10;
			const int h = f1.height() + int(lines.size() - 1) * assets.font10.height();
			for (size_t k = 0; k < lines.size(); ++k) {
				const Font& f = k ? assets.font10 : f1;
				const int ly = (it.tx || it.ty) ? it.y0 + it.ty : big ? (it.y0 + it.y1 - h) / 2 : it.y0 + (it.y1 - it.y0 - f.height()) / 2;
				const int y = ly + (k ? f1.height() + int(k - 1) * assets.font10.height() : 0);
				if (it.tx || it.ty) text(out, f, lines[k], it.x0 + it.tx, y, k ? (it.enabled ? value : off) : c);
				else if (big) text_center(out, f, lines[k], (it.x0 + it.x1) / 2, y, k ? (it.enabled ? value : off) : c);
				else text(out, f, lines[k], it.x0 + 4, y, c);
			}
		}
	}
	void draw_create_game(uint32_t* out) {
		const char* bin = "rez\\glucustm.bin";
		draw_background(out, "glue\\palnl\\backgnd.pcx", 1.f);
		draw_glue_panels(out, bin, "glue\\palnl\\backgnd.pcx");
		const uint32_t gold = 0xffd8c060u, white = 0xffffffffu, green = 0xffd0f0d0u, grey = 0xff707070u;
		text(out, assets.font16, "Create Game", 40, 66, gold);
		const std::string selected_map = maps.empty() ? "" : maps[size_t(skirmish_map) % maps.size()];
		auto base = [](const std::string& p) { const auto k = p.find_last_of('/'); return k == std::string::npos ? p : p.substr(k + 1); };
		auto folder = [](const std::string& p) { const auto k = p.find_last_of('/'); return k == std::string::npos ? std::string("Maps") : "Maps/" + p.substr(0, k); };
		text(out, assets.font10, folder(selected_map), 60, 104, green);
		if (skirmish_map < map_list_top) map_list_top = skirmish_map;
		if (skirmish_map >= map_list_top + map_rows()) map_list_top = skirmish_map - map_rows() + 1;
		for (int r = 0; r < map_rows() && map_list_top + r < int(maps.size()); ++r) {
			const int i = map_list_top + r, y = map_list_y0 + r * map_row_h;
			if (i == skirmish_map) shade_rect(out, map_list_x0, y, map_list_x1, y + map_row_h, 0.4f);
			text(out, assets.font10, base(maps[size_t(i)]), map_list_x0 + 4, y, i == skirmish_map ? white : gold);
		}
		// Map information panel.
		std::string title = base(selected_map);
		if (title.size() > 4 && (title.substr(title.size() - 4) == ".scm" || title.substr(title.size() - 4) == ".scx")) title.resize(title.size() - 4);
		text_center(out, assets.font16, title, 505, 74, white);
		wrapped(out, std::string("Map file: ") + selected_map, 414, 112, 180, green);
		text(out, assets.font10, "Game Type", 58, 264, gold);
		text(out, assets.font10, "Difficulty", 58, 286, gold);
		// Player slots: occupants on the left; races are the placed items.
		const auto& s = skirmish_setup;
		const char* occupant[8] = {"You", "Computer", s.opponents[1] >= 0 ? "Computer" : "Closed", "Closed", "Closed", "Closed", "Closed", "Closed"};
		for (int r = 0; r < 8; ++r) if (const auto* c = control(bin, 20 + r)) text(out, assets.font10, occupant[r], c->x0 + 4, c->y0 + 1, r == 0 ? white : r < 2 || s.opponents[1] >= 0 && r == 2 ? green : grey);
		draw_glue_items(out);
	}
	void draw_buttons(uint32_t* out) {
		for (int i = 0; i < int(items.size()); ++i) {
			MenuItem it = items[size_t(i)];
			it.x0 = 200 + i * 130; it.x1 = it.x0 + 110; it.y0 = 420; it.y1 = 446;
			Canvas cv{out, screen_w, screen_h};
			draw_button(cv, it, i == selected || i == hover);
		}
	}
	// ---- Title menu drawing -------------------------------------------------
	static constexpr uint32_t t_bg = 0xff030407u, t_line = 0xff1c3c3au, t_green = 0xff2cf0aau, t_text = 0xff30e6a6u,
		t_dim = 0xff4c7a6cu, t_lavender = 0xffaaaae6u, t_purple = 0xffa046ffu;
	void plain_text(Canvas& cv, const Font& f, const std::string& s, int x, int y, uint32_t c, float a = 1) {
		f.draw(s, x, y, [&](int px, int py, uint8_t al) { cv.blend(px, py, c, al / 255.f * a); });
	}
	void plain_center(Canvas& cv, const Font& f, const std::string& s, int cx, int y, uint32_t c, float a = 1) { plain_text(cv, f, s, cx - f.width(s) / 2, y, c, a); }
	void draw_pedestal(Canvas& cv, float cx, float cy, bool active) {
		// Outer hairline, the segmented violet ring and its light.
		cv.ring(cx, cy, 84, 25, 1.2f, 0xff1d4644u, 0.9f);
		cv.ring(cx, cy, 72, 21, 1, 0xff16302eu, 0.7f);
		const float glow = active ? 0.55f : 0.22f;
		cv.ring(cx, cy, 60, 17, 14, t_purple, glow * 0.35f, {}, true);
		cv.ring(cx, cy, 60, 17, 7, active ? 0xffc070ffu : t_purple, active ? 1.f : 0.85f, [](float a) {
			const float seg = 6.2831853f / 18;
			const float f = std::fmod(a + 6.2831853f + 0.1f, seg);
			return f > 0.12f || (a > 0.6f && a < 2.5f);
		});
		cv.ring(cx, cy, 52, 14, 1.2f, 0xff7a3ad0u, active ? 0.9f : 0.5f, [](float a) { return std::fmod(a + 6.3f, 0.7f) > 0.25f; });
		// Shadow on the pedestal.
		std::vector<Pt> sh;
		for (int i = 0; i < 24; ++i) { const float t = i * 6.2831853f / 24; sh.push_back({cx + std::cos(t) * 30, cy - 2 + std::sin(t) * 7}); }
		cv.fill_poly(sh, 0xff000000u, 0.55f);
	}
	void draw_figure(Canvas& cv, unsigned e, float cx, float foot, bool active) {
		// The hover videos reach past the figure; keep them inside its column
		// so they never spill onto a neighbour or the screen edge.
		const float half = std::min(200.f, screen_w * 0.31f) / 2;
		const int left = std::max(0, int(cx - half)), right = std::min(screen_w, int(cx + half));
		figures.draw(root, e, active, elapsed_ms, cx, foot, 168, active ? 1.f : 0.72f, [&](int x, int y, uint32_t c, float a) {
			if (x < left || x >= right) return;
			const float edge = std::min(x - left, right - 1 - x) / 12.f; // soft fade at the column edge
			cv.blend(x, y, c, edge < 1 ? a * edge : a);
		});
	}
	void draw_button(Canvas& cv, const MenuItem& it, bool active) {
		const float x0 = float(it.x0), y0 = float(it.y0), x1 = float(it.x1), y1 = float(it.y1);
		const auto shape = chamfer_rect(x0, y0, x1, y1, 7);
		if (active) {
			cv.glow(shape, t_green, 1.f, 9);
			cv.fill_poly(shape, [&](int y) { return mix(0xff12704eu, 0xff083a2au, (y - y0) / (y1 - y0)); });
			cv.polyline(shape, 0xff40ffbau, 2, 1, true);
			// Offset corner brackets, as on the highlighted button.
			cv.polyline({{x0 - 4, y0 + 15}, {x0 - 4, y0 + 4}, {x0 + 5, y0 - 4}, {x0 + 64, y0 - 4}}, t_green, 2.4f);
			cv.polyline({{x1 + 4, y1 - 15}, {x1 + 4, y1 - 4}, {x1 - 5, y1 + 4}, {x1 - 64, y1 + 4}}, t_green, 2.4f);
		} else {
			cv.fill_poly(shape, 0xff0a1016u);
			cv.polyline(shape, 0xff345650u, 1.2f, 1, true);
		}
		const int ty = int(y0) + (int(y1 - y0) - title_button.height()) / 2 + 1;
		plain_center(cv, title_button, it.label, int((x0 + x1) / 2), ty, active ? 0xffffffffu : 0xff6a9488u);
	}
	void draw_chevron(Canvas& cv, bool right, float alpha, bool active) {
		if (alpha <= 0.01f) return;
		const float cy = float(chevron_y()), x = right ? screen_w - 30.f : 30.f, s = right ? 1.f : -1.f;
		const std::vector<Pt> tri = {{x - 9 * s, cy - 19}, {x + 11 * s, cy}, {x - 9 * s, cy + 19}};
		if (active) cv.glow(tri, t_green, alpha, 8);
		cv.fill_poly(tri, active ? 0xff70ffccu : 0xff22d898u, alpha);
	}
	void draw_title(uint32_t* out) {
		Canvas cv{out, screen_w, screen_h};
		cv.clear(t_bg);
		const float W = float(screen_w);
		const int act = hover >= 0 ? hover : selected;
		// Frame along the top, dipping around the tabs.
		const auto& ts = items[t_single]; const auto& tm = items[t_multi];
		const float ty = 16, ul = float(tab_line_y), tl = float(ts.x0) - 14, tr_ = float(tm.x1) + 14;
		cv.polyline({{8, ty}, {tl - 34, ty}, {tl - 8, ul}}, t_line, 1.2f);
		cv.polyline({{W - 8, ty}, {tr_ + 34, ty}, {tr_ + 8, ul}}, t_line, 1.2f);
		cv.line(tl + 6, ul, tr_ - 6, ul, t_line, 1);
		cv.polyline({{tl + 3, ul - 6}, {tl - 1, ul - 6}, {tl - 1, ul + 1}, {tl + 3, ul + 1}}, 0xff2c8a6cu, 1.2f);
		cv.polyline({{tr_ - 3, ul - 6}, {tr_ + 1, ul - 6}, {tr_ + 1, ul + 1}, {tr_ - 3, ul + 1}}, 0xff2c8a6cu, 1.2f);
		for (int i = 0; i < 3; ++i) cv.line(W - 104 + i * 5, ty + 4, W - 104 + i * 5, ty + 9, t_line, 1.2f);
		// Tabs: Singleplayer is the active one.
		{
			const float x0 = float(ts.x0), x1 = float(ts.x1);
			cv.fill_poly({{x0 + 4, ul - 34}, {x1 - 4, ul - 34}, {x1, ul}, {x0, ul}}, [&](int y) { return mix(t_bg, 0xff0c5a40u, (y - (ul - 34)) / 34.f); });
			const std::vector<Pt> bar = {{x0 - 2, ul - 3}, {x1 + 2, ul - 3}, {x1 - 5, ul + 3}, {x0 + 5, ul + 3}};
			cv.glow(bar, t_green, 1.2f, 8);
			cv.fill_poly(bar, t_green);
			plain_center(cv, title_tab, ts.label, int((x0 + x1) / 2), int(ul) - 26, 0xffffffffu);
			const bool h = act == t_multi;
			plain_center(cv, title_tab, tm.label, (tm.x0 + tm.x1) / 2, int(ul) - 26, h ? 0xff74b4a2u : t_dim);
			if (h) plain_center(cv, title_note, tr("Coming later", "Bus vėliau"), (tm.x0 + tm.x1) / 2, int(ul) + 8, 0xff74b4a2u);
		}
		// Episodes, three at a time.
		const float py = float(pedestal_y());
		for (unsigned e = 0; e < 6; ++e) {
			const float cx = figure_x(e);
			if (cx < -120 || cx > W + 120) continue;
			const bool active = int(e) == act;
			draw_pedestal(cv, cx, py, active);
			draw_figure(cv, e, cx, py, active);
			plain_center(cv, title_race, items[e].label, int(cx), int(py) + 30, active ? 0xff8cffd6u : t_text);
			plain_center(cv, title_episode, std::string(tr("Episode ", "Epizodas ")) + roman(e), int(cx), int(py) + 58, active ? 0xffd4d4ffu : t_lavender);
		}
		const float e = eased_page();
		draw_chevron(cv, true, 1 - e, act == t_next);
		draw_chevron(cv, false, e, act == t_prev);
		// Frame along the bottom, stepping down beside the buttons.
		const auto& b0 = items[t_load]; const auto& b2 = items[t_options];
		const float by = float(buttons_y()), bl = float(b0.x0) - 16, br = float(b2.x1) + 16;
		if (bl > 40) {
			const float step = std::min(30.f, bl - 14);
			cv.polyline({{8, by - 12}, {bl - step, by - 12}, {bl - 6, by + button_h - 6}, {bl + 4, by + button_h - 6}}, t_line, 1.2f);
			cv.polyline({{W - 8, by - 12}, {br + step, by - 12}, {br + 6, by + button_h - 6}, {br - 4, by + button_h - 6}}, t_line, 1.2f);
		} else {
			cv.line(8, by - 12, W - 8, by - 12, t_line, 1.2f);
		}
		const auto& b1 = items[t_custom];
		cv.line(float(b1.x0 + b1.x1) / 2, by + button_h + 5, float(b1.x0 + b1.x1) / 2, float(screen_h) - 4, t_line, 1.2f);
		for (int i = t_load; i <= t_options; ++i) draw_button(cv, items[size_t(i)], i == act);
		if (!message.empty()) plain_center(cv, title_note, message, screen_w / 2, int(by) - 34, 0xffff7070u);
	}
	void render(uint32_t* out) {
		const uint32_t gold = 0xffe8c860u;
		switch (screen) {
		case Screen::game:
			game->render(out);
			return;
		case Screen::title:
			draw_background(out, "glue\\title\\title.pcx", std::min(1.f, elapsed_ms / 600.f));
			return;
		case Screen::loading:
			draw_background(out, "glue\\palmm\\backgnd.pcx", 0.35f);
			text_center(out, assets.font16, "Loading...", 320, 230, gold);
			return;
		case Screen::pause: case Screen::save: case Screen::load: case Screen::replays: case Screen::options: case Screen::end_mission: case Screen::objectives:
			if (game) {
				game->render(out);
				shade_rect(out, 0, 0, screen_w, screen_h, 0.35f);
			} else Canvas{out, screen_w, screen_h}.clear(t_bg);
			draw_menu_panel(out, title, 70, 62, screen_w - 70, panel_bottom());
			if (screen == Screen::objectives) {
				wrapped(out, engine ? engine->campaign_objectives() : "", 100, 120, 440, 0xffffffffu);
				draw_buttons(out);
			} else draw_list(out);
			break;
		case Screen::briefing: {
			draw_background(out, "glue\\palnl\\backgnd.pcx", 0.3f);
			const auto& m = port3ds::campaign::missions[current_mission];
			text_center(out, assets.font10, episode_name(mission_episode(current_mission)), 320, 14, 0xffa0a0a0u);
			text_center(out, assets.font16, m.title, 320, 32, gold);
			// Speaker portrait (doubled, as in the briefing room).
			shade_rect(out, 28, 78, 156, 198, 0.3f);
			frame_rect(out, 28, 78, 156, 198, 0xff408040u);
			if (brief.page < brief.portraits.size() && brief.portraits[brief.page] < 110) {
				const auto& px = portrait_pixels(brief.portraits[brief.page]);
				if (!px.empty()) for (int y = 0; y < 112; ++y) for (int x = 0; x < 120; ++x) {
					const uint16_t p = px[(y / 2) * 60 + x / 2];
					if (!(p & 1)) continue;
					out[(82 + y) * screen_w + 32 + x] = 0xff000000u | ((p >> 11 & 31) * 255 / 31) << 16 | ((p >> 6 & 31) * 255 / 31) << 8 | ((p >> 1 & 31) * 255 / 31);
				}
			}
			shade_rect(out, 176, 78, 612, 198, 0.35f);
			frame_rect(out, 176, 78, 612, 198, 0xff408040u);
			text(out, assets.font16, "Objectives", 188, 84, gold);
			wrapped(out, brief.objectives.empty() && engine ? engine->campaign_objectives() : brief.objectives, 188, 108, 410, 0xffffffffu);
			shade_rect(out, 28, 214, 612, 404, 0.35f);
			frame_rect(out, 28, 214, 612, 404, 0xff408040u);
			if (brief.page < brief.pages.size()) {
				std::string page = brief.pages[brief.page];
				const uint32_t shown = (elapsed_ms - brief.page_start) / 25 + 1;
				if (page.size() > shown) page.resize(shown);
				wrapped(out, page, 40, 224, 560, 0xff60ff60u);
				char pg[32]; std::snprintf(pg, sizeof pg, "%u / %zu", brief.page + 1, brief.pages.size());
				text(out, assets.font8, pg, 570, 388, 0xffa0a0a0u);
			}
			draw_buttons(out);
			break;
		}
		case Screen::skirmish:
			draw_create_game(out);
			break;
		case Screen::main:
			draw_title(out);
			break;
		case Screen::result:
			draw_background(out, "glue\\palmm\\backgnd.pcx", 0.3f);
			text_center(out, assets.font16, title, 320, 150, victory ? 0xff60ff60u : 0xffff5050u);
			if (current_mission < port3ds::campaign::count) text_center(out, assets.font10, port3ds::campaign::missions[current_mission].title, 320, 190, gold);
			{
				const auto& f = final_snapshot;
				const unsigned secs = f.frame * 42 / 1000;
				char line[96];
				shade_rect(out, 170, 220, 470, 380, 0.4f);
				frame_rect(out, 170, 220, 470, 380, 0xff408040u);
				const std::pair<const char*, long> rows[] = {
					{"Units produced", long(f.units_completed)}, {"Structures constructed", long(f.buildings_completed)},
					{"Minerals mined", long(f.minerals_gathered)}, {"Vespene gas harvested", long(f.gas_gathered)}};
				int y = 236;
				std::snprintf(line, sizeof line, "%u:%02u:%02u", secs / 3600, secs / 60 % 60, secs % 60);
				text(out, assets.font10, "Game time", 190, y, gold); text(out, assets.font10, line, 450 - assets.font10.width(line), y, 0xffffffffu); y += 26;
				for (auto& r : rows) {
					std::snprintf(line, sizeof line, "%ld", r.second);
					text(out, assets.font10, r.first, 190, y, gold); text(out, assets.font10, line, 450 - assets.font10.width(line), y, 0xffffffffu); y += 26;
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
		draw_cursor(out);
	}
};

}
