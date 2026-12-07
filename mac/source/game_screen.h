// In-game screen in the original 640x480 PC layout: map view with the race
// console overlay, minimap, selection panel, portrait and 3x3 command card.
#pragma once
#include "pc_assets.h"
#include "engine.h"
#include <SDL.h>
#include <algorithm>
#include <cmath>
#include <memory>
#include <string>

namespace pc {
using namespace bwgame;

constexpr int screen_w = 640, screen_h = 480;

struct Assets {
	Loader load;
	image_data img;
	std::array<tileset_image_data, 8> tilesets;
	std::array<Pcx, 3> consoles; // zerg, terran, protoss
	Pcx tfontgam;
	Font font8, font10, font16;
	std::vector<std::pair<std::string, char>> hotkeys;
	bool ready = false;
	std::string error;
	bool init(const std::string& root) {
		try {
			using files_t = decltype(data_loading::data_files_directory(""));
			auto files = std::make_shared<files_t>(data_loading::data_files_directory(root.c_str()));
			load = [files](a_vector<uint8_t>& d, a_string name) { (*files)(d, std::move(name)); };
			load_image_data(img, load);
			for (size_t i = 0; i != 8; ++i) load_tileset_image_data(tilesets[i], i, load);
		} catch (const std::exception& e) { error = e.what(); return false; }
		consoles[0] = load_pcx(load, "game\\zconsole.pcx");
		consoles[1] = load_pcx(load, "game\\tconsole.pcx");
		consoles[2] = load_pcx(load, "game\\pconsole.pcx");
		tfontgam = load_pcx(load, "game\\tfontgam.pcx");
		{
			// Button strings in stat_txt.tbl start with their hotkey, then a
			// type byte, e.g. "M\x01Train <M>arine".
			string_table_data tbl;
			if (try_load(load, tbl.data, "rez\\stat_txt.tbl") && tbl.data.size() > 2) {
				const size_t count = size_t(tbl.data[0] | tbl.data[1] << 8);
				for (size_t i = 1; i <= count; ++i) {
					const std::string str = tbl[i];
					if (str.size() < 4 || str[1] < 1 || str[1] > 8 || str.find('<') == std::string::npos) continue;
					const char key = char(std::toupper((unsigned char)str[0]));
					if (key < 'A' || key > 'Z') continue;
					std::string text;
					for (size_t j = 2; j < str.size(); ++j) {
						const unsigned char c = (unsigned char)str[j];
						if (c == '<' || c == '>') continue;
						if (c < 32) { if (!text.empty()) break; continue; }
						text += char(std::tolower(c));
					}
					hotkeys.emplace_back(text, key);
				}
			}
		}
		font8 = Font(9, false);
		font10 = Font(11, false);
		font16 = Font(16, true);
		ready = true;
		return true;
	}
};

enum TextColor : uint32_t { text_normal = 0xffd0f0d0u, text_yellow = 0xfff0d050u, text_white = 0xffffffffu, text_grey = 0xffa0a0a0u, text_red = 0xffff5040u, text_green = 0xff40f040u };

struct MapView : ui_functions {
	explicit MapView(state& s) : ui_functions(s) {}
};

struct Button { port3ds::MenuOption option; int x = 0, y = 0; char hotkey = 0; };

struct GameScreen {
	Assets& assets;
	port3ds::Engine& engine;
	std::unique_ptr<MapView> view;
	unsigned race = 1;
	int cam_x = 0, cam_y = 0;
	int mouse_x = 320, mouse_y = 240;
	bool dragging = false, minimap_drag = false, drag_shift = false;
	bool watching = false; // replay viewer: camera only, no orders or selection
	bool typing = false; std::string typed;
	int drag_x = 0, drag_y = 0;
	// Command card state.
	port3ds::OptionPage page = port3ds::OptionPage::primary;
	bool sub_page = false;
	unsigned card_page = 0;
	std::array<Button, 9> card{};
	unsigned card_count = 0;
	unsigned target_code = 0;
	bool targeting = false, placing = false;
	std::string status, tooltip;
	uint32_t status_until = 0;
	uint64_t last_click_ms = 0;
	int last_click_x = 0, last_click_y = 0;
	std::array<uint64_t, 10> group_tap{};
	uint32_t anim_ms = 0;
	struct Spot { int x = 0, y = 0; bool set = false; };
	std::array<Spot, 3> locations{};
	std::vector<uint8_t> frame8 = std::vector<uint8_t>(screen_w * screen_h);

	GameScreen(Assets& a, port3ds::Engine& e) : assets(a), engine(e) {}
	std::function<void(const std::string&)> play_named;
	// The original advisor: text and the race's voice line.
	bool advise(unsigned code) {
		const auto s = engine.shortage(code);
		if (s == port3ds::Engine::Shortage::none) return false;
		static const char* text[3][3] = {
			{"Not enough minerals...mine more minerals.", "Not enough Vespene Gas...harvest more gas.", "Too many underlings...create more Overlords."},
			{"Not enough minerals.", "Insufficient Vespene Gas.", "Additional Supply Depots required."},
			{"You have not enough minerals.", "You require more Vespene Gas.", "You must construct additional Pylons."}};
		static const char* files[3] = {"Zerg\\Advisor\\ZAdErr0%d.WAV", "Terran\\Advisor\\TAdErr0%d.WAV", "Protoss\\Advisor\\PAdErr0%d.WAV"};
		const int k = int(s) - 1;
		say(text[race][k]);
		char name[64]; std::snprintf(name, sizeof name, files[race], k);
		if (play_named) play_named(name);
		return true;
	}

