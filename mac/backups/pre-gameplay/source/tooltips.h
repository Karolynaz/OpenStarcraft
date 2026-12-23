// Included in GameScreen. Anchor the whole box above the controls as it grows.
using TipLines = std::vector<std::string>;
struct TipCost {
	int minerals=0, gas=0;
	fp1 supply=fp1::zero();
	int count=0;
	bool supply_short=false;
	bool shown(int i) const {
		return i<count && (i==0?minerals>0:i==1?gas>0:supply.raw_value>0);
	}
	std::string value(int i) const {
		if(i<2)return std::to_string(i==0?minerals:gas);
		return std::to_string(supply.integer_part())+(supply.raw_value%2?".5":"");
	}
};
TipCost tooltip_cost;
TipCost option_cost(const port3ds::MenuOption& option) const {
	using Kind=port3ds::OptionKind;
	const unsigned id=option.code&65535;
	auto& f=*view;
	switch(Kind(option.code>>16)) {
	case Kind::build: case Kind::addon: case Kind::train: case Kind::morph: {
		auto* t=f.get_unit_type(UnitTypes(id));
		return {int(t->mineral_cost),int(t->gas_cost),f.production_supply(t),f.ut_building(t)?2:3,!f.ut_building(t) && !f.has_available_supply_for(0,t)};
	}
	case Kind::research: {
		auto* t=f.get_tech_type(TechTypes(id));
		return {int(t->mineral_cost),int(t->gas_cost),fp1::zero(),2};
	}
	case Kind::upgrade: {
		auto* t=f.get_upgrade_type(UpgradeTypes(id));
		return {f.upgrade_mineral_cost(0,t),f.upgrade_gas_cost(0,t),fp1::zero(),2};
	}
	default:return {};
	}
}
void draw_tip(const TipLines& lines, const TipCost* cost=nullptr,int bottom=0) {
	const int step=hud.height()+2, icon=17, gap=10;
	int width=0, row_width=0;
	for(const auto& line:lines)width=std::max(width,hud.width(line));
	if(cost)for(int i=0;i<cost->count;++i)if(cost->shown(i))
		row_width+=(row_width?gap:0)+icon+hud.width(cost->value(i));
	const int w=std::min(screen_w-12,std::max(width,row_width)+16);
	const int h=12+step*int(lines.size())+(row_width?step+2:0);
	const int x=std::max(6,std::min(screen_w-w-6,mouse_x+12));
	const int y=bottom?bottom-h:mouse_y>h+10?mouse_y-h-8:std::min(screen_h-h-6,mouse_y+16);
	Canvas cv{rgba,screen_w,screen_h};
	cv.fill_rect(x,y,x+w,y+h,0xffa51b12);
	cv.fill_rect(x+1,y+1,x+w-1,y+h-1,0xff000000);
	int top=y+5;
	for(const auto& line:lines){
		text8(hud,line,x+8,top,text_normal);
		top+=step;
	}
	if(!row_width)return;
	int left=x+8;
	for(int i=0;i<cost->count;++i){
		if(!cost->shown(i))continue;
		const auto value=cost->value(i);
		const bool shortage=i==0?st().current_minerals[0]<cost->minerals:
			i==1?st().current_gas[0]<cost->gas:cost->supply_short;
		blit_sprite(rgba,engine.resource_icon(i),left,top+1);
		text8(hud,value,left+icon,top,shortage?text_red:text_normal);
		left+=icon+hud.width(value)+gap;
	}
}

