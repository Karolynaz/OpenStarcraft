// Desktop options, included in App. Only selectable rows become menu items.
MacHotkeys pending_keys;
int binding=-1, key_top=0;
static constexpr int key_visible=9, hotkey_tab=3, gameplay_tab=5, option_tabs=6;
struct KeyLine {int id; std::string heading;};
std::vector<KeyLine> key_lines;
std::vector<int> key_ids;
void key_items(std::vector<MenuItem>& list) {
	key_lines.clear();
	key_ids.clear();
	for(int i=0;i<int(pending_keys.rows.size());++i) {
		auto& row=pending_keys.rows[i];
		const char* heading=nullptr;
		switch(row.key) {
		case SDLK_m: heading="Orders"; break;
		case SDLK_g: heading="Workers and abilities"; break;
		case SDLK_TAB: heading="Map and alerts"; break;
		case SDLK_1: heading="Control groups"; break;
		case SDLK_F2: heading="Camera locations"; break;
		case SDLK_F10: heading="Game and replay"; break;
		case SDLK_LCTRL: heading="Modifiers"; break;
		case SDLK_F1: heading="Selection and display"; break;
		case SDLK_e: heading="Contextual commands"; break;
		}
		if(row.key<0 && (-row.key>>16)!=(-pending_keys.rows[i-1].key>>16)) {
			using K=port3ds::OptionKind;
			auto kind=K(-row.key>>16);
			heading=kind==K::train?"Unit production":kind==K::build?"Buildings":kind==K::research?"Research":"Upgrades";
		}
		if(heading)key_lines.push_back({-1,heading});
		key_lines.push_back({i,""});
	}
	key_top=std::min(key_top,std::max(0,int(key_lines.size())-key_visible));
	for(int i=0;i<key_visible;++i) {
		int id=key_lines[key_top+i].id;
		if(id<0)continue;
		auto& row=pending_keys.rows[id];
		int y=106+i*25;
		key_ids.push_back(id);
		list.push_back({row.label,true,pending_keys.name(row.key),65,y,screen_w-91,y+22});
	}
}
bool key_editor(const SDL_Event& e) {
	if(binding>=0) {
		if(e.type==SDL_KEYDOWN && !e.key.repeat) {
			auto k=e.key.keysym.sym;
			if(k==SDLK_ESCAPE || pending_keys.bind(binding,k)) {
				binding=-1;
				show_options(back_to);
			}
		} else if(e.type==SDL_MOUSEBUTTONDOWN)binding=-1;
		return true;
	}
	int old=key_top;
	ScrollBar bar{screen_w-76,106,329,key_visible,int(key_lines.size())-key_visible};
	if(!scroll_event(e,bar,key_top)) {
		if(e.type==SDL_MOUSEWHEEL)key_top-=e.wheel.y;
		else if(e.type==SDL_KEYDOWN) {
			switch(e.key.keysym.sym) {
			case SDLK_HOME:key_top=0;break;
			case SDLK_END:key_top=bar.limit;break;
			case SDLK_PAGEUP:key_top-=key_visible;break;
			case SDLK_PAGEDOWN:key_top+=key_visible;break;
			case SDLK_UP:if(selected!=0 || !key_top)return false;--key_top;break;
			case SDLK_DOWN:if(selected!=int(key_ids.size())-1 || key_top>=bar.limit)return false;++key_top;break;
			default:return false;
			}
		} else return false;
	}
	key_top=std::max(0,std::min(bar.limit,key_top));
	if(old!=key_top) {
		show_options(back_to);
		selected=key_top>old?int(key_ids.size())-1:0;
		hover=e.type==SDL_KEYDOWN?-1:hit_item(mouse_x,mouse_y);
	}
	return true;
}
void draw_key_editor(Canvas& cv,int count) {
	const uint32_t pale=0xffadbdec,green=0xffb7f36b;
	const int cx=screen_w/2;
	std::string prompt="Click a command to change its key. Used keys swap places.";
	if(binding>=0)prompt=MacHotkeys::mask(pending_keys.rows[binding].key)?
		"Press Ctrl, Cmd, Shift or Alt to swap modifiers. Esc cancels.":
		"Press a key to assign it. Esc cancels. Used keys swap places.";
	plain_center(cv,field_font,prompt,cx,81,pale);
	for(int i=0;i<key_visible;++i) {
		auto& line=key_lines[key_top+i];
		if(line.id<0)plain_text(cv,classic,line.heading,65,108+i*25,0xffecefff);
	}
	for(int i=0;i<count;++i) {
		auto& b=items[i];
		bool hot=hover==i || (hover<0 && selected==i);
		bool capture=binding==key_ids[i];
		int x=b.x1-138;
		plain_text(cv,field_font,b.label,b.x0+10,b.y0+3,hot?0xffffffff:pale);
		card_edge(cv,x,b.y0,b.x1,b.y1,capture,hot);
		plain_center(cv,field_font,capture?"...":fit_text(field_font,b.value,128),x+69,b.y0+3,green);
	}
	draw_scroll(cv,{screen_w-76,106,329,key_visible,int(key_lines.size())-key_visible},key_top);
	auto shift=pending_keys.name(SDLK_LSHIFT),ctrl=pending_keys.name(SDLK_LCTRL);
	int id=key_ids[std::max(0,std::min(count-1,hover>=0?hover:selected))];
	auto key=pending_keys.rows[id].key;
	std::string hint=shift+" + order queues it. "+shift+" + click adds or removes a unit.";
	if(key<0)hint="Choose a command key. Backspace resets. First slot wins ties.";
	else if(key==SDLK_F8)hint="Click +N to page through units. Ctrl + portrait selects a type.";
	else if(key==SDLK_F5)hint=ctrl+" + worker key selects all idle workers.";
	else if(key==SDLK_F1)hint="Select available army units across the map.";
	else if(key==SDLK_TAB)hint="Cycle mixed groups. "+ctrl+" + key toggles minimap terrain.";
	else if(key>=SDLK_0 && key<=SDLK_9)hint=ctrl+" saves. "+shift+" adds. "+pending_keys.name(SDLK_LALT)+" transfers.";
	else if(key>=SDLK_F2 && key<=SDLK_F4)hint=shift+" + camera key saves a view. Press the key alone to return.";
	else if(MacHotkeys::mask(key))hint=ctrl+" + click selects matching units. Double-click does the same.";
	else if(pending_keys.rows[id].label.find("Command key ")==0)hint="Commands depend on selection. Hover an action to see its key.";
	plain_center(cv,field_font,hint,cx,336,pale);
}

