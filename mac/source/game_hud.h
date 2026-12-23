// Included in GameScreen. Share pixel bounds between drawing and input.
struct HudBox {
	int x, y, w, h;
	bool contains(int px, int py) const { return px>=x && px<x+w && py>=y && py<y+h; }
};
std::function<void()> open_menu;
Font hud{12,"AvenirNext-Regular",true,.25f}, digits{10,"AvenirNext-Medium",true,.25f};
Font menu_label{12,"AvenirNext-DemiBold",true,.25f}, slot_number{19,"AvenirNext-DemiBold",true};
HudBox action_box(const Button& b) const { return {b.x-3,b.y-2,b.w,b.h}; }
HudBox terrain_box() const { return {4,320,64,24}; }
HudBox alliance_box() const { return {76,320,52,24}; }
HudBox menu_box() const { return {413+extra_width(),389,67,19}; }
HudBox queue_box(int i, bool training) const {
	return {inset()+239+(i ? (i-1)*40 : 0), i ? 440 : (training ? 403 : 411), 36,34};
}
void hud_fill(HudBox b, uint32_t color) {
	for(int y=b.y;y<b.y+b.h;++y)
		std::fill_n(rgba+y*screen_w+b.x,b.w,color);
}
void hud_frame(HudBox b) {
	hud_fill(b,0xff052259);
	hud_fill({b.x+1,b.y+1,b.w-2,b.h-2},0xff134fbc);
	hud_fill({b.x+2,b.y+2,b.w-4,b.h-4},0xff020c24);
}
// The minimap has two separate recesses in the race console.
void draw_map_icon(HudBox b, const char* const* art, int rows, bool active) {
	bool hover=b.contains(mouse_x,mouse_y);
	int x0=b.x+(b.w-int(std::strlen(art[0])))/2;
	int y0=b.y+(b.h-rows)/2;
	for(int j=0;j<rows;++j)for(int i=0;art[j][i];++i) {
		char c=art[j][i];
		if(c==' ')continue;
		uint32_t color=c=='#'?0xff06070b:c=='+'?0xff735221:
			c=='*'?(hover?0xffffffff:active?0xfffff79c:0xffe6ebff):
			(hover?0xffffef62:active?0xffffcb32:0xff97a0b7);
		hud_fill({x0+i,y0+j,1,1},color);
	}
}
bool alliances_open=false;
std::vector<unsigned> alliance_players() const {
	std::vector<unsigned> result;
	const auto snap=engine.snapshot(false,false);
	if(!watching && !snap.scripted && !snap.campaign && !snap.observer)
		for(unsigned i=1;i<port3ds::lobby_slots;++i)if(snap.players[i].ai)result.push_back(i);
	return result;
}
void draw_console_controls(const port3ds::Snapshot& snap) {
	static const char* peaks[]={
		"          ###               ",
		"         #***#              ",
		"        #*****#    ###      ",
		"       #**##***#  #***#     ",
		"      #**#  #***##*****#    ",
		"     #**#    #***#++#***#   ",
		"    #**#   o  #ooo#+ #ooo#  ",
		"   #oo#   oo+  #ooo#  #ooo# ",
		"  #oo#   ooo++  #ooo#  #oo# ",
		" #oo#   oooo+++  #ooo#  #o# ",
		"#oooooooooooooooooooooooooo#",
		" #++++++++++++++++++++++++# ",
		"  ########################  "};
	static const char* hands[]={
		" #####     #######     ##### ",
		"#*****#####*******#####*****#",
		"#ooo*#****#ooooooo#***#*oooo#",
		"#ooo*#oo##oooo####oooo#*oooo#",
		"#ooo*#o#ooo##*****#ooo#*oooo#",
		"#ooo*#oo###*ooooooo#oo#*oooo#",
		"#ooo*#ooo#oooo#ooooo#o#*oooo#",
		"#ooo*#o##oo#ooo#ooooo##*oooo#",
		"#ooo*##**#oo#ooo#ooo# #*oooo#",
		"#o*o*##oo*#oo#ooo###  #*oo*o#",
		" ##### #oo*#oo###      ##### ",
		"        #oo*###              ",
		"         ###                 "};
	draw_map_icon(terrain_box(),peaks,13,view->minimap_terrain);
	draw_map_icon(alliance_box(),hands,13,alliances_open);
	if(!watching) {
		auto b=menu_box();
		// Darken only the glyph edges over the striped console art.
		int x=b.x+(b.w-menu_label.width("MENU"))/2;
		menu_label.draw("MENU",x,b.y+2,[&](int px,int py,uint8_t a){
			if(a<64)return;
			hud_fill({px-1,py-1,3,3},0xff080808);
		});
		text8(menu_label,"MENU",x,b.y+2,b.contains(mouse_x,mouse_y)?text_white:text_yellow);
	}
	if(alliances_open)return;
	bool terrain=terrain_box().contains(mouse_x,mouse_y);
	if(typing || (!terrain && !alliance_box().contains(mouse_x,mouse_y)))return;
	std::vector<std::string> lines;
	if(terrain)lines.push_back(std::string(view->minimap_terrain?"Hide Terrain  (":"Show Terrain  (")+keys.name(SDLK_TAB)+")");
	else {
		lines.push_back(alliance_players().empty()?"Alliances":"Alliances  (click to change)");
		for(unsigned i=1;i<port3ds::lobby_slots;++i) {
			auto controller=st().players[i].controller;
			if(controller!=player_t::controller_computer && controller!=player_t::controller_computer_game && controller!=player_t::controller_occupied)continue;
			bool ally=st().alliances[0][i] && st().alliances[i][0];
			lines.push_back(std::string(controller==player_t::controller_occupied && !snap.players[i].ai?"Player ":"Computer ")+std::to_string(i)+(ally?"   Ally":"   Enemy"));
		}
		if(lines.size()==1)lines.push_back("No other players");
	}
	draw_tip(lines);
}
void hud_icon(unsigned id,HudBox b,bool enabled=true,int limit=0) {
	if(id==~0u)return;
	auto icon=engine.command_icon(id,enabled);
	auto size=engine.sprite_info(icon.image,icon.frame);
	blit_sprite(rgba,icon,b.x+(b.w-int(size.width))/2,b.y+(b.h-int(size.height))/2,false,limit);
}
void progress_bar(int x,int y,int remaining,int total) {
	constexpr int segments=36;
	hud_frame({x,y,segments*3+5,9});
	int filled=total>0 ? std::max(0,std::min(segments,(total-remaining)*segments/total)) : 0;
	for(int i=0;i<filled;++i)hud_fill({x+3+i*3,y+3,2,3},0xff29ae25);
}
void draw_rally(xy from,xy to,bool marker,bool worker=false) {
	Canvas cv{rgba,screen_w,screen_h};
	const float x=to.x-cam_x+.5f,y=to.y-cam_y+.5f;
	const float dx=to.x-from.x,dy=to.y-from.y,len=std::hypot(dx,dy);
	auto stroke=[&](float ax,float ay,float bx,float by,float width,float opacity){
		cv.line_if(ax,ay,bx,by,worker?0xff66e8fcu:0xffffffffu,width,opacity,false,
			[this](int i,int j){return map_pixel(i,j);});
	};
	if(len>10){
		const float ux=dx/len,uy=dy/len;
		// Rasterize short spans so even a long diagonal only visits nearby pixels.
		for(float d=10;d<len;d+=16){
			float end=std::min(len,d+16);
			stroke(x-ux*d,y-uy*d,x-ux*end,y-uy*end,1.1f,.42f);
		}
		// Constant speed along the route, fading at both ends.
		for(float d=(anim_ms%1000)*.036f;d<len-12;d+=36){
			const float ax=x-ux*(len-d),ay=y-uy*(len-d);
			float alpha=.88f*std::max(0.f,std::min(1.f,std::min(d-4,len-12-d)/10.f));
			for(int side:{-1,1})
				stroke(ax,ay,ax-4*ux-side*3*uy,ay-4*uy+side*3*ux,1.45f,alpha);
		}
	}
	if(!marker)return;
	const float phase=(anim_ms%1200)/1200.f;
	const float radius=6+10*phase,arm=3+3*phase;
	const float alpha=.95f*std::min(1.f,(1-phase)*2.5f);
	for(int i:{-1,1}) {
		stroke(x-3,y-3*i,x+3,y+3*i,1.8f,1);
		for(int j:{-1,1}){
			float ax=x+i*radius,ay=y+j*radius;
			stroke(ax,ay,ax-i*arm,ay,1.5f,alpha);
			stroke(ax,ay,ax,ay-j*arm,1.5f,alpha);
		}
	}
}

