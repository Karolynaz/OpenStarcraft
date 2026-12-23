#pragma once
// Bounded interpreter for the original campaign AIScript bytecode.
// Scripts remain private assets. Purchases, placement, research and orders use
// native action validation. Only explicit retail scenario creation opcodes may
// create actors directly; ordinary economy requests always pay native costs.
#include "actions.h"
#include "race_catalogue.h"
namespace port3ds { namespace detail {
using namespace bwgame;
class CampaignAI {
 struct Thread {unsigned pc=0,wake=0,owner=0;bool brood=false,active=false;xy center{};std::array<unsigned,16> calls{};unsigned depth=0;bool killable=false,kill_pending=false;rect area{};};
 struct Guard {bool active=false;unsigned owner=0,type=0,deaths=0;unit_id_32 unit{};xy position{};};
 struct Side {
  bool enabled=false,suicide=false,target_expansion=false;xy center{};unsigned search=0,build_frame=0;unit_id_32 builder{};
  bool nuclear=false;unsigned nuke_minutes=0,nuke_due=0;unit_id_32 spotter{},missile{};
  std::array<unsigned,228> desired{},defense{},attack{},maximum{};
  Side(){maximum.fill(255);}
  std::array<unsigned,61> upgrades{};std::array<bool,44> tech{};
 };
 std::array<unsigned,1700> committed_{};a_vector<uint8_t> original_,brood_;std::array<Thread,64> threads_{};std::array<Side,8> sides_{};std::array<Guard,128> guards_{};
 // Each bit records a player's defended region. Region indices are bounded by
 // the engine's original 5000-region limit; no per-tick allocation is needed.
 std::array<uint8_t,5000> defended_{};
 // Explicit value_area regions are separate from guard_all territory: a
 // buildingless location is consumed after one successful defensive wave.
 std::array<uint8_t,5000> valued_{};
 unsigned defending_owners_=0;
 // Units this controller put underground. Other burrowed units are authored
 // ambushers: they rise for intruders but do not leave with ordinary waves.
 std::array<unsigned,1700> dug_{};
 std::array<unsigned,1700> roaming_{};std::array<uint8_t,1700> roaming_owner_{};
 unsigned read(const a_vector<uint8_t>& b,unsigned at,unsigned n)const{if(at>b.size() || n>b.size()-at)throw std::runtime_error("Campaign AI bytecode bounds");unsigned v=0;for(unsigned i=0;i<n;++i)v|=unsigned(b[at+i])<<(i*8);return v;}
 unsigned entry(unsigned id,bool& expansion)const{
  const auto table=read(original_,0,4);for(unsigned at=table;at+16<=original_.size();at+=16){unsigned key=read(original_,at,4);if(!key)break;if(key==id){auto pc=read(original_,at+4,4);if(pc){expansion=false;return pc;}break;}}
  const auto bwtable=read(brood_,0,4);for(unsigned at=bwtable;at+8<=brood_.size();at+=8){unsigned key=read(brood_,at,4);if(!key)break;if(key==id){expansion=true;return read(brood_,at+4,4);}}return 0;
 }
 static bool idle(const unit_t* u){auto o=u->order_type->id;return o==Orders::PlayerGuard || o==Orders::Guard || o==Orders::Stop || o==Orders::Nothing || o==u->unit_type->return_to_idle->id;}
 bool dug(state_functions& f,const unit_t* u)const{return f.u_burrowed(u) && u->index<dug_.size() && dug_[u->index]==f.get_unit_id_32(u).raw_value;}
 bool ready(state_functions& f,const unit_t* u)const{return idle(u) || (lively && dug(f,u));}
 // Burrowed units only accept Unburrow, so queue the march behind it.
 bool march(state_functions& f,action_functions& a,unsigned owner,unit_t* u,xy target){
  auto* order=a.get_order_type(Orders::AttackMove);
  if(lively && f.u_burrowed(u)){
   if(u->order_type->id==Orders::Unburrowing)return false;
   f.unburrow_unit(u);f.set_queued_order(u,false,order,target);return true;
  }
  a.action_select(owner,u);return a.action_order(owner,order,target,nullptr,nullptr,false);
 }
 static xy spiral(unsigned n){unsigned r=1;while(n>=8*r){n-=8*r;++r;}int k=n%(2*r),d=r;switch(n/(2*r)){case 0:return {d,-d+k};case 1:return {d-k,d};case 2:return {-d,d-k};default:return {-d+k,-d};}}
 void attack(state_functions& f,unsigned owner,bool all){
  auto& side=sides_[owner];action_state state;action_functions a(f.st,state);auto remaining=side.attack;
  // Campaign attack scripts deliberately target the player's colony. Choose
  // the closest hostile target to the town, without altering map alliances.
  unit_t* target=nullptr;int distance=0x7fffffff;for(auto* u:ptr(f.st.visible_units))if(u->owner<8 && attack_target(f,owner,u->owner) && !f.unit_dying(u) && !f.ut_turret(u)){
   auto d=u->sprite->position-side.center;int n=d.x*d.x+d.y*d.y;if(n<distance){distance=n;target=u;}}
  if(side.target_expansion){unit_t* expansion=nullptr;int nearest=0x7fffffff;for(auto* u:ptr(f.st.visible_units))if(u->owner<8 && attack_target(f,owner,u->owner) && f.ut_resource_depot(u) && !f.unit_dying(u)){auto from=u->sprite->position-f.st.game->start_locations[u->owner];auto d=u->sprite->position-side.center;int n=d.x*d.x+d.y*d.y;if(from.x*from.x+from.y*from.y>512*512 && n<nearest){nearest=n;expansion=u;}}if(expansion)target=expansion;}
  if(!target)return;
  for(auto* u:ptr(f.st.player_units[owner])){unsigned type=unsigned(u->unit_type->id);if(type>=228 || f.ut_building(u) || f.ut_worker(u) || f.ut_turret(u) || !f.u_completed(u) || f.unit_dying(u) || f.us_hidden(u))continue;
   if(u->order_type->tech_type!=TechTypes::None || u->order_type->id==Orders::NukePaint || u->order_type->id==Orders::NukeTrack)continue;
   if(!all && u->index<committed_.size() && committed_[u->index]==f.get_unit_id_32(u).raw_value)continue;
   if(!(f.unit_or_subunit_ground_weapon(u) || f.unit_or_subunit_air_weapon(u)))continue;if(!all && !remaining[type])continue;
   if(lively && !all && f.u_burrowed(u) && !dug(f,u))continue;
   if(march(f,a,owner,u,target->sprite->position)){if(u->index<committed_.size())committed_[u->index]=f.get_unit_id_32(u).raw_value;if(remaining[type])--remaining[type];}
  }
 }
 bool attack_target(state_functions& f,unsigned owner,unsigned other)const{
  return filter_attack_targets?hostile(f,owner,other):owner!=other && !f.st.alliances[owner][other];
 }
 bool hostile(state_functions& f,unsigned owner,unsigned other)const{const auto c=f.st.players[other].controller;return owner!=other && !f.st.alliances[owner][other] && c!=player_t::controller_inactive && c!=player_t::controller_neutral && c!=player_t::controller_rescue_passive;}
 void create_nuke(state_functions& f,unsigned owner){
  for(auto* silo:ptr(f.st.player_units[owner]))if(f.unit_is(silo,UnitTypes::Terran_Nuclear_Silo) && f.u_completed(silo) && !f.unit_dying(silo) && !silo->building.silo.nuke && !silo->current_build_unit && silo->build_queue.empty()){
   auto* missile=f.create_initial_unit(f.get_unit_type(UnitTypes::Terran_Nuclear_Missile),silo->sprite->position,owner);
   if(missile){f.hide_unit(missile);missile->connected_unit=silo;silo->building.silo.nuke=missile;silo->building.silo.ready=true;}return;
  }
 }
 void nuclear_at(state_functions& f,unsigned owner,xy position){
  bool armed=false;for(auto* u:ptr(f.st.player_units[owner]))if(f.unit_is(u,UnitTypes::Terran_Nuclear_Silo) && !f.unit_dying(u) && u->building.silo.nuke && u->building.silo.ready){armed=true;break;}if(!armed)return;
  unit_t* ghost=nullptr;int nearest=0x7fffffff;
  for(auto* u:ptr(f.st.player_units[owner]))if(f.unit_is_ghost(u) && f.u_completed(u) && !f.unit_dying(u) && !f.us_hidden(u) && !f.unit_is_disabled(u) && u->order_type->tech_type==TechTypes::None && u->order_type->id!=Orders::NukeTrack && u->order_type->id!=Orders::NukePaint && u->order_type->id!=Orders::NukeUnit){auto d=u->sprite->position-position;int n=d.x*d.x+d.y*d.y;if(n<nearest){nearest=n;ghost=u;}}
  if(ghost){action_state state;action_functions a(f.st,state);a.action_select(owner,ghost);a.action_order(owner,a.get_order_type(Orders::NukePaint),position,nullptr,nullptr,false);}
 }
 void spell_at(state_functions& f,unsigned owner,xy position,UnitTypes type,Orders order,TechTypes tech){
  const auto* native=f.get_order_type(order);unit_t* caster=nullptr;int nearest=0x7fffffff;
  for(auto* u:ptr(f.st.player_units[owner]))if((type==UnitTypes::Protoss_Arbiter?f.unit_is_arbiter(u):f.unit_is(u,type) || f.unit_is(u,UnitTypes::Hero_Raszagal)) && f.u_completed(u) && !f.unit_dying(u) && !f.us_hidden(u) && !f.unit_is_disabled(u) && u->order_type->tech_type==TechTypes::None && f.unit_can_use_tech(u,f.get_tech_type(tech),owner) && u->energy>=fp8::integer(f.get_tech_type(tech)->energy_cost)){
   auto d=u->sprite->position-position;int n=d.x*d.x+d.y*d.y;if(n<nearest){nearest=n;caster=u;}
  }
  if(caster){action_state state;action_functions a(f.st,state);a.action_select(owner,caster);a.action_order(owner,native,position,nullptr,nullptr,false);}
 }
 void guard_regions(state_functions& f,unsigned owner){
  defending_owners_|=1u<<owner;
  for(auto* u:ptr(f.st.player_units[owner]))if(!f.unit_dying(u) && !f.us_hidden(u) && !f.ut_turret(u)){
   auto index=f.get_region_at(u->sprite->position)->index;
   if(index>=defended_.size())throw std::runtime_error("Campaign defense region bounds");
   defended_[index]|=1u<<owner;
  }
 }
 void value_area(state_functions& f,unsigned owner,xy center){
  const auto region=f.get_region_at(center)->index;
  if(region>=valued_.size())throw std::runtime_error("Campaign valued region bounds");
  for(auto* u:ptr(f.st.visible_units))if(u->owner<8 && hostile(f,owner,u->owner) && !f.unit_dying(u) && !f.us_hidden(u) && !f.ut_turret(u) && f.get_region_at(u->sprite->position)->index==region)return;
  valued_[region]|=1u<<owner;defending_owners_|=1u<<owner;
 }
 void defend(state_functions& f){
  if(!defending_owners_ || (!stagger && f.st.current_frame%96))return;
  action_state state;action_functions a(f.st,state);
  for(unsigned owner=0;owner<8;++owner){
   // Economy and nuclear checks occupy the first two frames of each triplet.
   static constexpr unsigned defend_frames[]={11,14,17,20,23,35,38,41};
   if(!(defending_owners_&(1u<<owner)) || (stagger && f.st.current_frame%96!=defend_frames[owner]))continue;
   static_vector<unit_t*,128> threats;
   for(auto* u:ptr(f.st.visible_units))if(u->owner<8 && hostile(f,owner,u->owner) && !f.unit_dying(u) && !f.u_invincible(u) && f.player_position_is_visible(owner,u->sprite->position) && !f.unit_is_undetected(u,owner)){
    auto index=f.get_region_at(u->sprite->position)->index;
    if(index<defended_.size() && ((defended_[index]|valued_[index])&(1u<<owner)) && threats.size()<128)threats.push_back(u);
   }
   if(threats.empty())continue;
   for(auto* u:ptr(f.st.player_units[owner]))if(f.u_completed(u) && !f.unit_dying(u) && !f.us_hidden(u) && !f.ut_worker(u) && !f.ut_building(u) && !f.ut_turret(u) && ready(f,u) && !(u->index<committed_.size() && committed_[u->index]==f.get_unit_id_32(u).raw_value)){
    unit_t* target=nullptr;int nearest=768*768;
    for(auto* enemy:threats)if(f.unit_can_attack_target(u,enemy)){auto d=enemy->sprite->position-u->sprite->position;int n=d.x*d.x+d.y*d.y;if(n<nearest){nearest=n;target=enemy;}}
    if(target){if(march(f,a,owner,u,target->sprite->position)){
     const auto region=f.get_region_at(target->sprite->position)->index;
     if(region<valued_.size() && (valued_[region]&(1u<<owner))){
      bool building=false;for(auto* b:ptr(f.st.player_units[owner]))if(f.ut_building(b) && !f.unit_dying(b) && !f.us_hidden(b) && f.get_region_at(b->sprite->position)->index==region){building=true;break;}
      if(!building)valued_[region]&=~(1u<<owner);
     }
    }}
   }
  }
 }
 void nuclear(state_functions& f,unsigned owner){
  auto& side=sides_[owner];if(!side.nuclear || f.st.current_frame%24!=(stagger?owner*3+1:0))return;
  const auto interval=side.nuke_minutes*60u*24u;
  if(auto* missile=f.get_unit(side.missile))if(missile->order_type->id==Orders::NukeLaunch){side.nuke_due=f.st.current_frame+interval;side.spotter={};side.missile={};}
  if(auto* ghost=f.get_unit(side.spotter)){
   if(!f.unit_dying(ghost) && ghost->owner==owner){
    if(ghost->order_type->id==Orders::NukeTrack && ghost->connected_unit){side.nuke_due=f.st.current_frame+interval;side.spotter={};}
    else if(ghost->order_type->id==Orders::NukePaint || ghost->order_type->id==Orders::NukeUnit || ghost->order_type->id==Orders::CastNuclearStrike)return;
    else side.spotter={};
   }else side.spotter={};
  }else side.spotter={};
  unsigned silos=0;unit_t* armed=nullptr;
  for(auto* u:ptr(f.st.player_units[owner]))if(f.unit_is(u,UnitTypes::Terran_Nuclear_Silo) && f.u_completed(u) && !f.unit_dying(u)){++silos;if(!armed && u->building.silo.ready && u->building.silo.nuke)armed=u->building.silo.nuke;}
  // Replacements are purchased by the ordinary native production path.
  if(silos)side.desired[unsigned(UnitTypes::Terran_Nuclear_Missile)]=silos;
  if(!armed || f.st.current_frame<side.nuke_due)return;
  unit_t* target=nullptr;unsigned best=0;
  for(auto* u:ptr(f.st.visible_units))if(u->owner<8 && hostile(f,owner,u->owner) && f.ut_building(u) && !f.unit_dying(u) && !f.u_invincible(u) && f.player_position_is_visible(owner,u->sprite->position)){
   bool friendly=false;for(auto* n:f.find_units({u->sprite->position-xy(256,256),u->sprite->position+xy(256,256)}))if(n->owner==owner && !f.unit_dying(n) && !f.unit_is_ghost(n)){friendly=true;break;}
   const unsigned value=(f.ut_resource_depot(u)?10000:0)+u->unit_type->mineral_cost+u->unit_type->gas_cost;
   if(!friendly && (!target || value>best)){target=u;best=value;}
  }
  if(!target)return;
  unit_t* chosen=nullptr;int nearest=0x7fffffff;
  for(auto* u:ptr(f.st.player_units[owner]))if(f.unit_is_ghost(u) && f.u_completed(u) && !f.unit_dying(u) && !f.us_hidden(u) && !f.unit_is_disabled(u) && u->order_type->tech_type==TechTypes::None && u->order_type->id!=Orders::NukeTrack && u->order_type->id!=Orders::NukePaint && u->order_type->id!=Orders::NukeUnit){auto d=u->sprite->position-target->sprite->position;int n=d.x*d.x+d.y*d.y;if(n<nearest && f.is_reachable(u,target)){nearest=n;chosen=u;}}
  if(chosen){action_state state;action_functions a(f.st,state);a.action_select(owner,chosen);if(a.action_order(owner,a.get_order_type(Orders::NukePaint),target->sprite->position,nullptr,nullptr,false)){side.spotter=f.get_unit_id_32(chosen);side.missile=f.get_unit_id_32(armed);}}
 }
 void place_guard(state_functions& f,unsigned owner,unsigned type,unsigned location,xy center){if(type>=228 || location>2)throw std::runtime_error("Campaign guard request bounds");xy position=center;if(location){int nearest=0x7fffffff;for(auto* u:ptr(f.st.visible_units))if(!f.unit_dying(u) && (location==1?f.unit_is_mineral_field(u):f.unit_is(u,UnitTypes::Resource_Vespene_Geyser) || (u->owner==owner && f.unit_is_refinery(u)))){auto d=u->sprite->position-center;int n=d.x*d.x+d.y*d.y;if(n<600*600 && n<nearest){nearest=n;position=u->sprite->position;}}}for(auto& g:guards_)if(!g.active){g={true,owner,type,0,{},position};return;}throw std::runtime_error("Campaign guard capacity");}
 void update_guards(state_functions& f){if(f.st.current_frame%24!=(stagger?2:0))return;action_state state;action_functions a(f.st,state);for(auto& g:guards_)if(g.active){auto* unit=f.get_unit(g.unit);if(g.unit.raw_value && (!unit || f.unit_dying(unit) || unit->owner!=g.owner || (unit->index<committed_.size() && committed_[unit->index]==g.unit.raw_value))){if(!unit || f.unit_dying(unit)){if(++g.deaths>=3){g.active=false;continue;}}g.unit={};unit=nullptr;}if(!unit){for(auto* candidate:ptr(f.st.player_units[g.owner]))if(unsigned(candidate->unit_type->id)==g.type && f.u_completed(candidate) && !f.unit_dying(candidate) && !f.us_hidden(candidate) && !f.ut_turret(candidate) && !(candidate->index<committed_.size() && committed_[candidate->index]==f.get_unit_id_32(candidate).raw_value)){auto id=f.get_unit_id_32(candidate);bool used=false;for(const auto& other:guards_)if(other.active && other.unit==id){used=true;break;}if(!used){unit=candidate;g.unit=id;break;}}}if(unit && ready(f,unit)){auto d=unit->sprite->position-g.position;if(d.x*d.x+d.y*d.y>96*96)march(f,a,g.owner,unit,g.position);}}}
 unsigned unit_count(state_functions& f,unsigned owner,unsigned type,bool completed)const{
  unsigned n=0;for(auto* u:ptr(f.st.player_units[owner]))if(!f.unit_dying(u) && !f.ut_turret(u)){
   // Hives and Greater Spires still satisfy requests for what they grew from.
   const auto have=u->unit_type->id,want=UnitTypes(type);
   if(lively && ((have==UnitTypes::Zerg_Hive && (want==UnitTypes::Zerg_Lair || want==UnitTypes::Zerg_Hatchery)) ||
                 (have==UnitTypes::Zerg_Lair && want==UnitTypes::Zerg_Hatchery) ||
                 (have==UnitTypes::Zerg_Greater_Spire && want==UnitTypes::Zerg_Spire)))++n;
   else if(unsigned(u->unit_type->id)==type && (!completed || f.u_completed(u)))++n;
   else if(!completed && (f.unit_is_egg(u) || f.unit_is_morphing_building(u)) && !u->build_queue.empty() && unsigned(u->build_queue.front()->id)==type)n+=f.ut_two_units_in_one_egg(f.get_unit_type(UnitTypes(type)))?2:1;
  }return n;
 }
 Thread& launch(unsigned pc,unsigned owner,bool brood,xy center,unsigned frame,rect area){for(auto& child:threads_)if(!child.active){child={pc,frame,owner,brood,true,center};child.area=area;return child;}throw std::runtime_error("Campaign AI thread capacity");}
 #include "campaign_expansion.h"
 void interpret(state_functions& f,Thread& t){
  const auto& bytes=t.brood?brood_:original_;auto& side=sides_[t.owner];
  auto byte=[&](){return read(bytes,t.pc++,1);};auto word=[&](){unsigned v=read(bytes,t.pc,2);t.pc+=2;return v;};
  for(unsigned budget=0;budget<64 && t.active && f.st.current_frame>=t.wake;++budget){if(t.kill_pending){t.active=false;return;}const unsigned instruction=t.pc;unsigned op=byte();
   switch(op){
   case 0:t.pc=word();break;
   case 1:case 106:{unsigned id=word(),address=word();if(id>=228)throw std::runtime_error("Campaign AI ownership bounds");const bool owns=unit_count(f,t.owner,id,false)!=0;if(owns==(op==106))t.pc=address;break;}
   case 2:t.wake=f.st.current_frame+std::max(1u,word());return;
   case 3:case 4:register_town(t.owner,t.center);side.enabled=true;side.center=t.center;break;
   case 6:{unsigned n=byte(),id=word();byte();if(id>=228)throw std::runtime_error("Campaign AI build bounds");side.desired[id]=std::max(side.desired[id],n);break;}
   case 7:{unsigned level=byte(),id=word();byte();if(id>=61)throw std::runtime_error("Campaign AI upgrade bounds");side.upgrades[id]=std::max(side.upgrades[id],level);break;}
   case 8:{unsigned id=word();byte();if(id>=44)throw std::runtime_error("Campaign AI research bounds");side.tech[id]=true;break;}
   case 9:case 10:case 78:{unsigned n=byte(),id=word();if(id>=228)throw std::runtime_error("Campaign AI wait type bounds");if(unit_count(f,t.owner,id,op!=10)<n){t.pc=instruction;t.wake=f.st.current_frame+24;return;}break;}
   case 11:side.attack.fill(0);break;
   case 12:{unsigned n=byte(),id=word();if(id>=228)throw std::runtime_error("Campaign AI attack bounds");side.attack[id]=std::min(128u,side.attack[id]+n);break;}
   case 13:break; // Persistent wave requests are paid by the town economy.
   case 14:attack(f,t.owner,false);break;
   case 16:break; // Captured town adoption already uses all existing owner units.
   case 19:case 20:case 21:case 22:{unsigned n=byte(),id=word();if(id>=228)throw std::runtime_error("Campaign AI defense bounds");side.defense[id]=std::max(side.defense[id],n);break;}
   case 23:case 24:case 25:case 26:byte();word();break; // Native guards engage nearby threats.
   case 31:{byte();side.enabled=true;side.suicide=true;side.center=t.center;attack(f,t.owner,true);break;}
   case 32:case 33:{
    const int alliance=op==32?0:2;
    if(!use_location_alliances){
     if(t.owner)f.st.alliances[t.owner][0]=f.st.alliances[0][t.owner]=alliance;
     break;
    }
    // Enmy/Ally use the owners represented in the script's target area.
    for(auto* u:f.find_units(t.area)){
     if(u->owner>=8 || u->owner==t.owner || f.unit_dying(u) || f.us_hidden(u))continue;
     f.st.alliances[t.owner][u->owner]=f.st.alliances[u->owner][t.owner]=alliance;
    }
    break;
   }
   case 34:byte();break;
   case 35:case 56:break;
   case 36:t.active=false;break;
   case 97:for(auto& child:threads_)if(child.active && child.killable)child.kill_pending=true;break;
   case 98:t.killable=true;break;
   case 37:side.enabled=false;f.st.players[t.owner].controller=player_t::controller_rescue_passive;for(auto& child:threads_)if(child.owner==t.owner)child.active=false;break;
   case 61:{unsigned type=word(),location=byte();place_guard(f,t.owner,type,location,t.center);break;}
   case 62:{unsigned n=byte(),id=word();if(id>=228)throw std::runtime_error("Campaign AI force bounds");if(unit_count(f,t.owner,id,true)<n){side.desired[id]=std::max(side.desired[id],n);t.pc=instruction;t.wake=f.st.current_frame+24;return;}break;}
   case 64:{unsigned address=word();if(t.depth==t.calls.size())throw std::runtime_error("Campaign AI call depth");t.calls[t.depth++]=t.pc;t.pc=address;break;}
   case 65:if(!t.depth)throw std::runtime_error("Campaign AI return without call");t.pc=t.calls[--t.depth];break;
   case 72:{unsigned address=word();launch(address,t.owner,t.brood,t.center,f.st.current_frame,t.area);break;}
   case 75:{unsigned n=byte(),id=word();if(id>=228)throw std::runtime_error("Campaign AI maximum bounds");side.maximum[id]=n;break;}
   case 76:{unsigned n=byte(),id=word();if(id>=228)throw std::runtime_error("Campaign AI train bounds");side.desired[id]=std::max(side.desired[id],n);break;}
   case 77:side.target_expansion=true;break;
   case 87:case 88:{unsigned p=byte();if(p>=8)throw std::runtime_error("Campaign AI shared vision bounds");if(op==87)f.st.shared_vision[p]|=1<<t.owner;else f.st.shared_vision[p]&=~(1<<t.owner);f.st.shared_vision[p]|=1<<p;f.st.update_tiles_countdown=1;break;}
   case 83:case 94:{unsigned minerals=word(),gas=word(),address=word();bool enough=false;for(unsigned p=0;p<8;++p)if((op==83?p==t.owner:hostile(f,t.owner,p)) && f.st.current_minerals[p]>=int(minerals) && f.st.current_gas[p]>=int(gas))enough=true;if(enough)t.pc=address;break;}
   case 93:{unsigned type=word(),address=word();if(type>=228)throw std::runtime_error("Campaign enemy ownership bounds");for(unsigned p=0;p<8;++p)if(hostile(f,t.owner,p) && unit_count(f,p,type,false)){t.pc=address;break;}break;}
   case 105:f.st.lcg_rand_state=read(bytes,t.pc,4);t.pc+=4;break;
   case 45:side.nuclear=true;side.nuke_minutes=byte();side.nuke_due=f.st.current_frame+side.nuke_minutes*60u*24u;break;
   case 92:guard_regions(f,t.owner);break;
   case 42:if(use_valued_regions)value_area(f,t.owner,t.center);break;
   case 102:side.nuke_due=f.st.current_frame+side.nuke_minutes*60u*24u;break;
   case 17:{unsigned n=byte(),address=word();request_nearest_expansion(f,t,n,address);break;}
   case 112:{unsigned n=byte(),address=word();if(town_count(f,t.owner)<n)t.pc=address;break;}
   case 111:{unsigned area=byte(),address=word();request_expansion(f,t,area,address);break;}
   case 110:{guard_regions(f,t.owner);for(unsigned p=0;p<8;++p)if(p!=t.owner && sides_[p].enabled && !hostile(f,t.owner,p) && f.st.alliances[t.owner][p]){defending_owners_|=1u<<p;for(auto& region:defended_)if(region&(1u<<t.owner))region|=1u<<p;}break;}
   case 47:for(auto* u:f.find_units(t.area))if(u->owner==t.owner && u->index<committed_.size())committed_[u->index]=0;break;
   case 101:for(auto* u:f.find_units(t.area))if(u->owner==t.owner && !f.unit_dying(u) && !f.ut_turret(u) && f.unit_can_move(u) && !f.us_hidden(u) && u->index<roaming_.size()){
    auto box=f.unit_inner_bounding_box(u,u->sprite->position);if(box.from.x>=t.area.from.x && box.from.y>=t.area.from.y && box.to.x<=t.area.to.x && box.to.y<=t.area.to.y){roaming_[u->index]=f.get_unit_id_32(u).raw_value;roaming_owner_[u->index]=t.owner;}
   }break;
   case 107:create_nuke(f,t.owner);break;
   case 108:{unsigned type=word();xy position;position.x=word();position.y=word();if(type>=228 || position.x>=int(f.st.game->map_width) || position.y>=int(f.st.game->map_height))throw std::runtime_error("Campaign scenario creation bounds");f.trigger_create_unit(f.get_unit_type(UnitTypes(type)),position,t.owner);break;}
   case 103:spell_at(f,t.owner,t.center,UnitTypes::Protoss_Corsair,Orders::CastDisruptionWeb,TechTypes::Disruption_Web);break;
   case 104:spell_at(f,t.owner,t.center,UnitTypes::Protoss_Arbiter,Orders::CastRecall,TechTypes::Recall);break;
   case 38:{action_state state;action_functions a(f.st,state);for(auto* u:ptr(f.st.player_units[t.owner]))if((f.unit_is(u,UnitTypes::Protoss_Dark_Templar) || f.unit_is(u,UnitTypes::Hero_Dark_Templar)) && f.u_completed(u) && !f.unit_dying(u) && !f.us_hidden(u)){a.action_select(t.owner,u);a.action_order(t.owner,a.get_order_type(Orders::Move),t.center,nullptr,nullptr,false);}break;}
   case 89:nuclear_at(f,t.owner,t.center);break;
   case 90:break; // Retail HaHe has no operand or gameplay effect.
   case 109:{xy position;position.x=word();position.y=word();if(position.x>=int(f.st.game->map_width) || position.y>=int(f.st.game->map_height))throw std::runtime_error("Campaign nuclear position bounds");nuclear_at(f,t.owner,position);break;}
   case 41:{action_state state;action_functions a(f.st,state);for(auto* bunker:ptr(f.st.player_units[t.owner]))if(f.unit_is(bunker,UnitTypes::Terran_Bunker))for(auto* u:ptr(f.st.player_units[t.owner]))if(f.unit_is(u,UnitTypes::Terran_Marine) && !f.us_hidden(u)){auto d=u->sprite->position-bunker->sprite->position;if(d.x*d.x+d.y*d.y<256*256){a.action_select(t.owner,u);a.action_default_order(t.owner,bunker->sprite->position,bunker,nullptr,false);}}break;}
   case 46:word();break; // Original force limits exceed our bounded unit request cap.
   default:throw std::runtime_error("Unsupported campaign AI opcode "+std::to_string(op));
   }
  }
 }
 void wander(state_functions& f){
  if(f.st.current_frame%96!=(stagger?56:0))return;action_state state;action_functions a(f.st,state);
  for(unsigned i=0;i<roaming_.size();++i)if(roaming_[i]){
   auto* u=f.get_unit(unit_id_32{roaming_[i]});if(!u || f.unit_dying(u) || u->owner!=roaming_owner_[i]){roaming_[i]=0;continue;}
   if(f.us_hidden(u) || !f.u_completed(u) || f.unit_is_disabled(u) || !idle(u))continue;
   for(unsigned attempt=0;attempt<8;++attempt){xy target{f.lcg_rand(29,32,int(f.st.game->map_width)-33),f.lcg_rand(29,32,int(f.st.game->map_height)-33)};if(!f.u_flying(u) && !f.is_reachable(u,target))continue;a.action_select(u->owner,u);if(a.action_order(u->owner,a.get_order_type(Orders::AttackMove),target,nullptr,nullptr,false))break;}
  }
 }
 // Retail computer players dig in idle Zerg, rise for intruders and burrow
 // Lurkers to attack. Workers and heroes stay up.
 void conceal(state_functions& f,unsigned owner){
  if(f.st.current_frame%12!=int(owner) || f.st.players[owner].controller!=player_t::controller_occupied)return;
  action_state state;action_functions a(f.st,state);
  for(auto* u:ptr(f.st.player_units[owner])){
   if(!f.ut_can_burrow(u) || f.ut_worker(u) || !f.u_completed(u) || f.unit_dying(u) || f.us_hidden(u) || f.unit_is_disabled(u))continue;
   const auto order=u->order_type->id;
   if(order==Orders::Burrowing || order==Orders::Unburrowing || !u->order_queue.empty())continue;
   const bool lurker=f.unit_is(u,UnitTypes::Zerg_Lurker),burrowed=f.u_burrowed(u);
   const bool resting=burrowed || idle(u);
   const auto id=f.get_unit_id_32(u).raw_value;
   const bool committed=u->index<committed_.size() && committed_[u->index]==id;
   if(!resting && !(lurker && committed))continue;
   const weapon_type_t* ground=u->unit_type->ground_weapon;const weapon_type_t* air=u->unit_type->air_weapon;
   const int sight=32*u->unit_type->sight_range;
   const int range=lurker?(ground?ground->max_range:0):std::min(sight,std::max(160,32*int(u->unit_type->target_acquisition_range)+32));
   unit_t* threat=nullptr;int nearest=0x7fffffff;bool near=false;
   const auto pos=u->sprite->position;
   for(auto* enemy:f.find_units({pos-xy(sight,sight),pos+xy(sight,sight)})){
    if(enemy->owner>=8 || !hostile(f,owner,enemy->owner) || f.unit_dying(enemy) || f.us_hidden(enemy) || f.u_invincible(enemy) ||
       !f.player_position_is_visible(owner,enemy->sprite->position) || f.unit_is_undetected(enemy,owner))continue;
    near=true;
    if(!(f.u_flying(enemy)?air:ground) || (lurker && f.ut_turret(enemy)))continue;
    const int distance=f.units_distance(u,enemy);
    if(distance>range && enemy->order_target.unit!=u)continue;
    if(lurker && distance>range)continue;
    if(distance<nearest){nearest=distance;threat=enemy;}
   }
   if(burrowed){
    if(!lurker){if(threat)march(f,a,owner,u,threat->sprite->position);continue;}
    // Resume an interrupted wave once this position has been cleared.
    if(threat || near || !committed || u->ground_weapon_cooldown)continue;
    unit_t* next=nullptr;int best=0x7fffffff;
    for(auto* enemy:ptr(f.st.visible_units))if(enemy->owner<8 && hostile(f,owner,enemy->owner) && !f.unit_dying(enemy) && !f.ut_turret(enemy) && !f.u_flying(enemy) && f.is_reachable(u,enemy)){
     auto d=enemy->sprite->position-pos;int n=d.x*d.x+d.y*d.y;if(n<best){best=n;next=enemy;}}
    if(next)march(f,a,owner,u,next->sprite->position);
    continue;
   }
   if(!f.unit_can_use_tech(u,f.get_tech_type(TechTypes::Burrowing),owner))continue;
   if(!(lurker && threat)){
    // Let units settle, and keep patrols on the surface.
    if(near || !idle(u) || f.ut_hero(u) || (unsigned(f.st.current_frame)/12+u->index)%8)continue;
    if(u->index<roaming_.size() && roaming_[u->index]==id)continue;
   }
   a.action_select(owner,u);
   if(a.action_burrow(owner,false) && u->index<dug_.size())dug_[u->index]=id;
  }
 }
 // Scripts own towns with captured workers, several bases and refineries.
 void employ(state_functions& f,action_functions& a,unsigned owner,const unit_t* builder){
  static_vector<unit_t*,128> workers;static_vector<std::pair<unit_t*,unsigned>,32> refineries;
  for(auto* u:ptr(f.st.player_units[owner]))if(f.u_completed(u) && !f.unit_dying(u)){
   if(f.ut_worker(u)){if(workers.size()<128)workers.push_back(u);}
   else if(f.unit_is_refinery(u) && refineries.size()<32)refineries.push_back({u,0});
  }
  auto distance=[](const unit_t* a,const unit_t* b){auto d=a->sprite->position-b->sprite->position;return d.x*d.x+d.y*d.y;};
  unsigned gas=0;
  for(auto* w:workers){auto o=w->order_type->id;
   if(o!=Orders::HarvestGas && o!=Orders::ReturnGas && o!=Orders::MoveToGas && o!=Orders::WaitForGas)continue;
   ++gas;std::pair<unit_t*,unsigned>* best=nullptr;
   for(auto& r:refineries)if(!best || distance(w,r.first)<distance(w,best->first))best=&r;
   if(best)++best->second;
  }
  const unsigned gas_limit=workers.size()>7?std::max(3u,unsigned(workers.size())/3):1;
  for(auto* w:workers){
   if(w==builder || expansion_worker(f.get_unit_id_32(w)) || f.us_hidden(w) || !(idle(w) || f.u_burrowed(w)))continue;
   if(f.u_burrowed(w)){if(w->order_type->id==Orders::Burrowed)f.unburrow_unit(w);continue;}
   unit_t* target=nullptr;int nearest=640*640;std::pair<unit_t*,unsigned>* staffed=nullptr;
   if(gas<gas_limit)for(auto& r:refineries)if(r.second<3 && distance(w,r.first)<nearest && f.is_reachable(w,r.first)){nearest=distance(w,r.first);staffed=&r;}
   if(staffed){target=staffed->first;++staffed->second;++gas;}
   else{nearest=0x7fffffff;for(auto* m:ptr(f.st.visible_units))if(f.unit_is_mineral_field(m) && !f.unit_dying(m) && distance(w,m)<nearest && f.is_reachable(w,m)){nearest=distance(w,m);target=m;}}
   if(target){a.action_select(owner,w);a.action_default_order(owner,target->sprite->position,target,nullptr,false);}
  }
 }
 // Do not raise workers on an island without minerals.
 bool can_mine(state_functions& f,const unit_t* from)const{for(auto* m:ptr(f.st.visible_units))if(f.unit_is_mineral_field(m) && !f.unit_dying(m) && f.is_reachable(from,m))return true;return false;}
 void economy(state_functions& f,unsigned owner){
  auto& side=sides_[owner];if(!side.enabled || f.st.current_frame%24!=(stagger?owner*3:0))return;auto& st=f.st;action_state state;action_functions a(st,state);
  if(unsigned(st.players[owner].race)>=3)throw std::runtime_error("Campaign AI race bounds");
  const bool z=st.players[owner].race==race_t::zerg,p=st.players[owner].race==race_t::protoss;
  const auto worker=z?UnitTypes::Zerg_Drone:p?UnitTypes::Protoss_Probe:UnitTypes::Terran_SCV;
  const auto supply=z?UnitTypes::Zerg_Overlord:p?UnitTypes::Protoss_Pylon:UnitTypes::Terran_Supply_Depot;
  const auto gas=z?UnitTypes::Zerg_Extractor:p?UnitTypes::Protoss_Assimilator:UnitTypes::Terran_Refinery;
  std::array<unsigned,228> counts{},training{};static_vector<unit_t*,128> workers,parents;unit_t* refinery=nullptr;unsigned live=0;
  for(auto* u:ptr(st.player_units[owner]))if(!f.unit_dying(u) && !f.ut_turret(u)){++live;unsigned id=unsigned(u->unit_type->id);if(id<228 && !(u->index<committed_.size() && committed_[u->index]==f.get_unit_id_32(u).raw_value))++counts[id];for(auto* q:u->build_queue)if(unsigned(q->id)<228){unsigned n=q->id==UnitTypes::Zerg_Zergling?2:1;counts[unsigned(q->id)]+=n;training[unsigned(q->id)]+=n;}
   if(f.u_completed(u)){if(f.unit_is(u,worker))workers.push_back(u);else if((f.ut_building(u) || f.unit_is(u,UnitTypes::Zerg_Larva)) && parents.size()<128)parents.push_back(u);else if(lively && z && parents.size()<128 && (f.unit_is(u,UnitTypes::Zerg_Hydralisk) || f.unit_is(u,UnitTypes::Zerg_Mutalisk)) && ready(f,u))parents.push_back(u);if(f.unit_is(u,gas))refinery=u;}}
  auto* builder=f.get_unit(side.builder);if(builder && (f.unit_dying(builder) || f.ut_building(builder) || (st.current_frame>side.build_frame+96 && builder->order_type->id!=Orders::PlaceBuilding && builder->order_type->id!=Orders::PlaceProtossBuilding && builder->order_type->id!=Orders::DroneStartBuild && builder->order_type->id!=Orders::ConstructingBuilding && builder->order_type->id!=Orders::DroneLand))){side.builder={};builder=nullptr;}
  unsigned gas_workers=0;for(auto* w:workers){auto o=w->order_type->id;if(o==Orders::HarvestGas || o==Orders::ReturnGas || o==Orders::MoveToGas || o==Orders::WaitForGas)++gas_workers;}
  if(lively)employ(f,a,owner,builder);
  else for(auto* w:workers)if(w!=builder && !expansion_worker(f.get_unit_id_32(w)) && !f.us_hidden(w) && idle(w)){
   unit_t* target=nullptr;if(refinery && gas_workers<(workers.size()>7?3u:1u)){target=refinery;++gas_workers;}else {int distance=0x7fffffff;for(auto* m:ptr(st.visible_units))if(f.unit_is_mineral_field(m) && !f.unit_dying(m) && f.is_reachable(w,m)){auto d=m->sprite->position-w->sprite->position;int n=d.x*d.x+d.y*d.y;if(n<distance){distance=n;target=m;}}}
   if(target){a.action_select(owner,w);a.action_default_order(owner,target->sprite->position,target,nullptr,false);}
  }
  if(side.suicide && st.current_frame%120==(stagger?owner*3:0))attack(f,owner,true);
  // The old cap counted buildings, so large authored bases never replaced losses.
  if(live>=(lively?400u:160u))return;
  if(lively){
   counts[unsigned(UnitTypes::Zerg_Lair)]+=counts[unsigned(UnitTypes::Zerg_Hive)];
   counts[unsigned(UnitTypes::Zerg_Hatchery)]+=counts[unsigned(UnitTypes::Zerg_Lair)];
   counts[unsigned(UnitTypes::Zerg_Spire)]+=counts[unsigned(UnitTypes::Zerg_Greater_Spire)];
  }
  auto wants=side.desired;for(unsigned i=0;i<228;++i)wants[i]=std::max(wants[i],side.defense[i]+side.attack[i]);
  unsigned r=unsigned(st.players[owner].race);if(st.supply_available[owner][r]-st.supply_used[owner][r]<=fp1::integer(4))wants[unsigned(supply)]=std::max(wants[unsigned(supply)],counts[unsigned(supply)]+1);
  // Native campaign AI maintains a modest mining staff even with defaultbuild off.
  if(!workers.empty())wants[unsigned(worker)]=std::max(wants[unsigned(worker)],8u);
  for(unsigned id=0;id<228;++id)if(wants[id]>counts[id] && f.get_unit_type(UnitTypes(id))->gas_cost)wants[unsigned(gas)]=std::max(wants[unsigned(gas)],1u);
  for(unsigned id=0;id<228;++id)wants[id]=std::min(wants[id],side.maximum[id]);
  if(lively && wants[unsigned(UnitTypes::Protoss_Archon)]>counts[unsigned(UnitTypes::Protoss_Archon)]){
   static_vector<unit_t*,2> pair;
   for(auto* u:ptr(st.player_units[owner]))if(pair.size()<2 && f.unit_is(u,UnitTypes::Protoss_High_Templar) && f.u_completed(u) && !f.unit_dying(u) && !f.us_hidden(u) && idle(u) && (pair.empty() || f.is_reachable(u,pair[0])))pair.push_back(u);
   if(pair.size()==2){a.action_select(owner,pair);a.action_morph_archon(owner);}
   else wants[unsigned(UnitTypes::Protoss_High_Templar)]=std::max(wants[unsigned(UnitTypes::Protoss_High_Templar)],2u);
  }
  for(unsigned id=0;id<228;++id){unsigned pending=0;for(const auto& g:guards_)if(g.active && g.owner==owner && g.type==id && !g.unit.raw_value)++pending;if(pending>training[id])wants[id]=std::max(wants[id],counts[id]+pending-training[id]);}
  for(unsigned id=0;id<228;++id)if(wants[id]>counts[id]){
   auto* type=f.get_unit_type(UnitTypes(id));if(!f.has_available_resources_for(owner,type))continue;
   if(f.ut_building(type) && !f.ut_addon(type)){
    bool morph=false;for(auto* parent:parents)if(z && f.unit_can_build(parent,type)){a.action_select(owner,parent);if(a.action_morph_building(owner,type)){morph=true;break;}}if(morph)break;
    if(builder)continue;unit_t* w=nullptr;for(auto* candidate:workers)if(!expansion_worker(f.get_unit_id_32(candidate)) && f.unit_can_build(candidate,type) && !f.us_hidden(candidate)){
     if(!lively){w=candidate;break;}
     // A worker from this town can reach the site; one from another island cannot.
     auto away=[&](unit_t* c){return distance2(c->sprite->position,side.center);};if(!w || away(candidate)<away(w))w=candidate;
    }if(!w)continue;
    auto place=[&](xy pos){if(pos.x<type->placement_size.x/2 || pos.y<type->placement_size.y/2 || pos.x>=int(st.game->map_width) || pos.y>=int(st.game->map_height))return false;auto tile=(pos-type->placement_size/2)/32;pos=tile*32+type->placement_size/2;if(!f.can_place_building(w,owner,type,pos,true,true))return false;a.action_select(owner,w);auto order=z?Orders::DroneStartBuild:p?Orders::PlaceProtossBuilding:Orders::PlaceBuilding;if(!a.action_build(owner,a.get_order_type(order),type,{size_t(tile.x),size_t(tile.y)}))return false;side.builder=f.get_unit_id_32(w);side.build_frame=st.current_frame;return true;};
    bool built=false;if(UnitTypes(id)==gas){for(auto* g:ptr(st.visible_units))if(f.unit_is(g,UnitTypes::Resource_Vespene_Geyser)){auto d=g->sprite->position-side.center;if(d.x*d.x+d.y*d.y<600*600 && place(g->sprite->position)){built=true;break;}}}else for(unsigned j=0;j<12;++j){if(side.search>=640)side.search=0;if(place(side.center+spiral(side.search++)*32)){built=true;break;}}if(built)break;
   }else for(auto* parent:parents)if(parent->build_queue.empty() && f.unit_can_build(parent,type) && !(lively && UnitTypes(id)==worker && !can_mine(f,parent))){a.action_select(owner,parent);bool ok=false;if(f.ut_addon(type)){auto pos=parent->sprite->position-parent->unit_type->placement_size/2+type->addon_position+type->placement_size/2;if(f.can_place_building(parent,owner,type,pos,true,true)){f.place_building(parent,a.get_order_type(Orders::PlaceAddon),type,parent->sprite->position);ok=true;}}else ok=z?a.action_morph(owner,type):a.action_train(owner,type);if(ok){++counts[id];break;}}
  }
  for(auto* b:parents)if(f.ut_building(b) && !f.unit_is_researching(b) && !f.unit_is_upgrading(b)){
   bool busy=false;catalogue::techs([&](const auto& e){if(!busy && side.tech[unsigned(e.type)] && zerg::parent(b->unit_type->id,e.parent)){a.action_select(owner,b);busy=a.action_research(owner,a.get_tech_type(e.type));}});
   catalogue::upgrades([&](const auto& e){if(!busy && side.upgrades[unsigned(e.type)]>st.upgrade_levels[owner][e.type] && zerg::parent(b->unit_type->id,e.parent)){a.action_select(owner,b);busy=a.action_upgrade(owner,a.get_upgrade_type(e.type));}});
  }
 }
public:
 // Previously released maps replay with their original port behavior.
 bool use_location_alliances=false;
 bool use_valued_regions=true;
 bool filter_attack_targets=false;
 bool stagger=false;
 // Burrowing, mixed-race workers and advanced Zerg morphs (new games only).
 bool lively=false;
 template<class Load>void load(Load load){load(original_,"scripts/aiscript.bin");load(brood_,"scripts/bwscript.bin");if(original_.size()>128*1024 || brood_.size()>128*1024)throw std::runtime_error("Campaign AI script size");}
 void start(state_functions& f,unsigned id,unsigned owner,xy center,const rect* location=nullptr){if(owner>=8)throw std::runtime_error("Campaign AI owner bounds");init_sites(f);
  if(id==0x63697553u){auto& s=sides_[owner];s.enabled=true;s.suicide=true;s.center=center;attack(f,owner,true);return;} // Suic
  bool expansion=false;unsigned pc=entry(id,expansion);if(!pc)throw std::runtime_error("Missing original campaign AI script");auto& thread=launch(pc,owner,expansion,center,f.st.current_frame,location?*location:rect{{0,0},{int(f.st.game->map_width),int(f.st.game->map_height)}});interpret(f,thread);
 }
 void step(state_functions& f){for(auto& t:threads_)if(t.active && f.st.current_frame>=t.wake)interpret(f,t);update_expansions(f);update_guards(f);defend(f);wander(f);if(lively)for(unsigned p=1;p<8;++p)conceal(f,p);for(unsigned p=0;p<8;++p){nuclear(f,p);economy(f,p);}}
 template<class Archive> void transfer_snapshot(Archive& archive) {
  archive.fields(committed_,defended_,valued_,defending_owners_,roaming_,roaming_owner_,
                 site_count_,sites_ready_,use_location_alliances,use_valued_regions);
  if(archive.version()>=6)archive.fields(dug_);
  if(site_count_>=sites_.size())throw std::runtime_error("Invalid campaign resource sites");
  for(auto& site:sites_)archive.value(site.center);
  for(auto& town:towns_)archive.fields(town.active,town.owner,town.center);
  for(auto& expansion:expansions_){
   archive.fields(expansion.active,expansion.brood,expansion.owner,expansion.site,expansion.pc,
                  expansion.search,expansion.position,expansion.located,expansion.worker,expansion.depot);
   if(expansion.owner>=8 || expansion.site>site_count_)throw std::runtime_error("Invalid campaign expansion");
  }
  for(auto& thread:threads_){
   archive.fields(thread.pc,thread.wake,thread.owner,thread.brood,thread.active,thread.center,
                  thread.calls,thread.depth,thread.killable,thread.kill_pending,thread.area);
   if(thread.owner>=8 || thread.depth>thread.calls.size())throw std::runtime_error("Invalid campaign AI thread");
  }
  for(auto& side:sides_)
   archive.fields(side.enabled,side.suicide,side.target_expansion,side.center,side.search,
                  side.build_frame,side.builder,side.nuclear,side.nuke_minutes,side.nuke_due,
                  side.spotter,side.missile,side.desired,side.defense,side.attack,side.maximum,
                  side.upgrades,side.tech);
  for(auto& guard:guards_){
   archive.fields(guard.active,guard.owner,guard.type,guard.deaths,guard.unit,guard.position);
   if(guard.owner>=8 || guard.type>=228)throw std::runtime_error("Invalid campaign guard");
  }
 }
 template<class Add>void digest(Add add,bool include_valued_regions=true)const{for(const auto& t:towns_){add(t.active);add(t.owner);add(t.center.x);add(t.center.y);}add(sites_ready_);add(site_count_);for(unsigned i=1;i<=site_count_;++i){add(sites_[i].center.x);add(sites_[i].center.y);}for(const auto& e:expansions_){add(e.active);add(e.brood);add(e.owner);add(e.site);add(e.pc);add(e.search);add(e.position.x);add(e.position.y);add(e.located);add(e.worker.raw_value);add(e.depot.raw_value);}add(defending_owners_);for(auto region:defended_)add(region);if(include_valued_regions)for(auto region:valued_)add(region);for(const auto& g:guards_){add(g.active);add(g.owner);add(g.type);add(g.deaths);add(g.unit.raw_value);add(g.position.x);add(g.position.y);}for(auto id:committed_)add(id);if(lively)for(auto id:dug_)add(id);for(unsigned i=0;i<roaming_.size();++i){add(roaming_[i]);add(roaming_owner_[i]);}for(const auto& t:threads_){add(t.pc);add(t.wake);add(t.owner);add(t.brood);add(t.active);add(t.center.x);add(t.center.y);add(t.depth);for(auto pc:t.calls)add(pc);add(t.killable);add(t.kill_pending);add(t.area.from.x);add(t.area.from.y);add(t.area.to.x);add(t.area.to.y);}for(const auto& s:sides_){add(s.enabled);add(s.suicide);add(s.target_expansion);add(s.nuclear);add(s.nuke_minutes);add(s.nuke_due);add(s.spotter.raw_value);add(s.missile.raw_value);add(s.center.x);add(s.center.y);add(s.search);add(s.build_frame);add(s.builder.raw_value);for(auto n:s.maximum)add(n);for(auto n:s.desired)add(n);for(auto n:s.defense)add(n);for(auto n:s.attack)add(n);for(auto n:s.upgrades)add(n);for(auto n:s.tech)add(n);}}
};
}}
