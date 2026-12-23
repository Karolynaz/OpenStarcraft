#pragma once
#include "engine.h"
#include "frontend.h"
namespace port3ds {
struct ResultScreen {
 static UiRect ok(){return {96,204,128,28};}
 static bool finale(unsigned scenario){
  switch(Scenario(scenario)){
  case Scenario::terran_campaign_10:
  case Scenario::zerg_campaign_10:
  case Scenario::protoss_campaign_10:
  case Scenario::bw_protoss_campaign_8:
  case Scenario::bw_terran_campaign_8:
  case Scenario::bw_zerg_campaign_10:
   return true;
  default:return false;
  }
 }
 static unsigned count(bool defeat,bool save_failed){return defeat?3:save_failed?2:1;}
 static UiRect button(unsigned choice,unsigned total){return total==1?ok():UiRect{66,232-int(total-choice)*31,188,27};}
 static const char* label(unsigned choice,bool defeat,bool save_failed){
  if(defeat){const char* labels[]={"Retry Mission","Load Game","Campaign Menu"};return labels[choice];}
  if(save_failed)return choice?"Continue without saving":"Retry Save";
  return "OK";
 }
 static int hit(int x,int y,unsigned total=1){
  for(unsigned i=0;i<total;++i)if(button(i,total).hit(x,y))return int(i);
  return -1;
 }
 static const char* race(unsigned value){return value==0?"zerg":value==2?"protoss":"terran";}
 static unsigned next_mission(unsigned scenario,bool won,const std::string& filename){
  return won?campaign::next_after(campaign::index(scenario),filename):~0u;
 }
};
}
