#pragma once
#include "engine.h"
#include "frontend.h"
namespace port3ds {
struct ResultScreen {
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
 static const char* race(unsigned value){return value==0?"zerg":value==2?"protoss":"terran";}
 static unsigned next_mission(unsigned scenario,bool won,const std::string& filename){
  return won?campaign::next_after(campaign::index(scenario),filename):~0u;
 }
};
}
