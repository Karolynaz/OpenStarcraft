// Menus and match flow for the desktop client: main menu, campaign episodes,
// custom games, save/load, in-game menu, mission briefing and results.
#pragma once
#include "game_screen.h"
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
	enum Kind { none, skirmish, campaign, load } kind = none;
	std::string map;
	unsigned race = 1, mission = 0;
	int opponents[2] = {0, -1}; // native race, 3 random, -1 closed
	port3ds::AiDifficulty difficulty = port3ds::AiDifficulty::medium;
	unsigned game_type = 0;
};

struct MenuItem { std::string label; bool enabled = true; std::string value; };

struct App {
	enum class Screen { title, main, episodes, missions, skirmish, load, options, loading, briefing, game, pause, save, objectives, end_mission, result };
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
		}
		apply_volume();
	}
	void save_settings() {
		std::ofstream f(user_dir + "settings.txt");
		f << "speed " << speed_index << "\nmusic " << music_level << "\nsound " << sound_level << "\n";
	}
	void apply_volume() { audio.music_volume = music_level / 10.f * 0.7f; audio.effects_volume = sound_level / 10.f; }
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
	void show_main() {
		open(Screen::main, "", {{"Campaign"}, {"Custom Game"}, {"Load Game"}, {"Options"}, {"Exit"}}, Screen::main);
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
	void show_episodes() {
		std::vector<MenuItem> list;
		for (unsigned e = 0; e < 7; ++e) list.push_back({episode_name(e)});
		list.push_back({"Back"});
		open(Screen::episodes, "Select Campaign", list, Screen::main);
	}
	void show_missions(unsigned e) {
		episode = e;
		episode_missions.clear();
		std::vector<MenuItem> list;
		bool previous_done = true;
		std::vector<std::string> chapters;
		for (unsigned i = 0; i < port3ds::campaign::count; ++i) {
			if (mission_episode(i) != e) continue;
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
		open(Screen::missions, episode_name(e), list, Screen::episodes);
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
		}
		if (!ok || !engine->ready()) {
			error_text = engine->error() && *engine->error() ? engine->error() : (error_text.empty() ? "The game could not be started." : error_text);
			engine.reset();
			show_main();
			message = error_text;
			return;
		}
		if (r.kind != LaunchRequest::load) engine->start_recording(session.c_str());
		current = r;
		game.reset(new GameScreen(assets, *engine));
		game->play_named = [this](const std::string& n) { audio.play_named(n); };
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
		case Screen::main:
			if (index == 0) show_episodes();
			else if (index == 1) { selected = 0; show_skirmish(); selected = 6; }
			else if (index == 2) show_slots(false);
			else if (index == 3) show_options(Screen::main);
			else quit = true;
			break;
		case Screen::episodes:
			if (index == 7) show_main(); else show_missions(unsigned(index));
			break;
		case Screen::missions:
			if (index >= int(episode_missions.size())) { show_episodes(); break; }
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
		case Screen::save:
			if (index >= 8) show_pause(); else save_slot(unsigned(index));
			break;
		case Screen::options:
			if (index == 0) speed_index = (speed_index + 1) % 7;
			else if (index == 1) music_level = (music_level + 1) % 11;
			else if (index == 2) sound_level = (sound_level + 1) % 11;
			else if (index == 3) { if (auto* w = window()) SDL_SetWindowFullscreen(w, (SDL_GetWindowFlags(w) & SDL_WINDOW_FULLSCREEN_DESKTOP) ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP); }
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
		case Screen::episodes: show_main(); break;
		case Screen::missions: show_episodes(); break;
		case Screen::skirmish: show_main(); break;
		case Screen::load: if (game) show_pause(); else show_main(); break;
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
		(void)x;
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
		if (screen == Screen::game && game) {
			switch (e.type) {
			case SDL_MOUSEBUTTONDOWN: game->mouse_down(e.button.button, e.button.x, e.button.y, now, SDL_GetModState() & KMOD_SHIFT); break;
			case SDL_MOUSEBUTTONUP: game->mouse_up(e.button.button, e.button.x, e.button.y, now); break;
			case SDL_MOUSEMOTION: game->mouse_move(e.motion.x, e.motion.y); break;
			case SDL_KEYDOWN:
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
		switch (e.type) {
		case SDL_MOUSEMOTION: hover = hit_item(e.motion.x, e.motion.y); break;
		case SDL_MOUSEBUTTONDOWN:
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
	bool focused = true;

	// ---- Simulation ---------------------------------------------------------
	void update(float dt, uint64_t now, bool headless) {
		elapsed_ms += uint32_t(dt * 1000);
		audio.poll();
		if (screen == Screen::loading) { if (++load_frames >= 2) finish_launch(); return; }
		if (screen == Screen::title && elapsed_ms > 4000) screen = Screen::main;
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
		while (tick_debt >= 1 && ticks < 8) {
			engine->tick();
			tick_debt -= 1; ++ticks;
		}
		if (tick_debt > 4) tick_debt = 4;
		if (ticks) game->refresh_card_if_needed();
		play_sounds();
		follow_cinematic();
		check_result(now);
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
		f.draw(s, x + 1, y + 1, [&](int px, int py, uint8_t a) { if (px >= 0 && py >= 0 && px < screen_w && py < screen_h) blend(out[py * screen_w + px], 0xff000000u, a); });
		f.draw(s, x, y, [&](int px, int py, uint8_t a) { if (px >= 0 && py >= 0 && px < screen_w && py < screen_h) blend(out[py * screen_w + px], color, a); });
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
	void draw_list(uint32_t* out) {
		const uint32_t gold = 0xffe8c860u, hi = 0xffffffffu, off = 0xff707070u, value = 0xff60d8ffu;
		for (int i = scroll; i < int(items.size()) && i < scroll + visible_rows(); ++i) {
			const auto& it = items[i];
			const int y = item_y(i);
			const bool active = i == selected || i == hover;
			if (active && it.enabled) shade_rect(out, 90, y - 3, 550, y + row_h() - 5, 0.55f);
			const uint32_t c = !it.enabled ? off : active ? hi : gold;
			if (it.value.empty()) text_center(out, assets.font16, it.label, 320, y, c);
			else {
				text(out, assets.font16, it.label, 110, y, c);
				std::string v = it.value;
				while (assets.font10.width(v) > 300 && v.size() > 4) v = "..." + v.substr(4);
				text(out, assets.font10, v, 530 - assets.font10.width(v), y + 4, it.enabled ? value : off);
			}
		}
		if (scroll > 0) text_center(out, assets.font10, "^", 320, menu_top() - 18, gold);
		if (scroll + visible_rows() < int(items.size())) text_center(out, assets.font10, "v", 320, item_y(scroll + visible_rows()), gold);
	}
	void draw_buttons(uint32_t* out) {
		for (int i = 0; i < int(items.size()); ++i) {
			const int bx = 200 + i * 130;
			const bool active = i == selected || i == hover;
			shade_rect(out, bx, 420, bx + 110, 446, active ? 0.3f : 0.55f);
			frame_rect(out, bx, 420, bx + 110, 446, active ? 0xff60ff60u : 0xff408040u);
			text_center(out, assets.font10, items[i].label, bx + 55, 427, active ? 0xffffffffu : 0xffe8c860u);
		}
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
		case Screen::pause: case Screen::save: case Screen::load: case Screen::options: case Screen::end_mission: case Screen::objectives:
			if (game) {
				game->render(out);
				shade_rect(out, 0, 0, screen_w, screen_h, 0.45f);
				shade_rect(out, 70, 60, 570, 440, 0.4f);
				frame_rect(out, 70, 60, 570, 440, 0xff408040u);
			} else draw_background(out, "glue\\palmm\\backgnd.pcx", 0.4f);
			text_center(out, assets.font16, title, 320, 76, gold);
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
			draw_background(out, "glue\\palmm\\backgnd.pcx", screen == Screen::main ? 1.f : 0.4f);
			if (screen == Screen::main) {
				text_center(out, assets.font16, "OpenBW for macOS", 320, 160, gold);
			} else text_center(out, assets.font16, title, 320, 70, gold);
			draw_list(out);
			if (!message.empty()) wrapped(out, message, 80, 440, 480, 0xffff7070u);
			break;
		}
		draw_cursor(out);
	}
};

}
