#include "engine.h"
#include "battle_ai.h"
#include <cassert>
#include <cstdio>
using namespace bwgame;using namespace port3ds;
struct Fixture {
 game_player player;game_load_functions f;unit_t* base[2]{};
 Fixture(const char* root,const char* map,unsigned race):player(data_loading::data_files_directory(root)),f(player.st()){
  a_vector<uint8_t> chk;data_loading::mpq_file<> archive(map);archive(chk,"staredit/scenario.chk");
  f.load_map_data(chk.data(),chk.size(),[&]{f.setup_info.starting_units=1;f.setup_info.resource_type=1;f.setup_info.starting_minerals=50;for(unsigned p=0;p<12;++p){auto& s=player.st().players[p];s.controller=p<2?player_t::controller_occupied:player_t::controller_inactive;s.race=race_t(race);f.setup_info.create_melee_units_for_player[p]=p<2;}});
  for(unsigned p=0;p<2;++p)for(auto* u:ptr(player.st().player_units[p]))if(f.ut_resource_depot(u)){base[p]=u;u->status_flags|=unit_t::status_flag_invincible;}assert(base[0] && base[1]);
 }
 unit_t* spawn(UnitTypes t,xy pos,unsigned p){for(unsigned n=0;n<64;++n){auto d=xy{int(n%8)*16-64,int(n/8)*16-64};if(auto* u=f.create_initial_unit(f.get_unit_type(t),pos+d,p))return u;}fprintf(stderr,"spawn failed type%u at%d,%d\n",unsigned(t),pos.x,pos.y);assert(false);return nullptr;}
 void step(detail::BattleTactics& t,unsigned n){std::array<bool,lobby_slots> enemy{{true,false,false}};while(n--){player.next_frame();if(player.st().current_frame%12==0)t.step(player,1,base[1],enemy,AiDifficulty::medium);}}
};
static void transport(const char* root,const char* map,unsigned race){
 Fixture x(root,map,race);detail::BattleTactics t;auto home=x.base[1]->sprite->position;
 assert(!x.f.is_reachable(x.base[1],x.base[0]));
 auto type=race==0?UnitTypes::Zerg_Overlord:race==2?UnitTypes::Protoss_Shuttle:UnitTypes::Terran_Dropship;
 if(!race)x.player.st().upgrade_levels[1][UpgradeTypes::Ventral_Sacs]=1;
 auto* carrier=x.spawn(type,home+xy{0,128},1);carrier->status_flags|=unit_t::status_flag_invincible;
 for(unsigned n=0;n<8;++n)x.spawn(race==0?UnitTypes::Zerg_Zergling:race==2?UnitTypes::Protoss_Zealot:UnitTypes::Terran_Marine,home+xy{int(n%4)*24-48,128+int(n/4)*24},1);
 x.player.st().current_frame=24*60*3;
 x.step(t,24*180);printf("race%u island=%u loadorders=%u drops=%u\n",race,t.island(),t.loads(),t.drops());assert(t.island() && t.loads()>0 && t.drops()>0);
 bool arrived=false;for(auto* u:ptr(x.player.st().player_units[1]))if(!x.f.u_flying(u) && !x.f.ut_worker(u) && !x.f.ut_building(u) && x.f.is_reachable(u,x.base[0]))arrived=true;assert(arrived);
}
static void spell(const char* root,const char* map,UnitTypes caster,TechTypes tech,UnitTypes target,unsigned race){
 Fixture x(root,map,race);detail::BattleTactics t;auto home=x.base[1]->sprite->position;
 auto* c=x.spawn(caster,home+xy{0,192},1);c->energy=fp8::integer(250);c->status_flags|=unit_t::status_flag_invincible;x.player.st().tech_researched[1][tech]=true;
 for(unsigned n=0;n<4;++n){x.spawn(target,c->sprite->position+xy{160+int(n)*8,0},0);}
 // Real sight is updated by native frames, including the hostile target's island.
 bool energy_paid=false;for(unsigned i=0;i<24*15;++i){x.step(t,1);if(c->energy<fp8::integer(200))energy_paid=true;}
 printf("spell caster=%u accepted=%u energy=%d\n",unsigned(caster),t.casts(),c->energy.integer_part());assert(t.casts()>0 && energy_paid);
}
static void knowledge(const char* root,const char* map){Fixture x(root,map,1);detail::BattleTactics t;auto* e=x.spawn(UnitTypes::Terran_Wraith,x.base[0]->sprite->position+xy{0,128},0);e->sprite->visibility_flags&=~2;std::array<bool,lobby_slots> enemy{{true,false,false}};
 t.step(x.player,1,x.base[1],enemy,AiDifficulty::medium);assert(t.seen_air()==0);e->sprite->visibility_flags|=2;t.step(x.player,1,x.base[1],enemy,AiDifficulty::medium);assert(t.seen_air()==1);e->sprite->visibility_flags&=~2;x.player.st().current_frame+=24*91;t.step(x.player,1,x.base[1],enemy,AiDifficulty::medium);assert(t.seen_air()==0);
 puts("Hidden aircraft ignored, visible aircraft remembered, stale intelligence expires PASS");}
