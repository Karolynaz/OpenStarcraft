// In-game screen in the original 640x480 PC layout: map view with the race
// console overlay, minimap, selection panel, portrait and 3x3 command card.
#pragma once
#include "pc_assets.h"
#include "engine.h"
#include "race_catalogue.h"
#include <SDL.h>
#include "mac_hotkeys.h"
#include "speech.h"
#include <deque>
#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <string>

namespace pc {
using namespace bwgame;

struct Gameplay {
 enum Key { Production, Batch, SmartCast, Subgroups, Workers, Idle, Army, Groups, Cooldowns, Range, Grid, Traffic, Labels, Overview,
    Split, Routes, Construction, Alerts, Progress, Aim, GridKeys, Rapid, Transport,
    Repair, Cast, Replace, Train, Heal, Siege, IdleArmy, Sort, Danger, Overkill, Balance, Count };
 static const char* label(int i){static const char* labels[]={"Multi-building production","Shift trains five","Smart casting","Tab cycles unit types","Worker counts","Idle worker button","Select army (F1)","Control group bar","Ability cooldowns","Defense range","Placement grid","Squad movement","Command hotkeys","Production overview",
    "Separate Drone rally","Rally waypoints","Distribute construction","Event notifications","Building progress",
    "Spell area and range","Grid hotkeys","Rapid fire","Transport unloading",
    "SCV auto repair","Ability auto-cast","Replace lost workers","Repeat training","Prioritize wounded","Tank positioning","Idle army button","Drag production queue",
    "Target nearby threats","Avoid overkill","Balance workers"};return labels[i];}
 uint64_t flags=((1u<<Repair)-1) & ~((1u<<GridKeys)|(1u<<Rapid));
 int health=0;
 // 0 Classic, 1 Improved, 2 Modern. The Traffic bit only keeps old settings readable.
 int movement=1;
 static const char* movements(int i){static const char* names[]={"Classic","Improved","Modern"};return names[i];}
 static constexpr unsigned extra=(1u<<20)-1;
 static constexpr unsigned legacy=(1u<<14)-1;
 static const char* bars(int i){static const char* names[]={"Selected","Damaged only","Always","Never"};return names[i];}
 bool operator[](Key key)const{return flags>>key&1;}
};
constexpr int classic_w = 640, wide_w = 854, screen_h = 480;
static int screen_w = classic_w;
inline int extra_width() { return screen_w - classic_w; }
inline int inset() { return extra_width() / 2; }

// Preserve both ends and tile a short reflected strip across the seam.
inline int extend_x(int x, int split, int add, int tile = 8) {
	if (x < split) return x;
	if (x >= split + add) return x - add;
	int d = (x - split) % (2 * tile);
	return split - 1 - std::min(d, 2 * tile - 1 - d);
}

struct Assets {
	MacHotkeys hotkeys_mac;
	Loader load;
	image_data img;
	std::array<tileset_image_data, 8> tilesets;
	std::array<Pcx, 3> consoles; // zerg, terran, protoss
	Pcx tfontgam;
	grp_t menu_arrow;
	Font font8, font10, font16;
	string_table_data labels;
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
		load_grp(load, "cursor/arrow.grp", menu_arrow);
		tfontgam = load_pcx(load, "game\\tfontgam.pcx");
		{
			// Button strings in stat_txt.tbl start with their hotkey, then a
			// type byte, e.g. "M\x01Train <M>arine".
			auto& tbl=labels;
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

enum TextColor : uint32_t { text_normal = 0xffc1c6f6u, text_yellow = 0xfff0d050u, text_white = 0xffffffffu, text_grey = 0xffa0a0a0u, text_red = 0xffff5040u, text_green = 0xff40f040u, text_gold = 0xffffde48u };

struct MapView : ui_functions {
	explicit MapView(state& s) : ui_functions(s) {}
	std::array<uint8_t,256> blue{};
	std::vector<uint8_t> illusions;
	void mark_illusions(int viewer) {
		illusions.assign(health_units.size(),0);
		if(viewer<0)return;
		for(auto* u:ptr(st.player_units[viewer])){
			if(!u_hallucination(u))continue;
			if(u->sprite)illusions.at(u->sprite->index)=1;
			if(u->subunit && u->subunit->sprite)illusions.at(u->subunit->sprite->index)=1;
		}
	}
	// The simulation moves about 24 times a second. Frames between two steps
	// show every sprite part of the way there; the game state is never touched.
	std::vector<xy> step_from;
	std::vector<unsigned> step_seen;
	unsigned step_id=1;
	float step_part=1; // 0: where the last step began, 1: where it ended
	void begin_step(){
		++step_id;
		for(auto& line:st.sprites_on_tile_line)for(auto* s:ptr(line)){
			if(s->index>=step_from.size()){step_from.resize(s->index+256);step_seen.resize(step_from.size());}
			step_from[s->index]=s->position;
			step_seen[s->index]=step_id;
		}
	}
	xy step_shift(const sprite_t* s)const{
		if(step_part>=1 || s->index>=step_seen.size() || step_seen[s->index]!=step_id)return {};
		const xy d=step_from[s->index]-s->position;
		if((!d.x && !d.y) || std::abs(d.x)>40 || std::abs(d.y)>40)return {}; // Recalled or reused: no slide across the map.
		return {int(std::lround(d.x*(1-step_part))),int(std::lround(d.y*(1-step_part)))};
	}
	void draw_sprite(const sprite_t* s,uint8_t* data,size_t pitch) override {
		const xy camera=screen_pos,d=step_shift(s);
		screen_pos=camera-d;
		ui_functions::draw_sprite(s,data,pitch);
		screen_pos=camera;
	}
	const uint8_t* sprite_tint(const sprite_t* s) const override {
		return s->index<illusions.size() && illusions[s->index] ? blue.data() : nullptr;
	}
};

struct Button { port3ds::MenuOption option; int x = 0, y = 0; char hotkey = 0; int w=42,h=38; };

struct GameScreen {
	Faces faces;
	std::function<void(uint32_t*,int)> radio_frame;

	Font radio_label{12,"AvenirNext-Bold",true,.25f};
	std::deque<port3ds::SoundEvent> transmissions;
	port3ds::SoundEvent speaking{};
	unsigned radio_start=0,radio_id=0,radio_until=0;
	std::string spoken;
	std::string radio_text;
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
	std::array<Button, 72> card{};
	unsigned card_count = 0;
	unsigned selection_offset=0;
	unsigned mixed_worker=0, idle_index=0;
	bool clock_visible=false, all_health=false;
	int queue_drag=-1;
	unsigned drag_producer=0,drag_type=0,drag_count=0;
	unsigned signal_until=0;
	xy signal_pos{};
	std::vector<port3ds::UnitView> group_buffer=std::vector<port3ds::UnitView>(port3ds::Engine::unit_capacity);
	size_t group_window(){
		size_t count=engine.selected_units(group_buffer.data(),group_buffer.size());
		if(selection_offset>=count || count<=2*selection_columns())selection_offset=0;
		return std::min(count-selection_offset,size_t(2*selection_columns()));
	}
	unsigned target_code = 0;
	bool targeting = false, placing = false;
	std::string status;
	std::vector<std::string> tooltip;
	uint32_t status_until = 0;
	uint64_t portrait_ms=0;
	int portrait_x=0, portrait_y=0;
	unsigned portrait_id=0, focused_id=0;
	// Keep the full squad selected outside the card query or order itself.
	template<class F> bool for_recipient(bool record,F fn,bool halt_march=false){
		unsigned id=focused_id;
		if(active_type>=0){
			auto group=squad();
			if(group.empty()){active_type=-1;cancel_modes();return false;}
			id=uid(group.front());
		}
		if(!id)return fn();
		if(!engine.select_member(id,true,record,false,active_type>=0)){
			focused_id=0;
			cancel_modes();sub_page=false;
			return false;
		}
		struct Restore {
			port3ds::Engine& engine;
			bool record;
			bool halt=false;
			~Restore(){engine.select_member(0,true,record,halt);}
		} restore{engine,record};
		bool ok=fn();
		restore.halt=ok && halt_march;
		return ok;
	}
	uint64_t last_click_ms = 0;
	int last_click_x = 0, last_click_y = 0;
	std::array<uint64_t, 10> group_tap{};
	Gameplay gameplay;
	bool hd_effects=true, weather_effects=true;
	bool showcase() const { return st().game->scenario_name=="HD Effects" && map_w()==1024 && map_h()==1024; }
	uint32_t anim_ms = 0;
	struct Spot { int x = 0, y = 0; bool set = false; };
	std::array<Spot, 8> locations{};
	std::vector<uint8_t> frame8 = std::vector<uint8_t>(screen_w * screen_h);

	const MacHotkeys& keys=assets.hotkeys_mac;
	GameScreen(Assets& a, port3ds::Engine& e) : assets(a), engine(e) {}
	std::function<void(const std::string&)> play_named;
	// The original advisor: text and the race's voice line.
	bool advise(unsigned code) {
		auto s=port3ds::Engine::Shortage::none;
		for_recipient(false,[&]{s=engine.advise(code);return true;}); // plays the advisor line
		if (s == port3ds::Engine::Shortage::none) return false;
		static const char* text[3][3] = {
			{"Not enough minerals...mine more minerals.", "Not enough Vespene Gas...harvest more gas.", "Too many underlings...create more Overlords."},
			{"Not enough minerals.", "Insufficient Vespene Gas.", "Additional Supply Depots required."},
			{"You have not enough minerals.", "You require more Vespene Gas.", "You must construct additional Pylons."}};
		const int k = int(s) - 1;
		say(text[race][k]);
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
		view->tileset_img.minimap_flat_color = 0; // Black backdrop when terrain is hidden.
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
			for(int i=0;i<256;++i){
				int l=(3*wpe[i*4]+6*wpe[i*4+1]+wpe[i*4+2])/10;
				view->blue[i]=nearest(l/4,l*2/3,48+l*4/5);
			}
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
	void resize(int old_width) {
		frame8.resize(screen_w * screen_h);
		dragging = minimap_drag = false;
		view->screen_width = view->view_width = screen_w;
		cam_x += (old_width - screen_w) / 2;
		clamp_camera();
		refresh_card();
	}
	int console_x(int x) const { return extend_x(x, 290, extra_width(), 24); }
	int selection_columns() const { return 6 + extra_width() / 38; }
	bool in_console(int x, int y) const {
		x = console_x(x);
		const auto& c = assets.consoles[race];
		if (x>=501 && y>=355 && y<475 && x<639) return true;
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
	char pick_hotkey(const char* label, const decltype(card)& used, unsigned count) const {
		std::string s = label;
		while (!s.empty() && s[0] == ' ') s.erase(0, 1);
		if (s.rfind("x ", 0) == 0) s = s.substr(2);
		while (!s.empty() && s[0] == ' ') s.erase(0, 1);
		auto taken = [&](char c) {
			 for (unsigned i = 0; i < count; ++i) if (used[i].hotkey == c) return true; return false; };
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
		if (card_count >= card.size()) return;
		auto& b = card[card_count];
		b.w=42;b.h=38;
		b.option = o;
		if (port3ds::OptionKind(o.code >> 16) == port3ds::OptionKind::cancel) b.option.icon = 236;
		b.x = extra_width() + 503 + int(slot % 3) * 46;
		// Extend large mixed selections above the console without hiding actions.
		unsigned extra=slot>=9?slot-9:0;
		if(slot>=9)b.x=screen_w-43-int(extra%10)*46;
		b.y = slot<9 ? 360 + int(slot / 3) * 40 : 285-int(extra/10)*40;
		b.hotkey = key ? key : pick_hotkey(o.label, card, card_count);
		++card_count;
	}
	#include "gameplay.h"
	void refresh_card() {
		if(active_type>=0 && (engine.selection_summary().count<=1 || squad().empty()))reset_focus();
		if(focused_id && engine.selection_summary().count<=1){
			reset_focus();cancel_modes();sub_page=false;
		}
		if((watching || placing || !producer_card()) && !for_recipient(false,[&]{build_card();return true;}))build_card();
		if(gameplay[Gameplay::GridKeys]){
			// Map the actual three-by-three slots, even on sparse cards.
			for(unsigned i=0;i<card_count;++i){
				auto& b=card[i];int col=(b.x-extra_width()-503)/46,row=(b.y-360)/40;
				if(b.y>=360 && col>=0 && col<3 && row<3)b.hotkey="QWEASDZXC"[3*row+col];
				else b.hotkey=0;
			}
			return;
		}
		// Overrides are local to the visible card. Keep displaced shortcuts usable.
		for(unsigned i=0;i<card_count;++i) {
			auto& b=card[i];
			char requested=keys.command_letter(b.option.code);
			if(!requested || requested==b.hotkey || b.hotkey==27)continue;
			bool reserved=false;
			for(unsigned j=0;j<card_count;++j)if(card[j].hotkey==requested) {
				if(j<i && keys.command_letter(card[j].option.code)==requested)reserved=true;
				else card[j].hotkey=b.hotkey;
				break;
			}
			if(!reserved)b.hotkey=requested;
		}
	}
	void build_card() {
		card_count = mixed_worker = 0;
		if (watching) return;
		const auto sel = engine.selection_summary();
		if (!sel.count || !sel.own) return;
		port3ds::MenuOption all[64];
		auto back = [&]() {
			port3ds::MenuOption o; std::snprintf(o.label, sizeof o.label, "Cancel"); o.code = 0xfffffff0; o.enabled = true; o.icon = 236;
			add_button(o, 8, 27);
		};
		if (placing) { back(); return; }
		const auto info = engine.selection_info();
		using Work = port3ds::WorkKind;
		if (sel.eggs_only || (info.count == 1 && (info.work == Work::construction || info.work == Work::morph))) {
			port3ds::MenuOption cancel{};
			std::snprintf(cancel.label, sizeof cancel.label, "Cancel %s", sel.eggs_only || info.work == Work::morph ? "Morph" : "Construction");
			cancel.code = port3ds::option_code(port3ds::OptionKind::cancel, 0);
			cancel.enabled = true;
			cancel.icon = 236;
			add_button(cancel, 8);
			return;
		}
		if (sub_page) {
			const unsigned total = engine.options(page, all, 64);
			for(unsigned i=0;i<total;++i)add_button(all[i],i<8?i:i+1);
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
			total = unsigned(std::remove_if(all, all + total, [&](const port3ds::MenuOption& option) {
				return info.work == Work::none && port3ds::OptionKind(option.code >> 16) == port3ds::OptionKind::cancel;
			}) - all);
			// Drone, Zergling, Overlord. Keep the remaining recipes in catalogue order.
			if(total>=3 && all[1].code==port3ds::option_code(port3ds::OptionKind::morph,unsigned(UnitTypes::Zerg_Overlord))
					&& all[2].code==port3ds::option_code(port3ds::OptionKind::morph,unsigned(UnitTypes::Zerg_Zergling)))
				std::swap(all[1],all[2]);
			auto lift=[](const port3ds::MenuOption& o){
				auto k=port3ds::OptionKind(o.code>>16);
				return k==port3ds::OptionKind::liftoff || k==port3ds::OptionKind::land;
			};
			bool reserve=std::any_of(all,all+total,lift);
			unsigned slot=0;
			for(unsigned i=0;i<total;++i){
				if(reserve && slot==6)++slot;
				add_button(all[i],lift(all[i])?6:slot++);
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
			add_button(b,6,'B');
			add_button(a,7,'V');
			if(type==41){
				unsigned count=engine.abilities(all,64);
				for(unsigned i=0;i<count;++i)
					if(port3ds::OptionKind(all[i].code>>16)==port3ds::OptionKind::burrow)add_button(all[i],8);
			}
			return;
		}
		if(sel.count>1){
			auto n=engine.selected_units(group_buffer.data(),group_buffer.size());
			for(size_t i=0;i<n;++i)if(group_buffer[i].worker){mixed_worker=group_buffer[i].type;break;}
		}
		if(mixed_worker){
			add_button(order("Gather",bwgame::Orders::Harvest1,231,true),5,'G');
			auto build=order(mixed_worker==41?"Basic Mutation":"Build Structure",bwgame::Orders::Stop,mixed_worker==41?257:mixed_worker==64?272:234,false);
			build.enabled=true;build.code=0xffff0001;
			add_button(build,6,'B');
			build.code=0xffff0002;++build.icon;
			std::snprintf(build.label,sizeof build.label,mixed_worker==41?"Advanced Mutation":"Build Advanced Structure");
			add_button(build,7,'V');
		}
		add_button(move[1], 3, 'P');
		const unsigned hold_code = port3ds::option_code(port3ds::OptionKind::order, unsigned(bwgame::Orders::HoldPosition));
		if (move[0].enabled) add_button(order("Hold Position", bwgame::Orders::HoldPosition, 255, false), 4, 'H');
		unsigned total=engine.abilities(all,64);
		using K=port3ds::OptionKind;
		// Keep special actions in the bottom band, including mixed squads.
		int burrow=-1;
		unsigned slot=mixed_worker?8:6;
		for(unsigned i=0;i<total;++i){
			auto kind=K(all[i].code>>16);
			if(all[i].code==hold_code)continue;
			if(kind==K::burrow){burrow=int(i);continue;}
			char key=kind==K::stim?'T':kind==K::siege?'D':kind==K::cloak?'C':0;
			add_button(all[i],slot++,key);
		}
		if(burrow>=0)add_button(all[burrow],8);
		unsigned count=0;
		for(unsigned i=0;i<card_count;++i)if(card[i].y==440 || card[i].y<358)++count;
		if(count>3){
			int rows=(count+6)/7,cols=(count+rows-1)/rows;
			int n=0;
			for(unsigned i=0;i<card_count;++i){
				auto& b=card[i];
				if(b.y!=440 && b.y>=358)continue;
				b.w=135/cols;b.h=38/rows;
				b.x=extra_width()+503+(n%cols)*b.w;
				b.y=440+(n/cols)*b.h;
				++n;
			}
		}
	}
	uint64_t card_revision = ~0ull;
	void refresh_card_if_needed() {
		if (engine.view_revision() == card_revision) return;
		card_revision = engine.view_revision();
		refresh_card();
	}
	void cancel_modes() { worker_route=false; targeting = placing = false; target_code = 0; }
	void use_button(const Button& b,bool shift=false) {
		const auto o = b.option;
		if(mixed_worker && (o.code==0xffff0001 || o.code==0xffff0002 ||
				o.code==port3ds::option_code(port3ds::OptionKind::order,unsigned(bwgame::Orders::Harvest1)))){
			if(!engine.focus_type(mixed_worker)){refresh_card();return;}
			selection_offset=0;refresh_card();
		}
		if (o.code == 0xfffffff0) { sub_page = false; cancel_modes(); refresh_card(); return; }
		if (o.code == 0xffff0001 || o.code == 0xffff0002) {
			page = o.code == 0xffff0001 ? port3ds::OptionPage::basic : port3ds::OptionPage::advanced;
			sub_page = true; refresh_card(); return;
		}
		if (!o.enabled) { if (!advise(o.code)) say(engine.command_status()[0] ? engine.command_status() : "Unavailable"); return; }
		const auto kind = port3ds::OptionKind(o.code >> 16);
		if (kind == port3ds::OptionKind::build || kind == port3ds::OptionKind::land || kind == port3ds::OptionKind::nydus) { placing = true; targeting = false; target_code = o.code; refresh_card(); return; }
		if (o.target) { targeting = true; placing = false; target_code = o.code; return; }
		const bool queue = shift || keys.held(SDLK_LSHIFT,SDL_GetModState());
		const bool ok = execute(o.code,world_x(mouse_x),world_y(mouse_y),queue);
		if (!ok && !advise(o.code)) report();
		refresh_card();
	}
	void report() {
		const char* s = engine.command_status();
		if (s && *s) say(s);
	}

	// ---- Input --------------------------------------------------------------
	void select_click(int sx, int sy, bool similar) {
		const int wx = world_x(sx), wy = world_y(sy);
		if(building_pick(wx,wy,similar,false))return;
		if (similar) engine.select_similar(wx, wy, cam_x, cam_y, screen_w, screen_h - 108);
		else engine.select(wx, wy);
		sub_page = false; refresh_card();
	}
	// Local order acknowledgement. Keep the simulation cursor hidden and
	// use its five GRP frames without executing the legacy end-marker opcode.
	unit_id marker_target{};
	xy marker_pos{};
	uint32_t marker_start = 0;
	bool marker_active = false;
	bool visible_target(const unit_t* u) const {
		return u && u->sprite && !view->unit_dead(u) && !view->s_hidden(u->sprite) &&
			(view->fog_player < 0 || u->owner == 0 ||
			((u->sprite->visibility_flags & 1) && !view->unit_is_undetected(u,0)));
	}
	void acknowledge(int wx,int wy) {
		marker_active = true;
		marker_start = anim_ms;
		marker_pos = {wx,wy};
		auto* u = view->select_get_unit_at(marker_pos);
		marker_target = visible_target(u) ? view->get_unit_id(u) : unit_id{};
	}
	void draw_acknowledgement() {
		if (!marker_active || watching) return;
		unsigned elapsed = anim_ms - marker_start;
		if (marker_target.index()) {
			auto* u = view->get_unit(marker_target);
			if (elapsed >= 480 || !visible_target(u)) { marker_active=false; return; }
			if (elapsed % 240 < 160)
				view->draw_selection_circle(u->sprite,u,frame8.data(),screen_w,true);
			return;
		}
		auto* grp = st().global->image_grp.at(size_t(ImageTypes::IMAGEID_Cursor_Marker));
		unsigned frame = elapsed / 84;
		if (frame >= grp->frames.size()) { marker_active=false; return; }
		const auto& f = grp->frames[frame];
		int x = marker_pos.x-cam_x-int(grp->width/2)+int(f.offset.x);
		int y = marker_pos.y-cam_y-int(grp->height/2)+int(f.offset.y);
		int w = std::min(int(f.size.x),screen_w-x), h = std::min(int(f.size.y),screen_h-y);
		if (x+w<=0 || y+h<=0 || w<=0 || h<=0) return;
		// Decode into a small local surface so clipping never forms a pointer
		// before the framebuffer when the target is off the top or left edge.
		std::vector<uint8_t> pixels(f.size.x*f.size.y);
		draw_frame(f,false,pixels.data(),f.size.x,0,0,f.size.x,f.size.y);
		for(int j=std::max(0,-y);j<h;++j)
			for(int i=std::max(0,-x);i<w;++i)
				if(auto c=pixels[j*f.size.x+i])frame8[(y+j)*screen_w+x+i]=c;
	}
	void issue_target(int wx, int wy,bool shift=false) {
		if (placing || targeting) {
			const bool repeat=placing && port3ds::OptionKind(target_code>>16)==port3ds::OptionKind::build &&
				for_recipient(false,[&]{
					auto t=engine.selection_info().type;
					return t==unsigned(UnitTypes::Terran_SCV) || t==unsigned(UnitTypes::Protoss_Probe) ||
						(t==unsigned(UnitTypes::Zerg_Drone) && engine.selection_info().count>1 && gameplay[Gameplay::Construction]);
				});
			const bool queue=(!placing || repeat) && shift;
			bool march=target_code==port3ds::option_code(port3ds::OptionKind::order,unsigned(Orders::Move)) ||
				target_code==port3ds::option_code(port3ds::OptionKind::order,unsigned(Orders::AttackMove));
			const bool ok=execute(target_code,wx,wy,queue,march);
			if (ok && !placing) {
				if (port3ds::OptionKind(target_code>>16)==port3ds::OptionKind::rally) marker_active=false;
				else acknowledge(wx,wy);
			}
			if (!ok && !advise(target_code)) report();
			if ((ok && !(repeat && queue)) || !placing) cancel_modes();
			if (ok) { sub_page = false; }
			refresh_card();
			return;
		}
	}
	void mouse_down(int button, int x, int y, uint64_t now_ms, bool shift) {
		mouse_x = x; mouse_y = y;
		bool repeat_portrait=portrait_ms && now_ms-portrait_ms<350 &&
			std::abs(x-portrait_x)+std::abs(y-portrait_y)<8;
		portrait_ms=0;
		if(button==SDL_BUTTON_RIGHT && !watching && !placing && !targeting)
			for(unsigned i=0;i<card_count;++i)if(action_box(card[i]).contains(x,y) && toggle_auto(card[i]))return;
		if(button==SDL_BUTTON_LEFT && click_controls(x,y,now_ms,shift))return;
		if(button==SDL_BUTTON_LEFT && terrain_box().contains(x,y)){alliances_open=false;view->minimap_terrain=!view->minimap_terrain;return;}
		if(button==SDL_BUTTON_LEFT && !watching && menu_box().contains(x,y) && open_menu){alliances_open=false;open_menu();return;}

		if (watching) {
			if (button == SDL_BUTTON_LEFT && in_minimap(x, y)) { int wx, wy; minimap_world(x, y, wx, wy); minimap_drag = true; center_on(wx, wy); }
			return;
		}
		if (button == SDL_BUTTON_LEFT) {
			for (unsigned i = 0; i < card_count; ++i) {
				const auto& b = card[i];
				if (action_box(b).contains(x,y)) { use_button(b,shift); return; }
			}
			{
				const auto info = engine.selection_info();
				if (!placing && info.valid && info.count == 1 && info.own && info.work != port3ds::WorkKind::none && info.work != port3ds::WorkKind::construction) {
					bool training = info.work == port3ds::WorkKind::training;
					for (unsigned i = 0; i < (training ? info.queue_count : 1); ++i) {
						if (!queue_box(i, training).contains(x, y)) continue;
						if(training && i && gameplay[Gameplay::Sort]){
							auto list=squad();
							if(list.size()==1){queue_drag=i;drag_producer=uid(list.front());drag_type=info.queue[i];drag_count=info.queue_count;}
							return;
						}
						if(!engine.cancel_selected_work(i)) report();
						refresh_card();return;
					}
				}
			}
			{
				const auto info = engine.selection_info();
				if (info.valid && info.count > 1 && x >= 168 && x < 168 + selection_columns() * 38 && y >= 396 && y < 396 + 2 * 38) {
					const auto n=group_window();
					auto* units=group_buffer.data()+selection_offset;
					const size_t i = size_t((x - 168) / 38) * 2 + size_t((y - 396) / 38);
					if(i<n && i+1==n && info.count>selection_offset+n){selection_offset+=n-1;return;}
					if (i < n) {
						cancel_modes();
						const auto& unit=units[i];
						active_type=-1;
						bool ctrl=keys.held(SDLK_LCTRL,SDL_GetModState());
						if(ctrl || shift || (repeat_portrait && portrait_id==unit.member_id)){
							focused_id=0;
							selection_offset=0;
							if(ctrl && shift)toggle_type(unit.type,true);
							else if(ctrl)engine.select_member(unit.member_id,false,true,false,true);
							else if(shift)engine.desktop_edit(E::remove_id,unit.member_id);
							else engine.select_member(unit.member_id,false,true);
						}else{
							focused_id=focused_id==unit.member_id?0:unit.member_id;
							portrait_ms=now_ms;portrait_x=x;portrait_y=y;
							portrait_id=unit.member_id;
						}
						sub_page = false; refresh_card();
					}
					return;
				}
			}
			if (in_minimap(x, y)) {
				int wx, wy; minimap_world(x, y, wx, wy);
				if (placing || targeting) { issue_target(wx, wy,shift); return; }
				if(keys.held(SDLK_LCTRL,SDL_GetModState())){
					if(signal_until>anim_ms)return;
					signal_pos={wx,wy};signal_until=anim_ms+2600;
					auto n=engine.request_help(wx,wy);
					say(n?"Allied reinforcements: "+std::to_string(n):"No allied units available",2400);
					return;
				}
				minimap_drag = true; center_on(wx, wy); return;
			}
			if (in_console(x, y)) return;
			if (placing || targeting) { issue_target(world_x(x), world_y(y),shift); return; }
			dragging = true; drag_x = x; drag_y = y; drag_shift = shift;
			(void)now_ms;
		} else if (button == SDL_BUTTON_RIGHT) {
			if (placing || targeting) { cancel_modes(); refresh_card(); return; }
			int wx, wy;
			if (in_minimap(x, y)) minimap_world(x, y, wx, wy);
			else if (in_console(x, y)) return;
			else { wx = world_x(x); wy = world_y(y); }
			auto group=squad();
			if(!group.empty() && view->unit_is_factory(group.front()) && view->u_grounded_building(group.front())){
				execute(port3ds::option_code(K::rally,0),wx,wy,shift);return;
			}
			if(!for_recipient(true,[&]{return engine.command(port3ds::Command::context_engage, wx, wy, shift);},!shift)) report();
			else {
				unsigned index;
				auto* u=engine.selected_indices(&index,1)?st().units_container.try_get(index):nullptr;
				if(u && !view->unit_is_factory(u))acknowledge(wx,wy);
				else marker_active=false;
			}
		}
	}
	void mouse_up(int button, int x, int y, uint64_t now_ms) {
		mouse_x = x; mouse_y = y;
		if (button != SDL_BUTTON_LEFT) return;
		minimap_drag = false;
		if(queue_drag>=0){
			int from=queue_drag;queue_drag=-1;
			auto s=squad();
			if(s.size()!=1 || uid(s.front())!=drag_producer || s.front()->build_queue.size()!=drag_count ||
				unsigned(s.front()->build_queue[from]->id)!=drag_type)return;
			for(unsigned i=1;i<drag_count;++i)if(queue_box(i,true).contains(x,y)){
				if(i==unsigned(from))engine.cancel_selected_work(i);
				else engine.control(E::swap_queue,drag_producer,from,int(i));
				refresh_card();break;
			}
			return;
		}
		if (!dragging) return;
		dragging = false;
		reset_focus();
		if (std::abs(x - drag_x) + std::abs(y - drag_y) > 6) {
			const int x0 = std::min(x, drag_x), y0 = std::min(y, drag_y);
			if(building_area(world_x(x0),world_y(y0),std::abs(x-drag_x),std::abs(y-drag_y),drag_shift))return;
			if (drag_shift) engine.add_area(world_x(x0), world_y(y0), std::abs(x - drag_x), std::abs(y - drag_y));
			else engine.select_area(world_x(x0), world_y(y0), std::abs(x - drag_x), std::abs(y - drag_y));
			sub_page = false; refresh_card();
			return;
		}
		const bool dbl = now_ms - last_click_ms < 350 && std::abs(x - last_click_x) + std::abs(y - last_click_y) < 8;
		const bool ctrl = keys.held(SDLK_LCTRL,SDL_GetModState());
		selection_offset=0;
		if(drag_shift && ctrl){
			auto* u=view->select_get_unit_at({world_x(x),world_y(y)});
			if(u && !u->owner)toggle_type(unsigned(u->unit_type->id),false);
			return;
		}
		if (drag_shift && !dbl && !ctrl) {
			if(!building_pick(world_x(x),world_y(y),false,true))engine.toggle_select(world_x(x), world_y(y));
			sub_page = false; refresh_card();
		} else select_click(x, y, dbl || ctrl);
		last_click_ms = now_ms; last_click_x = x; last_click_y = y;
	}
	void mouse_move(int x, int y) {
		mouse_x = x; mouse_y = y;
		if (minimap_drag) { int wx, wy; minimap_world(x, y, wx, wy); center_on(wx, wy); }
	}
	bool key_down(SDL_Keycode key, uint16_t mod, uint64_t now_ms) {
		portrait_ms=0;
		const bool ctrl = keys.held(SDLK_LCTRL,mod);

		if (watching) { if (key == SDLK_TAB) view->minimap_terrain = !view->minimap_terrain; return true; }
		if(key==SDLK_BACKSPACE){cycle_base();return true;}
		if(key>=SDLK_F1 && key<=SDLK_F8 && ((ctrl && keys.held(SDLK_LSHIFT,mod)) || keys.held(SDLK_LALT,mod))){
			auto& spot=locations[key-SDLK_F1];
			if(ctrl){spot={cam_x,cam_y,true};say("Camera saved");}
			else if(spot.set){cam_x=spot.x;cam_y=spot.y;clamp_camera();}
			else say("Camera location empty");
			return true;
		}
		if(!ctrl && key==SDLK_g && gameplay[Gameplay::Split]){
			auto s=squad();
			if(!s.empty() && view->unit_is_hatchery(s.front())){
				cancel_modes();target_code=port3ds::option_code(K::rally,0);
				targeting=worker_route=true;say("Drone rally point");return true;
			}
		}
		if(key==SDLK_F1 && gameplay[Gameplay::Army]){
			auto army=army_units(false);
			if(!army.empty())choose(army);else say("No army available");
			return true;
		}
		if(key==SDLK_F5){
			auto free=idle_workers();
			if(free.empty()){say("No idle workers");return true;}
			if(ctrl){choose(free);return true;}
			auto pos=free[idle_index++%free.size()]->sprite->position;
			cancel_modes();sub_page=false;selection_offset=0;
			reset_focus();engine.select(pos.x,pos.y);center_on(pos.x,pos.y);refresh_card();
			say("Idle workers: "+std::to_string(free.size()));return true;
		}
		if(key==SDLK_F6){clock_visible=!clock_visible;return true;}
		if(key==SDLK_F7){all_health=!all_health;return true;}
		if(key==SDLK_F8){selection_offset=0;return true;}
		if(key==SDLK_F9){
			auto n=group_window();
			if(n && engine.selection_info().count>1){
				reset_focus();cancel_modes();engine.focus_type(group_buffer[selection_offset].type);
				sub_page=false;selection_offset=0;
				refresh_card();
			}
			return true;
		}
		if (key == SDLK_ESCAPE && (placing || targeting || sub_page)) { cancel_modes(); sub_page = false; refresh_card(); return true; }
		if (key >= SDLK_0 && key <= SDLK_9) {
			selection_offset=0;
			const unsigned slot = unsigned(key - SDLK_0);
			if(keys.held(SDLK_LALT,mod) || keys.held(SDLK_LSHIFT,mod)){
				if(engine.selection_summary().own && engine.selection_summary().count){
					engine.desktop_edit(keys.held(SDLK_LALT,mod)?E::steal_group:E::add_group,slot);
					say("Group "+std::to_string(slot)+" updated");
				}
				return true;
			}
			if (ctrl) { if (engine.store_group(slot)) say("Group " + std::to_string(slot) + " assigned"); return true; }
			int cx = 0, cy = 0;
			if (engine.recall_group(slot, &cx, &cy)) {
				limit_building_selection();
				reset_focus();cancel_modes();
				if (group_tap[slot] && now_ms - group_tap[slot] < 400) center_on(cx, cy);
				group_tap[slot] = now_ms;
				sub_page = false; refresh_card();
			}
			return true;
		}
		if (key == SDLK_SPACE) {
			if(!history.empty()){
				if(now_ms-notice_at>1600)notice_cursor=0;
				auto& n=history[notice_cursor++%history.size()];
				notice_at=now_ms;center_on(n.pos.x,n.pos.y);say(n.title,900);return true;
			}
			const auto alert = engine.latest_alert();
			if (alert.frame) center_on(alert.x, alert.y);
			return true;
		}
		if (key == SDLK_TAB) { if(!ctrl && cycle_type(keys.held(SDLK_LSHIFT,mod)))return true;view->minimap_terrain = !view->minimap_terrain; return true; }
		if (key >= SDLK_F2 && key <= SDLK_F4) {
			auto& spot = locations[size_t(key - SDLK_F1)];
			if (keys.held(SDLK_LSHIFT,mod)) { spot = {cam_x, cam_y, true}; say("Screen location saved"); }
			else if (spot.set) { cam_x = spot.x; cam_y = spot.y; clamp_camera(); }
			return true;
		}
		if (ctrl) return false;
		if (key >= SDLK_a && key <= SDLK_z) {
			const char c = char('A' + (key - SDLK_a));
			for (unsigned i = 0; i < card_count; ++i) if (card[i].hotkey == c) {
				if(gameplay[Gameplay::Rapid] && card[i].option.target && card[i].option.enabled &&
					K(card[i].option.code>>16)==K::order && spell_order(card[i].option.code) && map_pixel(mouse_x,mouse_y)){
					unsigned code=card[i].option.code;
					if(execute(code,world_x(mouse_x),world_y(mouse_y),keys.held(SDLK_LSHIFT,mod)))acknowledge(world_x(mouse_x),world_y(mouse_y));
					refresh_card();return true;
				}
				use_button(card[i],keys.held(SDLK_LSHIFT,mod));return true;
			}
		}
		return false;
	}
	float pan_x=0, pan_y=0; // fractions of a pixel left over from the last frame
	void scroll(float dt, const uint8_t* keys, bool focused,int keyboard,int mouse) {
		const float speed = (300+keyboard*200)*dt;
		float dx = 0, dy = 0;
		if (keys[SDL_GetScancodeFromKey(this->keys.physical(SDLK_LEFT))]) dx -= speed;
		if (keys[SDL_GetScancodeFromKey(this->keys.physical(SDLK_RIGHT))]) dx += speed;
		if (keys[SDL_GetScancodeFromKey(this->keys.physical(SDLK_UP))]) dy -= speed;
		if (keys[SDL_GetScancodeFromKey(this->keys.physical(SDLK_DOWN))]) dy += speed;
		if (focused && !dragging) {
			const float mouse_speed=(300+mouse*200)*dt;
			if (mouse_x <= 1) dx -= mouse_speed; else if (mouse_x >= screen_w - 2) dx += mouse_speed;
			if (mouse_y <= 1) dy -= mouse_speed; else if (mouse_y >= screen_h - 2) dy += mouse_speed;
		}
		pan_x = dx ? pan_x+dx : 0; pan_y = dy ? pan_y+dy : 0;
		const int mx = int(pan_x), my = int(pan_y);
		pan_x -= mx; pan_y -= my;
		cam_x += mx; cam_y += my;
		clamp_camera();
	}

	// ---- Drawing ------------------------------------------------------------
	uint32_t* rgba = nullptr;
	void text8(const Font& f, const std::string& s, int x, int y, TextColor color) {
		// Keep the menu glyphs flat, with a one-pixel shadow on map artwork.
		for(int pass=0;pass<2;++pass) {
			f.draw(s,x+1-pass,y+1-pass,[&](int px,int py,uint8_t a) {
				if(px>=0 && px<screen_w && py>=0 && py<screen_h)
					blend(rgba[py*screen_w+px],pass?color:0xff000000u,a);
			});
		}
	}
	void text8_center(const Font& f, const std::string& s, int cx, int y, TextColor color) { text8(f, s, cx - f.width(s) / 2, y, color); }

	// Animate only terrain indices, before sprites, fog and the HUD. Timing is
	// approximate. Keep each WPE ramp separate, especially the gap at index 6.
	static void cycle_palette(uint8_t* indices,int set,uint32_t ms){
		auto cycle=[&](int first,int count,int period){
			int shift=(ms/period)%count;
			for(int i=0;i<count;++i)indices[first+i]=first+(i+shift)%count;
		};
		switch(set){
		case 0: case 4: cycle(1,5,120);cycle(7,7,120);break;
		case 3: // Three independent five-shade ember ramps in Ashworld.
				for(int start:{1,6,11})cycle(start,5,100);
				break;
		case 5: cycle(1,13,100);break;
			case 6: case 7: cycle(1,13,100);cycle(248,7,120);break;
		}
	}
	void draw_world(bool animate) {
		auto& v = *view;
		v.screen_pos = xy(cam_x, cam_y);
		v.desktop_bars=(all_health || keys.held(SDLK_LALT,SDL_GetModState()))?2:gameplay.health;
		v.show_all_health=v.desktop_bars==1 || v.desktop_bars==2;
		v.current_selection.clear();
		unsigned ids[port3ds::Engine::unit_capacity];
		const auto n = engine.selected_indices(ids, port3ds::Engine::unit_capacity);
		for (size_t i = 0; i < n; ++i)
			if (auto* u = st().units_container.try_get(ids[i])) v.current_selection.push_back(v.get_unit_id(u));
		uint8_t* d = frame8.data();
		v.draw_tiles(d, screen_w);
		int set=st().game->tileset_index;
		if(set==1)draw_stars();
		if(animate && set!=1 && set!=2){
			uint8_t indices[256];
			for(int i=0;i<256;++i)indices[i]=i;
			cycle_palette(indices,set,anim_ms);
			for(auto& k:frame8)k=indices[k];
		}
		if(hd_effects || weather_effects || showcase())hd_ground=frame8;
		v.mark_illusions(watching ? -1 : v.local_player);
		draw_acknowledgement();
		v.draw_sprites(d, screen_w);
		if (v.fog_player >= 0) v.draw_fog(d, screen_w);
		if (dragging && std::abs(mouse_x - drag_x) + std::abs(mouse_y - drag_y) > 6) {
			rect r{{std::min(drag_x, mouse_x), std::min(drag_y, mouse_y)}, {std::max(drag_x, mouse_x), std::max(drag_y, mouse_y)}};
			v.line_rectangle(d, screen_w, r, 117);
		}
	}
	void draw_console() {
		const auto& c = assets.consoles[race];
		if (c.valid()) {
			for (int y = 0; y < std::min(c.height, screen_h); ++y)
				for (int x = 0; x < screen_w; ++x) {
					const int src = console_x(x);
					if (src >= c.width) continue;
					uint8_t p = c.at(src, y);
					// Transparent holes in the Zerg card must not show the world.
					if (p || (src >= 501 && src < 639 && y >= 355 && y < 475)) frame8[y * screen_w + x] = p;
				}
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
	#include "game_hud.h"
	bool liquid_pass() const {
		int set=st().game->tileset_index;
		return showcase() || (hd_effects && (set==0 || set==3 || set==4 || set==6 || set==7));
	}
	#include "hd_effects.h"
	#include "weather.h"

	// SPK stores five lists of positions with absolute offsets to shared indexed bitmaps.
	struct Star { int layer,x,y,w,h; size_t pixels; };
	a_vector<uint8_t> spk;
	std::vector<Star> stars;
	bool stars_loaded=false;
	void load_stars(){
		stars_loaded=true;
		try { assets.load(spk,"parallax/star.spk"); }
		catch(const std::exception&){return;}
		auto word=[&](size_t p){return int(spk[p])+256*spk[p+1];};
		if(spk.size()<12 || word(0)!=5)return;
		size_t p=12;
		for(int layer=0;layer<5;++layer){
			int n=word(2+layer*2);
			for(int i=0;i<n;++i,p+=8){
				if(p+8>spk.size())return;
				size_t at=word(p+4)+65536ull*word(p+6);
				if(at+4>spk.size())return;
				int w=word(at),h=word(at+2);
				if(w>648 || h>488 || at+4+w*h>spk.size())return;
				stars.push_back({layer,word(p),word(p+2),w,h,at+4});
			}
		}
	}
	void draw_stars(){
		if(!stars_loaded)load_stars();
		// Near layers move faster. Repeat across widescreen and clip at both edges.
		for(const auto& s:stars){
			int dx=cam_x*(5-s.layer)/10,dy=cam_y*(5-s.layer)/10;
			int left=((s.x-dx+s.w)%648+648)%648-s.w;
			int top=((s.y-dy+s.h)%488+488)%488-s.h;
			for(int y=top;y<screen_h;y+=488)for(int x=left;x<screen_w;x+=648){
				for(int j=std::max(0,-y);j<s.h && y+j<screen_h;++j)
					for(int i=std::max(0,-x);i<s.w && x+i<screen_w;++i){
						auto& dst=frame8[(y+j)*screen_w+x+i];
						if(!dst)dst=spk[s.pixels+j*s.w+i];
					}
			}
		}
	}
	#include "tooltips.h"
	#include "gameplay_hud.h"
	void draw_texts() {
		const auto snap = engine.snapshot(false, true);
		char buf[64];
		draw_alert_ping();
		if(signal_until>anim_ms){
			auto a=minimap_area();
			int x=a.from.x+signal_pos.x*(a.to.x-a.from.x)/std::max(1,map_w());
			int y=a.from.y+signal_pos.y*(a.to.y-a.from.y)/std::max(1,map_h());
			int r=3+int((signal_until-anim_ms)%650)/60;
			for(int j=-r;j<=r;++j)for(int dir:{-1,1}){
				int px=x+j,py=y+dir*(r-std::abs(j));
				if(px>=a.from.x && px<a.to.x && py>=a.from.y && py<a.to.y)rgba[py*screen_w+px]=0xff60fbff;
			}
		}
		if(!watching && clock_visible){
			unsigned sec=engine.frame()*42/1000;
			std::snprintf(buf,sizeof buf,"%02u:%02u",sec/60,sec%60);
			// Under the supply counter, clear of mission messages at the top left.
			text8(hud,buf,extra_width()+588,20,text_yellow);
		}
		// Resources, top right (icons are drawn later in colour).
		std::snprintf(buf, sizeof buf, "%d", snap.minerals); text8(hud, buf, extra_width() + 452, 3, text_normal);
		std::snprintf(buf, sizeof buf, "%d", snap.gas); text8(hud, buf, extra_width() + 520, 3, text_normal);
		std::snprintf(buf, sizeof buf, "%d/%d", snap.supply, snap.supply_max);
		text8(hud.width(buf)>50?digits:hud, buf, extra_width() + 588, 3, snap.supply > snap.supply_max ? text_red : text_normal);
		// Selection panel.
		const auto info = engine.selection_info();
		if (info.valid && info.count == 1) draw_selection(info);
		if (watching) {
			const unsigned secs = engine.frame() * 42 / 1000;
			std::snprintf(buf, sizeof buf, "REPLAY %u:%02u%s", secs / 60, secs % 60, engine.replay_finished() ? "  (ended)" : "");
			const int top=radio_text.empty()?4:84; // below a mission message
			text8(hud, buf, 10, top, text_yellow);
			text8(digits, keys.name(SDLK_p)+" pause   "+keys.name(SDLK_EQUALS)+"/"+keys.name(SDLK_MINUS)+" speed   "+keys.name(SDLK_ESCAPE)+" leave", 10, top+16, text_grey);
		}
		if (typing) {
			std::string entry=typed;
			while(!entry.empty() && hud.width(entry)>screen_w-405)entry.erase(0,1);
			text8(hud,"Message: "+entry+((anim_ms/400)%2?"_":""),161,group_top()-17,text_white);
		}
		// Status line, mission text.
		if (!typing && !status.empty() && anim_ms < status_until) text8(hud, status, 10, alliance_box().contains(mouse_x,mouse_y) ? 176 : (gameplay[Gameplay::Idle] || gameplay[Gameplay::Overview] ? 248 : 281), text_yellow);
		const bool voiced=anim_ms<radio_until;
		if (voiced || (!snap.transmission.empty() && (!speaking.serial || speaking.serial!=snap.radio_serial))) {
			std::string t=voiced?spoken:snap.transmission;
			unsigned serial=voiced?speaking.serial:snap.radio_serial;
			unsigned speaker=voiced?speaking.speaker:snap.speaker;
			if (t.find("Circle Pad") != std::string::npos)
				t = "TIP\nLeft-click selects a unit; drag a box to select a group. Right-click moves, attacks or gathers. "+keys.name(SDLK_LCTRL)+" + group key assigns a group. Press the key alone to recall it.";
			if(lang::current() && t.find("TIP\nLeft-click")==0)
				t="PATARIMAS\nKairysis pelės mygtukas pasirenka vienetą, o tempiant – grupę. Dešinysis juda, puola arba renka. "+keys.name(SDLK_LCTRL)+" + grupės klavišas įrašo grupę. Vien klavišas ją grąžina.";
			else t=lang::say(t);
			if(t!=radio_text || radio_id!=serial){
				radio_start=anim_ms;radio_text=t;radio_id=serial;
			}
			unsigned age=anim_ms-radio_start;
			Canvas cv{rgba,screen_w,screen_h};
			int dx=-int(110*std::pow(1-std::min(1.f,age/280.f),3));
			int y=5;
			int face=speaker<228?view->get_unit_type(UnitTypes(speaker))->portrait:110;
			int left=12;
			if(face>=0 && face<110){
				if(radio_frame)radio_frame(rgba,dx);
				faces.draw(cv,face,true,age,31+dx,12,60,56);
				left=102;
				y=10;
			}
			int width=std::min(screen_w-left-222,426);
			pc::speech(cv,hud,t,left+6,y,width,4,15,age,voiced?speaking.duration:face<110?std::max(1200u,snap.radio_frames*unsigned(step_ms)):1u,&radio_label);
		}
		if(!voiced && snap.transmission.empty())radio_text.clear();
		if (snap.countdown_active) {
			std::snprintf(buf, sizeof buf, "%u:%02u", snap.countdown_seconds / 60, snap.countdown_seconds % 60);
			text8(hud, buf, extra_width() + 560, 300, text_white);
		}
		// Tooltips of the minimap buttons go above the management boxes.
		notifications(false,mouse_x,mouse_y);draw_management(snap);
		draw_console_controls(snap);
		if (!typing && (targeting || placing)) text8_center(hud, placing ? "Select Location" : "Select Target", screen_w/2, 341, text_normal);
	}
	// RGBA overlays (portrait, icons, wireframes, cursor) after palette conversion.
	std::vector<uint16_t> pixels = std::vector<uint16_t>(512 * 512);
	void blit_sprite(uint32_t* out, const port3ds::SpriteView& v, int x, int y, bool dim = false, int limit=0) {
		const auto info = engine.sprite_info(v.image, v.frame);
		if (!info.valid || !engine.sprite_pixels(v.image, v.frame, v.owner, pixels.data(), pixels.size())) return;
		unsigned w=info.width,h=info.height;
		if(limit>0 && std::max(w,h)>unsigned(limit)){
			unsigned side=std::max(w,h);
			w=w*limit/side;h=h*limit/side;
			x+=(int(info.width)-int(w))/2;y+=(int(info.height)-int(h))/2;
		}
		for (unsigned yy = 0; yy < h; ++yy) for (unsigned xx = 0; xx < w; ++xx) {
			unsigned sx=xx*info.width/w,sy=yy*info.height/h;
			const uint16_t p = pixels[sy * info.width + (v.flipped ? info.width - 1 - sx : sx)];
			if (!(p & 1)) continue;
			const int dx = x + int(xx), dy = y + int(yy);
			if (dx < 0 || dy < 0 || dx >= screen_w || dy >= screen_h) continue;
			uint32_t r = (p >> 11 & 31) * 255 / 31, g = (p >> 6 & 31) * 255 / 31, b = (p >> 1 & 31) * 255 / 31;
			if (dim) { r /= 2; g /= 2; b /= 2; }
			out[dy * screen_w + dx] = 0xff000000u | r << 16 | g << 8 | b;
		}
	}
	void draw_overlays(uint32_t* out, bool show_cursor) {
		// Resource icons.
		for (unsigned k = 0; k < 3; ++k) {
			const auto icon = engine.resource_icon(k);
			blit_sprite(out, icon, extra_width() + 436 + int(k) * 68, 2);
		}
		// Portrait (60x56) with its idle animation.
		port3ds::SpriteView portrait{};
		for_recipient(false,[&]{portrait=engine.portrait();return true;});
		if (portrait.image) {
			Canvas cv{out,screen_w,screen_h};
			if(!faces.draw(cv,portrait.frame,false,anim_ms,extra_width()+415,411,60,56)){
			auto p = portrait;
			p.frame = portrait.frame + ((anim_ms / 70) % 17) * 110;
			blit_sprite(out, p, extra_width() + 415, 411);
			}
		}
		// Selection wireframes.
		const auto info = engine.selection_info();
		if (info.valid && info.count == 1) {
			blit_sprite(out, engine.selection_wireframe(), 170, info.max_shields ? 384 : 390);
		} else if (info.valid && info.count > 1) {
			const auto n=group_window();
			auto* units=group_buffer.data()+selection_offset;
			for (size_t i = 0; i < n; ++i) {
				if (info.count > selection_offset+n && i+1 == n) {
					int x=168+int(i/2)*38,y=396+int(i%2)*38;
					hud_frame({x,y,32,32});
					auto label="+"+std::to_string(info.count-selection_offset-i);
					text8_center(menu_label.width(label)>30?digits:menu_label,label,x+16,y+9,text_yellow);
					break;
				}
				int x=168+int(i/2)*38,y=396+int(i%2)*38;
				const auto& unit=units[i];
				if((focused_id && focused_id==unit.member_id) || active_type==int(unit.type)){
					Canvas cv{out,screen_w,screen_h};
					cv.polyline(chamfer_rect(x-2,y-2,x+34,y+34,4),0xffffd555,1,1,true);
				}
				if(HudBox{x,y,38,38}.contains(mouse_x,mouse_y)){
					TipLines lines{unit.member_name,"HP: "+std::to_string(unit.hp)+"/"+std::to_string(unit.max_hp)};
					auto type=view->get_unit_type(UnitTypes(unit.type));
					if(view->unit_is_carrier(type))lines.push_back("Interceptors: "+std::to_string(unit.fighters));
					if(view->unit_is_reaver(type))lines.push_back("Scarabs: "+std::to_string(unit.fighters));
					if(unit.max_shields)lines.push_back("Shields: "+std::to_string(unit.shields)+"/"+std::to_string(unit.max_shields));
					producer_badge(unit,x,y,&lines);
					draw_tip(lines,nullptr,380);
				}
				const auto w = engine.unit_wireframe(units[i].type, units[i].hp, units[i].max_hp, units[i].shields, true);
				blit_sprite(out,w,x,y);
				producer_badge(unit,x,y,nullptr);
			}
		}
		auto selected_for_cues=squad();
		for (unsigned i = 0; i < card_count; ++i) {
			const auto& b = card[i];
			auto box=action_box(b);
			if(b.y<358){
				Canvas cv{rgba,screen_w,screen_h};
				cv.fill_rect(box.x,box.y,box.x+box.w,box.y+box.h,0xff080911);
				cv.polyline(chamfer_rect(box.x,box.y,box.x+box.w,box.y+box.h,3),0xff57585c,1,1,true);
			}
			hud_icon(b.option.icon,box,b.option.enabled,b.w<42?std::min(b.w,b.h)-2:0);
			card_cues(b,box,selected_for_cues);
		}
		// Keep the panel compact. Detailed per-hit stats are available on hover.
		if(info.valid && info.count==1 && info.work==port3ds::WorkKind::none && info.upgrade_count){
			int x=317+inset()-int(info.upgrade_count)*19;
			unsigned id;
			if(HudBox{x,438,int(info.upgrade_count)*38,34}.contains(mouse_x,mouse_y) && engine.selected_indices(&id,1)){
				auto* u=st().units_container.try_get(id);
				if(u && (mouse_x-x)%38<36 && !view->unit_provides_space(u)){
					const auto& badge=info.upgrades[(mouse_x-x)/38];
					TipLines stats;
					auto name=[&](int i,const char* fallback){
						return i>0 && !assets.labels.data.empty()?std::string(assets.labels[i]):std::string(fallback);
					};
					auto weapon=[&](const char* title,const weapon_type_t* w){
						if(!w || unsigned(w->icon)!=badge.icon)return;
						if(stats.empty())stats.push_back(name(w->label,"Weapon"));
						int damage=view->weapon_damage_amount(w,u->owner).integer_part();
						char line[110];
						std::snprintf(line,sizeof line,"%s: %d + %d   Range %.1f",title,w->damage_amount,damage-w->damage_amount,view->weapon_max_range(u,w)/32.);
						stats.push_back(line);
					};
					weapon("Ground",view->unit_or_subunit_ground_weapon(u));
					weapon("Air",view->unit_or_subunit_air_weapon(u));
					if(stats.empty()){
						auto armor=u->unit_type->armor_upgrade;
						if(info.max_shields && badge.icon==unsigned(view->get_upgrade_type(UpgradeTypes::Protoss_Plasma_Shields)->icon))
							stats.push_back("Plasma Shields   Level "+std::to_string(info.shield_level));
						else{
							stats.push_back(armor==UpgradeTypes::None?"Structure armor":name(view->get_upgrade_type(armor)->label,"Armor"));
							stats.push_back("Armor: "+std::to_string(info.armor-info.armor_level)+"  (+"+std::to_string(info.armor_level)+")");
						}
					}
					draw_tip(stats,nullptr,435);
				}
			}
		}
		if(info.valid && info.own && info.count==1){
			unsigned index;
			if(engine.selected_indices(&index,1))if(auto* u=st().units_container.try_get(index)){
				if(u->spell_cooldown>0){
					char wait[32];std::snprintf(wait,sizeof wait,"Spell ready in %.1f s",u->spell_cooldown*step_ms/1000.);
					text8_center(digits,wait,screen_w-75,327,text_yellow);
				}
			}
		}
		// Tooltip over the command card.
		tooltip.clear();
		tooltip_cost={};
		for (unsigned i = 0; i < card_count; ++i) {
			const auto& b = card[i];
			if (action_box(b).contains(mouse_x,mouse_y)) {
				std::string label = b.option.label;
				if (label.rfind("x ", 0) == 0) label = label.substr(2);
				if (!label.empty() && label.front()==' ') label.erase(0,1);
				tooltip_cost=option_cost(b.option);
				// The engine's shared label includes a trailing minerals/gas price.
				if(tooltip_cost.count) {
					const auto space=label.rfind(' ');
					if(space!=std::string::npos && label.find('/',space)!=std::string::npos)label.resize(space);
				}
				tooltip.push_back(label);
				if(!b.option.enabled)for_recipient(false,[&]{explain_option(b.option,tooltip);return true;});
				if(tooltip_cost.count && tooltip.size()>1){
					// Permanent prerequisites and busy states take precedence over cost.
					tooltip_cost={};
				}else{
					if(b.hotkey){
						const auto key=b.hotkey==27?SDLK_ESCAPE:SDL_Keycode(std::tolower((unsigned char)b.hotkey));
						tooltip.front()+="  ("+keys.name(key)+")";
					}
					TipLines description;
					describe_option(b.option,description);
					tooltip.insert(tooltip.begin()+1,description.begin(),description.end());
					auto kind=K(b.option.code>>16);
					if(automatic_order(b))tooltip.push_back("Right-click to toggle automatic use");
					else if(gameplay[Gameplay::Train]){
						const auto recipients=squad();
						if(kind==K::train || (kind==K::morph && !recipients.empty() && view->unit_is(recipients.front(),UnitTypes::Zerg_Larva)))
							tooltip.push_back("Right-click to toggle repeat training");
						else if(kind==K::larvae)tooltip.push_back("Right-click to stop repeat training");
					}
				}
				draw_tip(tooltip,&tooltip_cost);
				break;
			}
		}
		if (!show_cursor) return;
		// Cursor.
		port3ds::CursorKind kind = port3ds::CursorKind::arrow;
		if (dragging) kind = port3ds::CursorKind::drag;
		else if (placing) kind=port3ds::CursorKind::arrow;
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
	void render(uint32_t* out, bool show_cursor = true,bool animate = true) {
		draw_world(animate);
		draw_console();
		const auto& wpe = view->tileset_img.wpe;
		uint32_t pal[256];
		for (int i = 0; i < 256; ++i) pal[i] = 0xff000000u | uint32_t(wpe[i * 4]) << 16 | uint32_t(wpe[i * 4 + 1]) << 8 | wpe[i * 4 + 2];
		for (int i = 0; i < screen_w * screen_h; ++i) out[i] = pal[frame8[i]];
		rgba = out;
		if(showcase()){
			for(int i=0;i<16;++i)ash_indices[i]=i;
			if(animate)cycle_palette(ash_indices,3,anim_ms);
		}
		if(liquid_pass())hd_terrain(pal,hd_effects ? int(anim_ms/15) : 0);
		if(hd_effects)hd_creep(pal);
		if(hd_effects){
			int set=st().game->tileset_index;
			if(set==0 || set==1 || set==4 || set==6 || set==7)hd_foliage(pal);
			hd_mineral_glow(pal);
		}
		if(hd_effects && (st().game->tileset_index==5 || st().game->tileset_index==6))
			hd_drift(st().game->tileset_index==6);
		if(hd_effects && st().game->tileset_index==6)hd_ice(pal);
		if(weather_effects)draw_weather(pal);
		if(keys.held(SDLK_LSHIFT,SDL_GetModState())){
			unsigned id;
			if(for_recipient(false,[&]{return engine.selected_indices(&id,1)!=0;}))if(auto* u=st().units_container.try_get(id))if(!u->owner && !view->ut_building(u)){
				auto last=u->sprite->position;
				int seq=0;
				auto point=[&](xy pos){
					if(pos==xy{} || pos.x<0 || pos.y<0 || pos.x>=st().game->map_width || pos.y>=st().game->map_height)return;
					auto delta=pos-last;
					int n=std::max(std::abs(delta.x),std::abs(delta.y));
					for(int i=0;i<n;i+=5){
						int x=last.x+delta.x*i/n-cam_x,y=last.y+delta.y*i/n-cam_y;
						if(map_pixel(x,y))rgba[y*screen_w+x]=0xff80ff88;
					}
					last=pos;++seq;
					int x=pos.x-cam_x,y=pos.y-cam_y;
					if(map_pixel(x,y) && map_pixel(x,y+12))text8_center(digits,std::to_string(seq),x,y,text_yellow);
				};
				if(!u->order_target.unit)point(u->order_target.pos);
				for(auto* order:ptr(u->order_queue))if(!order->target.unit)point(order->target.position);
			}
		}
		draw_rallies();draw_ranges();draw_aim();worker_labels();progress_bars();
		draw_placement(pal);
		draw_texts();
		draw_overlays(out, show_cursor);
	}
};

}
