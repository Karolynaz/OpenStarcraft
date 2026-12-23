// Included in GameScreen. Keep UI preferences out of the replay simulation.
// Concrete selections and individual issued orders go through the engine journal.
using E=port3ds::Engine;
using K=port3ds::OptionKind;
int active_type=-1;
void reset_focus(){active_type=-1;focused_id=0;selection_offset=0;}
void apply_gameplay(Gameplay next){
	if(!watching)engine.desktop_edit(E::movement_mode,next[Gameplay::Traffic]?2:0);
	if(gameplay.flags==next.flags)return;
	gameplay=next;
	if(!watching)limit_building_selection();
	if(!gameplay[Gameplay::Subgroups])active_type=-1;
	card_revision=~0ull;
}
unsigned uid(unit_t* u)const{return view->get_unit_id_32(u).raw_value;}
using Squad=std::vector<unit_t*>;
Squad squad(bool filtered=true){
	std::array<unsigned,E::unit_capacity> ids;
	auto count=engine.selected_indices(ids.data(),ids.size());
	Squad list;
	for(size_t i=0;i<count;++i){
		auto* u=st().units_container.try_get(ids[i]);
		if(!u || u->owner)continue;
		if(filtered && ((focused_id && uid(u)!=focused_id) || (active_type>=0 && int(u->unit_type->id)!=active_type)))continue;
		list.push_back(u);
	}
	return list;
}
void choose(const Squad& units,bool add=false){
	if(!add)engine.clear_selection();
	for(auto* u:units)engine.desktop_edit(E::append_id,uid(u));
	reset_focus();cancel_modes();sub_page=false;refresh_card();
}
void limit_building_selection(){
	if(gameplay[Gameplay::Production])return;
	auto list=squad(false);
	if(list.size()>1 && view->ut_building(list.front()))choose({list.front()});
}
bool cycle_type(bool reverse){
	if(!gameplay[Gameplay::Subgroups])return false;
	auto all=squad(false);
	std::vector<int> types{-1};
	for(auto* u:all){
		int type=int(u->unit_type->id);
		if(std::find(types.begin(),types.end(),type)==types.end())types.push_back(type);
	}
	if(types.size()<3)return false;
	auto i=std::find(types.begin(),types.end(),active_type)-types.begin();
	active_type=types[(i+(reverse?types.size()-1:1))%types.size()];
	focused_id=0;selection_offset=0;cancel_modes();sub_page=false;
	if(active_type>=0){
		auto n=engine.selected_units(group_buffer.data(),group_buffer.size());
		for(size_t j=0;j<n;++j)if(int(group_buffer[j].type)==active_type){
			unsigned step=2*selection_columns()-1;
			selection_offset=(j/step)*step;
			say(group_buffer[j].member_name,1300);break;
		}
	}else say("Entire group",1300);
	refresh_card();return true;
}
bool building_pick(int x,int y,bool similar,bool shift){
	if(!gameplay[Gameplay::Production])return false;
	auto* u=view->select_get_unit_at({x,y});
	if(!u || u->owner || !view->ut_building(u))return false;
	auto list=squad(false);
	if(shift && !list.empty() && view->ut_building(list.front())){
		bool exists=std::find(list.begin(),list.end(),u)!=list.end();
		engine.desktop_edit(exists?E::remove_id:E::append_id,uid(u));
		reset_focus();cancel_modes();sub_page=false;refresh_card();return true;
	}
	if(!similar && !shift)return false;
	Squad buildings{u};
	if(similar)for(auto* v:ptr(st().player_units[0])){
		auto p=v->sprite->position;
		if(v!=u && !view->unit_dead(v) && !view->us_hidden(v) && v->unit_type==u->unit_type &&
			map_pixel(p.x-cam_x,p.y-cam_y))buildings.push_back(v);
	}
	choose(buildings);return true;
}
bool building_area(int x,int y,int w,int h,bool shift){
	if(!gameplay[Gameplay::Production])return false;
	Squad buildings;
	for(auto* u:ptr(st().player_units[0])){
		if(view->unit_dead(u)||view->us_hidden(u)||view->ut_turret(u))continue;
		auto p=u->sprite->position;
		if(p.x<x || p.y<y || p.x>x+w || p.y>y+h)continue;
		if(!view->ut_building(u))return false;
		buildings.push_back(u);
	}
	if(buildings.empty())return false;
	auto old=squad();
	choose(buildings,shift && !old.empty() && view->ut_building(old.front()));return true;
}
bool producer_card(){
	if(!gameplay[Gameplay::Production] || focused_id)return false;
	auto list=squad();
	if(list.size()<2 || !std::all_of(list.begin(),list.end(),[&](auto* u){return view->ut_building(u);}))return false;
	card_count=mixed_worker=0;
	std::vector<port3ds::MenuOption> opts;
	// Mixed buildings display the first production type until Tab is used.
	for(auto* u:list){
		if(u->unit_type!=list.front()->unit_type && !(view->unit_is_hatchery(u)&&view->unit_is_hatchery(list.front())))continue;
		if(!engine.select_member(uid(u),true,false))continue;
		for(auto page:{port3ds::OptionPage::primary,port3ds::OptionPage::secondary}){
			port3ds::MenuOption rows[48];
			unsigned n=engine.options(page,rows,48);
			for(unsigned j=0;j<n;++j){
				auto& o=rows[j];
				auto k=K(o.code>>16);
				if(k==K::cancel || k==K::land || k==K::liftoff)continue;
				auto it=std::find_if(opts.begin(),opts.end(),[&](auto& old){return old.code==o.code;});
				if(it==opts.end())opts.push_back(o);
				else it->enabled|=o.enabled;
			}
		}
		engine.select_member(0,true,false);
	}
	for(auto& o:opts)add_button(o,card_count);
	return true;
}
bool execute(unsigned code,int x,int y,bool shift,bool march=false){
	auto kind=K(code>>16);
	auto list=squad();
	auto single=[&](unit_t* u,unsigned action){
		if(!engine.select_member(uid(u),true,true))return false;
		bool ok=engine.perform(action,x,y);
		engine.select_member(0,true,true);
		return ok;
	};
	bool buildings=gameplay[Gameplay::Production] && list.size()>1 &&
		std::all_of(list.begin(),list.end(),[&](auto* u){return view->ut_building(u);});
	if(kind==K::larvae && (buildings || focused_id || active_type>=0)){
		Squad larvae;
		for(auto* v:ptr(st().player_units[0]))if(view->unit_is(v,UnitTypes::Zerg_Larva) &&
			!view->unit_dead(v) && !view->us_hidden(v) && v->build_queue.empty() &&
			std::find(list.begin(),list.end(),v->connected_unit)!=list.end())larvae.push_back(v);
		if(larvae.empty()){say("No larvae available");return true;}
		choose(larvae);return true;
	}
	if(buildings && kind==K::rally){
		bool ok=false;
		for(auto* u:list)if(view->unit_is_factory(u))ok=single(u,code)||ok;
		return ok;
	}
	if(kind==K::train || buildings){
		bool ok=false;
		int count=kind==K::train && shift && gameplay[Gameplay::Batch]?5:1;
		while(count--){
			std::stable_sort(list.begin(),list.end(),[](auto* a,auto* b){return a->build_queue.size()<b->build_queue.size();});
			bool placed=false;
			for(auto* u:list){
				if(!engine.select_member(uid(u),true,false))continue;
				port3ds::MenuOption rows[48];
				bool eligible=false;
				for(auto page:{port3ds::OptionPage::primary,port3ds::OptionPage::secondary}){
					auto n=engine.options(page,rows,48);
					eligible=std::any_of(rows,rows+n,[&](auto& o){return o.code==code && o.enabled;});
					if(eligible)break;
				}
				engine.select_member(0,true,false);
				if(eligible && single(u,code)){placed=ok=true;break;}
			}
			if(!placed)break;
		}
		return ok;
	}
	if(gameplay[Gameplay::SmartCast] && kind==K::order && list.size()>1 && (code&65535)<unsigned(Orders::None)){
		auto tech=view->get_order_type(Orders(code&65535))->tech_type;
		if(tech!=TechTypes::None){
			auto* t=view->get_tech_type(tech);
			unit_t* best=nullptr; int cost=INT_MAX;
			for(auto* u:list){
				if(!view->unit_can_use_tech(u,t) || u->energy.integer_part()<int(t->energy_cost) || view->unit_is_disabled(u))continue;
				int score=view->xy_length(u->position-xy(x,y))+(u->spell_cooldown?100000:0)+(u->order_type->tech_type!=TechTypes::None?50000:0);
				if(score<cost){best=u;cost=score;}
			}
			if(best)return single(best,code|(shift?E::queued_option:0u));
			return false;
		}
	}
	return for_recipient(true,[&]{return engine.perform(code|(shift?E::queued_option:0u),x,y);},march && !shift);
}