static void team_victory(const char* root,const char* map){
 Fixture x(root,map,1);x.player.st().players[2].controller=player_t::controller_occupied;
 auto* ally=x.spawn(UnitTypes::Terran_Supply_Depot,x.base[0]->sprite->position+xy{256,0},2);assert(ally);
 MatchSetup setup;setup.enabled=setup.observer=true;setup.races[0]=1;setup.races[1]=2;setup.races[2]=0;setup.teams={{0,1,1}};setup.side_difficulty={{1,0,0}};detail::BattleAI ai;ai.configure(setup);ai.step(x.player);assert(ai.winner()<0 && ai.enabled(0) && ai.enabled(1) && ai.enabled(2));assert(ai.difficulty(0)==AiDifficulty::medium && ai.difficulty(1)==AiDifficulty::easy && ai.difficulty(2)==AiDifficulty::easy);
 x.base[1]->status_flags&=~unit_t::status_flag_invincible;x.f.kill_unit(x.base[1]);ai.step(x.player);assert(ai.winner()<0); // the surviving Easy ally keeps the team alive
 x.base[0]->status_flags&=~unit_t::status_flag_invincible;x.f.kill_unit(x.base[0]);ai.step(x.player);assert(ai.winner()==2);
 puts("Mixed difficulty: dead Easy partner does not end team game; surviving Easy team wins PASS");
}
static void economy(const char* root,const char* map,unsigned race){
 Fixture x(root,map,race);detail::BattleAI ai;MatchSetup setup;setup.enabled=true;setup.observer=false;setup.difficulty=AiDifficulty::medium;setup.races[0]=setup.races[1]=int(race);ai.configure(setup);
 unsigned ready=0,nearby=0,clustered=0;
 bool carrier=false,caster=false;unsigned drops=0,casts=0;
 for(unsigned n=0;n<60000;++n){x.player.next_frame();ai.step(x.player);if(n%120)continue;
  for(auto* u:ptr(x.player.st().player_units[1])){if(x.f.unit_provides_space(u) && (race!=0 || x.player.st().upgrade_levels[1][UpgradeTypes::Ventral_Sacs]))carrier=true;
   if(race==2 && x.f.unit_is(u,UnitTypes::Protoss_High_Templar) && x.f.u_completed(u) && !x.f.us_hidden(u)
       && x.f.unit_can_use_tech(u,x.f.get_tech_type(TechTypes::Psionic_Storm),1) && u->energy>=fp8::integer(75)){
    ++ready;
    for(auto* e:ptr(x.player.st().player_units[0])){
     auto close=[](xy a,xy b,int radius){auto d=a-b;return d.x*d.x+d.y*d.y<radius*radius;};
     if(!e->sprite || !(e->sprite->visibility_flags&2) || !close(e->sprite->position,u->sprite->position,288))continue;
     ++nearby;
     int count=0;
     for(auto* v:ptr(x.player.st().player_units[0]))if(!x.f.ut_building(v) && v->sprite && (v->sprite->visibility_flags&2) && close(v->sprite->position,e->sprite->position,72))++count;
     if(count>=3)++clustered;
    }
   }
   if(x.f.unit_is(u,race==0?UnitTypes::Zerg_Queen:race==2?UnitTypes::Protoss_High_Templar:UnitTypes::Terran_Science_Vessel))caster=true;}
  drops=std::max(drops,ai.tactics(1).drops());casts=std::max(casts,ai.tactics(1).casts());
 }
 unsigned live=0,workers=0;for(auto* u:ptr(x.player.st().player_units[1])){++live;if(x.f.ut_worker(u))++workers;}
 if(race==2)printf("Storm samples ready=%u nearby=%u clustered=%u\n",ready,nearby,clustered);
 printf("economy workers=%u live=%u minerals=%d gas=%d built=%u trained=%u\n",workers,live,x.player.st().current_minerals[1],x.player.st().current_gas[1],ai.built(1),ai.trained(1));
 printf("Island native economy race%u carrier=%u caster=%u drops=%u castorders=%u scouts=%u casterdrops=%u\n",race,carrier,caster,drops,casts,ai.tactics(1).scouts(),ai.tactics(1).caster_drops());assert(carrier && caster && drops && ai.tactics(1).scouts());
}
static void crowd(const char* root,const char* map){
 for(unsigned race:{1,0,2}){
 Fixture x(root,map,race);
 auto pos=x.base[0]->sprite->position;
 std::vector<unit_t*> army;
 for(int i=0;i<40;i++){
  auto t=race==1?(i%4?UnitTypes::Terran_Marine:UnitTypes::Terran_Siege_Tank_Tank_Mode):race==2?UnitTypes::Protoss_Zealot:UnitTypes::Zerg_Zergling;
  army.push_back(x.spawn(t,pos+xy{(i%8)*40-100,160+(i/8)*40},0));
 }
 action_state st;action_functions a(x.player.st(),st);
 for(auto goal:{xy{2016,1536},xy{2016,400}}){
  for(auto u:army){a.action_select(0,u);assert(a.action_order(0,a.get_order_type(Orders::Move),goal,nullptr,nullptr,false));}
  for(int i=0;i<3600;i++)x.player.next_frame();
  unsigned n=0;for(auto u:army){auto d=u->sprite->position-goal;if(d.x*d.x+d.y*d.y<320*320)++n;}
  printf("race %u from %d,%d to %d,%d arrived %u\n",race,pos.x,pos.y,goal.x,goal.y,n);fflush(stdout);assert(n==40);
 }
 }
}

