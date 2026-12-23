#pragma once
// Bounded melee controller. Every purchase and order uses the native engine;
// no resource grants, instant buildings, free research or campaign triggers.
#include "actions.h"
#include "race_catalogue.h"
#include "battle_tactics.h"
namespace port3ds { namespace detail {
using namespace bwgame;
class BattleAI {
 struct KnownBuilding {unit_id_32 id;xy position;bool valid=false;};
 struct Side {
  bool enabled=false,building=false;BattleTactics tactics;AiDifficulty difficulty=AiDifficulty::medium;
  unit_id_32 builder;UnitTypes plan=UnitTypes::Terran_Supply_Depot;
  unsigned search=24,trained=0,built=0,waves=0,lost=0,researches=0;
  unsigned build_frame=0,attack_frame=0,visited_starts=0,sector=0;
  xy target{};std::array<KnownBuilding,16> known{};
  static_vector<unit_id_32,Engine::unit_capacity> previous;
 };
 std::array<Side,lobby_slots> sides_{};
 std::array<bool,lobby_slots> active_{{true,true,false}};bool custom_=false,gas_=false;
 int winner_=-1;bool observing_=false;std::array<unsigned,lobby_slots> teams_{{0,1,2}};
 bool improved_melee_=true;
 unsigned pace_=0;
 bool hostile(const state& st,unsigned p,unsigned other)const{
  return other<lobby_slots && p!=other && active_[other] && !st.alliances[p][other];
 }
 static bool idle(const unit_t* u){auto o=u->order_type->id;return o==Orders::PlayerGuard || o==Orders::Guard || o==Orders::Stop || o==Orders::Nothing || o==u->unit_type->return_to_idle->id;}
 static xy spiral(unsigned n){unsigned r=1;while(n>=8*r){n-=8*r;++r;}const int k=n%(2*r),d=r;switch(n/(2*r)){case 0:return {d,-d+k};case 1:return {d-k,d};case 2:return {-d,d-k};default:return {-d+k,-d};}}
 void update(game_player& player,unsigned owner){
  auto& side=sides_[owner];auto profile=ai_profile(side.difficulty);if(!side.enabled || player.st().current_frame%profile.think_frames)return;
  if(pace_==1){profile.first_attack/=2;profile.wave_delay=profile.wave_delay*2/3;}
  if(pace_==2){profile.first_attack+=24*90;profile.wave_size+=4;profile.workers+=2;}
  auto& f=player.funcs();auto& st=player.st();action_state state;action_functions a(st,state);
  const auto race=st.players[owner].race;const bool z=race==race_t::zerg,p=race==race_t::protoss;
  const auto base_type=z?UnitTypes::Zerg_Hatchery:p?UnitTypes::Protoss_Nexus:UnitTypes::Terran_Command_Center;
  const auto worker_type=z?UnitTypes::Zerg_Drone:p?UnitTypes::Protoss_Probe:UnitTypes::Terran_SCV;
  const auto supply_type=z?UnitTypes::Zerg_Overlord:p?UnitTypes::Protoss_Pylon:UnitTypes::Terran_Supply_Depot;
  const auto gas_type=z?UnitTypes::Zerg_Extractor:p?UnitTypes::Protoss_Assimilator:UnitTypes::Terran_Refinery;
  const auto place_order=z?Orders::DroneStartBuild:p?Orders::PlaceProtossBuilding:Orders::PlaceBuilding;
  std::array<unsigned,228> counts{},pending{};std::array<unit_t*,228> structures{};
  static_vector<unit_t*,128> workers,army,larvae,production,detectors;
  unit_t* base=nullptr;unit_t* refinery=nullptr;unit_t* unfinished=nullptr;unsigned live=0;
  for(auto* u:ptr(st.player_units[owner])){
   if(f.unit_dying(u))continue;++live;const unsigned id=unsigned(u->unit_type->id);++counts[id];
   for(const auto* t:u->build_queue)++pending[unsigned(t->id)];
   if(f.ut_building(u)){if(f.u_completed(u)){structures[id]=u;production.push_back(u);}else unfinished=u;}
   if(f.unit_is(u,base_type) || (z && (f.unit_is(u,UnitTypes::Zerg_Lair) || f.unit_is(u,UnitTypes::Zerg_Hive)))){auto distance=[&](unit_t* b){auto d=b->sprite->position-st.game->start_locations[owner];return d.x*d.x+d.y*d.y;};if(!base || distance(u)<distance(base))base=u;}
   if(f.unit_is(u,gas_type) && f.u_completed(u))refinery=u;
   if(f.unit_is(u,worker_type) && f.u_completed(u))workers.push_back(u);
   else if(f.u_completed(u) && (f.unit_is(u,UnitTypes::Protoss_Observer) || f.unit_is(u,UnitTypes::Zerg_Overlord) || f.unit_is(u,UnitTypes::Terran_Science_Vessel)))detectors.push_back(u);
   else if(f.unit_is(u,UnitTypes::Zerg_Larva) && u->build_queue.empty())larvae.push_back(u);
   else if(f.u_completed(u) && !f.ut_building(u) && !f.ut_turret(u) && (f.unit_or_subunit_ground_weapon(u) || f.unit_or_subunit_air_weapon(u) || f.unit_is(u,UnitTypes::Terran_Medic) || f.unit_is(u,UnitTypes::Protoss_High_Templar) || f.unit_is(u,UnitTypes::Zerg_Queen) || f.unit_is(u,UnitTypes::Zerg_Defiler)))army.push_back(u);
  }
  std::array<bool,lobby_slots> enemies{};for(unsigned p=0;p<lobby_slots;++p)enemies[p]=hostile(st,owner,p);
  xy known_target{};for(const auto& known:side.known)if(known.valid){known_target=known.position;break;}
  side.tactics.step(player,owner,base,enemies,side.difficulty,known_target);
  const bool island=side.tactics.island(),anti_air=side.tactics.seen_air()>=2;
  auto reserved=[&](unit_t* u){return side.tactics.reserved(f.get_unit_id_32(u)) || f.us_hidden(u);};
  auto has=[&](UnitTypes id){return counts[unsigned(id)]!=0;};
  auto complete=[&](UnitTypes id){return structures[unsigned(id)]!=nullptr;};
  auto* builder=f.get_unit(side.builder);
  if(side.building && (!builder || f.unit_dying(builder) || (z && f.ut_building(builder)) || (st.current_frame>side.build_frame+96 && builder->order_type->id!=place_order && builder->order_type->id!=Orders::ConstructingBuilding && builder->order_type->id!=Orders::DroneLand))){side.building=false;side.builder={};side.search=z?0:24;}
  // Native SCVs can resume a foundation whose original builder was killed.
  if(!p && !z && unfinished && !side.building && (!unfinished->connected_unit || f.unit_dying(unfinished->connected_unit)))for(auto* w:workers){a.action_select(owner,w);if(a.action_default_order(owner,unfinished->sprite->position,unfinished,nullptr,false)){side.builder=f.get_unit_id_32(w);side.building=true;side.build_frame=st.current_frame;}break;}
  auto gas_order=[](const unit_t* w){return w->order_type->id==Orders::HarvestGas || w->order_type->id==Orders::ReturnGas || w->order_type->id==Orders::MoveToGas || w->order_type->id==Orders::WaitForGas;};
  unsigned gas_workers=0;for(auto* w:workers)if(gas_order(w))++gas_workers;
  for(auto* w:workers){
   if(reserved(w) || (side.building && f.get_unit_id_32(w)==side.builder))continue;
   // Keep stable gas assignments while workers are inside the refinery or
   // returning cargo, and grow to three only after an eight-worker economy.
   if(gas_order(w))continue;
   const bool assign_gas=gas_ && refinery && gas_workers<(workers.size()>=9?3u:1u);
   if(!idle(w) && !assign_gas)continue;
   unit_t* target=nullptr;
   if(assign_gas){target=refinery;++gas_workers;}
   else {int distance=0x7fffffff;for(auto* m:ptr(st.visible_units))if(f.unit_is_mineral_field(m) && !f.unit_dying(m) && m->building.resource.resource_count>0 && f.is_reachable(w,m)){auto d=m->sprite->position-w->sprite->position;int score=d.x*d.x+d.y*d.y;if(score<distance){distance=score;target=m;}}}
   if(target){a.action_select(owner,w);a.action_default_order(owner,target->sprite->position,target,nullptr,false);}
  }
  const unsigned r=unsigned(race);const int free=(st.supply_available[owner][r]-st.supply_used[owner][r]).integer_part();
  bool need=false;UnitTypes plan=supply_type;
  auto want=[&](UnitTypes type,bool condition=true){if(!need && condition && !has(type)){need=true;plan=type;}};
  if(!z && (counts[unsigned(supply_type)]==0 || (free<=5 && st.supply_available[owner][r]<fp1::integer(120)))){need=true;plan=supply_type;}
  if(z){
   want(UnitTypes::Zerg_Spawning_Pool,workers.size()>=6);
   want(gas_type,gas_ && complete(UnitTypes::Zerg_Spawning_Pool));
   want(UnitTypes::Zerg_Hydralisk_Den,refinery);
   want(UnitTypes::Zerg_Evolution_Chamber,army.size()>=4 && refinery);
   want(UnitTypes::Zerg_Spire,complete(UnitTypes::Zerg_Lair));
   want(UnitTypes::Zerg_Queens_Nest,complete(UnitTypes::Zerg_Spire) && army.size()>=8);
   want(UnitTypes::Zerg_Defiler_Mound,complete(UnitTypes::Zerg_Hive));
   want(UnitTypes::Zerg_Ultralisk_Cavern,complete(UnitTypes::Zerg_Defiler_Mound));
  }else if(p){
   want(UnitTypes::Protoss_Gateway,complete(UnitTypes::Protoss_Pylon));
   want(gas_type,gas_ && complete(UnitTypes::Protoss_Gateway));
   want(UnitTypes::Protoss_Cybernetics_Core,refinery);
   want(UnitTypes::Protoss_Forge,complete(UnitTypes::Protoss_Cybernetics_Core) && army.size()>=4);
   want(UnitTypes::Protoss_Citadel_of_Adun,complete(UnitTypes::Protoss_Forge));
   want(UnitTypes::Protoss_Robotics_Facility,complete(UnitTypes::Protoss_Cybernetics_Core) && island);
   want(UnitTypes::Protoss_Templar_Archives,complete(UnitTypes::Protoss_Citadel_of_Adun));
   want(UnitTypes::Protoss_Stargate,complete(UnitTypes::Protoss_Templar_Archives));
   want(UnitTypes::Protoss_Robotics_Facility,complete(UnitTypes::Protoss_Stargate));
   want(UnitTypes::Protoss_Observatory,complete(UnitTypes::Protoss_Robotics_Facility));
  }else{
   want(UnitTypes::Terran_Barracks,complete(UnitTypes::Terran_Supply_Depot));
   want(gas_type,gas_ && complete(UnitTypes::Terran_Barracks));
   want(UnitTypes::Terran_Academy,refinery && army.size()>=4);
   want(UnitTypes::Terran_Engineering_Bay,complete(UnitTypes::Terran_Academy));
   // An army at its production cap cannot add a Goliath until it takes losses.
   if(custom_ && improved_melee_ && anti_air)
    want(UnitTypes::Terran_Missile_Turret,complete(UnitTypes::Terran_Engineering_Bay));
   want(UnitTypes::Terran_Factory,complete(UnitTypes::Terran_Engineering_Bay));
   want(UnitTypes::Terran_Armory,complete(UnitTypes::Terran_Factory));
   want(UnitTypes::Terran_Starport,complete(UnitTypes::Terran_Armory));
   want(UnitTypes::Terran_Science_Facility,complete(UnitTypes::Terran_Starport));
  }
  // Medium may buy one reachable expansion. Reject occupied/enemy starts;
  // evaluate only known neutral resource geometry, never hidden enemy units.
  xy build_center=base?base->sprite->position:xy{};bool expansion=false;
  const unsigned bases=counts[unsigned(base_type)]+(z?counts[unsigned(UnitTypes::Zerg_Lair)]+counts[unsigned(UnitTypes::Zerg_Hive)]:0);
  if(side.difficulty==AiDifficulty::medium && base && !need && bases<2 && workers.size()>=12 && army.size()>=8 && st.current_frame>=24*60*8 && st.current_minerals[owner]>=600){
   int best=1536*1536;unit_t* patch=nullptr;
   for(auto* m:ptr(st.visible_units))if(f.unit_is_mineral_field(m) && !f.unit_dying(m) && m->building.resource.resource_count>=500 && f.is_reachable(base,m)){
    auto pos=m->sprite->position,d=pos-base->sprite->position;int distance=d.x*d.x+d.y*d.y;if(distance<512*512 || distance>=best)continue;
    bool safe=true;for(unsigned other=0;other<lobby_slots;++other)if(hostile(st,owner,other)){auto delta=pos-st.game->start_locations[other];if(delta.x*delta.x+delta.y*delta.y<640*640)safe=false;}
    if(safe){best=distance;patch=m;}
   }
   if(patch){need=true;plan=base_type;build_center=patch->sprite->position;expansion=true;}
  }
  const auto* type=f.get_unit_type(plan);
  if(base && f.u_completed(base) && need && !side.building && !unfinished && live<profile.budget && f.has_available_resources_for(owner,type)){
   unit_t* worker=nullptr;for(auto* w:workers)if(!reserved(w) && f.unit_can_build(w,type) && w->order_type->id!=Orders::HarvestGas){worker=w;break;}
   if(worker){if(side.plan!=plan){side.plan=plan;side.search=z?0:24;}
    auto place=[&](xy center){if(center.x<type->placement_size.x/2 || center.y<type->placement_size.y/2)return false;const auto tile=(center-type->placement_size/2)/32,pos=tile*32+type->placement_size/2;
     if(expansion){auto d=pos-build_center;if(d.x*d.x+d.y*d.y>320*320)return false;auto home=pos-base->sprite->position;if(home.x*home.x+home.y*home.y<400*400)return false;}
     if(!f.can_place_building(worker,owner,type,pos,true,true))return false;
     if(plan==UnitTypes::Terran_Factory || plan==UnitTypes::Terran_Starport){const auto* addon=f.get_unit_type(plan==UnitTypes::Terran_Factory?UnitTypes::Terran_Machine_Shop:UnitTypes::Terran_Control_Tower);const auto addon_pos=pos-type->placement_size/2+addon->addon_position+addon->placement_size/2;if(!f.can_place_building(worker,owner,addon,addon_pos,true,true))return false;}
     if(!z && plan!=gas_type)for(auto* b:ptr(st.player_units[owner]))if(f.ut_building(b) && !f.unit_dying(b)){auto d=pos-b->sprite->position;if(std::abs(d.x)<(type->placement_size.x+b->unit_type->placement_size.x)/2+16 && std::abs(d.y)<(type->placement_size.y+b->unit_type->placement_size.y)/2+16)return false;}
     a.action_select(owner,worker);if(!a.action_build(owner,a.get_order_type(place_order),type,{size_t(tile.x),size_t(tile.y)}))return false;side.builder=f.get_unit_id_32(worker);side.building=true;side.build_frame=st.current_frame;++side.built;++live;return true;};
    if(plan==gas_type){unit_t* geyser=nullptr;int best=512*512;for(auto* g:ptr(st.visible_units))if(f.unit_is(g,UnitTypes::Resource_Vespene_Geyser) && !f.unit_dying(g)){auto d=g->sprite->position-base->sprite->position;int distance=d.x*d.x+d.y*d.y;if(distance<best){best=distance;geyser=g;}}if(geyser)place(geyser->sprite->position);}
    else if(expansion && !f.player_position_is_visible(owner,build_center)){a.action_select(owner,worker);a.action_order(owner,a.get_order_type(Orders::Move),build_center,nullptr,nullptr,false);}
    else for(unsigned n=0;n<8;++n){if(side.search>=(z?224u:960u))side.search=z?0:24;if(place(build_center+spiral(side.search++)*32))break;}
   }
  }
  // Technology purchases reserve their actual cost before optional army units.
  const bool reserve=need && (st.current_minerals[owner]<type->mineral_cost+50 || st.current_gas[owner]<type->gas_cost);
  auto train=[&](unit_t* parent,UnitTypes next,bool morph=false){if(!parent || live>=profile.budget)return false;
   const bool support=next==worker_type || next==supply_type || next==UnitTypes::Terran_Dropship || next==UnitTypes::Protoss_Shuttle || next==UnitTypes::Protoss_Observer || next==UnitTypes::Terran_Science_Vessel || next==UnitTypes::Protoss_High_Templar || next==UnitTypes::Zerg_Queen || next==UnitTypes::Zerg_Defiler;
   // Keep room for tech buildings, native tank turrets, transport and casters.
   // A full low-tier army must not permanently prevent island technology.
   if(!support && live>=profile.budget-10)return false;a.action_select(owner,parent);bool ok=morph?a.action_morph(owner,a.get_unit_type(next)):a.action_train(owner,a.get_unit_type(next));if(ok){++side.trained;++pending[unsigned(next)];++live;}return ok;};
  if(z){
   for(auto* larva:larvae){
    if(free<=5 && !pending[unsigned(supply_type)] && st.supply_available[owner][r]<fp1::integer(120)){if(train(larva,supply_type,true))continue;}
    if(counts[unsigned(worker_type)]+pending[unsigned(worker_type)]<profile.workers){train(larva,worker_type,true);continue;}
    const bool need_caster=(complete(UnitTypes::Zerg_Queens_Nest) && counts[unsigned(UnitTypes::Zerg_Queen)]+pending[unsigned(UnitTypes::Zerg_Queen)]<1) || (complete(UnitTypes::Zerg_Defiler_Mound) && counts[unsigned(UnitTypes::Zerg_Defiler)]+pending[unsigned(UnitTypes::Zerg_Defiler)]<1);
    if(reserve || (!need_caster && army.size()+pending[unsigned(UnitTypes::Zerg_Hydralisk)]+pending[unsigned(UnitTypes::Zerg_Zergling)]*2>=profile.army-(complete(UnitTypes::Zerg_Spire)?2u:6u)) || !complete(UnitTypes::Zerg_Spawning_Pool))continue;
    UnitTypes next=UnitTypes::Zerg_Zergling;
    if(complete(UnitTypes::Zerg_Hydralisk_Den) && st.current_gas[owner]>=25)next=UnitTypes::Zerg_Hydralisk;
    if(complete(UnitTypes::Zerg_Spire) && st.current_gas[owner]>=100 && counts[unsigned(UnitTypes::Zerg_Mutalisk)]<6)next=UnitTypes::Zerg_Mutalisk;
    if(complete(UnitTypes::Zerg_Ultralisk_Cavern) && st.current_gas[owner]>=200 && counts[unsigned(UnitTypes::Zerg_Ultralisk)]<2)next=UnitTypes::Zerg_Ultralisk;
    if(anti_air && complete(UnitTypes::Zerg_Hydralisk_Den))next=UnitTypes::Zerg_Hydralisk;
    if(complete(UnitTypes::Zerg_Queens_Nest) && counts[unsigned(UnitTypes::Zerg_Queen)]+pending[unsigned(UnitTypes::Zerg_Queen)]<1)next=UnitTypes::Zerg_Queen;
    if(complete(UnitTypes::Zerg_Defiler_Mound) && counts[unsigned(UnitTypes::Zerg_Defiler)]+pending[unsigned(UnitTypes::Zerg_Defiler)]<1)next=UnitTypes::Zerg_Defiler;
    train(larva,next,true);
   }
   if(!reserve && army.size()>=4 && base && f.u_completed(base)){
    a.action_select(owner,base);
    if(f.unit_is(base,UnitTypes::Zerg_Hatchery) && complete(UnitTypes::Zerg_Hydralisk_Den))a.action_morph_building(owner,a.get_unit_type(UnitTypes::Zerg_Lair));
    else if(f.unit_is(base,UnitTypes::Zerg_Lair) && complete(UnitTypes::Zerg_Queens_Nest))a.action_morph_building(owner,a.get_unit_type(UnitTypes::Zerg_Hive));
   }
  }else{
   if(base && f.u_completed(base) && base->build_queue.empty() && counts[unsigned(worker_type)]+pending[unsigned(worker_type)]<profile.workers)train(base,worker_type);
   unsigned queued=0;for(auto* b:production)queued+=b->build_queue.size();
   for(auto* b:production)if(b->build_queue.empty() && !reserve && (army.size()+queued<profile.army || f.unit_is(b,UnitTypes::Terran_Starport) || f.unit_is(b,UnitTypes::Protoss_Robotics_Facility) || (f.unit_is(b,UnitTypes::Protoss_Gateway) && complete(UnitTypes::Protoss_Templar_Archives) && counts[unsigned(UnitTypes::Protoss_High_Templar)]+pending[unsigned(UnitTypes::Protoss_High_Templar)]<2))){
    UnitTypes next=p?UnitTypes::Protoss_Zealot:UnitTypes::Terran_Marine;bool produces=true;
    if(p){if(f.unit_is(b,UnitTypes::Protoss_Gateway)){if(counts[65]+counts[66]+pending[65]+pending[66]>=16 && (!complete(UnitTypes::Protoss_Templar_Archives) || counts[unsigned(UnitTypes::Protoss_High_Templar)]+pending[unsigned(UnitTypes::Protoss_High_Templar)]>=2))continue;if(complete(UnitTypes::Protoss_Cybernetics_Core) && st.current_gas[owner]>=50 && counts[unsigned(UnitTypes::Protoss_Dragoon)]<(army.size()+queued)/2+1)next=UnitTypes::Protoss_Dragoon;}
     else if(f.unit_is(b,UnitTypes::Protoss_Stargate)){if(counts[70]+pending[70]>=6)continue;next=UnitTypes::Protoss_Scout;}
     else if(f.unit_is(b,UnitTypes::Protoss_Robotics_Facility) && complete(UnitTypes::Protoss_Observatory) && !has(UnitTypes::Protoss_Observer))next=UnitTypes::Protoss_Observer;
     else if(f.unit_is(b,UnitTypes::Protoss_Robotics_Facility) && (island || side.difficulty==AiDifficulty::medium) && !has(UnitTypes::Protoss_Shuttle) && !pending[unsigned(UnitTypes::Protoss_Shuttle)])next=UnitTypes::Protoss_Shuttle;
     else produces=false;
     if(f.unit_is(b,UnitTypes::Protoss_Gateway) && complete(UnitTypes::Protoss_Templar_Archives) && counts[unsigned(UnitTypes::Protoss_High_Templar)]+pending[unsigned(UnitTypes::Protoss_High_Templar)]<2)next=UnitTypes::Protoss_High_Templar;
     else if(f.unit_is(b,UnitTypes::Protoss_Gateway) && anti_air && complete(UnitTypes::Protoss_Cybernetics_Core))next=UnitTypes::Protoss_Dragoon;
    }else{
     if(f.unit_is(b,UnitTypes::Terran_Barracks)){if(counts[0]+counts[32]+counts[34]+pending[0]+pending[32]+pending[34]>=12)continue;if(complete(UnitTypes::Terran_Academy) && st.current_gas[owner]>=25){if(counts[unsigned(UnitTypes::Terran_Medic)]<2)next=UnitTypes::Terran_Medic;else if(counts[unsigned(UnitTypes::Terran_Firebat)]<2)next=UnitTypes::Terran_Firebat;}}
     else if(f.unit_is(b,UnitTypes::Terran_Factory)){
      if(counts[2]+counts[3]+counts[5]+counts[30]+pending[2]+pending[3]+pending[5]>=8)continue;
      if(!b->building.addon){a.action_select(owner,b);const auto* addon=a.get_unit_type(UnitTypes::Terran_Machine_Shop);const auto pos=b->sprite->position-b->unit_type->placement_size/2+addon->addon_position+addon->placement_size/2;
       if(f.unit_can_build(b,addon) && f.has_available_resources_for(owner,addon) && f.can_place_building(b,owner,addon,pos,true,true))f.place_building(b,a.get_order_type(Orders::PlaceAddon),addon,b->sprite->position);produces=false;}
      else next=st.current_gas[owner]>=100 && counts[unsigned(UnitTypes::Terran_Siege_Tank_Tank_Mode)]<3?UnitTypes::Terran_Siege_Tank_Tank_Mode:complete(UnitTypes::Terran_Armory)?UnitTypes::Terran_Goliath:UnitTypes::Terran_Vulture;
     }else if(f.unit_is(b,UnitTypes::Terran_Starport)){
      if(!b->building.addon){a.action_select(owner,b);const auto* addon=a.get_unit_type(UnitTypes::Terran_Control_Tower);const auto pos=b->sprite->position-b->unit_type->placement_size/2+addon->addon_position+addon->placement_size/2;
       if(f.unit_can_build(b,addon) && f.has_available_resources_for(owner,addon) && f.can_place_building(b,owner,addon,pos,true,true))f.place_building(b,a.get_order_type(Orders::PlaceAddon),addon,b->sprite->position);produces=false;}
      else if(complete(UnitTypes::Terran_Science_Facility) && counts[unsigned(UnitTypes::Terran_Science_Vessel)]+pending[unsigned(UnitTypes::Terran_Science_Vessel)]<1)next=UnitTypes::Terran_Science_Vessel;
      else if((island || side.difficulty==AiDifficulty::medium) && !has(UnitTypes::Terran_Dropship) && !pending[unsigned(UnitTypes::Terran_Dropship)])next=UnitTypes::Terran_Dropship;
      else {if(counts[8]+pending[8]>=4 || army.size()+queued>=profile.army)continue;next=UnitTypes::Terran_Wraith;}
     }else produces=false;
     if(anti_air && f.unit_is(b,UnitTypes::Terran_Factory) && b->building.addon && complete(UnitTypes::Terran_Armory))next=UnitTypes::Terran_Goliath;
    }
    if(produces && train(b,next))++queued;
   }
  }
  // Research is paid and runs for native durations; one level at a time.
  if(!reserve && army.size()>=4)for(auto* b:production){if(f.unit_is_researching(b) || f.unit_is_upgrading(b) || !b->build_queue.empty())continue;a.action_select(owner,b);
   bool busy=false;
   // Combat tech comes before generic upgrades; no free tech flags.
   catalogue::techs([&](const auto& entry){
    const bool useful=entry.type==TechTypes::Cloaking_Field || entry.type==TechTypes::Stim_Packs || entry.type==TechTypes::Tank_Siege_Mode || entry.type==TechTypes::Psionic_Storm || entry.type==TechTypes::EMP_Shockwave || entry.type==TechTypes::Irradiate || entry.type==TechTypes::Spawn_Broodlings || entry.type==TechTypes::Ensnare || entry.type==TechTypes::Plague || entry.type==TechTypes::Consume;
    if(useful && !busy && zerg::parent(b->unit_type->id,entry.parent) && !st.tech_researched[owner][entry.type] && a.action_research(owner,a.get_tech_type(entry.type))){busy=true;++side.researches;}
   });
   if(!busy)catalogue::upgrades([&](const auto& entry){if(!busy && zerg::parent(b->unit_type->id,entry.parent) && st.upgrade_levels[owner][entry.type]<1)if(a.action_upgrade(owner,a.get_upgrade_type(entry.type))){busy=true;++side.researches;}});
  }
  // Keep one native detector with the army; do not order every supply
  // Overlord into combat. Follow uses the ordinary action validation.
  if(army.size()>=6 && !detectors.empty() && st.current_frame%120==0){auto* lead=army.front();auto* detector=detectors.front();a.action_select(owner,detector);if(!f.unit_is(detector,UnitTypes::Terran_Science_Vessel) && !reserved(detector) && detector->order_type->tech_type==TechTypes::None && detector->order_target.unit!=lead)a.action_default_order(owner,lead->sprite->position,lead,nullptr,false);}
  // Retain only information actually seen by this side. An empty, visible
  // last-known location clears the record; hidden deaths do not leak to AI.
  auto sees=[&](const unit_t* e){return e && e->sprite && (e->sprite->visibility_flags&(1u<<owner)) && !f.unit_is_undetected(e,owner) && !f.unit_dying(e);};
  // A destroyed gas building keeps its ID when it reverts to a neutral geyser.
  for(auto& known:side.known)if(known.valid && f.player_position_is_visible(owner,known.position)){auto* e=f.get_unit(known.id);if(!sees(e) || (improved_melee_ && !hostile(st,owner,e->owner)) || e->sprite->position!=known.position)known.valid=false;}
  unit_t* threat=nullptr;int nearest=480*480;
  for(auto* e:ptr(st.visible_units))if(e->owner<lobby_slots && hostile(st,owner,e->owner) && sees(e)){
   if(f.ut_building(e)){const auto id=f.get_unit_id_32(e);KnownBuilding* slot=nullptr;
    for(auto& known:side.known)if(known.valid && known.id==id){slot=&known;break;}
    if(!slot)for(auto& known:side.known)if(!known.valid){slot=&known;break;}
    if(slot){slot->id=id;slot->position=e->sprite->position;slot->valid=true;}
   }
   if(base){auto d=e->sprite->position-base->sprite->position;int distance=d.x*d.x+d.y*d.y;if(distance<nearest){nearest=distance;threat=e;}}
  }
  for(unsigned other=0;other<8;++other)if(st.game->start_locations[other]!=xy{} && f.player_position_is_visible(owner,st.game->start_locations[other]))side.visited_starts|=1u<<other;
  if((threat || st.current_frame>=std::max(side.attack_frame,profile.first_attack)) && (threat || army.size()>=6)){
   xy target{};bool found=false;int best=0x7fffffff;
   if(threat){target=threat->sprite->position;found=true;}
   else for(const auto& known:side.known)if(known.valid){auto d=known.position-(base?base->sprite->position:xy{});int distance=d.x*d.x+d.y*d.y;if(distance<best){best=distance;target=known.position;found=true;}}
   if(!found)for(unsigned n=1;n<=8;++n){const unsigned other=(owner+n)%8;if(st.game->start_locations[other]!=xy{} && !(side.visited_starts&(1u<<other))){target=st.game->start_locations[other];found=true;break;}}
   // Once known starts are cleared, sweep bounded map sectors instead of
   // reading the positions/counts of unseen enemy expansions.
   if(!found)for(unsigned n=0;n<16;++n){unsigned cell=side.sector++%16;xy pos{int((cell%4*2+1)*st.game->map_width/8),int((cell/4*2+1)*st.game->map_height/8)};if((!base || f.is_reachable(base,pos)) && !f.player_position_is_visible(owner,pos)){target=pos;found=true;break;}}
   side.target=target;unsigned sent=0;
   if(found)for(auto* u:army){
    if(reserved(u) || u->order_type->tech_type!=TechTypes::None || f.unit_is(u,UnitTypes::Protoss_High_Templar) || f.unit_is(u,UnitTypes::Zerg_Defiler) || f.unit_is(u,UnitTypes::Zerg_Queen) || (!f.u_flying(u) && !f.is_reachable(u,target)))continue;
    if(!threat && sent>=profile.wave_size)break;
    const bool tank=f.unit_is(u,UnitTypes::Terran_Siege_Tank_Tank_Mode),sieged=f.unit_is(u,UnitTypes::Terran_Siege_Tank_Siege_Mode);
    if(st.tech_researched[owner][TechTypes::Tank_Siege_Mode] && (tank || sieged)){auto d=target-u->sprite->position;int distance=d.x*d.x+d.y*d.y;a.action_select(owner,u);if(tank && distance<350*350 && distance>80*80){a.action_siege(owner,false);continue;}if(sieged && distance>400*400){a.action_unsiege(owner,false);continue;}}
    if(!threat && !idle(u))continue;a.action_select(owner,u);if(a.action_order(owner,a.get_order_type(Orders::AttackMove),target,nullptr,nullptr,false))++sent;
   }
   if(sent>=4)++side.waves;side.attack_frame=st.current_frame+profile.wave_delay;
  }
 }
public:
 unsigned snapshot_slots()const{
  for(unsigned i=3;i<lobby_slots;++i)if(active_[i])return lobby_slots;
  return 3;
 }
 template<class Archive> void transfer_snapshot(Archive& archive) {
  // Short matches keep the original three-slot snapshot layout.
  unsigned slots=snapshot_slots();
  for(unsigned p=0;p<slots;++p)archive.fields(active_[p]);
  archive.fields(custom_,gas_,winner_,observing_);
  for(unsigned p=0;p<slots;++p)archive.fields(teams_[p]);
  for(unsigned p=0;p<slots;++p){
   auto& side=sides_[p];
   archive.fields(side.enabled,side.building,side.difficulty,side.builder,side.plan,
                  side.search,side.trained,side.built,side.waves,side.lost,side.researches,
                  side.build_frame,side.attack_frame,side.visited_starts,side.sector,
                  side.target,side.previous);
   side.tactics.transfer_snapshot(archive);
   for(auto& building:side.known)archive.fields(building.id,building.position,building.valid);
  }
 }
 static constexpr unsigned unit_budget=ai_unit_budget;
 void reset(bool red,bool blue,bool gas=false,bool=false,bool=false){pace_=0;custom_=false;observing_=false;teams_={{0,1,2}};active_={{true,true,false}};gas_=gas;sides_={};sides_[0].enabled=red;sides_[1].enabled=blue;winner_=-1;}
 void improved_melee(bool enabled){improved_melee_=enabled;}
 unsigned assist(game_player& player,xy target){
  auto& st=player.st();auto& f=player.funcs();action_state actions;action_functions a(st,actions);
  unsigned sent=0;
  for(unsigned p=1;p<lobby_slots;++p){
   if(!enabled(p) || !st.alliances[0][p] || !st.alliances[p][0])continue;
   unsigned n=0;
   for(auto* u:ptr(st.player_units[p])){
    if(f.unit_dead(u) || f.us_hidden(u) || !f.u_completed(u) || f.ut_worker(u) || f.ut_building(u) || f.ut_turret(u) || !idle(u) ||
       !f.unit_or_subunit_ground_weapon(u) || sides_[p].tactics.reserved(f.get_unit_id_32(u)) || (!f.u_flying(u) && !f.is_reachable(u,target)))continue;
    a.action_select(p,u);
    if(a.action_order(p,a.get_order_type(Orders::AttackMove),target,nullptr,nullptr,false)){
     ++sent;if(++n==6)break;
    }
   }
  }
  return sent;
 }
 void configure(const MatchSetup& setup){pace_=setup.pace;custom_=true;observing_=setup.observer;teams_=setup.teams;gas_=true;sides_={};winner_=-1;for(unsigned p=0;p<lobby_slots;++p){active_[p]=setup.races[p]>=0;sides_[p].enabled=(setup.observer || p!=0) && active_[p];sides_[p].difficulty=setup.side_difficulty[p]<0?setup.difficulty:setup.side_difficulty[p]==0?AiDifficulty::easy:AiDifficulty::medium;}}
 void forget_targets(unsigned p) {
  sides_[p].known={};
  sides_[p].target={};
 }
 bool enabled(unsigned p)const{return p<lobby_slots && sides_[p].enabled;}
 bool observer()const{return observing_ || (enabled(0) && enabled(1));}
 AiDifficulty difficulty(unsigned p)const{return sides_[p].difficulty;}
 const BattleTactics& tactics(unsigned p)const{return sides_[p].tactics;}
 int winner()const{return winner_;}
 bool surrender(){if(enabled(0) || winner_>=0)return false;winner_=active_[1]?1:active_[2]?2:3;return true;}
 unsigned remembered(unsigned p)const{unsigned n=0;for(const auto& b:sides_[p].known)if(b.valid)++n;return n;}
 xy target(unsigned p)const{return sides_[p].target;}
 unsigned trained(unsigned p)const{return sides_[p].trained;}unsigned built(unsigned p)const{return sides_[p].built;}unsigned waves(unsigned p)const{return sides_[p].waves;}unsigned lost(unsigned p)const{return sides_[p].lost;}
 void step(game_player& player){
  if(winner_>=0 || std::none_of(sides_.begin(),sides_.end(),[](const Side& s){return s.enabled;}) || player.st().current_frame%12)return;
  auto& f=player.funcs();bool buildings[lobby_slots]{};
  for(unsigned p=0;p<lobby_slots;++p){auto& side=sides_[p];for(auto id:side.previous){auto* u=f.get_unit(id);if(!u || f.unit_dying(u))++side.lost;}side.previous.clear();
   for(auto* u:ptr(player.st().player_units[p]))if(!f.unit_dying(u)){side.previous.push_back(f.get_unit_id_32(u));if(f.ut_building(u))buildings[p]=true;}
  }
  if(custom_ && observing_){unsigned living=0,representative=lobby_slots;for(unsigned p=0;p<lobby_slots;++p)if(active_[p] && buildings[p]){bool seen=false;for(unsigned q=0;q<p;++q)if(active_[q] && buildings[q] && teams_[q]==teams_[p])seen=true;if(!seen)++living;representative=std::min(representative,p);}if(living<=1){winner_=int(representative);return;}}
  else if(custom_){
   // Allied bases keep a team alive. A practice game with no opponents
   // must not declare victory as soon as the starting units appear.
   bool ally_alive=buildings[0],has_enemy=false;
   int enemy=lobby_slots;
   for(unsigned p=1;p<lobby_slots;++p)if(active_[p]){
    if(hostile(player.st(),0,p)){
     has_enemy=true;
     if(buildings[p] && enemy==lobby_slots)enemy=int(p);
    }else if(buildings[p])ally_alive=true;
   }
   if(!ally_alive){winner_=enemy;return;}
   if(has_enemy && enemy==lobby_slots){winner_=0;return;}
  }
  else if(!buildings[0] || !buildings[1]){winner_=buildings[0]?0:buildings[1]?1:2;return;}
  for(unsigned p=0;p<lobby_slots;++p)if(active_[p] && buildings[p])update(player,p);
 }
};
} }
