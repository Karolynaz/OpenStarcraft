#include "tactics.h"
#include "actions.h"
#include "race_catalogue.h"
#include <algorithm>
#include <climits>
#include <cmath>
#include <map>
using namespace bwgame;
namespace port3ds {
using E=Engine;
using K=OptionKind;
using Squad=std::vector<unit_t*>;
namespace {
constexpr unsigned rgb(unsigned v,unsigned a=255){return ink::rgb(v,a);}
std::string structure_name(UnitTypes id){
 if(auto name=protoss::name(id))return name;
 if(auto name=zerg::name(id))return name;
 return terran::name(id);
}
const char* effect(TechTypes tech){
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
 return unsigned(tech)<sizeof effects/sizeof *effects?effects[unsigned(tech)]:nullptr;
}
}
struct Tactics::Impl {
 Engine& engine;
 std::unique_ptr<state_functions> funcs;
 Gameplay gameplay;
 bool watching=false;
 int active_type=-1;unsigned focused=0;
 std::string status;
 unsigned idle_index=0,base_index=0,event_index=0;
 std::uint64_t event_at=0,now=0;
 std::vector<Notice> notices;
 unsigned attack_seen=0;bool supply_warned=false;
 struct Record {unsigned id=0;int work=0,level=0,ore=0;};
 std::vector<Record> tracked;
 std::array<std::pair<unsigned,int>,E::unit_capacity> cooldowns{};
 Counts counts;std::vector<Mark> marks;unsigned marked=~0u;
 explicit Impl(Engine& e):engine(e){}