	state& st() const { return *const_cast<state*>(static_cast<const state*>(engine.native_state())); }
	int map_w() const { return int(st().game->map_width); }
	int map_h() const { return int(st().game->map_height); }

	void attach() {
		view.reset(new MapView(st()));
		view->img = assets.img;
		view->all_tileset_img = assets.tilesets;
		view->tileset_img = assets.tilesets.at(st().game->tileset_index);
		uint32_t seed = 0x1234567;
		for (auto& v : view->creep_random_tile_indices) {
			seed = seed * 22695477 + 1;
			const unsigned r = (seed >> 16) & 0x7fff;
			seed = seed * 22695477 + 1;
			const unsigned r2 = (seed >> 16) & 0x7fff;
			v = uint8_t(r % 100 < 4 ? 6 + r2 % 7 : r2 % 6);
		}
		view->screen_width = view->view_width = screen_w;
		view->screen_height = view->view_height = screen_h;
		view->view_scale = fp16::integer(1);
		view->fog_player = engine.fog_enabled() ? 0 : -1;
		{
			const auto& wpe = view->tileset_img.wpe;
			auto nearest = [&](int r, int g, int b) {
				int best = 0, best_d = 1 << 30;
				for (int i = 1; i < 256; ++i) {
					const int dr = wpe[i * 4] - r, dg = wpe[i * 4 + 1] - g, db = wpe[i * 4 + 2] - b, d = dr * dr + dg * dg + db * db;
					if (d < best_d) best_d = d, best = i;
				}
				return uint8_t(best);
			};
			view->local_player = 0;
			view->ring_own = nearest(16, 252, 24);
			view->ring_neutral = nearest(252, 252, 56);
			view->ring_enemy = nearest(244, 4, 4);
		}
		view->minimap_x = 6;
		view->minimap_bottom = 4;
		const int largest = std::max(int(st().game->map_tile_width), int(st().game->map_tile_height));
		view->minimap_scale = largest / 128.0;
		race = engine.snapshot(false, false).human_race;
		if (race > 2) race = 1;
		// Centre on the player's first unit.
		port3ds::UnitView units[64];
		const auto n = engine.visible_units(units, 64);
		for (size_t i = 0; i < n; ++i)
			if (units[i].owner == 0) { center_on(units[i].x, units[i].y); break; }
		refresh_card();
	}

	void center_on(int x, int y) {
		cam_x = x - screen_w / 2;
		cam_y = y - (screen_h - 160) / 2;
		clamp_camera();
	}
	void clamp_camera() {
		cam_x = std::max(0, std::min(cam_x, map_w() - screen_w));
		cam_y = std::max(0, std::min(cam_y, map_h() - (screen_h - 108)));
	}
	int world_x(int sx) const { return cam_x + sx; }
	int world_y(int sy) const { return cam_y + sy; }

	// Areas of the console that capture the mouse instead of the map.
	bool in_console(int x, int y) const {
		const auto& c = assets.consoles[race];
		if (!c.valid() || x < 0 || y < 0 || x >= c.width || y >= c.height) return y >= 400;
		return c.at(x, y) != 0;
	}
	rect minimap_area() const { return view ? const_cast<MapView&>(*view).get_minimap_area() : rect{}; }
	bool in_minimap(int x, int y) const {
		auto a = minimap_area();
		return x >= a.from.x && y >= a.from.y && x < a.to.x && y < a.to.y;
	}
	void minimap_world(int x, int y, int& wx, int& wy) const {
		auto a = minimap_area();
		const int w = std::max(1, a.to.x - a.from.x), h = std::max(1, a.to.y - a.from.y);
		wx = std::max(0, std::min(x - a.from.x, w - 1)) * map_w() / w;
		wy = std::max(0, std::min(y - a.from.y, h - 1)) * map_h() / h;
	}

	void say(const std::string& s, uint32_t ms = 3000) { status = s; status_until = anim_ms + ms; }