void draw_rallies(){
	// Shared destinations need only one animated marker, even for many producers.
	std::vector<xy> markers;
	for(auto* u:squad()){
		if(!view->ut_building(u) || !view->unit_is_factory(u))continue;
		if(auto* policy=engine.policy(uid(u))){
			for(auto* route:{&policy->army,&policy->workers}){
				if(route==&policy->workers && !gameplay[Gameplay::Split])continue;
				auto from=u->sprite->position;
				for(unsigned i=0;i<route->count;++i){
					auto pt=route->points[i];
					auto* t=pt.target?view->get_unit(unit_id_32(pt.target)):nullptr;
					auto dest=t && !t->owner && !view->us_hidden(t)?t->sprite->position:xy(pt.x,pt.y);
					bool marker=std::find(markers.begin(),markers.end(),dest)==markers.end();
					if(marker)markers.push_back(dest);
					draw_rally(from,dest,marker,route==&policy->workers);
					from=dest;
				}
			}
			if(policy->army.count)continue;
		}
		const auto& rally=u->building.rally;
		if(rally.unit==u)continue;
		auto dest=rally.unit && rally.unit->owner==0?rally.unit->sprite->position:rally.pos;
		if(dest==xy{})continue;
		auto from=u->sprite->position;
		if(std::max(from.x,dest.x)<cam_x-18 || std::min(from.x,dest.x)>=cam_x+screen_w+18 ||
			std::max(from.y,dest.y)<cam_y-18 || std::min(from.y,dest.y)>=cam_y+screen_h+18)continue;
		bool marker=std::find(markers.begin(),markers.end(),dest)==markers.end();
		if(marker)markers.push_back(dest);
		draw_rally(from,dest,marker);
	}
}

