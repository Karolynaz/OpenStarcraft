#pragma once
#include <SDL.h>
#include "engine.h"
#include "race_catalogue.h"
#include <vector>
#include <string>
#include <fstream>
#include <algorithm>

namespace pc {
// Only the desktop input boundary translates SDL keys. Simulation commands,
// control group indices and saved matches stay platform-independent.
struct MacHotkeys {
	struct Binding { SDL_Keycode key, physical; std::string label; };
	std::vector<Binding> rows;
	MacHotkeys() {
		auto add=[&](SDL_Keycode key,std::string label){rows.push_back({key,key,label});};
		add(SDLK_m,"Move"); add(SDLK_s,"Stop"); add(SDLK_a,"Attack");
		add(SDLK_p,"Patrol / replay pause"); add(SDLK_h,"Hold position");
		add(SDLK_g,"Gather"); add(SDLK_r,"Repair"); add(SDLK_c,"Cloak / return cargo");
		add(SDLK_b,"Build"); add(SDLK_v,"Advanced build");
		add(SDLK_t,"Stim packs"); add(SDLK_d,"Siege mode");
		add(SDLK_TAB,"Cycle types / terrain"); add(SDLK_SPACE,"Last alert / replay pause");
		for(int i=1;i<=10;++i)add(SDLK_0+i%10,"Control group "+std::to_string(i%10));
		for(int i=0;i<3;++i)add(SDLK_F2+i,"Camera location "+std::to_string(i+1));
		add(SDLK_F10,"Game menu");
		add(SDLK_LEFT,"Scroll left"); add(SDLK_RIGHT,"Scroll right");
		add(SDLK_UP,"Scroll up"); add(SDLK_DOWN,"Scroll down");
		add(SDLK_RETURN,"Chat"); add(SDLK_PAUSE,"Pause menu");
		add(SDLK_EQUALS,"Speed up"); add(SDLK_MINUS,"Slow down");
		add(SDLK_KP_PLUS,"Speed up (keypad)"); add(SDLK_KP_MINUS,"Slow down (keypad)");
		add(SDLK_KP_ENTER,"Chat (keypad)");
		add(SDLK_ESCAPE,"Cancel / game menu");
		add(SDLK_LCTRL,"Store group / select type");
		add(SDLK_LSHIFT,"Queue / add / save view");
		add(SDLK_LALT,"Transfer group / fullscreen");
		add(SDLK_F1,"Select army");
		add(SDLK_F5,"Next idle worker");
		add(SDLK_F6,"Game clock");
		add(SDLK_F7,"All health bars");
		add(SDLK_F8,"First group page");
		add(SDLK_F9,"Select first visible type");
		for(int k=SDLK_a;k<=SDLK_z;++k)if(!find(k))
			add(k,std::string("Command key ")+SDL_GetKeyName(k));
		// Negative identifiers are catalogue entries, never SDL keystrokes.
		using K=port3ds::OptionKind;
		auto product=[&](K kind,const auto& item) {
			auto id=-SDL_Keycode(port3ds::option_code(kind,unsigned(item.type)));
			if(!find(id))rows.push_back({id,0,item.name});
		};
		port3ds::catalogue::units([&](auto& p){product(K::train,p);});
		port3ds::catalogue::buildings([&](auto& p){product(K::build,p);});
		port3ds::catalogue::techs([&](auto& p){product(K::research,p);});
		port3ds::catalogue::upgrades([&](auto& p){product(K::upgrade,p);});
	}
	char command_letter(unsigned code) const {
		using K=port3ds::OptionKind;
		auto kind=K(code>>16);
		if(kind==K::addon)kind=K::build;
		if(kind==K::morph)kind=(code&65535)>=unsigned(bwgame::UnitTypes::Terran_Command_Center)?K::build:K::train;
		if(kind!=K::train && kind!=K::build && kind!=K::research && kind!=K::upgrade)return 0;
		auto row=find(-SDL_Keycode(port3ds::option_code(kind,code&65535)));
		if(!row || !row->physical)return 0;
		auto k=translate(row->physical);
		return k>=SDLK_a && k<=SDLK_z ? char('A'+k-SDLK_a):0;
	}
	const Binding* find(SDL_Keycode key) const {
		for(auto& r:rows)if(r.key==key)return &r;
		return nullptr;
	}
	SDL_Keycode physical(SDL_Keycode key) const {
		auto row=find(key);
		return row?row->physical:key;
	}
	static int mask(SDL_Keycode k) {
		if(k==SDLK_LCTRL || k==SDLK_RCTRL || k==SDLK_LGUI || k==SDLK_RGUI)return KMOD_CTRL|KMOD_GUI;
		if(k==SDLK_LSHIFT || k==SDLK_RSHIFT)return KMOD_SHIFT;
		if(k==SDLK_LALT || k==SDLK_RALT)return KMOD_ALT;
		return 0;
	}
	bool held(SDL_Keycode key,int mods) const {return (mask(physical(key)) & mods)!=0;}
	std::string name(SDL_Keycode key) const {
		auto v=physical(key);
		if(key<0 && !v)return "Auto";
		if(v==SDLK_LCTRL)return "Ctrl / Cmd";
		if(v==SDLK_LSHIFT)return "Shift";
		if(v==SDLK_LALT)return "Alt";
		return SDL_GetKeyName(v);
	}
	SDL_Keycode translate(SDL_Keycode key) const {
		for(auto& r:rows)if(r.key>=0 && r.physical==key)return r.key;
		return find(key)?SDLK_UNKNOWN:key;
	}
	bool bind(int i,SDL_Keycode key) {
		if(i<0 || size_t(i)>=rows.size() || !key || !*SDL_GetKeyName(key))return false;
		if(rows[i].key<0) {
			if(key==SDLK_BACKSPACE){rows[i].physical=0;return true;}
			auto k=translate(key);
			if(k<SDLK_a || k>SDLK_z)return false;
			rows[i].physical=key;
			return true;
		}
		if(bool(mask(rows[i].key))!=bool(mask(key)))return false;
		if(mask(key))for(auto k:{SDLK_LCTRL,SDLK_LSHIFT,SDLK_LALT})if(mask(key)==mask(k))key=k;
		for(auto& r:rows)if(r.key>=0 && r.physical==key) {
			std::swap(r.physical,rows[i].physical);
			return true;
		}
		rows[i].physical=key;
		return true;
	}
	void read(const std::string& dir) {
		std::ifstream f(dir+"mac-hotkeys.txt");
		SDL_Keycode k,v;
		while(f>>k>>v)for(size_t i=0;i<rows.size();++i)if(rows[i].key==k)bind(int(i),v);
	}
	void write(const std::string& dir) const {
		std::ofstream f(dir+"mac-hotkeys.txt");
		for(auto& r:rows)if(r.physical)f<<r.key<<" "<<r.physical<<"\n";
	}
};
}