using G=Gameplay;
struct GameRow {const char* title; int left=-1,right=-1;};
const std::vector<GameRow> game_rows={
 {"Economy and production"},{nullptr,G::Production,G::Batch},{nullptr,G::Workers,G::Idle},
 {nullptr,G::Overview,G::Construction},{nullptr,G::Split,G::Routes},
 {"Combat"},{nullptr,G::SmartCast,G::Aim},{nullptr,G::Traffic,G::Range},{nullptr,G::Cooldowns,G::Transport},
 {"Controls"},{nullptr,G::Army,G::Subgroups},{nullptr,G::GridKeys,G::Rapid},
 {"Interface"},{nullptr,G::Labels,G::Groups},{nullptr,G::Grid,G::Progress},{nullptr,G::Alerts,G::Count},
 {"Optional automation"},{nullptr,G::Repair,G::Cast},{nullptr,G::Replace,G::Train},{nullptr,G::Heal,G::Siege},
 {nullptr,G::Danger,G::Overkill},{nullptr,G::Balance},
 {"Extra controls"},{nullptr,G::IdleArmy,G::Sort}
};
int game_top=0;
std::vector<int> game_ids;
static constexpr int page_rows=10;
auto game_bar()const{return ScrollBar{screen_w-76,84,352,page_rows,int(game_rows.size())-page_rows};}
void game_items(std::vector<MenuItem>& list){
	game_ids.clear();
	int pitch=(screen_w-143)/2;
	for(int i=0;i<page_rows;++i){
		auto row=game_rows[game_top+i];
		if(row.title)continue;
		int x=59,y=81+27*i;
		for(int id:{row.left,row.right}){
			if(id<0)continue;
			game_ids.push_back(id);
			list.push_back({id==G::Count?std::string("Health   ")+G::bars(gameplay.health):id==G::Traffic?std::string("Movement   ")+G::movements(gameplay.movement):G::label(id),true,"",x,y,x+pitch-4,y+25});
			x+=pitch;
		}
	}
}
bool game_scroll(const SDL_Event& e){
	int old=game_top;
	auto bar=game_bar();
	if(!scroll_event(e,bar,game_top)){
		if(e.type==SDL_MOUSEWHEEL)game_top-=e.wheel.y;
		else if(e.type==SDL_KEYDOWN){
			switch(e.key.keysym.sym){
			case SDLK_HOME:game_top=0;break;
			case SDLK_END:game_top=bar.limit;break;
			case SDLK_PAGEUP:game_top-=page_rows-1;break;
			case SDLK_PAGEDOWN:game_top+=page_rows-1;break;
			case SDLK_UP:if(selected || !old)return false;--game_top;break;
			case SDLK_DOWN:if(selected!=int(game_ids.size())-1 || old==bar.limit)return false;++game_top;break;
			default:return false;
			}
		}else return false;
	}
	game_top=std::max(0,std::min(bar.limit,game_top));
	if(old!=game_top){
		show_options(back_to);
		selected=game_top>old?int(game_ids.size())-1:0;
		hover=e.type==SDL_KEYDOWN?-1:hit_item(mouse_x,mouse_y);
	}
	return true;
}
void draw_game_items(Canvas& cv){
	for(int i=0;i<page_rows;++i)if(auto title=game_rows[game_top+i].title){
		int y=84+i*27;
		plain_text(cv,classic,title,59,y,0xffbbec80);
		cv.fill_rect(69+classic.width(title),y+9,screen_w-94,y+10,0xff51232b);
	}
	for(int i=0;i<int(game_ids.size());++i){
		auto& b=items[i]; int id=game_ids[i],x=b.x0,y=b.y0;
		bool hot=hover==i || (hover<0 && selected==i);
		if(id==G::Count || id==G::Traffic)card_edge(cv,x,y,b.x1-6,y+24,false,hot);
		else{
			cv.polyline(chamfer_rect(x,y+4,x+16,y+20,2),hot?0xffff4824:0xff9f1408,2,1,true);
			if(gameplay[G::Key(id)])cv.fill_rect(x+4,y+8,x+12,y+16,0xffffed4a);
		}
		plain_text(cv,field_font,b.label,x+(id==G::Count || id==G::Traffic?10:25),y+4,hot?0xffffffff:0xffc7d4fa);
	}
	draw_scroll(cv,game_bar(),game_top);
}
