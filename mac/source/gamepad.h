// A game controller plays through the same events as the mouse and keyboard.
// The left stick moves the pointer, A is the left button and X the right one.
#pragma once
#include "menus.h"
namespace pc {
struct PadState {
	float lx=0,ly=0,rx=0,ry=0,lt=0,rt=0;
	uint32_t buttons=0;
	bool down(int b) const { return buttons>>b&1; }
};
struct Gamepad {
	SDL_GameController* device=nullptr;
	PadState last;
	float x=-1,y=0,pan_x=0,pan_y=0;
	uint64_t repeat_at=0, scroll_at=0;
	bool shift=false;

	void open() {
		if(device) return;
		for(int i=0;i<SDL_NumJoysticks();++i) if(SDL_IsGameController(i) && (device=SDL_GameControllerOpen(i))) break;
	}
	void changed(const SDL_Event& e) {
		if(e.type==SDL_CONTROLLERDEVICEADDED) open();
		else if(e.type==SDL_CONTROLLERDEVICEREMOVED && device && e.cdevice.which==SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(device))) {
			SDL_GameControllerClose(device); device=nullptr; open();
		}
	}
	PadState read() const {
		PadState s;
		if(!device) return s;
		auto axis=[&](SDL_GameControllerAxis a){return SDL_GameControllerGetAxis(device,a)/32767.f;};
		s.lx=axis(SDL_CONTROLLER_AXIS_LEFTX); s.ly=axis(SDL_CONTROLLER_AXIS_LEFTY);
		s.rx=axis(SDL_CONTROLLER_AXIS_RIGHTX); s.ry=axis(SDL_CONTROLLER_AXIS_RIGHTY);
		s.lt=axis(SDL_CONTROLLER_AXIS_TRIGGERLEFT); s.rt=axis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT);
		for(int b=0;b<SDL_CONTROLLER_BUTTON_MAX;++b) if(SDL_GameControllerGetButton(device,SDL_GameControllerButton(b))) s.buttons|=1u<<b;
		return s;
	}
	static float eased(float v) {
		const float a=std::abs(v);
		if(a<.18f) return 0;
		const float t=std::min(1.f,(a-.18f)/.8f);
		return (v<0?-1:1)*t*t;
	}
	void key(App& app,SDL_Keycode k,uint64_t now,int mod=0) {
		SDL_Event e{}; e.type=SDL_KEYDOWN;
		const bool battle=app.screen==App::Screen::game;
		e.key.keysym.sym=battle?app.assets.hotkeys_mac.physical(k):k;
		if(battle && mod&KMOD_CTRL) mod=MacHotkeys::mask(app.assets.hotkeys_mac.physical(SDLK_LCTRL));
		if(battle && mod&KMOD_SHIFT) mod=MacHotkeys::mask(app.assets.hotkeys_mac.physical(SDLK_LSHIFT));
		e.key.keysym.mod=Uint16(mod);
		app.event(e,now);
	}
	void mouse(App& app,Uint32 type,int button,uint64_t now) {
		SDL_Event e{}; e.type=type;
		if(type==SDL_MOUSEMOTION) { e.motion.x=int(x); e.motion.y=int(y); }
		else { e.button.button=Uint8(button); e.button.x=int(x); e.button.y=int(y); e.button.clicks=1; }
		app.event(e,now);
	}
	// The D-pad steps over the command card like over a menu.
	void step_card(GameScreen& g,int dx,int dy) {
		int best=-1; float score=1e9f;
		for(unsigned i=0;i<g.card_count;++i) {
			const auto b=g.action_box(g.card[i]);
			const float ox=b.x+b.w/2-x, oy=b.y+b.h/2-y;
			const bool inside=g.in_console(int(x),int(y)) && x>screen_w-160;
			if(!inside) { const float s=float(b.y)*10+b.x; if(s<score) { score=s; best=int(i); } continue; } // Enter at the first button.
			const float along=ox*dx+oy*dy, across=std::abs(ox*dy)+std::abs(oy*dx);
			if(along<8) continue;
			if(along+across*3<score) { score=along+across*3; best=int(i); }
		}
		if(best<0) return;
		const auto b=g.action_box(g.card[best]);
		x=b.x+b.w/2.f; y=b.y+b.h/2.f;
	}
	void update(App& app,const PadState& s,float dt,uint64_t now) {
		const auto pressed=[&](int b){return s.down(b) && !last.down(b);};
		const auto released=[&](int b){return !s.down(b) && last.down(b);};
		auto* g=app.game.get();
		const bool battle=app.screen==App::Screen::game && g && !g->alliances_open;
		const int mx=app.screen==App::Screen::game && g?g->mouse_x:app.mouse_x, my=app.screen==App::Screen::game && g?g->mouse_y:app.mouse_y;
		if(x<0 || int(x)!=mx || int(y)!=my) { x=mx; y=my; } // The real mouse has moved.
		const float dx=eased(s.lx)*520*dt, dy=eased(s.ly)*520*dt;
		bool moved=dx || dy;
		if(moved) { x=std::max(0.f,std::min(screen_w-1.f,x+dx)); y=std::max(0.f,std::min(screen_h-1.f,y+dy)); }
		if(battle) {
			const float speed=(400+app.key_scroll*200)*dt;
			pan_x+=eased(s.rx)*speed; pan_y+=eased(s.ry)*speed;
			const int px=int(pan_x),py=int(pan_y); pan_x-=px; pan_y-=py;
			if(px || py) { g->cam_x+=px; g->cam_y+=py; g->clamp_camera(); }
			// The left shoulder is Shift: queue orders, add to the selection.
			const bool hold=s.down(SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
			if(hold!=shift) {
				shift=hold;
				const int bit=MacHotkeys::mask(app.assets.hotkeys_mac.physical(SDLK_LSHIFT));
				SDL_SetModState(SDL_Keymod(hold?SDL_GetModState()|bit:SDL_GetModState()&~bit));
			}
		} else if(shift) { shift=false; SDL_SetModState(KMOD_NONE); }
		const int pad[]={SDL_CONTROLLER_BUTTON_DPAD_UP,SDL_CONTROLLER_BUTTON_DPAD_RIGHT,SDL_CONTROLLER_BUTTON_DPAD_DOWN,SDL_CONTROLLER_BUTTON_DPAD_LEFT};
		const SDL_Keycode arrows[]={SDLK_UP,SDLK_RIGHT,SDLK_DOWN,SDLK_LEFT};
		for(int d=0;d<4;++d) {
			bool go=pressed(pad[d]);
			if(go) repeat_at=now+380;
			else if(s.down(pad[d]) && now>=repeat_at && !(battle && (s.lt>.4f || s.rt>.4f))) { go=true; repeat_at=now+110; }
			if(!go) continue;
			if(!battle) { key(app,arrows[d],now); if(app.screen!=App::Screen::game) last_keys=true; }
			else if(s.rt>.4f) key(app,SDLK_1+d,now,KMOD_LCTRL); // store groups 1-4
			else if(s.lt>.4f) key(app,SDLK_1+d,now);            // recall them
			else { step_card(*g,d==1?1:d==3?-1:0,d==2?1:d==0?-1:0); moved=true; }
		}
		if(moved) { mouse(app,SDL_MOUSEMOTION,0,now); if(!battle) last_keys=dx || dy?false:last_keys; }
		const int a=SDL_CONTROLLER_BUTTON_A;
		if(battle || app.screen==App::Screen::game) {
			if(pressed(a)) { mouse(app,SDL_MOUSEBUTTONDOWN,SDL_BUTTON_LEFT,now); held=true; }
			if(pressed(SDL_CONTROLLER_BUTTON_X)) { mouse(app,SDL_MOUSEBUTTONDOWN,SDL_BUTTON_RIGHT,now); mouse(app,SDL_MOUSEBUTTONUP,SDL_BUTTON_RIGHT,now); }
			if(pressed(SDL_CONTROLLER_BUTTON_B)) {
				if(g && g->alliances_open) key(app,SDLK_ESCAPE,now);
				else if(g && (g->placing || g->targeting || g->sub_page)) key(app,SDLK_ESCAPE,now);
				else if(g && g->watching) key(app,SDLK_ESCAPE,now);
			}
			if(g && pressed(SDL_CONTROLLER_BUTTON_Y))
				for(unsigned i=0;i<g->card_count;++i) if(!std::strcmp(g->card[i].option.label,"Attack")) { g->use_button(g->card[i],shift); break; }
			if(pressed(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)) key(app,SDLK_F5,now);
			if(pressed(SDL_CONTROLLER_BUTTON_LEFTSTICK)) key(app,SDLK_F1,now);
			if(pressed(SDL_CONTROLLER_BUTTON_RIGHTSTICK)) key(app,SDLK_SPACE,now);
			if(pressed(SDL_CONTROLLER_BUTTON_BACK)) key(app,SDLK_TAB,now);
			if(pressed(SDL_CONTROLLER_BUTTON_START)) key(app,SDLK_F10,now);
		} else {
			// After the D-pad A confirms the highlight, after the stick it clicks.
			if(pressed(a)) {
				if(last_keys) key(app,SDLK_RETURN,now);
				else { mouse(app,SDL_MOUSEBUTTONDOWN,SDL_BUTTON_LEFT,now); held=true; }
			}
			if(pressed(SDL_CONTROLLER_BUTTON_B)) key(app,SDLK_ESCAPE,now);
			if(pressed(SDL_CONTROLLER_BUTTON_START)) key(app,app.screen==App::Screen::pause?SDLK_ESCAPE:SDLK_RETURN,now);
			const float turn=eased(s.ry);
			if(turn && now>=scroll_at) {
				SDL_Event e{}; e.type=SDL_MOUSEWHEEL; e.wheel.y=turn>0?-1:1;
				app.event(e,now); scroll_at=now+90;
			}
		}
		if(held && released(a)) { mouse(app,SDL_MOUSEBUTTONUP,SDL_BUTTON_LEFT,now); held=false; }
		last=s;
	}
private:
	bool last_keys=false, held=false;
};
}