 state& st()const{return *const_cast<state*>(static_cast<const state*>(engine.native_state()));}
 state_functions& f()const{return *funcs;}
 bool live()const{return funcs && engine.ready();}
 unsigned uid(const unit_t* u)const{return f().get_unit_id_32(u).raw_value;}
 void say(std::string s){status=std::move(s);}
 Squad squad(bool filtered=true)const{
  static std::array<unsigned,E::unit_capacity> ids;
  const auto count=engine.selected_indices(ids.data(),ids.size());
  Squad list;
  for(std::size_t i=0;i<count;++i){
   auto* u=st().units_container.try_get(ids[i]);
   if(!u || u->owner)continue;
   if(filtered && ((focused && uid(u)!=focused) || (active_type>=0 && int(u->unit_type->id)!=active_type)))continue;
   list.push_back(u);
  }
  return list;
 }
 // The whole squad stays selected outside the query or order itself.
 template<class F> bool recipient(bool record,F fn,bool halt_march=false){
  unsigned id=focused;
  if(active_type>=0){
   auto group=squad();
   if(group.empty()){active_type=-1;return false;}
   id=uid(group.front());
  }
  if(!id)return fn();
  if(!engine.select_member(id,true,record,false,active_type>=0)){focused=0;return false;}
  const bool ok=fn();
  engine.select_member(0,true,record,ok && halt_march);
  return ok;
 }
 void choose(const Squad& units,bool add=false){
  if(!add)engine.clear_selection();
  for(auto* u:units)engine.desktop_edit(E::append_id,uid(u));
  active_type=-1;focused=0;
 }
 unit_t* unit_at(int x,int y,bool own)const{
  unit_t* best=nullptr;int distance=INT_MAX;
  for(auto* u:f().find_units({{x-6,y-6},{x+7,y+7}})){
   if(f().ut_turret(u) || f().unit_dead(u) || f().us_hidden(u) || (own && u->owner))continue;
   if(u->owner && engine.fog_enabled() && (!(u->sprite->visibility_flags&1) || f().unit_is_undetected(u,0)))continue;
   const auto box=f().unit_sprite_inner_bounding_box(u);
   if(x<box.from.x-6 || y<box.from.y-6 || x>box.to.x+6 || y>box.to.y+6)continue;
   const int d=f().xy_length(u->sprite->position-xy(x,y));
   if(d<distance){best=u;distance=d;}
  }
  return best;
 }
 bool all_buildings(const Squad& list)const{return std::all_of(list.begin(),list.end(),[&](unit_t* u){return f().ut_building(u);});}
 bool shared()const{
  if(!live() || watching || !gameplay[Gameplay::Production] || focused)return false;
  auto list=squad();
  return list.size()>1 && all_buildings(list);
 }
 Squad army(bool idle)const{
  Squad out;
  for(auto* u:ptr(st().player_units[0])){
   if(f().unit_dead(u) || f().us_hidden(u) || !f().u_completed(u) || f().ut_turret(u) || f().ut_worker(u) || f().ut_building(u))continue;
   switch(u->unit_type->id){
   case UnitTypes::Zerg_Larva:case UnitTypes::Zerg_Egg:case UnitTypes::Zerg_Cocoon:case UnitTypes::Zerg_Lurker_Egg:
   case UnitTypes::Zerg_Overlord:case UnitTypes::Protoss_Interceptor:case UnitTypes::Protoss_Scarab:
   case UnitTypes::Terran_Vulture_Spider_Mine:case UnitTypes::Terran_Nuclear_Missile:continue;
   default:break;
   }
   if(!f().ut_can_move(u) && !f().unit_is_sieged_tank(u))continue;
   const auto o=u->order_type->id;
   if(!idle || (u->order_queue.empty() && (o==Orders::Guard || o==Orders::PlayerGuard || o==Orders::MedicIdle || o==Orders::Nothing || o==Orders::PickupIdle)))
    out.push_back(u);
  }
  return out;
 }
 Squad idle_workers()const{
  Squad out;
  for(auto* u:ptr(st().player_units[0]))if(f().ut_worker(u) && f().u_completed(u) && !f().us_hidden(u) && !f().unit_dead(u) && u->order_queue.empty() &&
   (u->order_type->id==Orders::PlayerGuard || u->order_type->id==Orders::Guard || u->order_type->id==Orders::Nothing))out.push_back(u);
  return out;
 }
 bool busy(unit_t* u)const{return !u->build_queue.empty() || f().unit_is_researching(u) || f().unit_is_upgrading(u) || f().unit_is_building_addon(u);}
 bool producer(unit_t* u)const{return f().unit_is_factory(u) && f().u_grounded_building(u) && !f().unit_is_hatchery(u) && !f().unit_is_disabled(u);}
 Squad idle_producers()const{
  Squad out;
  for(auto* u:ptr(st().player_units[0]))if(!f().unit_dead(u) && f().u_completed(u) && f().ut_building(u) && producer(u) && !busy(u))out.push_back(u);
  return out;
 }
 Squad bases()const{
  Squad out;
  for(auto* u:ptr(st().player_units[0]))if(f().ut_resource_depot(u) && !f().unit_dead(u) && !f().us_hidden(u))out.push_back(u);
  return out;
 }
 const order_type_t* spell(unsigned code)const{
  if(K(code>>16)!=K::order || (code&65535)>=unsigned(Orders::None))return nullptr;
  auto* order=f().get_order_type(Orders(code&65535));
  return order->tech_type!=TechTypes::None?order:nullptr;
 }
 // The caster that would be used: ready, close and with enough energy.
 unit_t* caster(const Squad& list,const tech_type_t* t,xy pos)const{
  unit_t* best=nullptr;int cost=INT_MAX;
  for(auto* u:list){
   if(!f().unit_can_use_tech(u,t) || u->energy.integer_part()<int(t->energy_cost) || f().unit_is_disabled(u))continue;
   const int score=f().xy_length(u->position-pos)+(u->spell_cooldown?100000:0)+(u->order_type->tech_type!=TechTypes::None?50000:0);
   if(score<cost){best=u;cost=score;}
  }
  return best;
 }
 bool offers(unit_t* u,unsigned code){
  if(!engine.select_member(uid(u),true,false))return false;
  MenuOption rows[48];bool found=false;
  for(auto page:{OptionPage::primary,OptionPage::secondary}){
   const auto n=engine.options(page,rows,48);
   found=found || std::any_of(rows,rows+n,[&](const MenuOption& o){return o.code==code && o.enabled;});
  }
  engine.select_member(0,true,false);
  return found;
 }
 bool single(unit_t* u,unsigned code,int x,int y){
  if(!engine.select_member(uid(u),true,true))return false;
  const bool ok=engine.perform(code,x,y);
  engine.select_member(0,true,true);
  return ok;
 }
 bool perform(unsigned code,int x,int y,bool queue,bool march){
  const auto kind=K(code>>16);
  auto list=squad();
  const bool buildings=shared();
  if(kind==K::larvae && (buildings || focused || active_type>=0)){
   Squad larvae;
   for(auto* v:ptr(st().player_units[0]))if(f().unit_is(v,UnitTypes::Zerg_Larva) && !f().unit_dead(v) && !f().us_hidden(v) && v->build_queue.empty() &&
    std::find(list.begin(),list.end(),v->connected_unit)!=list.end())larvae.push_back(v);
   if(larvae.empty())say("No larvae available");else choose(larvae);
   return true;
  }
  if(kind==K::build && gameplay[Gameplay::Construction] && list.size()>1){
   auto load=[&](unit_t* u){
    const auto o=u->order_type->id;
    return engine.tasks(uid(u))+unsigned(o==Orders::PlaceBuilding || o==Orders::ConstructingBuilding || o==Orders::PlaceProtossBuilding || o==Orders::DroneStartBuild || o==Orders::DroneLand);
   };
   std::stable_sort(list.begin(),list.end(),[&](unit_t* a,unit_t* b){
    const auto la=load(a),lb=load(b);
    return la!=lb?la<lb:f().xy_length(a->position-xy(x,y))<f().xy_length(b->position-xy(x,y));
   });
   for(auto* u:list){
    if(!f().ut_worker(u) || !f().unit_can_build(u,f().get_unit_type(UnitTypes(code&65535)),nullptr,true))continue;
    const auto tasks=load(u);
    if(tasks && f().unit_is(u,UnitTypes::Zerg_Drone))continue;
    if(single(u,code|(queue || tasks?E::queued_option:0u),x,y))return true;
   }
   return false;
  }
  if(kind==K::rally)return rally(x,y,queue,false);
  if(kind==K::train || buildings){
   bool ok=false;
   for(int count=kind==K::train && queue && gameplay[Gameplay::Batch]?5:1;count--;){
    std::stable_sort(list.begin(),list.end(),[](unit_t* a,unit_t* b){return a->build_queue.size()<b->build_queue.size();});
    bool placed=false;
    for(auto* u:list)if(offers(u,code) && single(u,code,x,y)){placed=ok=true;break;}
    if(!placed)break;
   }
   return ok;
  }
  if(gameplay[Gameplay::SmartCast] && list.size()>1)if(auto* order=spell(code)){
   auto* u=caster(list,f().get_tech_type(order->tech_type),{x,y});
   return u && single(u,code|(queue?E::queued_option:0u),x,y);
  }
  return recipient(true,[&]{return engine.perform(code|(queue?E::queued_option:0u),x,y);},march && !queue);
 }
 bool rally(int x,int y,bool queue,bool workers){
  bool ok=false;
  for(auto* u:squad())if(f().unit_is_factory(u))
   ok=engine.control(workers?E::worker_path:E::rally_path,uid(u),queue && gameplay[Gameplay::Routes]?~x:x,y)||ok;
  if(!ok)say("No available rally route");
  return ok;
 }
 Squad repeaters(unsigned code)const{
  const auto k=K(code>>16);const unsigned type=code&65535;
  Squad out;
  if(k!=K::train && k!=K::morph && k!=K::larvae)return out;
  for(auto* u:squad()){
   if(k==K::larvae){if(!f().unit_is_hatchery(u))continue;}
   else if(k==K::morph){if(!f().unit_is(u,UnitTypes::Zerg_Larva) || !u->connected_unit)continue;u=u->connected_unit;}
   else{
    bool matches=false;
    catalogue::units([&](const auto& r){if(unsigned(r.type)==type && r.parent==u->unit_type->id)matches=true;});
    if(!matches)continue;
   }
   if(std::find(out.begin(),out.end(),u)==out.end())out.push_back(u);
  }
  return out;
 }
 bool automatic_spell(unsigned code)const{
  if(K(code>>16)!=K::order)return false;
  switch(Orders(code&65535)){
  case Orders::Repair:return gameplay[Gameplay::Repair];
  case Orders::CastDefensiveMatrix:case Orders::CastRestoration:case Orders::CastFeedback:
  case Orders::CastLockdown:case Orders::CastOpticalFlare:case Orders::CastParasite:return gameplay[Gameplay::Cast];
  default:return false;
  }
 }

