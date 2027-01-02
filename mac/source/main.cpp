// OpenBW desktop client for macOS: the port engine (campaigns, AI, saves)
// presented in the original 640x480 PC interface.
#include "game_screen.h"
#include "menus.h"
#include "gamepad.h"
#include "mac_audio.h"
#include "mac_menu.h"
#include <SDL.h>
#include <CoreGraphics/CoreGraphics.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <sys/stat.h>
#include <fstream>
#include <vector>

namespace bwgame { namespace ui {
void log_str(a_string s) { fwrite(s.data(), s.size(), 1, stdout); fflush(stdout); }
void fatal_error_str(a_string s) { std::fprintf(stderr, "fatal error: %s\n", s.c_str()); std::terminate(); }
}}

namespace {
uint64_t now_ms() {
	using namespace std::chrono;
	return uint64_t(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}
// Keep the full-resolution introduction separate from the 480-line game texture.
SDL_Texture* load_picture(SDL_Renderer* renderer,const std::string& name) {
	char* base=SDL_GetBasePath();
	if (!base) return nullptr;
	const auto path=std::string(base)+"menu-art/"+name+".png";
	SDL_free(base);
	auto source=CGDataProviderCreateWithFilename(path.c_str());
	if (!source) return nullptr;
	auto image=CGImageCreateWithPNGDataProvider(source,nullptr,false,kCGRenderingIntentDefault);
	CGDataProviderRelease(source);
	if (!image) return nullptr;
	const int w=CGImageGetWidth(image), h=CGImageGetHeight(image);
	auto surface=SDL_CreateRGBSurfaceWithFormat(0,w,h,32,SDL_PIXELFORMAT_ARGB8888);
	auto space=CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
	auto ctx=surface?CGBitmapContextCreate(surface->pixels,w,h,8,surface->pitch,space,
		uint32_t(kCGBitmapByteOrder32Little)|uint32_t(kCGImageAlphaPremultipliedFirst)):nullptr;
	CGColorSpaceRelease(space);
	SDL_Texture* result=nullptr;
	if (ctx) {
		CGContextDrawImage(ctx,CGRectMake(0,0,w,h),image);
		CGContextRelease(ctx);
		result=SDL_CreateTextureFromSurface(renderer,surface);
		if (result) SDL_SetTextureScaleMode(result,SDL_ScaleModeLinear);
	}
	SDL_FreeSurface(surface);
	CGImageRelease(image);
	return result;
}

void draw_startup(SDL_Renderer* renderer,SDL_Texture* image,uint32_t elapsed) {
	int w=0,h=0;
	SDL_QueryTexture(image,nullptr,nullptr,&w,&h);
	// Preserve both illustrated sides. In 16:9 only trim the empty top/bottom
	// margins. In 4:3 center the full image with black bars above and below.
	const int height=(pc::screen_w*h+w/2)/w;
	SDL_Rect src{0,0,w,h};
	if (height>pc::screen_h) {
		src.h=w*pc::screen_h/pc::screen_w;
		src.y=(h-src.h)/2;
	}
	SDL_Rect dst{0,std::max(0,(pc::screen_h-height)/2),pc::screen_w,std::min(height,int(pc::screen_h))};
	const Uint8 light=std::min(255u,elapsed*255/600);
	SDL_SetTextureColorMod(image,light,light,light);
	SDL_RenderCopy(renderer,image,&src,&dst);
}

bool file_exists(const std::string& p) { struct stat s{}; return !stat(p.c_str(), &s); }
std::string dirname(const std::string& p) { auto i = p.find_last_of('/'); return i == std::string::npos ? "." : p.substr(0, i); }

std::string find_data_root(const char* argv0, const char* override_root) {
	auto ok = [](const std::string& d) { return file_exists(d + "/StarDat.mpq") || file_exists(d + "/stardat.mpq"); };
	std::vector<std::string> candidates;
	if (override_root) candidates.push_back(override_root);
	if (const char* env = std::getenv("OPENBW_DATA")) candidates.push_back(env);
	if (char* base = SDL_GetBasePath()) {
		const std::string b = base; SDL_free(base);
		candidates.push_back(b + "openbw");                 // inside .app/Contents/Resources
		candidates.push_back(b + "../../../openbw");        // next to the .app
		candidates.push_back(b + "../../../../nintendo3ds/local-data/3ds/openbw");
		candidates.push_back(b + "../../../../../nintendo3ds/local-data/3ds/openbw");
	}
	if (char* pref = SDL_GetPrefPath("OpenBW", "OpenBW")) { candidates.push_back(std::string(pref) + "data"); SDL_free(pref); }
	candidates.push_back(dirname(argv0) + "/../nintendo3ds/local-data/3ds/openbw");
	candidates.push_back("nintendo3ds/local-data/3ds/openbw");
	candidates.push_back("../nintendo3ds/local-data/3ds/openbw");
	for (auto& c : candidates) if (ok(c)) return c;
	return {};
}
}

int main(int argc, char** argv) {
	const char* data_arg = nullptr;
	pc::LaunchRequest direct;
	const char* screenshot = nullptr;
	unsigned shot_frames = 48;
	bool fullscreen = false, mute = false;
	std::vector<std::string> script;
	unsigned wait_frames = 0;
	for (int i = 1; i < argc; ++i) {
		const std::string a = argv[i];
		auto next = [&]() -> const char* { return i + 1 < argc ? argv[++i] : ""; };
		if (a == "--data") data_arg = next();
		else if (a == "--map") { direct.kind = pc::LaunchRequest::skirmish; direct.map = next(); }
		else if (a == "--race") { const std::string r = next(); direct.race = r == "z" ? 0 : r == "p" ? 2 : 1; }
		else if (a == "--campaign") { direct.kind = pc::LaunchRequest::campaign; direct.mission = unsigned(std::atoi(next())); }
		else if (a == "--load") { direct.kind = pc::LaunchRequest::load; direct.map = next(); }
		else if (a == "--screenshot") screenshot = next();
		else if (a == "--frames") shot_frames = unsigned(std::atoi(next()));
		else if (a == "--fullscreen") fullscreen = true;
		else if (a == "--mute") mute = true;
		else if (a == "--script") { std::ifstream f(next()); std::string l; while (std::getline(f, l)) if (!l.empty() && l[0] != '#') script.push_back(l); }
	}
	if (screenshot) SDL_setenv("SDL_VIDEODRIVER", "dummy", 1), SDL_setenv("SDL_AUDIODRIVER", "dummy", 1);
	if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_EVENTS | (screenshot ? 0 : SDL_INIT_GAMECONTROLLER)) != 0) {
		std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
		return 1;
	}
	const std::string root = find_data_root(argv[0], data_arg);
	if (root.empty()) {
		SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "OpenBW",
			"Game data was not found.\n\nCopy StarDat.mpq, BrooDat.mpq and Patch_rt.mpq (plus the prepared campaign folder) into\n~/Library/Application Support/OpenBW/OpenBW/data\nor start with --data <folder>.", nullptr);
		return 1;
	}
	std::printf("Data: %s\n", root.c_str());
	pc::Assets assets;
	if (!assets.init(root)) {
		SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "OpenBW", ("Could not read the game data: " + assets.error).c_str(), nullptr);
		return 1;
	}
	std::string user_dir;
	if (char* pref = SDL_GetPrefPath("OpenBW", "OpenBW")) { user_dir = pref; SDL_free(pref); }
	else user_dir = "./";
	if (screenshot && std::getenv("OPENBW_TEST_PROFILE")) user_dir = std::string(std::getenv("OPENBW_TEST_PROFILE")) + "/";

	SDL_Window* window = SDL_CreateWindow("OpenBW", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1280, 960,
		SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI | (fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0));
	SDL_Renderer* renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
	if (!renderer) renderer = SDL_CreateRenderer(window, -1, 0);
	SDL_Texture* texture = nullptr;
	int applied_width = 0;
	SDL_ShowCursor(SDL_DISABLE);
	if (!screenshot) pc::install_menu_bar();
	int applied_scale = -1, applied_language = 0; bool applied_mute = false;

	const bool test_audio = std::find(script.begin(),script.end(),"music") != script.end();
	pc::Audio audio(assets.load, mute || (screenshot && !test_audio));
	pc::App app(assets, root, user_dir, audio);
	if (direct.kind != pc::LaunchRequest::none) app.launch(direct);

	std::vector<uint32_t> frame(pc::screen_w * pc::screen_h);
	SDL_Texture* startup=app.screen==pc::App::Screen::title?load_picture(renderer,"startup"):nullptr;
	SDL_Texture* result_art=nullptr;
	// Text and panels in the resolution of the window (sharp.h), laid over the game picture.
	SDL_Texture* fine=nullptr; int fine_w=0,fine_h=0;
	std::vector<uint32_t> fine_px;
	std::vector<uint8_t> fine_rows;
	const int test_scale=std::getenv("OPENBW_SHARP")?std::atoi(std::getenv("OPENBW_SHARP")):1;
	auto refine=[&](bool see_through) {
		auto& s=pc::sharp();
		const int k=s.k,w=pc::screen_w,h=pc::screen_h;
		fine_px.resize(size_t(w)*k*h*k); fine_rows.resize(h);
		bool any=false;
		for(int y=0;y<h;++y) {
			bool row=false;
			for(int x=0;x<w && !row;++x) row=s.screen.valid(y*w+x,frame[y*w+x]);
			auto* to=&fine_px[size_t(y)*k*w*k];
			if(!row) { if(fine_rows[y]) std::fill_n(to,size_t(w)*k*k,0u); fine_rows[y]=0; continue; }
			fine_rows[y]=1; any=true;
			for(int x=0;x<w;++x) {
				const int i=y*w+x;
				const bool valid=s.screen.valid(i,frame[i]);
				const auto* from=valid?s.screen.spot(i):nullptr;
				for(int n=0;n<k*k;++n) to[size_t(n/k)*w*k+x*k+n%k]=valid?from[n]:frame[i]&0xffffffu;
				if(valid && see_through) frame[i]=0;
			}
		}
		return any;
	};
	uint64_t last = now_ms();
	unsigned rendered = 0;
	pc::Gamepad gamepad;
	pc::PadState scripted; // set by the test commands "pad" and "stick"
	if (!screenshot) gamepad.open();
	while (!app.quit) {
		SDL_Event e;
		while (SDL_PollEvent(&e)) {
			if (e.type == SDL_QUIT) app.quit = true;
			else if (e.type == pc::menu_event_type()) app.menu_command(e.user.code);
			else if (e.type == SDL_CONTROLLERDEVICEADDED || e.type == SDL_CONTROLLERDEVICEREMOVED) gamepad.changed(e);
			else app.event(e, now_ms());
		}
		const uint64_t now = now_ms();
		if (gamepad.device || screenshot) gamepad.update(app, screenshot ? scripted : gamepad.read(), float(std::min<uint64_t>(now - last, 100)) / 1000.f, now);
		app.update(float(std::min<uint64_t>(now - last, 250)) / 1000.f, now, screenshot != nullptr);
		last = now;
		// Keep the cursor inside the window while playing so edge scrolling works.
		const bool want_grab = app.screen == pc::App::Screen::game && !screenshot;
		if (bool(SDL_GetWindowGrab(window)) != want_grab) SDL_SetWindowGrab(window, want_grab ? SDL_TRUE : SDL_FALSE);
		if (applied_width != pc::screen_w) {
			SDL_DestroyTexture(texture);
			applied_width = pc::screen_w;
			texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, applied_width, pc::screen_h);
			if (!texture) { std::fprintf(stderr, "%s\n", SDL_GetError()); break; }
			frame.resize(applied_width * pc::screen_h);
			if (!screenshot && !(SDL_GetWindowFlags(window) & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MAXIMIZED))) {
				int w;
				SDL_GetWindowSize(window, &w, nullptr);
				SDL_SetWindowSize(window, w, w * pc::screen_h / applied_width);
			}
			if (screenshot) SDL_SetWindowSize(window,applied_width,pc::screen_h);
			SDL_RenderSetLogicalSize(renderer, applied_width, pc::screen_h);
			applied_scale = -1;
		}
		if (!screenshot && app.language != applied_language) pc::set_menu_language(applied_language = app.language);
		if (app.scale_mode != applied_scale || app.muted != applied_mute) {
			// Scaling: smooth (linear), sharp (nearest) or sharp at whole multiples.
			applied_scale = app.scale_mode; applied_mute = app.muted;
			SDL_SetTextureScaleMode(texture, applied_scale == 0 ? SDL_ScaleModeLinear : SDL_ScaleModeNearest);
			SDL_RenderSetIntegerScale(renderer, applied_scale == 2 ? SDL_TRUE : SDL_FALSE);
			if (!screenshot) pc::set_menu_checks(applied_scale, applied_mute);
		}
		SDL_RenderClear(renderer);
		if (startup && app.screen==pc::App::Screen::title) {
			draw_startup(renderer,startup,app.elapsed_ms);
			if (screenshot) SDL_RenderReadPixels(renderer,nullptr,SDL_PIXELFORMAT_ARGB8888,frame.data(),pc::screen_w*4);
		} else {
			if (startup) { SDL_DestroyTexture(startup); startup=nullptr; }
			// Composite the native-resolution illustration behind the logical UI.
			const bool result=app.screen==pc::App::Screen::result;
			if(result && !result_art) result_art=load_picture(renderer,app.result_picture());
			if(result_art && !result) { SDL_DestroyTexture(result_art); result_art=nullptr; }
			if(result_art) {
				int w,h;
				SDL_QueryTexture(result_art,nullptr,nullptr,&w,&h);
				int sw=std::min(w,h*pc::screen_w/pc::screen_h);
				int sh=std::min(h,w*pc::screen_h/pc::screen_w);
				SDL_Rect src{(w-sw)/2,(h-sh)/2,sw,sh};
				SDL_SetTextureColorMod(result_art,175,175,175);
				SDL_RenderCopy(renderer,result_art,&src,nullptr);
			}
			SDL_SetTextureBlendMode(texture,result?SDL_BLENDMODE_BLEND:SDL_BLENDMODE_NONE);
			{
				int out_w=0,out_h=0;
				SDL_GetRendererOutputSize(renderer,&out_w,&out_h);
				pc::sharp().k=screenshot?std::max(1,std::min(3,test_scale)):out_h<=600?1:out_h<=1200?2:3;
			}
			app.render(frame.data());
			const int k=pc::sharp().k;
			const bool finer=k>1 && refine(result);
			SDL_UpdateTexture(texture, nullptr, frame.data(), pc::screen_w * 4);
			SDL_RenderCopy(renderer, texture, nullptr, nullptr);
			if(finer) {
				if(!fine || fine_w!=pc::screen_w*k || fine_h!=pc::screen_h*k) {
					SDL_DestroyTexture(fine);
					fine_w=pc::screen_w*k; fine_h=pc::screen_h*k;
					fine=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,fine_w,fine_h);
					if(fine) { SDL_SetTextureBlendMode(fine,SDL_BLENDMODE_BLEND); SDL_SetTextureScaleMode(fine,SDL_ScaleModeLinear); }
				}
				if(fine) { SDL_UpdateTexture(fine,nullptr,fine_px.data(),fine_w*4); SDL_RenderCopy(renderer,fine,nullptr,nullptr); }
			}
			if(screenshot && result) SDL_RenderReadPixels(renderer,nullptr,SDL_PIXELFORMAT_ARGB8888,frame.data(),pc::screen_w*4);
		}
		SDL_RenderPresent(renderer);
		// Test hook: --script FILE runs one line per frame once a match is up:
		// click X Y | rclick X Y | drag X0 Y0 X1 Y1 | key NAME | wait FRAMES | shot PATH | menu INDEX
		if (!script.empty() && wait_frames) --wait_frames;
		else if (!script.empty()) {
			const std::string line = script.front(); script.erase(script.begin());
			char cmd[32] = {}, arg[512] = {}; int a = 0, b = 0, c = 0, d = 0;
			std::sscanf(line.c_str(), "%31s", cmd);
			const std::string op = cmd;
			auto* g = app.game.get();
			const auto t = now_ms();
			if ((op == "click" || op == "move" || op == "drag") && (app.in_menu() || g) &&
				std::sscanf(line.c_str(), "%*s %d %d %d %d", &a, &b, &c, &d) == (op=="drag"?4:2)) {
				SDL_Event e{};
				e.type = SDL_MOUSEMOTION;
				e.motion.x = a;
				e.motion.y = b;
				app.event(e, t);
				if (op != "move") {
					e.type = SDL_MOUSEBUTTONDOWN;
					e.button.button = SDL_BUTTON_LEFT;
					e.button.x = a;
					e.button.y = b;
					app.event(e, t);
					if (op=="drag") {
						e.type=SDL_MOUSEMOTION;
						e.motion.x=c; e.motion.y=d;
						app.event(e,t);
					}
					e.type=SDL_MOUSEBUTTONUP;
					e.button.button=SDL_BUTTON_LEFT;
					e.button.x=op=="drag"?c:a; e.button.y=op=="drag"?d:b;
					app.event(e,t);
				}
			}
			else if(op=="csclick" && g && std::sscanf(line.c_str(),"%*s %d %d",&a,&b)==2){
				auto prev=SDL_GetModState();SDL_SetModState(SDL_Keymod(KMOD_LCTRL|KMOD_LSHIFT));
				g->mouse_move(a,b);g->mouse_down(SDL_BUTTON_LEFT,a,b,t,true);g->mouse_up(SDL_BUTTON_LEFT,a,b,t);SDL_SetModState(prev);
			}
			else if (op == "sclick" && g && std::sscanf(line.c_str(), "%*s %d %d", &a, &b) == 2) { g->mouse_move(a, b); g->mouse_down(SDL_BUTTON_LEFT, a, b, t, true); g->mouse_up(SDL_BUTTON_LEFT, a, b, t + 1000); }
			else if (op == "sdrag" && g && std::sscanf(line.c_str(), "%*s %d %d %d %d", &a, &b, &c, &d) == 4) { g->mouse_down(SDL_BUTTON_LEFT, a, b, t, true); g->mouse_move(c, d); g->mouse_up(SDL_BUTTON_LEFT, c, d, t); }
			else if (op == "srclick" && g && std::sscanf(line.c_str(), "%*s %d %d", &a, &b) == 2) { g->mouse_move(a, b); g->mouse_down(SDL_BUTTON_RIGHT, a, b, t, true); g->mouse_up(SDL_BUTTON_RIGHT, a, b, t); }
			else if ((op == "ckey" || op == "skey" || op == "akey") && std::sscanf(line.c_str(), "%*s %511s", arg) == 1) {
				SDL_Event e{}; e.type = SDL_KEYDOWN; e.key.keysym.sym = SDL_GetKeyFromName(arg); e.key.keysym.mod = op=="skey"?KMOD_LSHIFT:op=="akey"?KMOD_LALT:KMOD_LCTRL; app.event(e, t);
			}
			else if (op == "rclick" && g && std::sscanf(line.c_str(), "%*s %d %d", &a, &b) == 2) { g->mouse_move(a, b); g->mouse_down(SDL_BUTTON_RIGHT, a, b, t, false); g->mouse_up(SDL_BUTTON_RIGHT, a, b, t); }
			else if (op == "key" && std::sscanf(line.c_str(), "%*s %511s", arg) == 1) {
				SDL_Event e{}; e.type = SDL_KEYDOWN; e.key.keysym.sym = SDL_GetKeyFromName(arg); app.event(e, t);
			}
			else if (op == "wait" && std::sscanf(line.c_str(), "%*s %d", &a) == 1) wait_frames = unsigned(a);
			else if (op == "menu" && std::sscanf(line.c_str(), "%*s %d", &a) == 1) app.activate(a);
			else if (op == "terrainbench" && g) {
				unsigned start_ms=0; std::sscanf(line.c_str(),"%*s %u",&start_ms);
				// Same camera and game state, no simulation, frame limiter or presentation.
				const auto saved_ms=g->anim_ms;
				const bool saved_hd=g->hd_effects;
				for(int mode=0;mode<3;++mode){
					g->hd_effects=mode==2;
					std::array<double,121> samples{};
					for(unsigned i=0;i<samples.size();++i){
						g->anim_ms=start_ms+i*17;
						auto start=std::chrono::steady_clock::now();
						g->render(frame.data(),false,mode!=0);
						samples[i]=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count();
					}
					std::sort(samples.begin(),samples.end());
					std::printf("terrainbench mode=%d width=%d median_us=%.1f p95_us=%.1f\n",mode,pc::screen_w,samples[60],samples[114]);
				}
				g->anim_ms=saved_ms;
				g->hd_effects=saved_hd;
			}
			else if (op == "camera" && g && std::sscanf(line.c_str(), "%*s %d %d", &a, &b) == 2) g->center_on(a, b);
			else if (op == "shot" && std::sscanf(line.c_str(), "%*s %511s", arg) == 1) {
				// Optional animation timestamp for reproducible terrain comparisons.
				if(g && std::sscanf(line.c_str(), "%*s %*s %d", &a)==1 && a>=0){
					const auto saved=g->anim_ms;
					g->anim_ms=unsigned(a);
					g->render(frame.data(),false);
					g->anim_ms=saved;
				}
				SDL_Surface* s = SDL_CreateRGBSurfaceWithFormatFrom(frame.data(), pc::screen_w, pc::screen_h, 32, pc::screen_w * 4, SDL_PIXELFORMAT_ARGB8888);
				SDL_SaveBMP(s, arg); SDL_FreeSurface(s);
				std::printf("shot %s sel=%u frame=%u minerals=%d ai_workers=%u ai_army=%u ai_buildings=%u\n", arg, [&]{ static unsigned ids[port3ds::Engine::unit_capacity]; return app.engine ? unsigned(app.engine->selected_indices(ids, port3ds::Engine::unit_capacity)) : 0u; }(), app.engine ? app.engine->frame() : 0, app.engine ? app.engine->snapshot(false, false).minerals : 0, app.engine ? app.engine->snapshot(true, false).players[1].workers : 0, app.engine ? app.engine->snapshot(true, false).players[1].army : 0, app.engine ? app.engine->snapshot(true, false).players[1].buildings : 0);
			}
			else if (op == "gather" && g && app.engine) {
				// Send the selection to the nearest visible mineral field.
				std::vector<port3ds::UnitView> units(port3ds::Engine::unit_capacity);
				const auto n = app.engine->visible_units(units.data(), units.size());
				const int cx = g->cam_x + 320, cy = g->cam_y + 180;
				long best = -1; int bx = 0, by = 0;
				for (size_t i = 0; i < n; ++i) if (units[i].mineral) {
					const long d = long(units[i].x - cx) * (units[i].x - cx) + long(units[i].y - cy) * (units[i].y - cy);
					if (best < 0 || d < best) { best = d; bx = units[i].x; by = units[i].y; }
				}
				if (best >= 0) app.engine->command(port3ds::Command::context, bx, by);
			}
			else if (op == "clickmineral" && g && app.engine) {
				// Left-click the nearest visible mineral field (tests targeted buttons).
				std::vector<port3ds::UnitView> units(port3ds::Engine::unit_capacity);
				const auto n = app.engine->visible_units(units.data(), units.size());
				const int cx = g->cam_x + 320, cy = g->cam_y + 180;
				long best = -1; int bx = 0, by = 0;
				for (size_t i = 0; i < n; ++i) if (units[i].mineral) {
					const long d = long(units[i].x - cx) * (units[i].x - cx) + long(units[i].y - cy) * (units[i].y - cy);
					if (best < 0 || d < best) { best = d; bx = units[i].x; by = units[i].y; }
				}
				if (best >= 0) { g->center_on(bx, by); const int sx = bx - g->cam_x, sy = by - g->cam_y; g->mouse_move(sx, sy); g->mouse_down(SDL_BUTTON_LEFT, sx, sy, t, false); g->mouse_up(SDL_BUTTON_LEFT, sx, sy, t); }
			}
			else if (op == "iconsheet" && g && app.engine && std::sscanf(line.c_str(), "%*s %d %511s", &a, arg) == 2) {
				// Debug: icons a..a+79 on a 10x8 grid, numbered by position.
				std::fill(frame.begin(), frame.end(), 0xff000000u);
				for (int i = 0; i < 80; ++i) g->blit_sprite(frame.data(), app.engine->command_icon(unsigned(a + i), true), (i % 10) * 64 + 8, (i / 10) * 60 + 8);
				SDL_Surface* s = SDL_CreateRGBSurfaceWithFormatFrom(frame.data(), pc::screen_w, pc::screen_h, 32, pc::screen_w * 4, SDL_PIXELFORMAT_ARGB8888);
				SDL_SaveBMP(s, arg); SDL_FreeSurface(s);
			}
			else if (op == "fine" && std::sscanf(line.c_str(), "%*s %511s", arg) == 1 && pc::sharp().k > 1) {
				// The composed picture in k times the resolution.
				const int k = pc::sharp().k, w = pc::screen_w * k, h = pc::screen_h * k;
				app.render(frame.data());
				refine(false);
				std::vector<uint32_t> big(size_t(w) * h);
				size_t spots = 0;
				for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
					const auto c = fine_px[size_t(y) * w + x];
					spots += c >> 24 != 0;
					big[size_t(y) * w + x] = c >> 24 ? c : frame[size_t(y / k) * pc::screen_w + x / k];
				}
				SDL_Surface* sf = SDL_CreateRGBSurfaceWithFormatFrom(big.data(), w, h, 32, w * 4, SDL_PIXELFORMAT_ARGB8888);
				SDL_SaveBMP(sf, arg); SDL_FreeSurface(sf);
				std::printf("fine %dx%d spots=%zu\n", w, h, spots);
			}
			else if (op == "part" && g && std::sscanf(line.c_str(), "%*s %d", &a) == 1) {
				// Redraw between two simulation steps (A percent of the way).
				g->view->step_part = float(a) / 100; g->render(frame.data(), false);
				unsigned long sum = 0; for (auto p : g->frame8) sum = sum * 31 + p;
				std::printf("part %d sum=%lu\n", a, sum);
				g->view->step_part = 1;
			}
			else if (op == "lines" && app.engine) {
				// Every text the mission map holds, and whether it has a translation.
				for (unsigned id = 1; id < 2048; ++id) {
					const auto s = app.engine->campaign_line(id);
					std::string lt;
					if (!s.empty()) std::printf("line %u %d\n", id, int(pc::lang::spoken().find(pc::lang::text_key(s), lt)));
				}
			}
			else if (op == "pad" && std::sscanf(line.c_str(), "%*s %511s %d", arg, &a) == 2) {
				const auto b = SDL_GameControllerGetButtonFromString(arg);
				if (b >= 0) scripted.buttons = a ? scripted.buttons | 1u << b : scripted.buttons & ~(1u << b);
				else if (!std::strcmp(arg, "lt")) scripted.lt = float(a); else if (!std::strcmp(arg, "rt")) scripted.rt = float(a);
			}
			else if (op == "stick" && std::sscanf(line.c_str(), "%*s %d %d %d %d", &a, &b, &c, &d) == 4) { scripted.lx = a / 100.f; scripted.ly = b / 100.f; scripted.rx = c / 100.f; scripted.ry = d / 100.f; }
			else if (op == "pointer") std::printf("pointer %d,%d camera %d,%d screen=%d targeting=%d\n", g ? g->mouse_x : app.mouse_x, g ? g->mouse_y : app.mouse_y, g ? g->cam_x : 0, g ? g->cam_y : 0, int(app.screen), g ? int(g->targeting) : 0);
			else if (op == "blur" && g) { app.focus_lost(); std::printf("blur screen=%d\n", int(app.screen)); }
			else if (op == "autosave") { app.autosave(); std::printf("autosave frame=%u\n", app.engine ? app.engine->frame() : 0); }
			else if (op == "save" && app.engine && std::sscanf(line.c_str(), "%*s %d", &a) == 1) { app.save_slot(unsigned(a)); std::printf("save %d: frame=%u %s\n", a, app.engine ? app.engine->frame() : 0, app.game ? app.game->status.c_str() : "?"); }
			else if (op == "load" && std::sscanf(line.c_str(), "%*s %d", &a) == 1) { pc::LaunchRequest r; r.kind = pc::LaunchRequest::load; r.map = app.slot_path(unsigned(a)); app.launch(r); }
			else if (op == "sides" && app.engine && app.game) {
				const auto snap = app.engine->snapshot(true, false);
				unsigned ai = 0, bases = 0;
				for (const auto& side : snap.players) {
					ai += side.ai;
					bases += side.buildings > 0;
				}
				std::printf("sides ai=%u bases=%u color7=%u\n", ai, bases, unsigned(app.game->st().players[7].color));
			}
			else if (op == "units" && app.engine) {
				// Print a checksum of unit positions (save/load determinism tests).
				std::vector<port3ds::UnitView> units(port3ds::Engine::unit_capacity);
				const auto n = app.engine->visible_units(units.data(), units.size());
				unsigned long sum = 0; for (size_t i = 0; i < n; ++i) sum = sum * 31 + unsigned(units[i].x) * 7919u + unsigned(units[i].y);
				port3ds::UnitView sel[64]; const auto k = app.engine->selected_units(sel, 64); long mx = 0; for (size_t i = 0; i < k; ++i) mx += sel[i].x;
				std::printf("units frame=%u n=%zu sum=%lu sel_mean_x=%ld\n", app.engine->frame(), n, sum, k ? mx / long(k) : -1);
			}
			else if (op == "wavcheck" && std::sscanf(line.c_str(), "%*s %511s", arg) == 1) {
				// Debug: report whether sound\<arg> decodes and its length.
				auto c = audio.load_wav(arg);
				std::printf("wav %s %s %.2fs\n", arg, c ? "ok" : "missing", c ? c->samples.size() / 22050.0 : 0.0);
			}
			else if (op == "sfxcheck" && std::sscanf(line.c_str(), "%*s %d", &a) == 1) {
				const bool before = audio.effects[unsigned(a)] != nullptr;
				audio.ensure(unsigned(a));
				std::printf("sfx %d bank=%d now=%d name=%s\n", a, int(before), int(audio.effects[unsigned(a)] != nullptr), unsigned(a) < audio.sfx_names.size() ? audio.sfx_names[unsigned(a)].c_str() : "?");
			}
			else if (op == "filecheck" && std::sscanf(line.c_str(), "%*s %511s", arg) == 1) {
				bwgame::a_vector<uint8_t> d; const bool ok = pc::try_load(assets.load, d, arg);
				std::printf("file %s %s %zu\n", arg, ok ? "ok" : "missing", d.size());
			}
			else if (op == "dump" && std::sscanf(line.c_str(), "%*s %255s %255s", arg, arg + 256) == 2) {
				// Debug: copy a file out of the MPQs.
				bwgame::a_vector<uint8_t> d; pc::try_load(assets.load, d, arg);
				if (FILE* f = std::fopen(arg + 256, "wb")) { std::fwrite(d.data(), 1, d.size(), f); std::fclose(f); }
			}
			else if (op == "grpsheet" && std::sscanf(line.c_str(), "%*s %d %160s %160s %160s", &a, arg, arg + 170, arg + 340) == 4) {
				// Debug: GRP frames a..a+47 in an 8x6 grid with a PCX palette.
				bwgame::grp_t grp; const auto pal = pc::load_pcx(assets.load, arg + 170);
				std::fill(frame.begin(), frame.end(), 0xff202020u);
				if (pc::load_grp(assets.load, arg, grp)) {
					std::vector<uint8_t> buf(pc::screen_w * pc::screen_h, 0);
					for (int i = 0; i < 48 && size_t(a + i) < grp.frames.size(); ++i)
						pc::blit_grp(grp, size_t(a + i), (i % 8) * 80, (i / 8) * 80, buf.data(), pc::screen_w, pc::screen_w, pc::screen_h, [](uint8_t c) { return c; });
					for (size_t i = 0; i < buf.size(); ++i) if (buf[i]) { const auto c = pal.palette[buf[i]]; frame[i] = 0xff000000u | c.r << 16 | c.g << 8 | c.b; }
					std::printf("grp %s frames=%zu %zux%zu\n", arg, grp.frames.size(), grp.width, grp.height);
				}
				SDL_Surface* sf = SDL_CreateRGBSurfaceWithFormatFrom(frame.data(), pc::screen_w, pc::screen_h, 32, pc::screen_w * 4, SDL_PIXELFORMAT_ARGB8888);
				SDL_SaveBMP(sf, arg + 340); SDL_FreeSurface(sf);
			}
			else if (op == "damage" && g && std::sscanf(line.c_str(), "%*s %d", &a) == 1) {
				// Test: set every own unit of type A to a third of its hit points,
				// and pretend player 2 hit it (drives the under-attack alert).
				for (auto* u : bwgame::ptr(g->st().player_units[0])) if (int(u->unit_type->id) == a) { u->hp = u->hp / 3; u->last_attacking_player = 2; }
			}
			else if (op == "orders" && app.engine) {
				port3ds::UnitView sel[64]; const auto k = app.engine->selected_units(sel, 64);
				std::printf("orders");
				for (size_t i = 0; i < k; ++i) std::printf(" %u:%u hp=%d", sel[i].type, sel[i].order, sel[i].hp);
				std::printf("\n");
			}
			else if (op == "hp" && app.engine && std::sscanf(line.c_str(), "%*s %d", &a) == 1) {
				std::vector<port3ds::UnitView> units(port3ds::Engine::unit_capacity);
				const auto n = app.engine->visible_units(units.data(), units.size());
				for (size_t i = 0; i < n; ++i) if (int(units[i].type) == a && units[i].owner == 0) std::printf("hp type=%d %d/%d at %d,%d\n", a, units[i].hp, units[i].max_hp, units[i].x, units[i].y);
			}
			else if (op == "alert" && app.engine) { const auto al = app.engine->latest_alert(); std::printf("alert frame=%u at %d,%d now=%u\n", al.frame, al.x, al.y, app.engine->frame()); }
			else if (op == "allies" && g) {
				std::printf("allies");
				for(unsigned i=1;i<port3ds::lobby_slots;++i)
					std::printf(" %u=%d/%d",i,g->st().alliances[0][i],g->st().alliances[i][0]);
				std::printf("\n");
			}
			else if (op == "tooltip" && g) {
				std::printf("tooltip");
				for(const auto& line:g->tooltip)std::printf(" [%s]",line.c_str());
				for(int i=0;i<g->tooltip_cost.count;++i)if(g->tooltip_cost.shown(i))std::printf(" cost%d=%s",i,g->tooltip_cost.value(i).c_str());
				std::printf("\n");
			}
			else if(op=="details" && g){
				for(auto* unit:g->squad(false)){
					unsigned passengers=0;
					for(auto* v:g->view->loaded_units(unit)){(void)v;++passengers;}
					auto* p=g->engine.policy(g->uid(unit));
					std::printf("details type=%u passengers=%u timer=%d rally=%u drones=%u repeat=%u spell=%u queue=",unsigned(unit->unit_type->id),passengers,unit->main_order_timer,p?p->army.count:0,p?p->workers.count:0,p?p->repeat:0,p?p->spell:0);
					for(auto* type:unit->build_queue)std::printf("%u,",unsigned(type->id));
					std::printf("\n");
				}
			}
			else if (op == "hud" && g) {
				const auto info = app.engine->selection_info();
				std::printf("hud queue=%u hp=%d shields=%d terrain=%d placing=%d\n",
					info.queue_count, info.hp, info.shields, int(g->view->minimap_terrain), int(g->placing));
			}
			else if (op == "card" && g) {
				std::printf("card");
				for (unsigned i = 0; i < g->card_count; ++i) std::printf(" [%d,%d %s]", g->card[i].x, g->card[i].y, g->card[i].option.label);
				std::printf("\n");
			}
			else if (op == "replay" && std::sscanf(line.c_str(), "%*s %d", &a) == 1) { pc::LaunchRequest r; r.kind = pc::LaunchRequest::replay; r.map = a >= 0 ? app.slot_path(unsigned(a)) : app.user_dir + "session.ob3"; app.launch(r); }
			else if (op == "nextmusic") audio.next_track();
			else if (op == "music") {
				std::lock_guard<std::mutex> guard(audio.lock);
				std::printf("music %s samples=%zu\n",audio.now_playing.c_str(),audio.music.size());
			}
			else if (op == "panel") std::printf("panel shift=%d pending=%d first=%d scroll=%d\n",app.panel_shift(),app.departing,app.cards.first,app.scroll);
			else if (op == "titlepage") std::printf("titlepage %d pos=%.2f lang=%d\n", app.page, app.page_pos, app.language);
			else if (op == "screen") std::printf("screen %d items=%zu first=%s\n", int(app.screen), app.items.size(), app.items.empty() ? "" : app.items[0].label.c_str());
			else if (op == "chat" && g) { app.enter_message(line.size() > 5 ? line.substr(5) : ""); std::printf("chat: %s\n", g->status.c_str()); }
			else if (op == "result") std::printf("result screen=%d winner=%d\n", int(app.screen), app.engine ? app.engine->snapshot(false, false).winner : -9);
			else if (op == "text" && line.size()>5) {
				SDL_Event input{};
				input.type = SDL_TEXTINPUT;
				SDL_strlcpy(input.text.text, line.c_str() + 5, sizeof input.text.text);
				app.event(input, now);
			}
			else if (op == "menucmd" && std::sscanf(line.c_str(), "%*s %d", &a) == 1) { app.menu_command(a); std::printf("menucmd %d screen=%d scale=%d\n", a, int(app.screen), app.scale_mode); }
			else if (op == "replaystate") std::printf("replaystate ready=%d finished=%d frame=%u screen=%d error=%s\n", app.engine ? int(app.engine->ready()) : 0, app.engine ? int(app.engine->replay_finished()) : 0, app.engine ? app.engine->frame() : 0, int(app.screen), app.engine && app.engine->error() ? app.engine->error() : "");
			else if (op == "press" && g && line.size() > 6) {
				// Click the command card button whose label contains the text.
				const std::string want = line.substr(6);
				for (unsigned i = 0; i < g->card_count; ++i) if (std::string(g->card[i].option.label).find(want) != std::string::npos) {
					const int x = g->card[i].x + 18, y = g->card[i].y + 17; g->mouse_move(x, y); g->mouse_down(SDL_BUTTON_LEFT, x, y, t, false); g->mouse_up(SDL_BUTTON_LEFT, x, y, t); break;
				}
			}
			else if (op == "activate" && app.engine && std::sscanf(line.c_str(), "%*s %d %d %d", &a, &b, &c) == 3) { const bool ok = app.engine->activate(a, b, c != 0); std::printf("activate %d: %s\n", int(ok), app.engine->command_status()); }
			else if (op == "perform" && app.engine && std::sscanf(line.c_str(), "%*s %x %d %d", &a, &b, &c) == 3) { const bool ok = app.engine->perform(unsigned(a), b, c); std::printf("perform %d: %s\n", int(ok), app.engine->command_status()); }
			else if (op == "quit") app.quit = true;
		}
		if (screenshot && script.empty() && applied_width == pc::screen_w && ++rendered >= shot_frames) {
			SDL_Surface* s = SDL_CreateRGBSurfaceWithFormatFrom(frame.data(), pc::screen_w, pc::screen_h, 32, pc::screen_w * 4, SDL_PIXELFORMAT_ARGB8888);
			SDL_SaveBMP(s, screenshot);
			SDL_FreeSurface(s);
			std::printf("Saved %s\n", screenshot);
			break;
		}
		if (screenshot) SDL_Delay(1);
	}
	app.autosave();
	if(result_art) SDL_DestroyTexture(result_art);
	if (startup) SDL_DestroyTexture(startup);
	SDL_DestroyTexture(fine);
	SDL_DestroyTexture(texture);
	SDL_DestroyRenderer(renderer);
	SDL_DestroyWindow(window);
	SDL_Quit();
	return 0;
}