	// ---- Command card -------------------------------------------------------
	char pick_hotkey(const char* label, const std::array<Button, 9>& used, unsigned count) const {
		std::string s = label;
		while (!s.empty() && s[0] == ' ') s.erase(0, 1);
		if (s.rfind("x ", 0) == 0) s = s.substr(2);
		while (!s.empty() && s[0] == ' ') s.erase(0, 1);
		auto taken = [&](char c) { for (unsigned i = 0; i < count; ++i) if (used[i].hotkey == c) return true; return false; };
		{
			// Drop a trailing "minerals/gas" cost, then match the original button text.
			std::string name = s;
			const auto sp = name.find_last_of(' ');
			if (sp != std::string::npos && name.find('/', sp) != std::string::npos) name.resize(sp);
			for (auto& c : name) c = char(std::tolower((unsigned char)c));
			static const char* verbs[] = {"train ", "build ", "research ", "upgrade ", "morph to ", "mutate into ", "warp in ", "evolve ", "develop ", "use ", "", nullptr};
			for (const char** v = verbs; *v; ++v)
				for (const auto& h : assets.hotkeys)
					if (h.first == std::string(*v) + name && !taken(h.second)) return h.second;
			for (const auto& h : assets.hotkeys)
				if (name.size() > 3 && h.first.size() >= name.size() && h.first.compare(h.first.size() - name.size(), name.size(), name) == 0 && !taken(h.second)) return h.second;
		}
		bool word = true;
		for (char ch : s) {
			const char c = char(std::toupper((unsigned char)ch));
			if (word && c >= 'A' && c <= 'Z' && !taken(c)) return c;
			word = ch == ' ' || ch == '/' || ch == '(';
		}
		for (char ch : s) { const char c = char(std::toupper((unsigned char)ch)); if (c >= 'A' && c <= 'Z' && !taken(c)) return c; }
		return 0;
	}
	void add_button(const port3ds::MenuOption& o, unsigned slot, char key = 0) {
		if (card_count >= 9 || slot >= 9) return;
		auto& b = card[card_count];
		b.option = o;
		b.x = 505 + int(slot % 3) * 46;
		b.y = 358 + int(slot / 3) * 40;
		b.hotkey = key ? key : pick_hotkey(o.label, card, card_count);
		++card_count;
	}
	static constexpr unsigned rally_code = 0xffff0004, rally_icon = 286;
	void refresh_card() {
		card_count = 0;
		if (watching) return;
		const auto sel = engine.selection_summary();
		if (!sel.count || !sel.own) return;
		port3ds::MenuOption all[64];
		auto back = [&]() {
			port3ds::MenuOption o; std::snprintf(o.label, sizeof o.label, "Cancel"); o.code = 0xfffffff0; o.enabled = true; o.icon = 236;
			add_button(o, 8, 27);
		};
		if (sub_page) {
			const unsigned total = engine.options(page, all, 64);
			const unsigned per = total > 8 ? 7 : 8, pages = std::max(1u, (total + per - 1) / per);
			card_page %= pages;
			for (unsigned i = card_page * per, slot = 0; i < total && slot < per; ++i, ++slot) add_button(all[i], slot);
			if (pages > 1) { port3ds::MenuOption o; std::snprintf(o.label, sizeof o.label, "More"); o.code = 0xffff0003; o.enabled = true; o.icon = 253; add_button(o, 7); }
			back();
			return;
		}
		if (sel.production) {
			port3ds::MenuOption extra[32];
			unsigned total = engine.options(port3ds::OptionPage::primary, all, 64);
			const unsigned n = engine.options(port3ds::OptionPage::secondary, extra, 32);
			for (unsigned i = 0; i < n && total < 64; ++i) {
				bool dup = false;
				for (unsigned j = 0; j < total; ++j) dup |= all[j].code == extra[i].code;
				if (!dup) all[total++] = extra[i];
			}
			const unsigned per = total > 9 ? 8 : 9, pages = std::max(1u, (total + per - 1) / per);
			card_page %= pages;
			for (unsigned i = card_page * per, slot = 0; i < total && slot < per; ++i, ++slot) add_button(all[i], slot);
			if (pages > 1) { port3ds::MenuOption o; std::snprintf(o.label, sizeof o.label, "More"); o.code = 0xffff0003; o.enabled = true; o.icon = 253; add_button(o, 8); }
			// Buildings that train units get Set Rally Point (slot 7, or the
			// first free slot when the page is full up to there).
			bool trains = false;
			for (unsigned i = 0; i < total; ++i) {
				const auto k = port3ds::OptionKind(all[i].code >> 16);
				trains |= k == port3ds::OptionKind::train || k == port3ds::OptionKind::larvae;
			}
			if (trains) {
				port3ds::MenuOption r; std::snprintf(r.label, sizeof r.label, "Set Rally Point"); r.code = rally_code; r.enabled = true; r.target = true; r.icon = rally_icon;
				bool used[9] = {};
				bool r_taken = false;
				for (unsigned i = 0; i < card_count; ++i) { used[(card[i].y - 358) / 40 * 3 + (card[i].x - 505) / 46] = true; r_taken |= card[i].hotkey == 'R'; }
				int slot = !used[7] ? 7 : -1;
				for (int i = 0; slot < 0 && i < 9; ++i) if (!used[i]) slot = i;
				if (slot >= 0) add_button(r, unsigned(slot), r_taken ? 0 : 'R');
			}
			return;
		}
		port3ds::MenuOption move[4];
		engine.movement_options(move);
		// Original order: Move, Stop, Attack / Patrol, Hold (workers: Repair,
		// Gather, Return Cargo) / abilities or the two build pages.
		std::snprintf(move[0].label, sizeof move[0].label, "Move");
		std::snprintf(move[3].label, sizeof move[3].label, "Attack");
		add_button(move[0], 0, 'M');
		add_button(move[2], 1, 'S');
		add_button(move[3], 2, 'A');
		auto order = [&](const char* label, bwgame::Orders o, unsigned icon, bool target) {
			port3ds::MenuOption r; std::snprintf(r.label, sizeof r.label, "%s", label);
			r.code = port3ds::option_code(port3ds::OptionKind::order, unsigned(o)); r.icon = icon; r.target = target; r.enabled = move[0].enabled;
			return r;
		};
		if (sel.workers_only) {
			port3ds::UnitView first[1];
			const unsigned type = engine.selected_units(first, 1) ? first[0].type : 7;
			if (type == 7) add_button(order("Repair", bwgame::Orders::Repair, 232, true), 3, 'R');
			add_button(order("Gather", bwgame::Orders::Harvest1, 231, true), 4, 'G');
			add_button(order("Return Cargo", bwgame::Orders::ReturnMinerals, 233, false), 5, 'C');
			// Build pages: Terran 234/235, Zerg mutations 257/258, Protoss 272/273.
			const unsigned basic = type == 41 ? 257 : type == 64 ? 272 : 234;
			port3ds::MenuOption b; std::snprintf(b.label, sizeof b.label, type == 41 ? "Basic Mutation" : "Build Structure"); b.code = 0xffff0001; b.enabled = true; b.icon = basic;
			port3ds::MenuOption a; std::snprintf(a.label, sizeof a.label, type == 41 ? "Advanced Mutation" : "Build Advanced Structure"); a.code = 0xffff0002; a.enabled = true; a.icon = basic + 1;
			add_button(b, 6, 'B');
			add_button(a, 7, 'V');
			return;
		}
		add_button(move[1], 3, 'P');
		const unsigned hold_code = port3ds::option_code(port3ds::OptionKind::order, unsigned(bwgame::Orders::HoldPosition));
		if (move[0].enabled) add_button(order("Hold Position", bwgame::Orders::HoldPosition, 255, false), 4, 'H');
		const unsigned first_slot = move[0].enabled ? 5 : 4;
		port3ds::MenuOption raw[64];
		const unsigned raw_total = engine.abilities(raw, 64);
		unsigned total = 0;
		for (unsigned i = 0; i < raw_total; ++i) if (raw[i].code != hold_code) all[total++] = raw[i];
		const unsigned room = 9 - first_slot;
		const unsigned per = total > room ? room - 1 : room, pages = std::max(1u, (total + per - 1) / per);
		card_page %= pages;
		for (unsigned i = card_page * per, slot = first_slot; i < total && slot < first_slot + per; ++i, ++slot) add_button(all[i], slot);
		if (pages > 1) { port3ds::MenuOption o; std::snprintf(o.label, sizeof o.label, "More"); o.code = 0xffff0003; o.enabled = true; o.icon = 253; add_button(o, 8); }
	}
	uint64_t card_revision = ~0ull;
	void refresh_card_if_needed() {
		if (engine.view_revision() == card_revision) return;
		card_revision = engine.view_revision();
		refresh_card();
	}
	void cancel_modes() { targeting = placing = false; target_code = 0; }
	void use_button(const Button& b) {
		const auto& o = b.option;
		if (o.code == 0xfffffff0) { sub_page = false; card_page = 0; cancel_modes(); refresh_card(); return; }
		if (o.code == 0xffff0003) { ++card_page; refresh_card(); return; }
		if (o.code == 0xffff0001 || o.code == 0xffff0002) {
			page = o.code == 0xffff0001 ? port3ds::OptionPage::basic : port3ds::OptionPage::advanced;
			sub_page = true; card_page = 0; refresh_card(); return;
		}
		if (!o.enabled) { if (!advise(o.code)) say(engine.command_status()[0] ? engine.command_status() : "Unavailable"); return; }
		const auto kind = port3ds::OptionKind(o.code >> 16);
		if (kind == port3ds::OptionKind::build) { placing = true; targeting = false; target_code = o.code; return; }
		if (o.target) { targeting = true; placing = false; target_code = o.code; return; }
		const bool queue = SDL_GetModState() & KMOD_SHIFT;
		const bool ok = engine.perform(o.code | (queue ? port3ds::Engine::queued_option : 0u), world_x(mouse_x), world_y(mouse_y));
		if (ok || !advise(o.code)) report();
		refresh_card();
	}
	void report() {
		const char* s = engine.command_status();
		if (s && *s) say(s);
	}