void draw_selection(const port3ds::SelectionInfo& info) {
	using Work=port3ds::WorkKind;
	const int cx=317+inset();
	std::string title=info.work==Work::construction && info.work_name?info.work_name:info.name;
	const auto race_id=view->unit_race(view->get_unit_type(UnitTypes(info.type)));
	if(info.building && info.type<unsigned(UnitTypes::Resource_Mineral_Field)) {
		const char* prefix=race_id==race_t::terran?"Terran ":race_id==race_t::protoss?"Protoss ":race_id==race_t::zerg?"Zerg ":"";
		if(title.find(prefix)!=0 && digits.width(prefix+title)<=158+extra_width())title=prefix+title;
	}
	text8_center(hud.width(title)<=158+extra_width()?hud:digits,title,cx,info.work==Work::construction?399:387,text_normal);
	auto fraction=[](int n,int max){return std::to_string(n)+"/"+std::to_string(max);};
	if(info.max_hp) {
		int pct=100*info.hp/info.max_hp;
		text8_center(digits,fraction(info.hp,info.max_hp),202,info.max_shields?462:460,pct>66?text_green:pct>33?text_yellow:text_red);
	}
	if(info.max_shields)text8_center(digits,fraction(info.shields,info.max_shields),202,451,text_normal);
	unsigned selected=0;
	auto* u=engine.selected_indices(&selected,1)?st().units_container.try_get(selected):nullptr;
	if(u && (view->unit_is_carrier(u) || view->unit_is_reaver(u))){
		bool carrier=view->unit_is_carrier(u);
		std::string ammo=carrier?"Interceptors: "+fraction(view->unit_interceptor_count(u),view->unit_max_interceptor_count(u)):
			"Scarabs: "+fraction(view->unit_scarab_count(u),view->unit_max_scarab_count(u));
		if(carrier && u->carrier.outside_count)ammo+=" ("+std::to_string(u->carrier.inside_count)+" docked)";
		bool training=info.work==Work::training;
		text8_center(digits,ammo,training?202:cx,training?437:421,text_normal);
	}
	if(info.work!=Work::none && info.total>0) {
		bool training=info.work==Work::training;
		bool construction=info.work==Work::construction;
		int center=construction?cx:cx+19;
		std::string label=training?"Building":construction?"Under Construction":info.work==Work::morph?"Morphing":info.work==Work::addon?"Building Add-on":info.work==Work::upgrade?"Upgrading":"Researching";
		text8_center(hud,label,center,training?407:419,text_normal);
		progress_bar(center-56,training?426:438,info.remaining,info.total);
		if(info.own && !construction) {
			for(int i=0;i<(training?5:1);++i) {
				auto b=queue_box(i,training);
				if(training){
					hud_frame(b);
					if(queue_drag>=0 && i && unsigned(i)<info.queue_count && (i==queue_drag || b.contains(mouse_x,mouse_y)))
						hud_fill({b.x+2,b.y+2,b.w-4,b.h-4},i==queue_drag?0xff1a446f:0xff246642);
				}
				else b.y+=5;
				if(!training || unsigned(i)<info.queue_count) {
					hud_icon(training?info.queue[i]:info.work_icon,b);
					if(training) {
						hud_fill({b.x+24,b.y+20,10,12},0xff020c24);
						text8(digits,std::to_string(i+1),b.x+26,b.y+20,text_white);
					}
				} else text8_center(slot_number,std::to_string(i+1),b.x+18,b.y+4,TextColor(0xff1956c9));
				if(i>1)for(int j=0;j<3;++j)hud_fill({b.x-4+j,b.y+14+j,1,7-2*j},0xff1956c9);
			}
		}
		return;
	}
	if(u && view->ut_resource(u)){
		int assigned=0;
		for(auto* w:ptr(st().player_units[0]))if(view->ut_worker(w) && !view->unit_dead(w) &&
			(w->worker.target_resource_unit==u || w->worker.gather_target==u || w->order_target.unit==u))++assigned;
		text8_center(hud,std::string(view->unit_is_mineral_field(u)?"Minerals: ":"Gas: ")+std::to_string(u->building.resource.resource_count),cx,411,text_normal);
		text8_center(digits,"Assigned workers: "+std::to_string(assigned),cx,433,text_normal);
		return;
	}
	if(u && info.own && view->unit_provides_space(u)){
		int n=0,used=0,cap=u->unit_type->space_provided;
		for(auto* passenger:view->loaded_units(u)){
			used+=passenger->unit_type->space_required;
			HudBox slot=cargo_slot(n,cap);
			hud_frame(slot);
			if(gameplay[Gameplay::Transport] && slot.contains(mouse_x,mouse_y))hud_fill({slot.x+1,slot.y+1,slot.w-2,slot.h-2},0xff22457a);
			hud_icon(unsigned(passenger->unit_type->id),slot,true,24);
			if(auto* p=engine.policy(uid(passenger)))if(p->unload_until)hud_fill({slot.x+1,slot.y+25,32,2},0xffe6b23d);
			++n;
		}
		text8_center(digits,"Passengers: "+std::to_string(n)+"   Space: "+fraction(used,cap),cx,401,text_normal);
		return;
	}
	if(info.supply_provided>0)text8_center(digits,"Supplies provided: "+std::to_string(info.supply_provided),cx,408,text_normal);
	else if(info.ground_weapon || info.air_weapon || info.kills)text8_center(hud,"Kills: "+std::to_string(info.kills),cx,404,text_normal);
	if(info.max_energy)text8_center(digits,"Energy: "+fraction(info.energy,info.max_energy),cx,421,text_normal);
	for(unsigned i=0;i<info.upgrade_count;++i) {
		HudBox b{cx-int(info.upgrade_count)*19+int(i)*38,438,36,34};
		hud_icon(info.upgrades[i].icon,b);
		hud_fill({b.x+24,b.y+20,12,14},0xff000000);
		text8(digits,std::to_string(info.upgrades[i].level),b.x+26,b.y+21,text_white);
	}
}

