#pragma once
// Native trigger presentation for the first audited retail mission. Text stays
// in the user's map string table; no purchased dialogue is compiled into code.
namespace port3ds { namespace detail {
struct CampaignRuntime {
 // Audited BW Zerg1: the map preplaces its ambushers underground. Native
 // loading supplies the Burrowed order, but this port must also initialize
 // their detection state before the first visible frame. Keep this scoped
 // to the mission whose trigger/unburrow route is covered by a playthrough.
 static void prepare_burrowed_ambushers(bwgame::state_functions& f){
  for(unsigned owner:{4u,5u})for(auto* u:bwgame::ptr(f.st.player_units[owner]))
   if(f.u_burrowed(u) && f.ut_can_burrow(u) && !f.u_requires_detector(u))f.cloak_unit(u);
 }

 bool active=false,cinematic=false,suppress_deaths=false,use_authored_hangars=false;
 bool honor_game_pause=false,game_paused=false;
 unsigned speaker=228,radio_serial=0,radio_frames=0;
 unsigned mission=0,next_scenario=0,objective=0,message=0,message_until=0,camera_serial=0;
 // Countdown advances only with simulation ticks, never with menu/loading time.
 uint64_t countdown_frames=0;bool countdown_paused=false,countdown_active=false;
 unsigned countdown()const{return unsigned((countdown_frames+23)/24);}
 void advance(){if(!countdown_paused && countdown_frames)--countdown_frames;}
 void timer(unsigned seconds,unsigned modifier){countdown_active=true;const uint64_t amount=uint64_t(seconds)*24;if(modifier==7)countdown_frames=amount;else if(modifier==8)countdown_frames=std::min(uint64_t(0xffffffffu)*24,countdown_frames+amount);else if(modifier==9)countdown_frames=countdown_frames>amount?countdown_frames-amount:0;}
 std::array<bool,256> switches{};std::array<int,12> scores{};
 // True Colors orders these Lurkers to move and then declares the nearby guards
 // hostile. The campaign controller must supply the computer's burrow order.
 void true_colors_opening(bwgame::state_functions& f){
  using namespace bwgame;
  constexpr unsigned handoff_switch=50, cutscene_player=4;
  if(switches[handoff_switch])return;
  action_state state;
  action_functions orders(f.st,state);
  for(auto* lurker:ptr(f.st.player_units[cutscene_player])){
   if(!f.unit_is(lurker,UnitTypes::Zerg_Lurker) || f.unit_dying(lurker) ||
      !f.u_completed(lurker) || f.us_hidden(lurker) || f.u_burrowed(lurker))continue;
   const auto order=lurker->order_type->id;
   if(order!=Orders::Guard && order!=Orders::PlayerGuard)continue;
   const weapon_type_t* weapon=lurker->unit_type->ground_weapon;
   if(!weapon)continue;
   const int range=weapon->max_range;
   const auto pos=lurker->sprite->position;
   for(auto* target:f.find_units({pos-xy(range,range),pos+xy(range,range)})){
    if(f.u_flying(target) || f.unit_dying(target) || f.u_invincible(target) ||
       !f.unit_target_is_enemy(lurker,target) || !f.unit_can_see_target(lurker,target) ||
       !f.unit_target_in_range(lurker,target,range))continue;
    if(orders.action_select(cutscene_player,lurker))orders.action_burrow(cutscene_player,false);
    break;
   }
  }
 }
 std::array<std::array<unsigned,228>,12> deaths{},kills{};std::array<unsigned,1700> death_ids{};
 std::array<std::array<uint8_t,20>,64> properties{};
 unsigned ping_frame=0;bwgame::xy ping{};
 bwgame::xy camera{};
 template<class Archive> void transfer_snapshot(Archive& archive) {
  archive.fields(active,cinematic,suppress_deaths,use_authored_hangars,honor_game_pause,
    game_paused,mission,next_scenario,objective,message,message_until,camera_serial,
    countdown_frames,countdown_paused,countdown_active,switches,scores,deaths,kills,
    death_ids,ping_frame,ping,camera);
 }
 std::string text(const bwgame::state& st,unsigned id)const{
  if(!id || id>st.game->map_strings.size())return {};
  if(mission==0 && id==20)return "TIP\nCircle Pad moves the cursor. A selects or gives an order; B cancels. Select selects units on screen. R+X selects the army; R+Y selects workers.";
  const auto& raw=st.game->map_strings[id-1];std::string out;bool space=false;
  for(unsigned char c:raw){if(c=='\r')continue;if(c=='\n'){while(!out.empty() && out.back()==' ')out.pop_back();out+='\n';space=false;}
   else if(c>=32){if(c==' '){if(space || out.empty() || out.back()=='\n')continue;space=true;}else space=false;out+=char(c);}}
  return out;
 }
 void rescue(bwgame::state_functions& f){
  using namespace bwgame;
  bool announced=false;
  auto transfer=[&](unit_t* u){
   if(!f.trigger_give_unit_to(u,0))return;
   if(!announced){f.play_sound(32,{},nullptr,true);announced=true;}
   f.set_unit_order(u,f.get_order_type(f.u_in_bunker(u)?Orders::BunkerGuard:u->unit_type->human_ai_idle->id));
  };
  for(unsigned p=1;p<8;++p)if(f.st.players[p].controller==player_t::controller_rescue_passive){
   // A rescued resource depot transfers the owner's entire colony. Other
   // rescuable actors transfer individually. Search uses the original 64px
   // rectangle against unit collision boxes, including friendly air units.
   for(auto it=f.st.player_units[p].begin();it!=f.st.player_units[p].end();){unit_t* u=&*it++;if(f.unit_dying(u) || f.ut_turret(u) || f.us_hidden(u))continue;
    bool close=false;auto pos=u->sprite->position;for(auto* v:f.find_units({pos-xy(64,64),pos+xy(64,64)}))if(v->owner==0 && !f.unit_dying(v) && !f.us_hidden(v)){close=true;break;}
    if(!close)continue;
    const bool depot=f.u_grounded_building(u) && f.ut_resource_depot(u) && (f.u_completed(u) || f.unit_is(u,UnitTypes::Zerg_Lair) || f.unit_is(u,UnitTypes::Zerg_Hive) || f.unit_is(u,UnitTypes::Zerg_Hatchery));
    if(depot){a_vector<unit_id_32> colony;for(auto* v:ptr(f.st.player_units[p]))if(!f.unit_dying(v) && !f.ut_turret(v))colony.push_back(f.get_unit_id_32(v));for(auto id:colony)if(auto* v=f.get_unit(id))if(v->owner==p && !f.unit_dying(v))transfer(v);break;}
    transfer(u);
   }
  }
 }
};
}}