static std::string structure_name(UnitTypes id) {
	if(auto name=port3ds::protoss::name(id))return name;
	if(auto name=port3ds::zerg::name(id))return name;
	return port3ds::terran::name(id);
}
void missing_research(TipLines& lines,TechTypes tech) {
	port3ds::catalogue::techs([&](const auto& entry) {
		if(entry.type==tech)lines.push_back(std::string("Research ")+entry.name+" at "+structure_name(entry.parent));
	});
}
void explain_option(const port3ds::MenuOption& option,TipLines& lines) {
	using Kind=port3ds::OptionKind;
	const auto kind=Kind(option.code>>16);
	const auto id=option.code&65535;
	unsigned ids[port3ds::Engine::unit_capacity];
	const auto count=engine.selected_indices(ids,port3ds::Engine::unit_capacity);
	if(!count)return;
	auto& f=*view;
	const auto* u=st().units_container.try_get(ids[0]);
	if(!u || u->owner!=0)return;
	state_functions::production_requirements missing;
	bool allowed=true;
	switch(kind) {
	case Kind::build: case Kind::addon: case Kind::train: case Kind::morph: {
		const auto* type=f.get_unit_type(UnitTypes(id));
		// In mixed groups the first unit may not be the one morphing.
		if(kind==Kind::morph && count>1) {
			port3ds::catalogue::units([&](const auto& product) {
				if(product.type!=type->id)return;
				for(size_t i=0;i<count;++i) {
					auto* candidate=st().units_container.try_get(ids[i]);
					if(candidate && candidate->unit_type->id==product.parent){u=candidate;break;}
				}
			});
		}
		allowed=f.unit_can_build(u,type,&missing);
		if(!st().game->unit_type_allowed[0][type->id])lines.push_back("Unavailable in this scenario");
		else if(u->build_queue.size()>=5)lines.push_back("Production queue full");
		else if(kind==Kind::addon && f.unit_addon(u))lines.push_back("Add-on already attached");
		else if(type->id==UnitTypes::Protoss_Interceptor && f.unit_is_carrier(u) && f.unit_interceptor_count(u)+f.unit_queued_fighter_units(u)>=f.unit_max_interceptor_count(u))lines.push_back("Interceptor capacity reached");
		else if(type->id==UnitTypes::Protoss_Scarab && f.unit_is_reaver(u) && f.unit_scarab_count(u)+f.unit_queued_fighter_units(u)>=f.unit_max_scarab_count(u))lines.push_back("Scarab capacity reached");
		break;
	}
	case Kind::research: {
		auto* tech=f.get_tech_type(TechTypes(id));
		if(f.player_has_researched(0,tech->id)){lines.push_back("Already researched");return;}
		if(f.player_is_researching(0,tech->id)){lines.push_back("Research in progress");return;}
		if(!f.player_tech_available(0,tech->id)){lines.push_back("Unavailable in this scenario");return;}
		allowed=f.check_research(u,tech,&missing);
		break;
	}
	case Kind::upgrade: {
		auto* upgrade=f.get_upgrade_type(UpgradeTypes(id));
		if(f.player_is_upgrading(0,upgrade->id)){lines.push_back("Upgrade in progress");return;}
		auto max=f.player_max_upgrade_level(0,upgrade->id);
		if(f.player_upgrade_level(0,upgrade->id)>=max){lines.push_back(max?"Maximum level reached":"Unavailable in this scenario");return;}
		allowed=f.check_upgrade(u,upgrade,&missing);
		break;
	}
	default: {
		TechTypes tech=TechTypes::None;
		switch(kind) {
		case Kind::stim: tech=TechTypes::Stim_Packs;break;
		case Kind::siege: tech=TechTypes::Tank_Siege_Mode;break;
		case Kind::burrow: tech=TechTypes::Burrowing;break;
		case Kind::cloak: {
			bool ghost=false,wraith=false;
			for(size_t i=0;i<count;++i){
				auto* caster=st().units_container.try_get(ids[i]);
				if(!caster)continue;
				ghost|=f.unit_is(caster,UnitTypes::Terran_Ghost);
				wraith|=f.unit_is(caster,UnitTypes::Terran_Wraith);
			}
			auto explain=[&](TechTypes t,const char* name){
				if(!f.player_tech_available(0,t))lines.push_back(std::string(name)+" unavailable");
				else if(!f.player_has_researched(0,t))missing_research(lines,t);
				else lines.push_back(std::string(name)+" needs energy or an available caster");
			};
			if(ghost)explain(TechTypes::Personnel_Cloaking,"Ghost");
			if(wraith)explain(TechTypes::Cloaking_Field,"Wraith");
			return;
		}
		case Kind::order: tech=f.get_order_type(Orders(id))->tech_type;break;
		case Kind::unload: lines.push_back("No units to unload");return;
		default:return;
		}
		if(tech==TechTypes::None)return;
		if(!f.player_tech_available(0,tech))lines.push_back("Unavailable in this scenario");
		else if(!f.player_has_researched(0,tech))missing_research(lines,tech);
		if(lines.size()==1 && f.get_tech_type(tech)->energy_cost)lines.push_back("Not enough energy");
		return;
	}
	}
	if(!missing.buildings.empty() || missing.addon!=UnitTypes::None || missing.research!=TechTypes::None){
		auto& title=lines.front();
		if(title.find("Morph ")==0)title.erase(0,6);
		title+=" Requires:";
		for(auto building:missing.buildings)lines.push_back("    "+structure_name(building));
		if(missing.addon!=UnitTypes::None)lines.push_back("    Attached "+structure_name(missing.addon));
		if(missing.research!=TechTypes::None)missing_research(lines,missing.research);
		return;
	}
	if(allowed)return;
	if(!f.u_completed(u))lines.push_back("Construction incomplete");
	else if(f.unit_is_disabled(u))lines.push_back(f.u_disabled(u) && f.ut_requires_psionic_matrix(u)?"Requires Pylon power":"Unit disabled");
	else if(f.ut_building(u) && !f.u_grounded_building(u))lines.push_back("Land the building first");
	else if(f.u_burrowed(u))lines.push_back("Unburrow first");
	else if(f.ut_building(u) && (f.unit_is_building_addon(u) ||
	        (kind!=Kind::train && (f.unit_is_researching(u) || f.unit_is_upgrading(u) || f.unit_is_constructing(u)))))
		lines.push_back("Building busy");
	else if(lines.size()==1)lines.push_back("Currently unavailable");
}