unsigned placement_type() {
	auto kind=port3ds::OptionKind(target_code>>16);
	if(kind==port3ds::OptionKind::land)return engine.selection_info().type;
	if(kind==port3ds::OptionKind::nydus)return unsigned(UnitTypes::Zerg_Nydus_Canal);
	return target_code&0xffff;
}
bool map_pixel(int x,int y) const {
	return x>=0 && x<screen_w && y>=0 && y<screen_h && !in_console(x,y) && !in_minimap(x,y);
}
void draw_power(bool building) {
	unsigned ids[1];
	if(!building && !engine.selected_indices(ids,1))return;
	if(!building){
		auto* source=st().units_container.try_get(ids[0]);
		if(source && view->u_completed(source))for(auto* structure:ptr(st().player_units[0])){
			if(!view->ut_requires_psionic_matrix(structure))continue;
			auto pos=structure->sprite->position;
			if(!view->is_in_psionic_matrix_range(pos-source->sprite->position))continue;
			bool backup=false;
			for(auto* other:ptr(st().psionic_matrix_units))if(!other->owner && other!=source && view->is_in_psionic_matrix_range(pos-other->sprite->position)){backup=true;break;}
			int x=pos.x-cam_x,y=pos.y-cam_y;
			if(!backup && map_pixel(x,y) && map_pixel(x,y+14))text8_center(digits,"Single power source",x,y,text_yellow);
		}
	}
	// Sample two slow travelling waves once per radius, shared by all pylons.
	// Only the opacity changes. The engine still checks the exact placement mask.
	std::array<uint8_t,513> opacity{};
	const float phase=(anim_ms%12000)*6.2831853f/12000.f;
	for(unsigned i=0;i<opacity.size();++i) {
		float r=i/512.f;
		float wave=10.f*std::sin(20.f*r-5.f*phase)+5.f*std::sin(33.f*r-7.f*phase);
		float fade=std::min(1.f,(1.f-r)*24.f);
		opacity[i]=uint8_t((55.f+wave)*fade*fade*(3.f-2.f*fade));
	}
	for(auto* u:ptr(st().psionic_matrix_units)) {
		if(u->owner!=0 || (!building && st().units_container.try_get(ids[0])!=u))continue;
		auto center=u->sprite->position;
		int cx=center.x-cam_x,cy=center.y-cam_y;
		if(cx < -256 || cy < -160 || cx >= screen_w+256 || cy >= screen_h+160)continue;
		for(int dy=std::max(-160,-cy);dy<=160 && cy+dy<screen_h;++dy) {
			int y=cy+dy;
			float h=dy/160.f;
			int span=int(256.f*std::sqrt(1.f-h*h));
			for(int dx=std::max(-span,-cx);dx<=span && cx+dx<screen_w;++dx) {
				int x=cx+dx;
				if(!map_pixel(x,y))continue;
				float r=std::sqrt(dx*dx/(256.f*256.f)+h*h);
				blend(rgba[y*screen_w+x],0xff346dff,opacity[int(r*512.f)]);
			}
		}
	}
}
// Render the building separately so the preview has uniform opacity.
std::vector<uint8_t> ghost;
void draw_ghost(const unit_type_t* type,const port3ds::PlacementView& p,const uint32_t* palette) {
	if(!type->flingy || !type->flingy->sprite || !type->flingy->sprite->image)return;
	auto grp=view->global_st.image_grp[size_t(type->flingy->sprite->image->id)];
	if(!grp || grp->frames.empty())return;
	int w=grp->width,h=grp->height;
	int x0=p.x+p.width/2-cam_x-w/2,y0=p.y+p.height/2-cam_y-h/2;
	ghost.assign(w*h,0);
	blit_grp(*grp,0,0,0,ghost.data(),w,w,h,[](uint8_t c){return c;});
	for(int y=0;y<h;++y)for(int x=0;x<w;++x) {
		uint8_t c=ghost[y*w+x];
		if(c && map_pixel(x0+x,y0+y))blend(rgba[(y0+y)*screen_w+x0+x],palette[c],128);
	}
}
void draw_placement(const uint32_t* palette) {
	if(!placing) {
		auto info=engine.selection_info();
		if(info.valid && info.own && info.type==unsigned(UnitTypes::Protoss_Pylon))draw_power(false);
		return;
	}
	unsigned id=placement_type();
	if(id>=228)return;
	auto type=view->get_unit_type(UnitTypes(id));
	if(id==unsigned(UnitTypes::Protoss_Pylon) || view->ut_requires_psionic_matrix(type))draw_power(true);
	if(!map_pixel(mouse_x,mouse_y))return;
	const auto p=engine.placement_unit(id,world_x(mouse_x),world_y(mouse_y));
	if(!p.width)return;
	if(gameplay[Gameplay::Grid]){
		for(int y=std::max(0,p.y-cam_y-64);y<std::min(screen_h,p.y+p.height-cam_y+64);++y)
			for(int x=std::max(0,p.x-cam_x-64);x<std::min(screen_w,p.x+p.width-cam_x+64);++x){
				if(!map_pixel(x,y) || ((x+cam_x)%32 && (y+cam_y)%32))continue;
				int edge=std::max({0,p.x-cam_x-x,x+cam_x-p.x-p.width,p.y-cam_y-y,y+cam_y-p.y-p.height});
				blend(rgba[y*screen_w+x],0xffb9dcff,100-edge*3/2);
			}
	}
	draw_ghost(type,p,palette);
	for(int y=p.y-cam_y;y<p.y-cam_y+p.height;++y)for(int x=p.x-cam_x;x<p.x-cam_x+p.width;++x)
		if(map_pixel(x,y))blend(rgba[y*screen_w+x],p.valid?0xff20dc38:0xffef3030,gameplay[Gameplay::Grid] && (!((x+cam_x)%32)||!((y+cam_y)%32))?186:93);
	if(!p.valid){
		const xy center{p.x+p.width/2,p.y+p.height/2};
		const char* reason=view->unit_is_refinery(type)?"Select an available geyser":
			view->ut_requires_psionic_matrix(type) && !view->is_in_psionic_matrix(0,center)?"Requires Pylon power":
			view->ut_requires_creep(type)?"Requires clear ground on creep":"Location blocked or unsuitable";
		text8_center(hud,reason,screen_w/2,284,text_yellow);
	}
	if(p.valid && view->ut_building(type)){
		bool checked=false;
		port3ds::catalogue::buildings([&](const auto& recipe){
			if(checked || recipe.parent!=type->id)return;
			auto* addon=view->get_unit_type(recipe.type);
			if(!view->ut_addon(addon))return;
			checked=true;
			xy at=xy{p.x,p.y}+addon->addon_position;
			bool clear=view->can_place_building(nullptr,0,addon,at+addon->placement_size/2,false,false);
			for(int y=0;y<addon->placement_size.y;++y)for(int x=0;x<addon->placement_size.x;++x){
				int px=at.x+x-cam_x,py=at.y+y-cam_y;
				if(map_pixel(px,py))blend(rgba[py*screen_w+px],clear?0xff60c4ff:0xffff8c30,80);
			}
			if(!clear)text8_center(hud,"No clear space for add-on",screen_w/2,284,text_yellow);
		});
	}
	if(!view->unit_is_refinery(type))return;
	port3ds::UnitView units[port3ds::Engine::unit_capacity];
	auto n=engine.visible_units(units,port3ds::Engine::unit_capacity);
	for(size_t i=0;i<n;++i) {
		const auto& g=units[i];
		if(!g.geyser)continue;
		const auto site=engine.placement_unit(id,g.x,g.y);
		if(!site.valid)continue;
		int x=site.x-cam_x,y=site.y-cam_y;
		auto dot=[&](int a,int b){if(map_pixel(a,b))rgba[b*screen_w+a]=0xff32ff24;};
		for(int j=0;j<site.width;++j){dot(x+j,y);dot(x+j,y+site.height-1);}
		for(int j=0;j<site.height;++j){dot(x,y+j);dot(x+site.width-1,y+j);}
	}
}
HudBox cargo_slot(int i,int capacity)const{
	return {317+inset()-74+i%4*38,(capacity<=4?424:415)+i/4*30,34,28};
}
