#pragma once
#include <array>
namespace port3ds {
enum class WorkKind {none,training,construction,morph,addon,research,upgrade};
struct SelectionInfo {
 struct Upgrade {unsigned icon=~0u;int level=0;};
 bool valid=false,own=false,building=false,completed=false;
 unsigned type=0,count=0,queue_count=0,work_icon=~0u,carried_powerup=0;
 const char* name="";const char* work_name="";
 int hp=0,max_hp=0,shields=0,max_shields=0,energy=0,max_energy=0;
 int armor=0,ground_damage=0,air_damage=0,kills=0;
 int armor_level=0,shield_level=0,ground_level=0,air_level=0;bool ground_weapon=false,air_weapon=false;
 int supply_used=0,supply_provided=0,supply_total=0;
 // Second line of the panel, whichever applies.
 bool resource=false,minerals=false;int resource_left=0,assigned=0;      // Minerals or gas.
 int ammo=0,max_ammo=0;bool interceptors=false;            // Carrier, Reaver.
 int passengers=0,space_used=0,space_total=0;              // Transports, Bunker.
 int remaining=0,total=0;WorkKind work=WorkKind::none;
 std::array<unsigned,5> queue{{~0u,~0u,~0u,~0u,~0u}};
 std::array<Upgrade,4> upgrades{};unsigned upgrade_count=0;
};
// A busy building shows its five cancellable queue entries in one row. Idle
// units use the same row for four native-size upgrade icons.
struct ProductionPanel {
 struct Cell{int x,y,w,h;};
 static Cell cell(unsigned slot){return {79+int(slot)*30,198,29,29};}
 static int hit(int x,int y,const SelectionInfo& info){
  if(!info.valid || info.count!=1 || !info.own || info.work==WorkKind::none || info.work==WorkKind::construction)return -1;
  const unsigned count=info.work==WorkKind::training?info.queue_count:1;
  for(unsigned i=0;i<count && i<5;++i){const auto c=cell(i);if(x>=c.x && y>=c.y && x<c.x+c.w && y<c.y+c.h)return int(i);}return -1;
 }
};
}
