// Included in App. Folder entries end in '/', files retain their launch paths.
	struct MapEntry { std::string path; int file; };
	std::vector<MapEntry> browser;
	std::string folder, map_query;
	std::vector<std::string> favorites;
	bool favorites_only=false;

	static std::string map_lower(std::string text){
		for(char& c:text)c=char(std::tolower(static_cast<unsigned char>(c)));
		return text;
	}
	bool favorite(const std::string& path)const{
		return std::find(favorites.begin(),favorites.end(),path)!=favorites.end();
	}
	void remember_custom(const LaunchRequest& request){

		std::ofstream out(user_dir+"last-custom.txt");
		out<<request.map<<'\n'<<request.race<<' '<<request.game_type;
		for(int v:request.opponents)out<<' '<<v;
		for(auto v:request.teams)out<<' '<<v;
		for(auto v:request.colors)out<<' '<<v;
		for(int v:request.levels)out<<' '<<v;
		out<<' '<<request.funds<<' '<<request.start<<' '<<request.pace;
	}
	bool restore_custom(){
		std::ifstream in(user_dir+"last-custom.txt");
		LaunchRequest r;r.kind=LaunchRequest::skirmish;
		if(!std::getline(in,r.map) || !(in>>r.race>>r.game_type) || r.race>3 || r.game_type>2)return false;
		for(auto& v:r.opponents)if(!(in>>v)||v< -1||v>3)return false;
		for(auto& v:r.teams)if(!(in>>v)||v>7)return false;
		for(auto& v:r.colors)if(!(in>>v)||v>7)return false;
		for(auto& v:r.levels)if(!(in>>v)||v< -1||v>1)return false;
		if(in>>r.funds>>r.start>>r.pace){
			if(r.funds>3 || r.start>=8 || r.pace>2)return false;
		}else r.funds=r.start=r.pace=0;
		auto it=std::find(maps.begin(),maps.end(),r.map);
		if(it==maps.end())return false;
		skirmish_map=int(it-maps.begin());capacity_filter=0;map_query.clear();favorites_only=false;
		browse("");
		if(!preview.valid)return false;
		if(r.start>=unsigned(slot_count()))r.start=0;
		skirmish_setup=r;configured_map=skirmish_map;lobby_tab=0;open_custom(true);
		return true;
	}
	int map_list_top=0, map_row=0, lobby_tab=0;
	bool lobby=false;
	port3ds::MapPreview preview;
	std::map<int,unsigned> player_counts;
	static constexpr int map_rows=7, map_top=172, map_step=27, map_end=map_top+map_rows*map_step;
	unsigned capacity_filter=0;
	int configured_map=-1;
	int slot_count() const { return std::min(8,std::max(1,int(preview.players))); }
	int player_y(int p) const {
		if(lobby_tab) return 116+31*p;
		// Slot zero is the human. Leave a small gap after the last computer.
		const int computers=slot_count()-1;
		return 110+30*(p ? p-1 : computers)+(!p && computers ? 10 : 0);
	}
	bool closed(int p) const { return p>0 && skirmish_setup.opponents[p-1]<0; }
	int player_left() const { return 65; }
	int race_x() const { return 235+inset()/2; }
	int level_x() const { return 408+inset(); }
	int col_end() const { return screen_w-88; }
	unsigned capacity(int file) {
		auto cached=player_counts.find(file);
		if(cached!=player_counts.end()) return cached->second;
		port3ds::MapPreview meta{};
		port3ds::Engine::preview_map(root.c_str(),map_file(maps[file]).c_str(),meta,true);
		return player_counts[file]=meta.players;
	}
	ScrollBar map_bar() const { return {318+inset(),map_top,map_end,map_rows,std::max(0,int(browser.size())-map_rows)}; }
	void select_map(int row) {
		if(browser.empty()) { skirmish_map=-1; preview={}; map_row=0; return; }
		map_row=std::max(0,std::min(row,int(browser.size())-1));
		map_list_top=std::max(std::min(map_list_top,map_row),map_row-map_rows+1);
		skirmish_map=browser[map_row].file;
		preview={};
		if(skirmish_map>=0) {
			port3ds::Engine::preview_map(root.c_str(),map_file(maps[skirmish_map]).c_str(),preview);
			player_counts[skirmish_map]=preview.players;
		}
	}
	void browse(std::string path) {
		folder=path;
		browser.clear();
		if(!path.empty()) browser.push_back({"..",-1});
		std::map<std::string,int> dirs;
		if(!capacity_filter && map_query.empty() && !favorites_only) for(int i=0;i<int(maps.size());++i) if(maps[i].compare(0,path.size(),path)==0) {
			auto end=maps[i].find('/',path.size());
			if(end!=std::string::npos) dirs[maps[i].substr(0,end+1)]=-1;
		}
		for(auto& d:dirs) browser.push_back({d.first,-1});
		int row=int(browser.size());
		// At the root, include every installed map, even in nested folders.
		for(int i=0;i<int(maps.size());++i) {
			if(!path.empty() && (maps[i].compare(0,path.size(),path)!=0 || maps[i].find('/',path.size())!=std::string::npos)) continue;
			if(favorites_only && !favorite(maps[i]))continue;
			if(!map_query.empty() && map_lower(maps[i]).find(map_query)==std::string::npos)continue;
			if(capacity_filter && capacity(i)!=capacity_filter) continue;
			if(i==skirmish_map) row=int(browser.size());
			browser.push_back({maps[i],i});
		}
		map_list_top=0;
		select_map(row==int(browser.size())?0:row);
	}
	void show_skirmish() {
		favorites.clear();
		std::ifstream in(user_dir+"favorite-maps.txt");
		std::string name;
		while(std::getline(in,name))if(!name.empty())favorites.push_back(name);
		browse(folder);
		open_custom(false);
	}
	void open_custom(bool settings) {
		lobby=settings;
		combo=grab_offset=-1;
		open(Screen::skirmish,settings?"Custom Settings":"Select map",{{settings?"Start":"Next",!browser.empty()},{settings?"Back":"Cancel"}},Screen::main);
	}
	void custom_action(int i) {
		if(i==1) {
			if(lobby) open_custom(false); else show_main();
		} else if(lobby) {
			auto match=skirmish_setup;
			match.map=maps[skirmish_map];
			remember_custom(match);
			if(match.race==3) match.race=unsigned(std::time(nullptr))%3;
			launch(match);
		} else if(skirmish_map<0) {
			auto path=browser[map_row].path;
			if(path=="..") path=folder.substr(0,folder.substr(0,folder.size()-1).rfind('/')+1);
			browse(path);
			entry=1;
		} else if(preview.valid && showcase(maps[skirmish_map])) {
			LaunchRequest demo;
			demo.kind=LaunchRequest::skirmish;
			demo.map=maps[skirmish_map];demo.game_type=2;demo.race=1;
			launch(demo);
		} else if(preview.valid) {
			// Keep Off selections when going Back and reopening the same map.
			if(configured_map!=skirmish_map) {
				configured_map=skirmish_map;
				skirmish_setup.start=0;
				for(int p=1;p<8;++p) {
					auto& race=skirmish_setup.opponents[p-1];
					if(p>=slot_count()) race=-1;
					else if(race<0) race=3;
				}
			}
			lobby_tab=0;
			open_custom(true);
		} else entry=1;
	}
	enum Field { Filter, Mode, Race, Team, Level, Color, Funds, StartSlot, Pace };
	struct Choice {
		MenuItem box;
		Field field;
		int side,value;
		std::vector<std::string> names;
		static constexpr int pad=6;
		int top() const {
			int h=20*int(names.size())+2*pad;
			return box.y1+h>389?box.y0-h:box.y1;
		}
	};
	std::vector<Choice> fields() const {
		std::vector<Choice> result;
		auto add=[&](Field f,int side,int x,int y,int width,int value,std::vector<std::string> names) {
			result.push_back({{"",true,"",x,y,x+width,y+(lobby?25:28)},f,side,value,names});
		};
		const auto& s=skirmish_setup;
		if(!lobby) {
			add(Filter,0,157,101,178+inset(),capacity_filter?capacity_filter-1:0,
				{"1-8 Players","2 Players","3 Players","4 Players","5 Players","6 Players","7 Players","8 Players"});
			if(skirmish_map<0 || !showcase(maps[skirmish_map]))add(Mode,0,157,136,178+inset(),s.game_type,{"Melee","Free For All","Use Map Settings"});
		} else if(s.game_type!=2 && lobby_tab==1){
			std::vector<std::string> starts;
			for(int i=1;i<=slot_count();++i)starts.push_back("Position "+std::to_string(i));
			add(Funds,0,290+inset(),116,250+inset(),s.funds,{"50","200","500","1000"});
			add(StartSlot,0,290+inset(),168,250+inset(),s.start,starts);
			add(Pace,0,290+inset(),220,250+inset(),s.pace,{"Standard","Early pressure","Build up"});
		} else if(s.game_type!=2) {
			for(int p=0;p<slot_count();++p) {
				int y=player_y(p);
				if(!lobby_tab) {
					add(Race,p,race_x(),y,level_x()-race_x()-12,p?s.opponents[p-1]:int(s.race),{"Zerg","Terran","Protoss","Random"});
					if(p) {
						auto& race=result.back();
						if(closed(p)) race.value=int(race.names.size());
						race.names.push_back("Off");
					}
					if(p && !closed(p)) add(Level,p,level_x(),y,col_end()-level_x(),s.levels[p],{"Easy","Normal"});
				} else {
					if(closed(p)) continue;
					if(!s.game_type) add(Team,p,race_x(),y,level_x()-race_x()-12,s.teams[p],{"Team 1","Team 2","Team 3","Team 4","Team 5","Team 6","Team 7","Team 8"});
					add(Color,p,level_x(),y,col_end()-level_x(),s.colors[p],{"Red","Blue","Teal","Purple","Orange","Brown","White","Yellow"});
				}
			}
		}
		return result;
	}
	void choose(const Choice& c,int row) {
		auto& s=skirmish_setup;
		int p=c.side;
		switch(c.field) {
		case Filter:
			capacity_filter=row?row+1:0;
			browse("");
			items[0].enabled=!browser.empty();
			break;
		case Funds:s.funds=row;break;
		case StartSlot:s.start=row;break;
		case Pace:s.pace=row;break;
		case Mode: s.game_type=row; break;
		case Race: if(p) s.opponents[p-1]=row==4?-1:row; else s.race=row; break;
		case Level: s.levels[p]=row; break;
		case Team: s.teams[p]=row; break;
		case Color:
			for(auto& color:s.colors) if(color==unsigned(row)) color=s.colors[p];
			s.colors[p]=row; break;
		}
	}
	MenuItem custom_tab(int tab) const {
		return top_tab(tab==2?"Teams":tab?"Rules":"Players",tab,3,264,74,32);
	}
	void custom_event(const SDL_Event& e) {
		const bool click=e.type==SDL_MOUSEBUTTONDOWN && e.button.button==SDL_BUTTON_LEFT;
		auto key=e.type==SDL_KEYDOWN?e.key.keysym.sym:SDLK_UNKNOWN;
		if(combo>=0) {
			if(click) {
				cue(click_sound);
				auto c=fields().at(combo);
				int y=mouse_y-c.top()-Choice::pad;
				if(mouse_x>=c.box.x0 && mouse_x<=c.box.x1 && y>=0 && y<20*int(c.names.size())) choose(c,y/20);
			}
			if(click || key) combo=-1;
			return;
		}
		if(!lobby && key){
			if(key==SDLK_F4){restore_custom();return;}
			if(key==SDLK_F3){
				std::vector<int> valid;
				for(int i=0;i<int(browser.size());++i)if(browser[i].file>=0)valid.push_back(i);
				if(!valid.empty())select_map(valid[SDL_GetPerformanceCounter()%valid.size()]);
				return;
			}
			if(key==SDLK_F1 && skirmish_map>=0){
				const auto& path=maps[skirmish_map];
				if(favorite(path))favorites.erase(std::remove(favorites.begin(),favorites.end(),path),favorites.end());
				else favorites.push_back(path);
				std::ofstream out(user_dir+"favorite-maps.txt");
				for(auto& name:favorites)out<<name<<'\n';
			}else if(key==SDLK_F2)favorites_only=!favorites_only;
			else if(key==SDLK_ESCAPE && (!map_query.empty() || favorites_only)){map_query.clear();favorites_only=false;}
			else if(key==SDLK_BACKSPACE && !map_query.empty())map_query.pop_back();
			else if((key>=SDLK_a && key<=SDLK_z) || (key>=SDLK_0 && key<=SDLK_9) || key==SDLK_SPACE || key==SDLK_MINUS){
				if(map_query.size()<40)map_query+=char(key);
			}else return browser_navigation(e);
			browse("");items[0].enabled=!browser.empty();return;
		}
		browser_navigation(e);
	}
	void browser_navigation(const SDL_Event& e){
		const bool click=e.type==SDL_MOUSEBUTTONDOWN && e.button.button==SDL_BUTTON_LEFT;
		auto key=e.type==SDL_KEYDOWN?e.key.keysym.sym:SDLK_UNKNOWN;
		if(key==SDLK_ESCAPE) { back(); return; }
		if(key==SDLK_RETURN || key==SDLK_KP_ENTER) { activate(0); return; }
		if(!lobby) {
			if(scroll_event(e,map_bar(),map_list_top)) return;
			if(e.type==SDL_MOUSEWHEEL) map_list_top=std::max(0,std::min(map_list_top-e.wheel.y,map_bar().limit));
			if(key==SDLK_HOME) select_map(0);
			if(key==SDLK_END) select_map(int(browser.size())-1);
			if(key==SDLK_PAGEUP || key==SDLK_PAGEDOWN) select_map(map_row+(key==SDLK_PAGEDOWN?map_rows:-map_rows));
			if(key==SDLK_UP || key==SDLK_DOWN) select_map(map_row+(key==SDLK_DOWN?1:-1));
			if(click && mouse_x>=44 && mouse_x<map_bar().x && mouse_y>=map_top && mouse_y<map_end) {
				int row=map_list_top+(mouse_y-map_top)/map_step;
				if(row<int(browser.size())) {
					cue(click_sound); select_map(row);
					if(skirmish_map<0) custom_action(0);
					else if(e.button.clicks>=2) activate(0);
				}
				return;
			}
		} else if(skirmish_setup.game_type!=2) {
			if(click) for(int i:{0,1,2}) if(over_button(custom_tab(i))) {
				cue(click_sound); lobby_tab=i; return;
			}
		}
		if(!click) return;
		for(int i:{0,1}) if(over_button(action_button(items[i].label,i))) { activate(i); return; }
		int i=0;
		for(auto& c:fields()) { if(over_button(c.box)) { cue(click_sound); combo=i; } ++i; }
	}
	void draw_browser(Canvas& cv,uint32_t* out) {
		const auto light=0xffb8c5f7u;
		int x=map_bar().x,left=378+inset(),right=screen_w-40,width=right-left-16;
		std::string heading=map_query.empty()?(favorites_only?"Favorites":"Type to find map"):"Find  "+map_query;
		plain_text(cv,field_font,"F1 Star   F2 Stars   F3 Random   F4 Last",55,365,light);
		plain_center(cv,title_race,fit_text(title_race,heading,290+inset()),(40+355+inset())/2,77,0xffecefffu);
		plain_text(cv,title_episode,"Map size",60,105,light);
		plain_text(cv,title_episode,"Game Type",60,140,light);
		if(skirmish_map>=0 && showcase(maps[skirmish_map]))plain_text(cv,classic,"Use Map Settings",161,140,light);
		for(int i=map_list_top;i<std::min(int(browser.size()),map_list_top+map_rows);++i) {
			auto& b=browser[i];
			int y=map_top+(i-map_list_top)*map_step;
			bool active=i==map_row,hot=mouse_y>=y && mouse_y<y+map_step && mouse_x>=44 && mouse_x<x;
			auto name=b.file>=0?b.path.substr(b.path.rfind('/')+1):b.path==".."?"..":b.path.substr(folder.size());
			if(b.file<0) {
				if(!name.empty() && name.back()=='/') name.pop_back();
				cv.fill_rect(57,y+8,76,y+22,0xffeac609u);
				cv.fill_rect(58,y+5,66,y+9,0xffffdf22u);
				plain_text(cv,classic,fit_text(classic,name,x-95),83,y+5,active||hot?0xffb7f36bu:0xff73c141u);
			} else {
				plain_text(cv,classic,fit_text(classic,(favorite(b.path)?"* ":"")+name,x-70),57,y+5,active?0xffb7f36bu:hot?0xffd5e5ffu:light);
			}
		}
		draw_scroll(cv,map_bar(),map_list_top);
		if(!preview.valid) {
			plain_center(cv,title_episode,browser.empty()?"No maps found":skirmish_map<0?"Select a map":"Preview unavailable",(left+right)/2,195,light);
			return;
		}
		if(!preview.width || !preview.height) return;
		const double scale=std::min(double(std::min(184,width-92))/preview.width,138.0/preview.height);
		const int w=std::max(1,int(std::round(scale*preview.width)));
		const int h=std::max(1,int(std::round(scale*preview.height)));
		const int top=88;
		for(int y=0;y<h;++y) for(int u=0;u<w;++u)
			out[(y+top)*screen_w+left+u]=pixel555(preview.pixels[y*128/h*128+u*128/w]);
		static const char* terrain[]={"Badlands","Space","Installation","Ashworld","Jungle","Desert","Ice","Twilight"};
		const int tx=left+w+10, step=inset()?47:42;
		auto info=[&](int row,const char* label,const std::string& value) {
			int y=top+row*step-3;
			plain_text(cv,field_font,label,tx,y,light);
			plain_text(cv,field_font,value,tx,y+18,0xffffffffu);
		};
		const unsigned n=preview.players;
		info(0,"Players:",n>2?"2-"+std::to_string(n):n?std::to_string(n):"Unknown");
		info(1,"Size:",std::to_string(preview.width)+" x "+std::to_string(preview.height));
		info(2,"Tileset:",terrain[preview.tileset&7]);
		int y=top+std::max(h,2*step+33)+10;
		plain_text(cv,classic,fit_text(classic,*preview.title?preview.title:maps[skirmish_map].substr(folder.size()),width),left,y,0xffffffffu);
		y+=24;
		std::string description=preview.description;
		if(description.rfind("Suggested Players:",0)==0) {
			auto end=description.find('\n');
			if(end==std::string::npos) {
				end=description.find_first_not_of(" 0123456789-+",18);
				if(end!=std::string::npos && description.compare(end,3,"or ")==0)
					end=description.find_first_not_of(" 0123456789",end+3);
			}
			description=end==std::string::npos?"":description.substr(end);
		}
		std::istringstream words(description);
		std::string line,word;
		while(words>>word) {
			if(!line.empty() && field_font.width(line+" "+word)>width) {
				if(y+34>327) { line=fit_text(field_font,line+" "+word,width); break; }
				plain_text(cv,field_font,line,left,y,light); y+=17; line.clear();
			}
			line=fit_text(field_font,line.empty()?word:line+" "+word,width);
		}
		plain_text(cv,field_font,line,left,y,light);
	}
	void draw_create_game(uint32_t* out) {
		if(!lobby || skirmish_setup.game_type==2) draw_menu_art(out,lobby?"dialog":"browser");
		Canvas cv{out,screen_w,screen_h};
		if(!lobby) draw_browser(cv,out);
		else if(skirmish_setup.game_type==2) {
			plain_center(cv,title_race,title,screen_w/2,50,0xffecefffu);
			card_edge(cv,inset()+62,96,inset()+578,310,false,false);
			plain_center(cv,title_race,"Use Map Settings",screen_w/2,126,0xffecefffu);
			plain_center(cv,title_episode,fit_text(title_episode,preview.title,480),screen_w/2,182,0xffb7f36bu);
			plain_center(cv,title_episode,"This scenario controls players, races, teams and AI.",screen_w/2,234,0xffb8c5f7u);
		} else {
			const auto light=0xffb8c5f7u;
			draw_settings_panel(out,cv,true);
			if(lobby_tab==1){
				plain_text(cv,title_episode,"Starting minerals",65,118,light);
				plain_text(cv,title_episode,"Player start",65,170,light);
				plain_text(cv,title_episode,"Computer strategy",65,222,light);
				plain_text(cv,field_font,"Minerals apply to everyone. Start positions swap with yours.",65,279,light);
				const char* strategy[]={"Standard timing for each difficulty.","Earlier attacks and shorter breaks between waves.","More workers and larger, later attack waves."};
				plain_text(cv,field_font,strategy[skirmish_setup.pace],65,303,light);
			}else{
			int header=player_y(lobby_tab ? 0 : 1)-24;
			if(lobby_tab && skirmish_setup.game_type) plain_text(cv,field_font,"Free For All",player_left(),header,light);
			plain_text(cv,field_font,lobby_tab?"Team":"Race",race_x(),header,light);
			plain_text(cv,field_font,lobby_tab?"Color":"Difficulty",level_x(),header,light);
			for(int p=0;p<slot_count();++p) {
				int y=player_y(p)+2;
				plain_text(cv,title_episode,p?"Computer "+std::to_string(p):fit_text(title_episode,username,race_x()-player_left()-8),player_left(),y,closed(p)?0xff9399adu:0xffffffffu);
				if(lobby_tab && closed(p)) plain_text(cv,field_font,"Off",race_x(),y,light);
				else if(lobby_tab && skirmish_setup.game_type) plain_text(cv,field_font,"Solo",race_x(),y,light);
			}
		}
		}
		draw_choices(cv);
		finish_dialog(out);
		for(int i:{0,1}) {
			auto b=action_button(items[i].label,i);
			if(items[i].enabled) draw_classic_label(cv,b,over_button(b));
			else plain_center(cv,classic,b.label,(b.x0+b.x1)/2,(b.y0+b.y1-classic.height())/2,0xff59604eu);
		}
	}
	void draw_choices(Canvas& cv) {
		auto controls=fields();
		int id=0;
		for(auto& c:controls) {
			auto b=c.box;
			int x=b.x1-14,y=b.y0+13;
			card_edge(cv,b.x0,b.y0,b.x1,b.y1,id++==combo,over_button(b));
			bool hot=over_button(b) || id-1==combo;
			auto& value=c.names.at(c.value);
			plain_text(cv,title_episode,value,b.x0+8,b.y0+(lobby?2:4),hot?0xffb7f36bu:0xff73c141u);
			if(!hot) plain_text(cv,title_episode,value.substr(0,1),b.x0+8,b.y0+(lobby?2:4),0xffa4de64u);
			for(int k=0;k<6;++k) cv.fill_rect(x-6+k,y-2+k,x+6-k,y-1+k,0xffdeb908u);
		}
		if(combo<0) return;
		auto& c=controls.at(combo);
		int x=c.box.x0,y=c.top(),r=c.box.x1,b=y+20*int(c.names.size())+2*Choice::pad;
		cv.fill_rect(x,y,r,b,0xff030303u);
		card_edge(cv,x,y,r,b,false,false);
		y+=Choice::pad;
		for(int i=0;i<int(c.names.size());++i,y+=20) {
			bool hot=mouse_y>=y && mouse_y<y+20 && mouse_x>=x && mouse_x<r;
			cv.ring(x+12,y+10,6,6,1,0xff980a05u,1);
			if(i==c.value) cv.ring(x+12,y+10,2,2,4,0xfffffa52u,1);
			plain_text(cv,field_font,c.names[i],x+25,y+1,hot||i==c.value?0xffb7f36bu:0xff73c141u);
		}
	}