int step_ms=42;
void describe_option(const port3ds::MenuOption& option,TipLines& lines){
	using K=port3ds::OptionKind;
	unsigned id=option.code&65535;
	static const char* effects[]={
		"Spend health to move and fire faster.","Disable a mechanical target.","Drain shields and energy in an area.",
		"Lay a mine that hunts nearby ground enemies.","Reveal an area and detect hidden units.","Switch between mobile and long-range artillery modes.",
		"Temporarily absorb damage on one unit.","Damage biological units around the target.","Fire a powerful blast at one target.",
		"Hide from enemies without detection. Drains energy.","Hide from enemies without detection. Drains energy.",
		"Hide underground until detected or unburrowed.","Take over a badly damaged Command Center.",
		"Kill a vulnerable ground unit and spawn two Broodlings.","Protect ground units from most ranged fire.",
		"Drain health in an area without killing.","Sacrifice a friendly Zerg unit to restore energy.",
		"Slow and reveal units in an area.","Share the target's vision.","Damage all units in the storm.",
		"Create two decoys that deal no damage.","Teleport nearby allies to the Arbiter.","Freeze units and protect them from damage.",
		"Merge two High Templar into an Archon.","Remove harmful effects from a unit.","Prevent ground units underneath from firing.",
		nullptr,"Take permanent control of a target.","Merge two Dark Templar into a Dark Archon.",
		"Drain energy and deal equal damage.","Reduce sight and disable detection until restored.",
		"Stun biological units in an area.","Allow Hydralisks to morph into Lurkers.",nullptr,"Restore health to a biological ally."
	};
	auto kind=K(option.code>>16);
	auto tech=kind==K::research?TechTypes(id):kind==K::order?view->get_order_type(Orders(id))->tech_type:
		kind==K::stim?TechTypes::Stim_Packs:kind==K::siege?TechTypes::Tank_Siege_Mode:
		kind==K::burrow?TechTypes::Burrowing:kind==K::cloak?TechTypes::Cloaking_Field:TechTypes::None;
	if(unsigned(tech)<sizeof(effects)/sizeof(*effects) && effects[unsigned(tech)])lines.push_back(effects[unsigned(tech)]);
	if(kind==K::order && id==unsigned(Orders::NukePaint))lines.push_back("Guide a nuclear missile onto the target area.");
	if(kind==K::order && id==unsigned(Orders::RechargeShieldsBattery))lines.push_back("Spend battery energy to restore friendly shields.");
	if(kind==K::merge)lines.push_back("Combine two compatible Templar into one unit.");
}
