// Desktop-only presentation and hit boxes. Counters always use player-owned units.
HudBox group_slot(int i)const{return {screen_w/2-145+29*i,349,27,19};}
HudBox idle_box()const{return {7,270,54,24};}
HudBox production_box()const{return {67,270,62,24};}
Squad idle_workers(){
	Squad free;
	for(auto* u:ptr(st().player_units[0]))if(view->ut_worker(u) && view->u_completed(u) && !view->us_hidden(u) &&
		!view->unit_dead(u) && u->order_queue.empty() && (u->order_type->id==Orders::PlayerGuard ||
		u->order_type->id==Orders::Guard || u->order_type->id==Orders::Nothing))free.push_back(u);
	return free;
}
struct Economy {
	Squad idle,producers,busy;
	int worker_supply=0,army_supply=0;
};
Economy economy(){
	Economy out;
	for(auto* u:ptr(st().player_units[0])){
		if(view->unit_dead(u) || !view->u_completed(u) || view->ut_turret(u))continue;
		if(!view->ut_building(u)){
			if(view->u_hallucination(u))continue;
			(view->ut_worker(u)?out.worker_supply:out.army_supply)+=u->unit_type->supply_required.raw_value;
			continue;
		}
		bool busy=!u->build_queue.empty() || view->unit_is_researching(u) || view->unit_is_upgrading(u) || view->unit_is_building_addon(u);
		if(busy)out.busy.push_back(u);
		if(!view->unit_is_factory(u) || !view->u_grounded_building(u) || view->unit_is_hatchery(u) || view->unit_is_disabled(u))continue;
		if(!busy)out.idle.push_back(u);
		out.producers.push_back(u);
	}
	return out;
}
bool click_controls(int x,int y,uint64_t now,bool shift){
	if(placing || targeting || watching)return false;
	auto mod=SDL_GetModState();
	if(gameplay[Gameplay::Idle] && idle_box().contains(x,y) && !idle_workers().empty())
		return key_down(SDLK_F5,mod,now);
	if(gameplay[Gameplay::Groups])for(int i=0;i<10;++i){
		int slot=(i+1)%10;
		if(group_slot(i).contains(x,y) && engine.group_size(slot))
			return key_down(SDLK_0+slot,mod|(shift?KMOD_SHIFT:0),now);
	}
	if(gameplay[Gameplay::Overview] && production_box().contains(x,y)){
		auto data=economy();
		if(data.producers.empty() && data.busy.empty())return false;
		auto& set=shift?data.busy:data.idle;
		if(!set.empty()){
			if(gameplay[Gameplay::Production])choose(set);else choose({set.front()});
			center_on(set.front()->position.x,set.front()->position.y);
		}else say(shift?"No ongoing production":"No idle production buildings");
		return true;
	}
	return false;
}
void draw_management(const port3ds::Snapshot& snap){
	if(watching || placing || targeting)return;
	TipLines hint;
	auto hovered=[&](HudBox b){return b.contains(mouse_x,mouse_y);};
	auto panel=[&](HudBox b){
		hud_fill(b,hovered(b)?0xffcba536:0xff385576);
		hud_fill({b.x+1,b.y+1,b.w-2,b.h-2},0xff070e19);
	};
	if(gameplay[Gameplay::Groups])for(int i=0;i<10;++i){
		int slot=(i+1)%10;
		unsigned count=engine.group_size(slot);
		if(!count)continue;
		auto b=group_slot(i);
		panel(b);
		text8(digits,std::to_string(slot),b.x+2,b.y+1,text_yellow);
		std::string s=count>99?"99+":std::to_string(count);
		text8(digits,s,b.x+b.w-digits.width(s)-2,b.y+5,text_normal);
		if(hovered(b))hint={"Group "+std::to_string(slot)+"   "+std::to_string(count)+" selected units",
			"Double-click to center","Shift adds   Alt transfers"};
	}
	if(gameplay[Gameplay::Idle]){
		auto free=idle_workers();
		if(!free.empty()){
			auto b=idle_box();
			panel(b);hud_icon(unsigned(free.front()->unit_type->id),{b.x+2,b.y+1,22,22},true,20);
			text8_center(digits,std::to_string(free.size()),b.x+38,b.y+6,text_yellow);
			if(hovered(b))hint={"Idle workers   ("+keys.name(SDLK_F5)+")","Ctrl / Cmd + click selects all"};
		}
	}
	bool supply=mouse_x>=screen_w-75 && mouse_y<21;
	if(gameplay[Gameplay::Overview] || supply){
		auto data=economy();
		if(gameplay[Gameplay::Overview] && (!data.producers.empty() || !data.busy.empty())){
			auto b=production_box();
			panel(b);
			for(int i=0;i<3;++i)hud_fill({b.x+5+i*5,b.y+13-i*4,3,5+i*4},i<2?0xff7cabea:0xffb5caff);
			text8_center(digits,std::to_string(data.idle.size())+" idle",b.x+40,b.y+6,data.idle.empty()?text_normal:text_yellow);
			if(hovered(b)){
				hint={"Production   "+std::to_string(data.idle.size())+" idle",
					"Click for idle   Shift + click for busy"};
				std::map<std::string,int> rows;
				for(auto* u:data.idle)++rows[structure_name(u->unit_type->id)+"   Idle"];
				for(auto* u:data.busy){
					std::string label=structure_name(u->unit_type->id);
					int total=0;
					if(view->unit_is_researching(u)){
						auto* tech=u->building.researching_type;total=tech->research_time;
						port3ds::catalogue::techs([&](auto& t){if(t.type==tech->id)label=t.name;});
					}else if(view->unit_is_upgrading(u)){
						auto* up=u->building.upgrading_type;total=view->upgrade_time_cost(u->owner,up);
						port3ds::catalogue::upgrades([&](auto& t){if(t.type==up->id)label=t.name;});
					}else if(!u->build_queue.empty()){
						for(auto* type:u->build_queue)++rows[structure_name(type->id)];
						continue;
					}else label+="   Add-on";
					if(total>0)label+="   "+std::to_string(100-100*u->building.upgrade_research_time/total)+"%";
					++rows[label];
				}
				for(auto& row:rows){
					if(hint.size()>=14){hint.push_back("...");break;}
					hint.push_back(row.first+(row.second>1?"   x"+std::to_string(row.second):""));
				}
			}
		}
		if(supply && gameplay[Gameplay::Workers]){
			auto amount=[](int value){return std::to_string(value/2)+(value%2?".5":"");};
			hint={"Supply   "+std::to_string(snap.supply)+"/"+std::to_string(snap.supply_max),
				"Workers   "+amount(data.worker_supply),"Army   "+amount(data.army_supply)};
		}
	}
	if(!hint.empty())draw_tip(hint);
}
void worker_labels(){
	if(!gameplay[Gameplay::Workers] || watching || placing)return;
	struct Site {unit_t* base;int workers=0,fields=0;bool gas;};
	std::vector<Site> sites;
	Squad workers;
	for(auto* u:ptr(st().player_units[0])){
		if(!view->u_completed(u) || view->unit_dead(u))continue;
		if(view->ut_worker(u))workers.push_back(u);
		else if(view->u_grounded_building(u) && (view->ut_resource_depot(u)||view->unit_is_refinery(u)))
			sites.push_back({u,0,0,view->unit_is_refinery(u)});
	}
	if(sites.empty())return;
	auto nearest=[&](unit_t* resource,bool gas){
		Site* best=nullptr; int dist=gas?160:384;
		for(auto& s:sites)if(s.gas==gas){
			int d=view->xy_length(resource->position-s.base->position);
			if(d<dist){dist=d;best=&s;}
		}
		return best;
	};
	for(auto* u:ptr(st().visible_units))if(view->unit_is_mineral_field(u) && !view->unit_dead(u) &&
		u->building.resource.resource_count && (u->sprite->visibility_flags&1))
		if(auto* site=nearest(u,false))++site->fields;
	for(auto* w:workers){
		bool gas=false;
		switch(w->order_type->id){
		case Orders::HarvestGas:case Orders::ReturnGas:case Orders::MoveToGas:case Orders::WaitForGas:gas=true;break;
		case Orders::MiningMinerals:case Orders::MoveToMinerals:case Orders::WaitForMinerals:case Orders::ReturnMinerals:break;
		default:continue;
		}
		auto* r=w->worker.target_resource_unit;
		if(!r)r=w->order_target.unit;
		if(auto* site=nearest(r && view->ut_resource(r)?r:w,gas))++site->workers;
	}
	for(auto& s:sites){
		auto* u=s.base;
		if(!s.gas && !s.fields && !s.workers)continue;
		int x=u->position.x-cam_x,y=u->position.y-cam_y-u->unit_type->placement_size.y/2-23;
		// A staffing guideline, not a hard cap on BW resource nodes.
		int goal=s.gas?3:s.fields*2;
		std::string label=(s.gas?"Gas ":"Workers ")+std::to_string(s.workers)+(goal?"/"+std::to_string(goal):"");
		int w=digits.width(label)/2+4;
		if(y<20 || x<w || x+w>=screen_w || !map_pixel(x-w,y+15) || !map_pixel(x+w,y+15))continue;
		for(int j=y;j<y+15;++j)for(int i=x-w;i<=x+w;++i)blend(rgba[j*screen_w+i],0xff030712,173);
		text8_center(digits,label,x,y+1,s.workers>goal?text_yellow:s.workers==goal?text_green:text_normal);
	}
}
void draw_ranges(){
	if(!gameplay[Gameplay::Range] || watching || placing)return;
	for(auto* u:squad()){
		if(!view->ut_building(u)||!view->u_completed(u))continue;
		auto p=u->sprite->position-xy(cam_x,cam_y);
		int range=0;
		for(auto* w:{view->unit_or_subunit_ground_weapon(u),view->unit_or_subunit_air_weapon(u)})
			if(w)range=std::max(range,int(view->weapon_max_range(u,w)));
		if(view->unit_is(u,UnitTypes::Terran_Bunker))for(auto* v:view->loaded_units(u))
			if(auto* w=view->unit_ground_weapon(v))range=std::max(range,int(view->weapon_max_range(v,w))+32);
		if(range<32 || p.x+range<0 || p.y+range<0 || p.x-range>=screen_w || p.y-range>=screen_h)continue;
		for(int i=0;i<range*6;++i)if(i%10<6){
			double a=i*3.14159265/(range*3);
			int x=p.x+int(std::lround(std::cos(a)*range)),y=p.y+int(std::lround(std::sin(a)*range));
			if(map_pixel(x,y))blend(rgba[y*screen_w+x],0xff94e4ff,183);
		}
	}
}
std::array<std::pair<unsigned,int>,E::unit_capacity> cooldown_peak{};
void card_cues(const Button& b,HudBox box,const Squad& selected){
	if(gameplay[Gameplay::Labels] && b.hotkey && b.hotkey!=27 && box.w>=26){
		auto key=keys.name(SDL_Keycode(std::tolower((unsigned char)b.hotkey)));
		if(key.size()==1){
			int x=box.x+box.w-12,y=box.y+1;
			hud_fill({x,y,11,12},0xff060910);
			text8_center(digits,key,x+5,y-1,b.option.enabled?text_yellow:text_normal);
		}
	}
	if(!gameplay[Gameplay::Cooldowns] || K(b.option.code>>16)!=K::order || (b.option.code&65535)>=unsigned(Orders::None))return;
	auto tech=view->get_order_type(Orders(b.option.code&65535))->tech_type;
	if(tech==TechTypes::None)return;
	int remaining=INT_MAX,peak=0;
	auto* t=view->get_tech_type(tech);
	for(auto* u:selected)if(view->unit_can_use_tech(u,t) && unsigned(u->index)<cooldown_peak.size()){
		auto& timer=cooldown_peak[u->index];
		int current=u->spell_cooldown;
		if(timer.first!=uid(u)||!current)timer={uid(u),0};
		timer.second=std::max(timer.second,current);
		if(current<remaining && (u->energy.integer_part()>=int(t->energy_cost) || selected.size()==1)){
			remaining=current;peak=timer.second;
		}
	}
	if(remaining==INT_MAX || !remaining || !peak)return;
	for(int y=box.y+box.h-box.h*remaining/peak;y<box.y+box.h;++y)
		for(int x=box.x;x<box.x+box.w;++x)blend(rgba[y*screen_w+x],0xff071328,142);
	text8_center(menu_label,std::to_string((remaining*step_ms+999)/1000),box.x+box.w/2,box.y+box.h/2-8,text_white);
}
void producer_badge(const port3ds::UnitView& item,int x,int y,TipLines* hint){
	if(!gameplay[Gameplay::Production] || item.owner)return;
	auto* u=view->get_unit(unit_id_32(item.member_id));
	if(!u || !view->ut_building(u))return;
	if(u->build_queue.empty()){
		if(hint && view->unit_is_factory(u) && !view->unit_is_hatchery(u))hint->push_back("Queue empty");
		return;
	}
	int i=0;
	for(auto* type:u->build_queue){
		hud_fill({x+1+6*i,y+31,5,3},i?0xff699aea:0xffffd865);
		if(hint)hint->push_back(std::to_string(i+1)+"  "+structure_name(type->id));
		++i;
	}
}