 // ---- Overlays ------------------------------------------------------------
 void notify(std::string title,xy pos,bool quiet=false){
  notices.insert(notices.begin(),Notice{std::move(title),pos.x,pos.y,now+5200000,quiet});
  if(notices.size()>8)notices.pop_back();
  event_index=0;
 }
 void events(){
  const auto alert=engine.latest_alert();
  if(alert.frame && alert.frame!=attack_seen){attack_seen=alert.frame;notify("Under attack",{alert.x,alert.y},true);}
  if(engine.frame()%6)return;
  if(tracked.empty())tracked.resize(E::unit_capacity);
  unit_t* base=nullptr;
  for(auto* u:ptr(st().player_units[0])){
   if(!f().ut_building(u) || f().unit_dead(u) || u->index>=tracked.size())continue;
   if(f().ut_resource_depot(u))base=u;
   auto& old=tracked[u->index];
   int work=0,level=0;
   if(!f().u_completed(u))work=-1;
   else if(f().unit_is_researching(u))work=1+int(u->building.researching_type->id);
   else if(f().unit_is_upgrading(u)){const auto id=u->building.upgrading_type->id;work=100+int(id);level=f().player_upgrade_level(0,id);}
   if(old.id==uid(u) && old.work!=work){
    if(old.work==-1)notify(structure_name(u->unit_type->id)+" complete",u->position);
    else if(old.work>0 && old.work<100 && engine.researched(unsigned(old.work-1)))notify("Research complete",u->position);
    else if(old.work>=100 && int(f().player_upgrade_level(0,UpgradeTypes(old.work-100)))>old.level)notify("Upgrade complete",u->position);
   }
   old={uid(u),work,level,0};
  }
  if(!base)return;
  const auto snap=engine.snapshot(false,false);
  const int free=snap.supply_max-snap.supply;
  if(free>3)supply_warned=false;
  if(!supply_warned && snap.supply_max>0 && free<=2 && snap.supply_max<200){notify("Supply low",base->position);supply_warned=true;}
  if(engine.frame()%48)return;
  for(auto* u:ptr(st().visible_units)){
   if(!f().unit_is_mineral_field(u) || u->index>=tracked.size() || !(u->sprite->visibility_flags&1))continue;
   auto& old=tracked[u->index];const int ore=u->building.resource.resource_count;
   if(old.id==uid(u) && old.ore>200 && ore<=200)
    for(auto* depot:ptr(st().player_units[0]))if(f().ut_resource_depot(depot) && f().xy_length(depot->position-u->position)<384){notify("Mineral patch running low",u->position);break;}
   old={uid(u),0,0,ore};
  }
 }
 void economy(){
  counts={};
  fp1 workers=fp1::zero(),fighters=fp1::zero();
  for(auto* u:ptr(st().player_units[0])){
   if(f().unit_dead(u) || !f().u_completed(u) || f().ut_turret(u))continue;
   if(!f().ut_building(u)){
    if(!f().u_hallucination(u))(f().ut_worker(u)?workers:fighters)+=u->unit_type->supply_required;
    continue;
   }
   const bool working=busy(u);
   counts.busy_production+=working;
   if(producer(u)){++counts.producers;counts.idle_production+=!working;}
  }
  counts.workers=workers.raw_value;counts.army=fighters.raw_value;
  counts.idle_workers=unsigned(idle_workers().size());counts.idle_army=unsigned(army(true).size());
 }
 void worker_labels(){
  struct Site {unit_t* base;int workers,fields;bool gas;};
  std::vector<Site> sites;Squad workers;
  for(auto* u:ptr(st().player_units[0])){
   if(!f().u_completed(u) || f().unit_dead(u))continue;
   if(f().ut_worker(u))workers.push_back(u);
   else if(f().u_grounded_building(u) && (f().ut_resource_depot(u) || f().unit_is_refinery(u)))sites.push_back({u,0,0,f().unit_is_refinery(u)});
  }
  if(sites.empty())return;
  auto nearest=[&](unit_t* resource,bool gas){
   Site* best=nullptr;int dist=gas?160:384;
   for(auto& s:sites)if(s.gas==gas){const int d=f().xy_length(resource->position-s.base->position);if(d<dist){dist=d;best=&s;}}
   return best;
  };
  for(auto* u:ptr(st().visible_units))if(f().unit_is_mineral_field(u) && !f().unit_dead(u) && u->building.resource.resource_count && (u->sprite->visibility_flags&1))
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
   if(auto* site=nearest(r && f().ut_resource(r)?r:w,gas))++site->workers;
  }
  for(auto& s:sites){
   if(!s.gas && !s.fields && !s.workers)continue;
   const int goal=s.gas?3:s.fields*2; // A guideline, not a hard cap.
   marks.push_back({Mark::label,s.base->position.x,s.base->position.y-s.base->unit_type->placement_size.y/2-16,0,0,
    s.workers>goal?rgb(0xf0d050):s.workers==goal?rgb(0x40f040):rgb(0xc1c6f6),
    (s.gas?"Gas ":"Workers ")+std::to_string(s.workers)+(goal?"/"+std::to_string(goal):"")});
  }
 }
 void progress(){
  const auto own=squad(false);
  for(auto* u:ptr(st().player_units[0])){
   if(!f().ut_building(u) || f().unit_dead(u) || f().us_hidden(u))continue;
   int total=0,left=0;
   if(f().unit_is_researching(u)){total=u->building.researching_type->research_time;left=u->building.upgrade_research_time;}
   else if(f().unit_is_upgrading(u)){total=f().upgrade_time_cost(0,u->building.upgrading_type);left=u->building.upgrade_research_time;}
   else{
    auto* w=f().u_completed(u)?u->current_build_unit:u;
    // A building site shows its progress only while it is selected.
    if(w==u && std::find(own.begin(),own.end(),u)==own.end())continue;
    if(!w || f().unit_dead(w))continue;
    total=w->unit_type->build_time;left=w->remaining_build_time;
   }
   if(total<=0 || left<=0)continue;
   marks.push_back({Mark::bar,u->position.x-24,u->position.y-u->unit_type->placement_size.y/2-7,48,std::max(1,46*(total-left)/total),rgb(0x64bfff),""});
  }
 }
 void ranges(){
  for(auto* u:squad()){
   if(!f().ut_building(u) || !f().u_completed(u))continue;
   int range=0;
   for(auto* w:{f().unit_or_subunit_ground_weapon(u),f().unit_or_subunit_air_weapon(u)})if(w)range=std::max(range,int(f().weapon_max_range(u,w)));
   if(f().unit_is(u,UnitTypes::Terran_Bunker))for(auto* v:f().loaded_units(u))
    if(auto* w=f().unit_ground_weapon(v))range=std::max(range,int(f().weapon_max_range(v,w))+32);
   if(range>=32)marks.push_back({Mark::ring,u->sprite->position.x,u->sprite->position.y,range,0,rgb(0x94e4ff,183),""});
  }
 }
 void missing_research(std::vector<std::string>& lines,TechTypes tech)const{
  catalogue::techs([&](const auto& e){if(e.type==tech)lines.push_back(std::string("Research ")+e.name+" at "+structure_name(e.parent));});
 }
 void explain(const MenuOption& option,std::vector<std::string>& lines)const;
};
Tactics::Tactics(Engine& e):impl_(new Impl(e)){}
Tactics::~Tactics(){}
void Tactics::attach(bool watching){
 auto& m=*impl_;const auto keep=m.gameplay;
 impl_.reset(new Impl(m.engine));auto& n=*impl_;
 n.gameplay=keep;n.watching=watching;
 if(n.engine.ready())n.funcs.reset(new state_functions(n.st()));
 apply(keep);
}
void Tactics::apply(const Gameplay& next){
 auto& m=*impl_;m.gameplay=next;m.marked=~0u;
 if(!m.live() || m.watching)return;
 m.engine.desktop_edit(E::movement_mode,next.movement?next.movement+1:0);
 m.engine.control(E::automation,next.automation());
 limit_buildings();
 if(!next[Gameplay::Subgroups])m.active_type=-1;
}
const Gameplay& Tactics::gameplay()const{return impl_->gameplay;}
bool Tactics::message(std::string& out){if(impl_->status.empty())return false;out.swap(impl_->status);impl_->status.clear();return true;}
bool Tactics::advise(unsigned code){
 auto& m=*impl_;auto s=E::Shortage::none;
 m.recipient(false,[&]{s=m.engine.advise(code);return true;});
 if(s==E::Shortage::none)return false;
 static const char* text[3][3]={
  {"Not enough minerals...mine more minerals.","Not enough Vespene Gas...harvest more gas.","Too many underlings...create more Overlords."},
  {"Not enough minerals.","Insufficient Vespene Gas.","Additional Supply Depots required."},
  {"You have not enough minerals.","You require more Vespene Gas.","You must construct additional Pylons."}};
 m.say(text[std::min(2u,m.engine.snapshot(false,false).human_race)][int(s)-1]);
 return true;
}
void Tactics::reset_focus(){impl_->active_type=-1;impl_->focused=0;}
int Tactics::active_type()const{return impl_->active_type;}
unsigned Tactics::focused()const{return impl_->focused;}
bool Tactics::mixed_types()const{
 auto& m=*impl_;if(!m.live() || !m.gameplay[Gameplay::Subgroups])return false;
 auto all=m.squad(false);
 return std::any_of(all.begin(),all.end(),[&](unit_t* u){return u->unit_type!=all.front()->unit_type;});
}
bool Tactics::cycle_type(bool reverse){
 auto& m=*impl_;
 if(!mixed_types())return false;
 std::vector<int> types{-1};
 for(auto* u:m.squad(false)){const int t=int(u->unit_type->id);if(std::find(types.begin(),types.end(),t)==types.end())types.push_back(t);}
 const auto i=std::find(types.begin(),types.end(),m.active_type)-types.begin();
 m.active_type=types[(i+(reverse?types.size()-1:1))%types.size()];m.focused=0;
 m.say(m.active_type<0?"Entire group":structure_name(UnitTypes(m.active_type)));
 return true;
}
void Tactics::toggle_member(unsigned id){impl_->active_type=-1;impl_->focused=impl_->focused==id?0:id;}
void Tactics::limit_buildings(){
 auto& m=*impl_;if(!m.live() || m.gameplay[Gameplay::Production])return;
 auto list=m.squad(false);
 if(list.size()>1 && m.f().ut_building(list.front()))m.choose({list.front()});
}
bool Tactics::builder_at_work(int x,int y)const{
 const auto& m=*impl_;if(!m.live() || m.watching)return false;
 const auto* site=m.unit_at(x,y,true);
 if(!site || !m.f().ut_building(site) || m.f().u_completed(site))return false;
 for(auto* u:ptr(m.st().player_units[0]))if(m.f().unit_is(u,UnitTypes::Terran_SCV) && !m.f().unit_dead(u) &&
  u->order_type->id==Orders::ConstructingBuilding && (u->current_build_unit==site || u->order_target.unit==site))return true;
 return false;
}
bool Tactics::pick_building(int x,int y,bool similar,bool add){
 auto& m=*impl_;if(!m.live() || m.watching || !m.gameplay[Gameplay::Production])return false;
 auto* u=m.unit_at(x,y,true);
 if(!u || !m.f().ut_building(u))return false;
 auto list=m.squad(false);
 if(add && !list.empty() && m.f().ut_building(list.front())){
  const bool exists=std::find(list.begin(),list.end(),u)!=list.end();
  m.engine.desktop_edit(exists?E::remove_id:E::append_id,m.uid(u));reset_focus();return true;
 }
 if(!similar)return false;
 Squad out{u};
 for(auto* v:ptr(m.st().player_units[0])){
  const auto d=v->sprite->position-u->sprite->position;
  if(v!=u && !m.f().unit_dead(v) && !m.f().us_hidden(v) && v->unit_type==u->unit_type && std::abs(d.x)<400 && std::abs(d.y)<240)out.push_back(v);
 }
 m.choose(out);return true;
}
bool Tactics::pick_area(int x,int y,int w,int h,bool add){
 auto& m=*impl_;if(!m.live() || m.watching || !m.gameplay[Gameplay::Production])return false;
 Squad out;
 for(auto* u:ptr(m.st().player_units[0])){
  if(m.f().unit_dead(u) || m.f().us_hidden(u) || m.f().ut_turret(u))continue;
  const auto p=u->sprite->position;
  if(p.x<x || p.y<y || p.x>x+w || p.y>y+h)continue;
  if(!m.f().ut_building(u))return false;
  out.push_back(u);
 }
 if(out.empty())return false;
 auto old=m.squad(false);
 m.choose(out,add && !old.empty() && m.f().ut_building(old.front()));return true;
}
bool Tactics::whole_army(bool idle){
 auto& m=*impl_;if(!m.live() || m.watching)return false;
 auto list=m.army(idle);
 if(list.empty()){m.say(idle?"No idle army":"No army available");return false;}
 m.choose(list);m.say("Army: "+std::to_string(list.size()));return true;
}
bool Tactics::next_idle_worker(int& x,int& y){
 auto& m=*impl_;if(!m.live() || m.watching)return false;
 auto list=m.idle_workers();
 if(list.empty()){m.say("No idle workers");return false;}
 auto* u=list[m.idle_index++%list.size()];
 m.choose({u});x=u->sprite->position.x;y=u->sprite->position.y;m.say("Idle workers: "+std::to_string(list.size()));return true;
}
bool Tactics::all_idle_workers(){
 auto& m=*impl_;if(!m.live() || m.watching)return false;
 auto list=m.idle_workers();if(list.empty())return false;
 m.choose(list);m.say("Idle workers: "+std::to_string(list.size()));return true;
}
bool Tactics::idle_production(int& x,int& y){
 auto& m=*impl_;if(!m.live() || m.watching)return false;
 auto list=m.idle_producers();
 if(list.empty()){m.say("No idle production buildings");return false;}
 const auto p=list.front()->position;x=p.x;y=p.y;
 m.choose(m.gameplay[Gameplay::Production]?list:Squad{list.front()});return true;
}
bool Tactics::next_base(int& x,int& y){
 auto& m=*impl_;if(!m.live())return false;
 auto list=m.bases();if(list.empty()){m.say("No bases available");return false;}
 const auto p=list[m.base_index++%list.size()]->position;x=p.x;y=p.y;return true;
}
bool Tactics::next_event(int& x,int& y){
 auto& m=*impl_;if(m.notices.empty())return false;
 if(m.now-m.event_at>1600000)m.event_index=0;
 const auto& n=m.notices[m.event_index++%m.notices.size()];m.event_at=m.now;x=n.x;y=n.y;if(!n.quiet)m.say(n.title);return true;
}
bool Tactics::shared_production()const{return impl_->shared();}
unsigned Tactics::production(MenuOption* out,unsigned capacity){
 auto& m=*impl_;if(!m.shared())return 0;
 unsigned count=0;auto list=m.squad();
 for(auto* u:list){
  // Mixed buildings show the first type until another one is chosen.
  if(u->unit_type!=list.front()->unit_type && !(m.f().unit_is_hatchery(u) && m.f().unit_is_hatchery(list.front())))continue;
  if(!m.engine.select_member(m.uid(u),true,false))continue;
  for(auto page:{OptionPage::primary,OptionPage::secondary}){
   MenuOption rows[48];const unsigned n=m.engine.options(page,rows,48);
   for(unsigned j=0;j<n;++j){
    const auto k=K(rows[j].code>>16);
    if(k==K::cancel || k==K::land || k==K::liftoff)continue;
    auto* it=std::find_if(out,out+count,[&](const MenuOption& o){return o.code==rows[j].code;});
    if(it!=out+count)it->enabled|=rows[j].enabled;else if(count<capacity)out[count++]=rows[j];
   }
  }
  m.engine.select_member(0,true,false);
 }
 return count;
}
bool Tactics::perform(unsigned code,int x,int y,bool queue,bool march){return impl_->live() && impl_->perform(code,x,y,queue,march);}
bool Tactics::worker_rally(int x,int y,bool queue){return impl_->live() && impl_->rally(x,y,queue,true);}
bool Tactics::has_worker_rally()const{
 auto& m=*impl_;if(!m.live() || !m.gameplay[Gameplay::Split])return false;
 auto list=m.squad();return !list.empty() && m.f().unit_is_hatchery(list.front());
}
bool Tactics::context(int x,int y,bool queue){
 auto& m=*impl_;if(!m.live())return false;
 auto list=m.squad();
 if(!list.empty() && m.f().unit_is_factory(list.front()) && m.f().u_grounded_building(list.front()))return m.rally(x,y,queue,false);
 return m.recipient(true,[&]{return m.engine.command(Command::context_engage,x,y,queue);},!queue);
}
bool Tactics::keeps_placing(unsigned code)const{
 auto& m=*impl_;if(!m.live() || K(code>>16)!=K::build)return false;
 auto list=m.squad();if(list.empty())return false;
 auto* u=list.front();
 return m.f().unit_is(u,UnitTypes::Terran_SCV) || m.f().unit_is(u,UnitTypes::Protoss_Probe) ||
  (m.f().unit_is(u,UnitTypes::Zerg_Drone) && list.size()>1 && m.gameplay[Gameplay::Construction]);
}
bool Tactics::can_automate(unsigned code)const{
 auto& m=*impl_;if(!m.live() || m.watching)return false;
 return m.automatic_spell(code) || (m.gameplay[Gameplay::Train] && !m.repeaters(code).empty());
}
bool Tactics::toggle_automatic(unsigned code){
 auto& m=*impl_;if(!can_automate(code))return false;
 const unsigned id=code&65535;
 if(!m.automatic_spell(code)){
  auto list=m.repeaters(code);
  auto* p=m.engine.policy(m.uid(list.front()));
  const unsigned value=K(code>>16)==K::larvae || (p && p->repeat==id+1)?0:id+1;
  for(auto* u:list)m.engine.control(E::repeat_train,m.uid(u),int(value));
  m.say(value?"Repeat training on":"Repeat training off");return true;
 }
 auto* o=m.f().get_order_type(Orders(id));
 bool enabled=false,changed=false;
 for(auto* u:m.squad()){
  if(o->id==Orders::Repair?!m.f().unit_is(u,UnitTypes::Terran_SCV):
     (o->tech_type==TechTypes::None || !m.f().unit_can_use_tech(u,m.f().get_tech_type(o->tech_type))))continue;
  auto* p=m.engine.policy(m.uid(u));
  if(!changed)enabled=!p || p->spell!=id;
  changed=m.engine.control(E::toggle_spell,m.uid(u),enabled?int(id):0)||changed;
 }
 m.say(!changed?"Ability unavailable":enabled?"Automatic use on":"Automatic use off");return true;
}
Tactics::Cue Tactics::cue(unsigned code)const{
 auto& m=*impl_;Cue out;if(!m.live() || m.watching)return out;
 const unsigned id=code&65535;const auto k=K(code>>16);
 if(m.gameplay[Gameplay::Train])for(auto* u:m.repeaters(code))if(auto* p=m.engine.policy(m.uid(u)))
  if(p->repeat && (k==K::larvae || p->repeat==id+1)){out.automatic=true;break;}
 const auto* order=m.gameplay[Gameplay::Cooldowns]?m.spell(code):nullptr;
 const bool automatic=m.automatic_spell(code);
 if(!order && !automatic)return out;
 const auto list=m.squad();
 if(automatic)for(auto* u:list)if(auto* p=m.engine.policy(m.uid(u)))if(p->spell==id){out.automatic=true;break;}
 if(!order)return out;
 auto* t=m.f().get_tech_type(order->tech_type);
 int remaining=INT_MAX,peak=0;
 for(auto* u:list)if(m.f().unit_can_use_tech(u,t) && u->index<m.cooldowns.size()){
  auto& timer=m.cooldowns[u->index];const int current=u->spell_cooldown;
  if(timer.first!=m.uid(u) || !current)timer={m.uid(u),0};
  timer.second=std::max(timer.second,current);
  if(current<remaining && (u->energy.integer_part()>=int(t->energy_cost) || list.size()==1)){remaining=current;peak=timer.second;}
 }
 if(remaining!=INT_MAX && peak){out.cooldown=remaining*42;out.peak=peak*42;}
 return out;
}
unsigned Tactics::passengers(Passenger* out,unsigned capacity)const{
 auto& m=*impl_;if(!m.live())return 0;
 auto list=m.squad();if(list.size()!=1 || !m.f().unit_provides_space(list.front()))return 0;
 unsigned n=0;
 for(auto* u:m.f().loaded_units(list.front()))if(n<capacity){
  auto* p=m.engine.policy(m.uid(u));out[n++]={unsigned(u->unit_type->id),p && p->unload_until};
 }
 return n;
}
bool Tactics::drop_passenger(unsigned slot){
 auto& m=*impl_;if(!m.live() || m.watching || !m.gameplay[Gameplay::Transport])return false;
 auto list=m.squad();if(list.size()!=1 || !m.f().unit_provides_space(list.front()))return false;
 unsigned n=0;
 for(auto* u:m.f().loaded_units(list.front()))if(n++==slot){if(!m.engine.control(E::drop_one,m.uid(u)))m.say("Cannot unload here");return true;}
 return false;
}
std::string Tactics::member_line(const UnitView& u)const{
 std::string s=(u.member_name?u.member_name:"Unit")+std::string("   HP ")+std::to_string(u.hp)+"/"+std::to_string(u.max_hp);
 if(u.max_shields)s+="   Shields "+std::to_string(u.shields)+"/"+std::to_string(u.max_shields);
 if(u.fighters)s+="   Loaded "+std::to_string(u.fighters);
 return s;
}
void Tactics::Impl::explain(const MenuOption& option,std::vector<std::string>& lines)const{
 const auto kind=K(option.code>>16);const auto id=option.code&65535;
 auto list=squad(false);if(list.empty())return;
 const unit_t* u=list.front();
 state_functions::production_requirements missing;
 bool allowed=true;
 switch(kind){
 case K::build:case K::addon:case K::train:case K::morph:{
  const auto* type=f().get_unit_type(UnitTypes(id));
  if(kind==K::morph && list.size()>1)catalogue::units([&](const auto& product){
   if(product.type!=type->id)return;
   for(auto* c:list)if(c->unit_type->id==product.parent){u=c;break;}
  });
  allowed=f().unit_can_build(u,type,&missing);
  if(!st().game->unit_type_allowed[0][type->id])lines.push_back("Unavailable in this scenario");
  else if(u->build_queue.size()>=5)lines.push_back("Production queue full");
  else if(kind==K::addon && f().unit_addon(u))lines.push_back("Add-on already attached");
  else if(type->id==UnitTypes::Protoss_Interceptor && f().unit_is_carrier(u) && f().unit_interceptor_count(u)+f().unit_queued_fighter_units(u)>=f().unit_max_interceptor_count(u))lines.push_back("Interceptor capacity reached");
  else if(type->id==UnitTypes::Protoss_Scarab && f().unit_is_reaver(u) && f().unit_scarab_count(u)+f().unit_queued_fighter_units(u)>=f().unit_max_scarab_count(u))lines.push_back("Scarab capacity reached");
  break;
 }
 case K::research:{
  auto* tech=f().get_tech_type(TechTypes(id));
  if(f().player_has_researched(0,tech->id)){lines.push_back("Already researched");return;}
  if(f().player_is_researching(0,tech->id)){lines.push_back("Research in progress");return;}
  if(!f().player_tech_available(0,tech->id)){lines.push_back("Unavailable in this scenario");return;}
  allowed=f().check_research(u,tech,&missing);break;
 }
 case K::upgrade:{
  auto* upgrade=f().get_upgrade_type(UpgradeTypes(id));
  if(f().player_is_upgrading(0,upgrade->id)){lines.push_back("Upgrade in progress");return;}
  const auto max=f().player_max_upgrade_level(0,upgrade->id);
  if(f().player_upgrade_level(0,upgrade->id)>=max){lines.push_back(max?"Maximum level reached":"Unavailable in this scenario");return;}
  allowed=f().check_upgrade(u,upgrade,&missing);break;
 }
 default:{
  TechTypes tech=TechTypes::None;
  switch(kind){
  case K::stim:tech=TechTypes::Stim_Packs;break;
  case K::siege:tech=TechTypes::Tank_Siege_Mode;break;
  case K::burrow:tech=TechTypes::Burrowing;break;
  case K::cloak:tech=f().unit_is(u,UnitTypes::Terran_Ghost)?TechTypes::Personnel_Cloaking:TechTypes::Cloaking_Field;break;
  case K::order:tech=f().get_order_type(Orders(id))->tech_type;break;
  case K::unload:lines.push_back("No units to unload");return;
  default:return;
  }
  if(tech==TechTypes::None)return;
  if(!f().player_tech_available(0,tech))lines.push_back("Unavailable in this scenario");
  else if(!f().player_has_researched(0,tech))missing_research(lines,tech);
  else if(f().get_tech_type(tech)->energy_cost)lines.push_back("Not enough energy");
  return;
 }
 }
 if(!missing.buildings.empty() || missing.addon!=UnitTypes::None || missing.research!=TechTypes::None){
  std::string need="Requires: ";bool first=true;
  auto append=[&](const std::string& s){need+=(first?"":", ")+s;first=false;};
  for(auto b:missing.buildings)append(structure_name(b));
  if(missing.addon!=UnitTypes::None)append("attached "+structure_name(missing.addon));
  if(!first)lines.push_back(need);
  if(missing.research!=TechTypes::None)missing_research(lines,missing.research);
  return;
 }
 if(allowed)return;
 if(!f().u_completed(u))lines.push_back("Construction incomplete");
 else if(f().unit_is_disabled(u))lines.push_back(f().u_disabled(u) && f().ut_requires_psionic_matrix(u)?"Requires Pylon power":"Unit disabled");
 else if(f().ut_building(u) && !f().u_grounded_building(u))lines.push_back("Land the building first");
 else if(f().u_burrowed(u))lines.push_back("Unburrow first");
 else if(f().ut_building(u) && (f().unit_is_building_addon(u) || (kind!=K::train && (f().unit_is_researching(u) || f().unit_is_upgrading(u) || f().unit_is_constructing(u)))))
  lines.push_back("Building busy");
 else if(lines.size()==1)lines.push_back("Currently unavailable");
}
Tactics::Tip Tactics::describe(const MenuOption& option)const{
 auto& m=*impl_;Tip tip;if(!m.live() || !option.label[0])return tip;
 const auto& f=m.f();const auto kind=K(option.code>>16);const unsigned id=option.code&65535;
 std::string label=option.label;
 if(!label.compare(0,2,"x "))label.erase(0,2);
 while(!label.empty() && label.front()==' ')label.erase(0,1);
 bool priced=false;
 switch(kind){
 case K::build:case K::addon:case K::train:case K::morph:{
  auto* t=f.get_unit_type(UnitTypes(id));const auto supply=f.production_supply(t);
  tip.cost[0]=t->mineral_cost;tip.cost[1]=t->gas_cost;priced=true;
  if(!f.ut_building(t)){tip.cost[2]=supply.integer_part();tip.half_supply=supply.raw_value%2;tip.short_of[2]=!f.has_available_supply_for(0,t);}
  break;
 }
 case K::research:{auto* t=f.get_tech_type(TechTypes(id));tip.cost[0]=t->mineral_cost;tip.cost[1]=t->gas_cost;priced=true;break;}
 case K::upgrade:{auto* t=f.get_upgrade_type(UpgradeTypes(id));tip.cost[0]=f.upgrade_mineral_cost(0,t);tip.cost[1]=f.upgrade_gas_cost(0,t);priced=true;break;}
 default:break;
 }
 if(priced){
  tip.short_of[0]=m.st().current_minerals[0]<tip.cost[0];tip.short_of[1]=m.st().current_gas[0]<tip.cost[1];
  const auto space=label.rfind(' ');
  if(space!=std::string::npos && label.find('/',space)!=std::string::npos)label.resize(space);
 }
 tip.lines.push_back(label);
 const auto tech=kind==K::research?TechTypes(id):kind==K::order && id<unsigned(Orders::None)?f.get_order_type(Orders(id))->tech_type:
  kind==K::stim?TechTypes::Stim_Packs:kind==K::siege?TechTypes::Tank_Siege_Mode:kind==K::burrow?TechTypes::Burrowing:kind==K::cloak?TechTypes::Cloaking_Field:TechTypes::None;
 if(auto* text=effect(tech))tip.lines.push_back(text);
 if(kind==K::order && id==unsigned(Orders::NukePaint))tip.lines.push_back("Guide a nuclear missile onto the target area.");
 if(kind==K::order && id==unsigned(Orders::RechargeShieldsBattery))tip.lines.push_back("Spend battery energy to restore friendly shields.");
 if(kind==K::merge)tip.lines.push_back("Combine two compatible Templar into one unit.");
 if(!option.enabled)m.explain(option,tip.lines);
 tip.automatic=can_automate(option.code);
 return tip;
}
void Tactics::tick(std::uint64_t now){
 auto& m=*impl_;m.now=now;
 if(!m.live())return;
 while(!m.notices.empty() && m.notices.size()>3 && now>m.notices.back().until+60000000)m.notices.pop_back();
 if(m.focused || m.active_type>=0)if(m.squad().empty() || m.engine.selection_summary().count<2)reset_focus();
 const unsigned frame=m.engine.frame();
 if(frame==m.marked)return;
 if(!m.watching)m.events();
 if(frame/6==m.marked/6 && m.marked!=~0u)return; // Four refreshes a second are enough.
 m.marked=frame;
 m.marks.clear();
 if(!m.watching){
  m.economy();
  if(m.gameplay[Gameplay::Workers])m.worker_labels();
  if(m.gameplay[Gameplay::Range])m.ranges();
 }
 if(m.gameplay[Gameplay::Progress])m.progress();
}
const std::vector<Tactics::Notice>& Tactics::notices()const{return impl_->notices;}
const Tactics::Counts& Tactics::counts()const{return impl_->counts;}
const std::vector<Tactics::Mark>& Tactics::marks()const{return impl_->marks;}
void Tactics::aim(unsigned code,int x,int y,std::vector<Mark>& out)const{
 auto& m=*impl_;if(!m.live() || !m.gameplay[Gameplay::Aim])return;
 auto* o=m.spell(code);
 if(!o && code!=option_code(K::order,unsigned(Orders::AttackMove)))return;
 if(auto* t=m.unit_at(x,y,false))
  out.push_back({Mark::ring,t->sprite->position.x,t->sprite->position.y,std::max(12,t->unit_type->dimensions.to.x+5),0,t->owner?rgb(0xff6340):rgb(0x59ed81),""});
 if(!o)return;
 auto* tech=m.f().get_tech_type(o->tech_type);
 auto* weapon=o->weapon==WeaponTypes::None?nullptr:m.f().get_weapon_type(o->weapon);
 auto* u=m.caster(m.squad(),tech,{x,y});
 if(!u)return;
 const int range=weapon?int(m.f().weapon_max_range(u,weapon)):int(m.f().unit_sight_range(u,true));
 unsigned color=m.f().xy_length(xy(x,y)-u->position)<=range?rgb(0x65e7f8,191):rgb(0xffb843,191);
 if(o->id!=Orders::CastScannerSweep)out.push_back({Mark::ring,u->position.x,u->position.y,range,0,color,""});
 int radius=weapon?int(std::max(weapon->outer_splash_radius,weapon->inner_splash_radius)):0;
 switch(o->id){
 case Orders::CastScannerSweep:radius=320;color=rgb(0x65e7f8,191);break;
 case Orders::CastDarkSwarm:radius=96;break;
 case Orders::CastRecall:case Orders::CastDisruptionWeb:radius=64;break;
 default:break;
 }
 out.push_back({Mark::disc,x,y,radius?radius:9,0,color,""});
}
void Tactics::waypoints(std::vector<Mark>& out)const{
 auto& m=*impl_;if(!m.live() || m.watching)return;
 auto list=m.squad();if(list.empty())return;
 auto* u=list.front();const int w=map_width(),h=map_height();
 xy last=u->sprite->position;int seq=0;
 auto point=[&](xy p,unsigned color){
  if(p==xy{} || p.x<0 || p.y<0 || p.x>=w || p.y>=h)return;
  out.push_back({Mark::line,last.x,last.y,p.x,p.y,color,""});
  out.push_back({Mark::label,p.x,p.y,0,0,rgb(0xf0d050),std::to_string(++seq)});last=p;
 };
 if(m.f().ut_building(u)){
  if(!m.f().unit_is_factory(u))return;
  auto* p=m.engine.policy(m.uid(u));
  if(p && p->army.count)for(unsigned i=0;i<p->army.count;++i)point({p->army.points[i].x,p->army.points[i].y},rgb(0xffffff,170));
  else point(u->building.rally.unit?u->building.rally.unit->sprite->position:u->building.rally.pos,rgb(0xffffff,170));
  last=u->sprite->position;seq=0;
  if(p)for(unsigned i=0;i<p->workers.count;++i)point({p->workers.points[i].x,p->workers.points[i].y},rgb(0x66e8fc,190));
  return;
 }
 if(u->order_queue.empty())return;
 if(!u->order_target.unit)point(u->order_target.pos,rgb(0x80ff88,190));
 for(auto* o:ptr(u->order_queue))if(!o->target.unit)point(o->target.position,rgb(0x80ff88,190));
}
void Tactics::with(const std::function<void()>& fn){
 if(!impl_->live()){fn();return;}
 impl_->recipient(false,[&]{fn();return true;});
}
unsigned Tactics::queue_length(unsigned id)const{
 auto& m=*impl_;if(!m.live())return 0;
 auto* u=m.f().get_unit(unit_id_32(id));return u && !u->owner && m.f().ut_building(u)?unsigned(u->build_queue.size()):0;
}
unsigned Tactics::worker_type()const{
 auto& m=*impl_;if(!m.live())return 0;
 for(auto* u:m.squad())if(m.f().ut_worker(u))return unsigned(u->unit_type->id);
 return 0;
}
static bool place_image(state_functions& f,unsigned image,unsigned frame,int cx,int cy,SpriteView& out){
 const auto* grp=f.st.global->image_grp.at(image);
 if(!grp || frame>=grp->frames.size())return false;
 const auto& r=grp->frames[frame];
 out={cx-int(grp->width/2)+int(r.offset.x),cy-int(grp->height/2)+int(r.offset.y),image,frame,0,false,false,~std::uint64_t(0),255};
 return true;
}
bool Tactics::ghost(unsigned type,const PlacementView& p,SpriteView& out)const{
 auto& m=*impl_;if(!m.live() || type>=228 || !p.width)return false;
 auto* t=m.f().get_unit_type(UnitTypes(type));
 if(!t->flingy || !t->flingy->sprite || !t->flingy->sprite->image)return false;
 if(!place_image(m.f(),unsigned(t->flingy->sprite->image->id),0,p.x+p.width/2,p.y+p.height/2,out))return false;
 out.opacity=128;return true;
}
bool Tactics::marker(int x,int y,std::uint64_t age,SpriteView& out)const{
 auto& m=*impl_;return m.live() && place_image(m.f(),unsigned(ImageTypes::IMAGEID_Cursor_Marker),unsigned(age/84000),x,y,out);
}
void Tactics::power(unsigned placing,std::vector<Mark>& out)const{
 auto& m=*impl_;if(!m.live() || m.watching)return;
 unit_t* only=nullptr;
 if(placing<228){
  if(placing!=unsigned(UnitTypes::Protoss_Pylon) && !m.f().ut_requires_psionic_matrix(m.f().get_unit_type(UnitTypes(placing))))return;
 }else{
  auto list=m.squad();
  if(list.size()!=1 || !m.f().unit_is(list.front(),UnitTypes::Protoss_Pylon) || !m.f().u_completed(list.front()))return;
  only=list.front();
 }
 for(auto* u:ptr(m.st().psionic_matrix_units))if(!u->owner && (!only || u==only))
  out.push_back({Mark::field,u->sprite->position.x,u->sprite->position.y,256,160,rgb(0x346dff,46),""});
}
const char* Tactics::site(unsigned id,const PlacementView& p,std::vector<Mark>& out)const{
 auto& m=*impl_;if(!m.live() || id>=228 || !p.width)return nullptr;
 auto& f=m.f();auto* type=f.get_unit_type(UnitTypes(id));
 out.push_back({Mark::area,p.x,p.y,p.width,p.height,p.valid?rgb(0x20dc38,93):rgb(0xef3030,93),""});
 if(!f.ut_building(type))return nullptr;
 const char* reason=nullptr;
 if(!p.valid)reason=f.unit_is_refinery(type)?"Select an available geyser":
  f.ut_requires_psionic_matrix(type) && !f.is_in_psionic_matrix(0,xy(p.x+p.width/2,p.y+p.height/2))?"Requires Pylon power":
  f.ut_requires_creep(type)?"Requires clear ground on creep":"Location blocked or unsuitable";
 else{
  bool checked=false;
  catalogue::buildings([&](const auto& recipe){
   if(checked || recipe.parent!=type->id)return;
   auto* addon=f.get_unit_type(recipe.type);
   if(!f.ut_addon(addon))return;
   checked=true;
   const xy at=xy{p.x,p.y}+addon->addon_position;
   const bool clear=f.can_place_building(nullptr,0,addon,at+addon->placement_size/2,false,false);
   out.push_back({Mark::area,at.x,at.y,addon->placement_size.x,addon->placement_size.y,clear?rgb(0x60c4ff,80):rgb(0xff8c30,80),""});
   if(!clear)reason="No clear space for add-on";
  });
 }
 if(f.unit_is_refinery(type)){
  static UnitView units[Engine::unit_capacity];
  const auto n=m.engine.visible_units(units,Engine::unit_capacity);
  for(std::size_t i=0;i<n;++i)if(units[i].geyser){
   const auto free=m.engine.placement_unit(id,units[i].x,units[i].y);
   if(free.valid)out.push_back({Mark::frame,free.x,free.y,free.width,free.height,rgb(0x32ff24),""});
  }
 }
 return reason;
}
bool Tactics::allied(unsigned p)const{auto& m=*impl_;return m.live() && p<8 && m.st().alliances[0][p] && m.st().alliances[p][0];}
int Tactics::map_width()const{return impl_->live()?int(impl_->st().game->map_width):0;}
int Tactics::map_height()const{return impl_->live()?int(impl_->st().game->map_height):0;}
void Tactics::sample(ScoreTable& table,bool final)const{
 auto& m=*impl_;if(!m.live() || m.watching)return;
 const unsigned frame=m.engine.frame();
 if(!final && !table.due(frame))return;
 const auto& st=m.st();ScorePoint p;p.frame=frame;
 for(unsigned i=0;i<8;++i){
  const auto combat=m.engine.combat_score(i);
  const unsigned resources=unsigned(std::max(0,st.total_minerals_gathered[i])+std::max(0,st.total_gas_gathered[i]));
  p.values[i]={resources+combat.unit_points+combat.building_points+unsigned(std::max(0,st.unit_score[i])+std::max(0,st.building_score[i])),
   unsigned(st.completed_non_building_counts[i]),unsigned(st.completed_building_counts[i]),resources};
 }
 table.add(p);
}
void Tactics::score(ScoreTable& table,const Snapshot& snap,const std::string& player,unsigned mission,unsigned actions)const{
 auto& m=*impl_;table.rows.clear();if(!m.live())return;
 const auto& st=m.st();
 for(unsigned i=0;i<8;++i){
  const auto& p=st.players[i];const PlayerView stats=i<snap.players.size()?snap.players[i]:PlayerView{};
  if(i && !stats.ai && !stats.live && !st.total_non_buildings_ever_completed[i] && !st.total_buildings_ever_completed[i] && !st.unit_score[i] && !st.building_score[i])continue;
  ScoreRow row;row.player=i;row.race=std::min(2u,unsigned(p.race));row.color=unsigned(p.color)%12;
  row.name=i?"Computer "+std::to_string(i):player;
  row.force=row.race==0?"Zerg":row.race==2?"Protoss":"Terran";
  if(mission<campaign::count && p.force>0 && p.force<=4){
   std::string name=st.game->forces[p.force-1].name.c_str();
   name.erase(std::remove_if(name.begin(),name.end(),[](unsigned char c){return c<32;}),name.end());
   if(i && (name=="unused" || name=="Unused"))continue;
   if(!name.empty())row.force=name;
  }
  if(!i && snap.frame)row.apm=unsigned(actions*60000ull/(42ull*snap.frame));
  const auto combat=m.engine.combat_score(i);
  const auto positive=[](int v){return unsigned(std::max(0,v));};
  const unsigned units=positive(st.unit_score[i])+combat.unit_points,buildings=positive(st.building_score[i])+combat.building_points;
  const unsigned minerals=positive(st.total_minerals_gathered[i]),gas=positive(st.total_gas_gathered[i]),resources=minerals+gas;
  row.tabs[0]={units,buildings,resources,units+buildings+resources};
  row.tabs[1]={unsigned(st.total_non_buildings_ever_completed[i]),combat.kills,unsigned(st.completed_non_building_counts[i]),units};
  row.tabs[2]={unsigned(st.total_buildings_ever_completed[i]),combat.razed,unsigned(st.completed_building_counts[i]),buildings};
  row.tabs[3]={minerals,gas,positive(stats.minerals+stats.gas),resources};
  table.rows.push_back(row);
 }
}
}