	// ---- Input --------------------------------------------------------------
	void select_click(int sx, int sy, bool similar) {
		const int wx = world_x(sx), wy = world_y(sy);
		if (similar) engine.select_similar(wx, wy, cam_x, cam_y, screen_w, screen_h - 108);
		else engine.select(wx, wy);
		sub_page = false; card_page = 0; refresh_card();
	}
	void issue_target(int wx, int wy) {
		if (placing || targeting) {
			// Shift queues the order behind the current ones (not buildings,
			// which the original never queues).
			const bool queue = !placing && (SDL_GetModState() & KMOD_SHIFT);
			if (target_code == rally_code) {
				// The building's own right-click order sets the rally point.
				const bool ok = engine.command(port3ds::Command::context, wx, wy);
				say(ok ? "Rally point set" : engine.command_status());
				cancel_modes(); refresh_card(); return;
			}
			const bool ok = engine.perform(target_code | (queue ? port3ds::Engine::queued_option : 0u), wx, wy);
			if (ok || !advise(target_code)) report();
			if (ok || !placing) cancel_modes();
			if (ok) { sub_page = false; card_page = 0; }
			refresh_card();
			return;
		}
	}
	void mouse_down(int button, int x, int y, uint64_t now_ms, bool shift) {
		mouse_x = x; mouse_y = y;
		if (watching) {
			if (button == SDL_BUTTON_LEFT && in_minimap(x, y)) { int wx, wy; minimap_world(x, y, wx, wy); minimap_drag = true; center_on(wx, wy); }
			return;
		}
		if (button == SDL_BUTTON_LEFT) {
			for (unsigned i = 0; i < card_count; ++i) {
				const auto& b = card[i];
				if (x >= b.x && y >= b.y && x < b.x + 36 && y < b.y + 34) { use_button(b); return; }
			}
			{
				const auto info = engine.selection_info();
				if (info.valid && info.count == 1 && info.own && info.work == port3ds::WorkKind::training && info.queue_count > 1 && y >= 432 && y < 466 && x >= 250 && x < 250 + 5 * 38) {
					engine.cancel_selected_work(unsigned((x - 250) / 38)); report(); return;
				}
			}
			{
				// Group panel: click a wireframe to select only that unit,
				// shift+click to drop it from the group.
				const auto info = engine.selection_info();
				if (info.valid && info.count > 1 && x >= 168 && x < 168 + 6 * 38 && y >= 396 && y < 396 + 2 * 38) {
					port3ds::UnitView units[12];
					const auto n = engine.selected_units(units, 12);
					const size_t i = size_t((x - 168) / 38) * 2 + size_t((y - 396) / 38);
					if (i < n) {
						if (shift) engine.toggle_select(units[i].x, units[i].y);
						else engine.select(units[i].x, units[i].y);
						sub_page = false; card_page = 0; refresh_card();
					}
					return;
				}
			}
			if (in_minimap(x, y)) {
				int wx, wy; minimap_world(x, y, wx, wy);
				if (placing || targeting) { issue_target(wx, wy); return; }
				minimap_drag = true; center_on(wx, wy); return;
			}
			if (in_console(x, y)) return;
			if (placing || targeting) { issue_target(world_x(x), world_y(y)); return; }
			dragging = true; drag_x = x; drag_y = y; drag_shift = shift;
			(void)now_ms;
		} else if (button == SDL_BUTTON_RIGHT) {
			if (placing || targeting) { cancel_modes(); return; }
			int wx, wy;
			if (in_minimap(x, y)) minimap_world(x, y, wx, wy);
			else if (in_console(x, y)) return;
			else { wx = world_x(x); wy = world_y(y); }
			engine.command(port3ds::Command::context_engage, wx, wy, shift);
			report();
		}
	}
	void mouse_up(int button, int x, int y, uint64_t now_ms) {
		mouse_x = x; mouse_y = y;
		if (button != SDL_BUTTON_LEFT) return;
		minimap_drag = false;
		if (!dragging) return;
		dragging = false;
		if (std::abs(x - drag_x) + std::abs(y - drag_y) > 6) {
			const int x0 = std::min(x, drag_x), y0 = std::min(y, drag_y);
			if (drag_shift) engine.add_area(world_x(x0), world_y(y0), std::abs(x - drag_x), std::abs(y - drag_y));
			else engine.select_area(world_x(x0), world_y(y0), std::abs(x - drag_x), std::abs(y - drag_y));
			sub_page = false; card_page = 0; refresh_card();
			return;
		}
		const bool dbl = now_ms - last_click_ms < 350 && std::abs(x - last_click_x) + std::abs(y - last_click_y) < 8;
		const bool ctrl = SDL_GetModState() & (KMOD_CTRL | KMOD_GUI);
		if (drag_shift && !dbl && !ctrl) {
			engine.toggle_select(world_x(x), world_y(y));
			sub_page = false; card_page = 0; refresh_card();
		} else select_click(x, y, dbl || ctrl);
		last_click_ms = now_ms; last_click_x = x; last_click_y = y;
	}
	void mouse_move(int x, int y) {
		mouse_x = x; mouse_y = y;
		if (minimap_drag) { int wx, wy; minimap_world(x, y, wx, wy); center_on(wx, wy); }
	}
	bool key_down(SDL_Keycode key, uint16_t mod, uint64_t now_ms) {
		const bool ctrl = mod & (KMOD_CTRL | KMOD_GUI);
		if (watching) { if (key == SDLK_TAB) view->minimap_terrain = !view->minimap_terrain; return true; }
		if (key == SDLK_ESCAPE && (placing || targeting || sub_page)) { cancel_modes(); sub_page = false; refresh_card(); return true; }
		if (key >= SDLK_0 && key <= SDLK_9) {
			const unsigned slot = unsigned(key - SDLK_0);
			if (ctrl) { if (engine.store_group(slot)) say("Group " + std::to_string(slot) + " assigned"); return true; }
			int cx = 0, cy = 0;
			if (engine.recall_group(slot, &cx, &cy)) {
				if (now_ms - group_tap[slot] < 400) center_on(cx, cy);
				group_tap[slot] = now_ms;
				sub_page = false; card_page = 0; refresh_card();
			}
			return true;
		}
		if (key == SDLK_SPACE) {
			const auto alert = engine.latest_alert();
			if (alert.frame) center_on(alert.x, alert.y);
			return true;
		}
		if (key == SDLK_TAB) { view->minimap_terrain = !view->minimap_terrain; return true; }
		if (key >= SDLK_F2 && key <= SDLK_F4) {
			auto& spot = locations[size_t(key - SDLK_F2)];
			if (mod & KMOD_SHIFT) { spot = {cam_x, cam_y, true}; say("Screen location saved"); }
			else if (spot.set) { cam_x = spot.x; cam_y = spot.y; clamp_camera(); }
			return true;
		}
		if (ctrl) return false;
		if (key >= SDLK_a && key <= SDLK_z) {
			const char c = char('A' + (key - SDLK_a));
			for (unsigned i = 0; i < card_count; ++i) if (card[i].hotkey == c) { use_button(card[i]); return true; }
		}
		return false;
	}
	void scroll(float dt, const uint8_t* keys, bool focused) {
		const float speed = 900.f * dt;
		float dx = 0, dy = 0;
		if (keys[SDL_SCANCODE_LEFT]) dx -= speed;
		if (keys[SDL_SCANCODE_RIGHT]) dx += speed;
		if (keys[SDL_SCANCODE_UP]) dy -= speed;
		if (keys[SDL_SCANCODE_DOWN]) dy += speed;
		if (focused && !dragging) {
			if (mouse_x <= 1) dx -= speed; else if (mouse_x >= screen_w - 2) dx += speed;
			if (mouse_y <= 1) dy -= speed; else if (mouse_y >= screen_h - 2) dy += speed;
		}
		cam_x += int(dx); cam_y += int(dy);
		clamp_camera();
	}