static void expansion_response(const char* root,const char* map){
for(unsigned race: {0u,1u,2u}){
 Fixture x(root,map,race);
 detail::BattleAI ai; MatchSetup setup;setup.enabled=true;setup.difficulty=AiDifficulty::medium;setup.races[0]=setup.races[1]=int(race);ai.configure(setup);
 auto pos=x.base[1]->sprite->position;
 bool expanded=false;unsigned aa=0,air=0;
 for(unsigned i=0;i<36000;++i){
  // Introduce three unarmed transports after the economy is established.
  if(i==18000)for(int j=0;j<3;j++){
   auto* w=x.spawn(UnitTypes::Terran_Dropship,pos+xy{192,128+32*j},0);
   w->status_flags|=unit_t::status_flag_invincible;
  }
  x.player.next_frame();ai.step(x.player);
  if(i%120)continue;
  unsigned guns=0;
  air=std::max(air,ai.tactics(1).seen_air());
  for(auto u:ptr(x.player.st().player_units[1])){
   if(x.f.unit_is(u,race==0?UnitTypes::Zerg_Hydralisk:race==1?UnitTypes::Terran_Missile_Turret:UnitTypes::Protoss_Dragoon))++guns;
   if(!expanded && x.f.ut_resource_depot(u) && x.f.u_completed(u) && u->sprite && std::abs(u->sprite->position.x-pos.x)+std::abs(u->sprite->position.y-pos.y)>400){
    printf("race %u expansion %d,%d to %d,%d f%u\n",race,pos.x,pos.y,u->sprite->position.x,u->sprite->position.y,i);expanded=true;
   }
  }
  aa=std::max(aa,guns);
 }
 printf("race%u expansion%d air%u aa%u built%u\n",race,expanded,air,aa,ai.built(1));fflush(stdout);assert(expanded && air>=3 && aa>0);
}}

int main(int argc,char** argv){assert(argc==4 || argc==5);if(argc==5 && std::string(argv[4])=="response"){expansion_response(argv[1],argv[2]);return 0;}if(argc==5 && std::string(argv[4])=="crowd"){crowd(argv[1],argv[2]);return 0;}if(argc==5){for(unsigned race:{1u,2u,0u})economy(argv[1],argv[3],race);return 0;}team_victory(argv[1],argv[2]);knowledge(argv[1],argv[2]);for(unsigned race:{1u,2u,0u})transport(argv[1],argv[3],race);
 spell(argv[1],argv[2],UnitTypes::Protoss_High_Templar,TechTypes::Psionic_Storm,UnitTypes::Terran_Marine,2);
 spell(argv[1],argv[2],UnitTypes::Terran_Science_Vessel,TechTypes::Irradiate,UnitTypes::Zerg_Ultralisk,1);
 spell(argv[1],argv[2],UnitTypes::Terran_Science_Vessel,TechTypes::EMP_Shockwave,UnitTypes::Protoss_Dragoon,1);
 spell(argv[1],argv[2],UnitTypes::Zerg_Queen,TechTypes::Spawn_Broodlings,UnitTypes::Zerg_Ultralisk,0);
 spell(argv[1],argv[2],UnitTypes::Zerg_Queen,TechTypes::Ensnare,UnitTypes::Terran_Marine,0);
 spell(argv[1],argv[2],UnitTypes::Zerg_Defiler,TechTypes::Plague,UnitTypes::Terran_Marine,0);
 puts("Native sight/energy/casting and all-race island cargo arrival PASS");}