	// ---- Drawing ------------------------------------------------------------
	uint32_t* rgba = nullptr;
	void text8(const Font& f, const std::string& s, int x, int y, TextColor color) {
		draw_text(rgba, screen_w, screen_h, f, s, x, y, color);
	}
	void text8_center(const Font& f, const std::string& s, int cx, int y, TextColor color) { text8(f, s, cx - f.width(s) / 2, y, color); }

	void draw_world() {
		auto& v = *view;
		v.screen_pos = xy(cam_x, cam_y);
		v.current_selection.clear();
		unsigned ids[port3ds::Engine::unit_capacity];
		const auto n = engine.selected_indices(ids, port3ds::Engine::unit_capacity);
		for (size_t i = 0; i < n; ++i)
			if (auto* u = st().units_container.try_get(ids[i])) v.current_selection.push_back(v.get_unit_id(u));
		uint8_t* d = frame8.data();
		v.draw_tiles(d, screen_w);
		v.draw_sprites(d, screen_w);
		if (v.fog_player >= 0) v.draw_fog(d, screen_w);
		if (placing) {
			// Ghost of the building under the cursor, drawn every other pixel.
			const unsigned type = target_code & 0xffff;
			const auto p = engine.placement_unit(type, world_x(mouse_x), world_y(mouse_y));
			if (p.width && type < 228) {
				const auto* ut = v.get_unit_type(UnitTypes(type));
				if (ut && ut->flingy && ut->flingy->sprite && ut->flingy->sprite->image) {
					const auto* grp = v.global_st.image_grp[size_t(ut->flingy->sprite->image->id)];
					if (grp && !grp->frames.empty()) {
						const int cx = p.x + p.width / 2 - cam_x, cy = p.y + p.height / 2 - cam_y;
						int n = 0;
						blit_grp(*grp, 0, cx - int(grp->width / 2), cy - int(grp->height / 2), d, screen_w, screen_w, screen_h,
							[&](uint8_t c) { return uint8_t((++n & 1) ? c : 0); });
					}
				}
			}
		}
		if (dragging && std::abs(mouse_x - drag_x) + std::abs(mouse_y - drag_y) > 6) {
			rect r{{std::min(drag_x, mouse_x), std::min(drag_y, mouse_y)}, {std::max(drag_x, mouse_x), std::max(drag_y, mouse_y)}};
			v.line_rectangle(d, screen_w, r, 117);
		}
	}
	void draw_console() {
		const auto& c = assets.consoles[race];
		if (c.valid()) {
			for (int y = 0; y < std::min(c.height, screen_h); ++y)
				for (int x = 0; x < std::min(c.width, screen_w); ++x)
					if (uint8_t p = c.at(x, y)) frame8[y * screen_w + x] = p;
		}
		view->draw_minimap(frame8.data(), screen_w);
	}
	// Attack ping on the minimap: a red square closing in on the spot for
	// three seconds, then a blinking dot until ten seconds have passed.
	void draw_alert_ping() {
		const auto alert = engine.latest_alert();
		const unsigned now = engine.frame();
		if (!alert.frame || now < alert.frame || now - alert.frame >= 24 * 10) return;
		const auto a = minimap_area();
		const int w = a.to.x - a.from.x, h = a.to.y - a.from.y;
		if (w <= 0 || h <= 0) return;
		const int px = a.from.x + alert.x * w / std::max(1, map_w()), py = a.from.y + alert.y * h / std::max(1, map_h());
		const uint32_t red = 0xffff3020u;
		auto put = [&](int x, int y) { if (x >= a.from.x && y >= a.from.y && x < a.to.x && y < a.to.y) rgba[y * screen_w + x] = red; };
		const unsigned age = now - alert.frame;
		if (age < 72) {
			const int r = 3 + int(72 - age) * 20 / 72;
			for (int i = -r; i <= r; ++i) { put(px + i, py - r); put(px + i, py + r); put(px - r, py + i); put(px + r, py + i); }
		}
		if ((age / 6) % 2 == 0) for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) put(px + x, py + y);
	}
	void draw_texts() {
		const auto snap = engine.snapshot(false, true);
		char buf[64];
		draw_alert_ping();
		// Resources, top right (icons are drawn later in colour).
		std::snprintf(buf, sizeof buf, "%d", snap.minerals); text8(assets.font10, buf, 452, 3, text_normal);
		std::snprintf(buf, sizeof buf, "%d", snap.gas); text8(assets.font10, buf, 520, 3, text_normal);
		std::snprintf(buf, sizeof buf, "%d/%d", snap.supply, snap.supply_max);
		text8(assets.font10, buf, 588, 3, snap.supply > snap.supply_max ? text_red : text_normal);
		// Selection panel.
		const auto info = engine.selection_info();
		if (info.valid && info.count == 1) {
			text8_center(assets.font10, info.name, 320, 392, text_normal);
			if (info.max_hp > 0) {
				std::snprintf(buf, sizeof buf, "%d/%d", info.hp, info.max_hp);
				const int pct = info.max_hp ? info.hp * 100 / info.max_hp : 100;
				text8_center(assets.font8, buf, 204, 458, pct > 66 ? text_green : pct > 33 ? text_yellow : text_red);
			}
			if (info.max_shields > 0) { std::snprintf(buf, sizeof buf, "%d/%d", info.shields, info.max_shields); text8_center(assets.font8, buf, 204, 448, text_normal); }
			int line = 412;
			if (info.max_energy > 0) { std::snprintf(buf, sizeof buf, "%d/%d", info.energy, info.max_energy); text8_center(assets.font8, buf, 204, 438, text_normal); }
			if (info.work == port3ds::WorkKind::training && info.queue_count > 1) line = 400;
			if (info.work != port3ds::WorkKind::none && info.total > 0) {
				const int done = std::max(0, std::min(100, (info.total - info.remaining) * 100 / std::max(1, info.total)));
				std::snprintf(buf, sizeof buf, "%s %d%%", info.work_name && *info.work_name ? info.work_name : "Working", done);
				text8_center(assets.font8, buf, 330, line, text_normal); line += 12;
				// progress bar
				for (int x = 0; x < 100; ++x) for (int y = 0; y < 5; ++y)
					rgba[(line + y) * screen_w + 280 + x] = x < done ? 0xff30d030u : 0xff202020u;
				line += 10;
			} else if (info.supply_provided > 0) {
				std::snprintf(buf, sizeof buf, "Supplies provided: %d", info.supply_provided / 2); text8_center(assets.font8, buf, 330, line, text_normal); line += 12;
			} else if (info.kills > 0) {
				std::snprintf(buf, sizeof buf, "Kills: %d", info.kills); text8_center(assets.font8, buf, 330, line, text_normal); line += 12;
			}
		} else if (info.valid && info.count > 1) {
			std::snprintf(buf, sizeof buf, "%u units", info.count);
			text8(assets.font8, buf, 170, 466, text_grey);
		}
		// Tooltip over the command card.
		tooltip.clear();
		for (unsigned i = 0; i < card_count; ++i) {
			const auto& b = card[i];
			if (mouse_x >= b.x && mouse_y >= b.y && mouse_x < b.x + 36 && mouse_y < b.y + 34) {
				std::string label = b.option.label;
				if (label.rfind("x ", 0) == 0) label = label.substr(2);
				tooltip = label;
				if (b.hotkey == 27) tooltip += "  (Esc)";
				else if (b.hotkey) tooltip += std::string("  (") + b.hotkey + ")";
			}
		}
		if (!tooltip.empty()) {
			const int w = assets.font10.width(tooltip) + 8, x = std::max(2, 636 - w), y = 334;
			for (int yy = y; yy < y + 16; ++yy) for (int xx = x; xx < x + w; ++xx)
				rgba[yy * screen_w + xx] = (yy == y || yy == y + 15 || xx == x || xx == x + w - 1) ? 0xff30a030u : 0xff000000u;
			text8(assets.font10, tooltip, x + 4, y + 2, text_normal);
		}
		if (watching) {
			const unsigned secs = engine.frame() * 42 / 1000;
			std::snprintf(buf, sizeof buf, "REPLAY %u:%02u%s", secs / 60, secs % 60, engine.replay_finished() ? "  (ended)" : "");
			text8(assets.font10, buf, 10, 4, text_yellow);
			text8(assets.font8, "P pause   +/- speed   Esc leave", 10, 20, text_grey);
		}
		if (typing) {
			for (int yy = 296; yy < 312; ++yy) for (int xx = 6; xx < 420; ++xx) rgba[yy * screen_w + xx] = 0xc0000000u | (rgba[yy * screen_w + xx] >> 1 & 0x7f7f7f);
			text8(assets.font10, "Message: " + typed + ((anim_ms / 400) % 2 ? "_" : ""), 10, 298, text_white);
		}
		// Status line, mission text.
		if (!status.empty() && anim_ms < status_until) text8(assets.font10, status, 10, 316, text_yellow);
		if (!snap.transmission.empty()) {
			std::string t = snap.transmission;
			if (t.find("Circle Pad") != std::string::npos)
				t = "TIP\nLeft-click selects a unit; drag a box to select a group. Right-click moves, attacks or gathers. Ctrl+number assigns a group, the number recalls it.";
			draw_wrapped(t, 10, 240, 420, text_normal);
		}
		if (snap.countdown_active) {
			std::snprintf(buf, sizeof buf, "%u:%02u", snap.countdown_seconds / 60, snap.countdown_seconds % 60);
			text8(assets.font16, buf, 560, 300, text_white);
		}
		if (targeting || placing) text8(assets.font10, placing ? "Select location" : "Select target", 10, 300, text_green);
	}
	void draw_wrapped(const std::string& s, int x, int y, int width, TextColor color) {
		std::string line, word;
		auto flush = [&]() { if (!line.empty()) { text8(assets.font10, line, x, y, color); y += 13; line.clear(); } };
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

	// RGBA overlays (portrait, icons, wireframes, cursor) after palette conversion.
	std::vector<uint16_t> pixels = std::vector<uint16_t>(512 * 512);
	void blit_sprite(uint32_t* out, const port3ds::SpriteView& v, int x, int y, bool dim = false) {
		const auto info = engine.sprite_info(v.image, v.frame);
		if (!info.valid || !engine.sprite_pixels(v.image, v.frame, v.owner, pixels.data(), pixels.size())) return;
		for (unsigned yy = 0; yy < info.height; ++yy) for (unsigned xx = 0; xx < info.width; ++xx) {
			const uint16_t p = pixels[yy * info.width + (v.flipped ? info.width - 1 - xx : xx)];
			if (!(p & 1)) continue;
			const int dx = x + int(xx), dy = y + int(yy);
			if (dx < 0 || dy < 0 || dx >= screen_w || dy >= screen_h) continue;
			uint32_t r = (p >> 11 & 31) * 255 / 31, g = (p >> 6 & 31) * 255 / 31, b = (p >> 1 & 31) * 255 / 31;
			if (dim) { r /= 2; g /= 2; b /= 2; }
			out[dy * screen_w + dx] = 0xff000000u | r << 16 | g << 8 | b;
		}
	}
	void draw_overlays(uint32_t* out) {
		// Resource icons.
		for (unsigned k = 0; k < 3; ++k) {
			const auto icon = engine.resource_icon(race * 0 + k);
			blit_sprite(out, icon, 436 + int(k) * 68, 2);
		}
		// Portrait (60x56) with its idle animation.
		const auto portrait = engine.portrait();
		if (portrait.image) {
			auto p = portrait;
			p.frame = portrait.frame + ((anim_ms / 70) % 17) * 110;
			blit_sprite(out, p, 415, 411);
		}
		// Selection wireframes.
		const auto info = engine.selection_info();
		if (info.valid && info.count == 1) {
			blit_sprite(out, engine.selection_wireframe(), 172, 390);
		} else if (info.valid && info.count > 1) {
			port3ds::UnitView units[12];
			const auto n = engine.selected_units(units, 12);
			for (size_t i = 0; i < n; ++i) {
				const auto w = engine.unit_wireframe(units[i].type, units[i].hp, units[i].max_hp, units[i].shields, true);
				blit_sprite(out, w, 168 + int(i / 2) * 38, 396 + int(i % 2) * 38);
			}
		}
		// Training queue: five slots under the progress bar, as in the original.
		if (info.valid && info.count == 1 && info.own && info.work == port3ds::WorkKind::training && info.queue_count > 1) {
			for (unsigned i = 0; i < 5; ++i) {
				const int x = 250 + int(i) * 38, y = 432;
				for (int yy = y; yy < y + 34; ++yy) for (int xx = x; xx < x + 36; ++xx)
					if (yy == y || yy == y + 33 || xx == x || xx == x + 35) out[yy * screen_w + xx] = 0xff306030u;
				if (i < info.queue_count && info.queue[i] != ~0u) {
					const auto icon = engine.command_icon(info.queue[i], true);
					const auto ii = engine.sprite_info(icon.image, icon.frame);
					blit_sprite(out, icon, x + (36 - int(ii.width)) / 2, y + (34 - int(ii.height)) / 2);
				}
			}
		}
				// Command card.
		const auto button = engine.command_button();
		for (unsigned i = 0; i < card_count; ++i) {
			const auto& b = card[i];
			blit_sprite(out, button, b.x, b.y);
			if (b.option.icon != ~0u) {
				const auto icon = engine.command_icon(b.option.icon, b.option.enabled);
				const auto ii = engine.sprite_info(icon.image, icon.frame);
				blit_sprite(out, icon, b.x + (36 - int(ii.width)) / 2, b.y + (34 - int(ii.height)) / 2);
			}
		}
		// Cursor.
		port3ds::CursorKind kind = port3ds::CursorKind::arrow;
		if (dragging) kind = port3ds::CursorKind::drag;
		else if (!in_console(mouse_x, mouse_y)) kind = engine.cursor_kind(world_x(mouse_x), world_y(mouse_y), targeting || placing);
		else if (targeting || placing) kind = port3ds::CursorKind::target;
		if (mouse_x <= 1 || mouse_x >= screen_w - 2 || mouse_y <= 1 || mouse_y >= screen_h - 2) {
			const int h = mouse_x <= 1 ? -1 : mouse_x >= screen_w - 2 ? 1 : 0, v = mouse_y <= 1 ? -1 : mouse_y >= screen_h - 2 ? 1 : 0;
			using C = port3ds::CursorKind;
			kind = v < 0 ? (h < 0 ? C::up_left : h > 0 ? C::up_right : C::up) : v > 0 ? (h < 0 ? C::down_left : h > 0 ? C::down_right : C::down) : (h < 0 ? C::left : C::right);
		}
		const auto cursor = engine.cursor_image(kind, uint64_t(anim_ms) * 1000);
		blit_sprite(out, cursor, mouse_x + cursor.x, mouse_y + cursor.y);
	}
	void draw_placement(uint32_t* out) {
		if (!placing) return;
		const auto p = engine.placement_unit(target_code & 0xffff, world_x(mouse_x), world_y(mouse_y));
		if (!p.width) return;
		const uint32_t c = p.valid ? 0xff20c020u : 0xffd02020u;
		for (int y = p.y; y < p.y + p.height; ++y) for (int x = p.x; x < p.x + p.width; ++x) {
			const int sx = x - cam_x, sy = y - cam_y;
			if (sx < 0 || sy < 0 || sx >= screen_w || sy >= screen_h) continue;
			if (((x + y) & 3) == 0 || x == p.x || y == p.y || x == p.x + p.width - 1 || y == p.y + p.height - 1) out[sy * screen_w + sx] = c;
		}
	}

	void render(uint32_t* out) {
		draw_world();
		draw_console();
		const auto& wpe = view->tileset_img.wpe;
		uint32_t pal[256];
		for (int i = 0; i < 256; ++i) pal[i] = 0xff000000u | uint32_t(wpe[i * 4]) << 16 | uint32_t(wpe[i * 4 + 1]) << 8 | wpe[i * 4 + 2];
		for (int i = 0; i < screen_w * screen_h; ++i) out[i] = pal[frame8[i]];
		rgba = out;
		draw_placement(out);
		draw_texts();
		draw_overlays(out);
	}
};

}
