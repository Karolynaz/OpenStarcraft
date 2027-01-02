#pragma once
#include "frontend.h"
#include "score_table.h"
#include <array>
namespace port3ds {
// Windows of a running mission. The command card (catalogue) keeps its own
// place in the HUD; everything else is a page of the shared menu model.
struct PauseMenu {
 enum class Page {none,system,options,saves,alliances,mission,surrender,leaving,dev,ai_tests,scenarios,legacy,catalogue,result,notice};
 enum Id {
  save=500,load,options_row,alliances_row,end_mission,resume,
  restart=510,give_up,leave,previous,yes,leave_now,
  ally=520,                          // plus the player number
  dev_first=530,rows=550,
  result_first=570,result_second,result_third,
  close=590
 };
 // Facts of the match that decide what a page offers.
 struct Context {
  bool scripted=false,campaign=false,new_3ds=false,auto_camera=false,logging=false,fog=true,custom=false;
  std::vector<unsigned> players;     // Computers that can become allies.
  std::array<bool,lobby_slots> allied{};
  bool defeat=false,save_failed=false,replay_saved=false,chart=false;
  std::string result_title;
 };
 Page page=Page::none;
 MenuUi ui;OptionsMenu options;SaveMenu saves;
 std::string notice_title,notice_text;Page notice_back=Page::system;
 int result_tab=0;float bars=1;
 static bool overlay(Page p){return p!=Page::none && p!=Page::catalogue;}
 static Page back(Page p){
  switch(p){
  case Page::options:case Page::saves:case Page::alliances:case Page::mission:return Page::system;
  case Page::surrender:case Page::leaving:return Page::mission;
  case Page::dev:return Page::options;
  case Page::ai_tests:case Page::scenarios:return Page::dev;
  case Page::legacy:return Page::scenarios;
  case Page::result:return Page::result;
  default:return Page::none;
  }
 }
 void notice(std::string title,std::string text,Page after=Page::system){
  notice_title=std::move(title);notice_text=std::move(text);notice_back=after;page=Page::notice;
 }
 static const std::vector<std::pair<const char*,unsigned>>& scenario_list(bool more){
  static const std::vector<std::pair<const char*,unsigned>> first={{"All Zerg battle",10},{"Zerg laboratory",11},{"All Protoss battle",8},
   {"Protoss laboratory",9},{"All Terran battle",6},{"Terran laboratory",7},{"Player vs AI",4}};
  static const std::vector<std::pair<const char*,unsigned>> second={{"Zerg AI vs AI",14},{"Zerg player vs AI",15},{"Protoss AI vs AI",12},
   {"Protoss player vs AI",13},{"Gas AI vs AI",5},{"Marines AI vs AI",3},{"Two Marines",1},{"Manual base",2}};
  return more?second:first;
 }
 // Metal buttons of the console, centred between the title and the lower edge.
 static void stack(MenuPage& p,const std::vector<std::pair<int,std::string>>& list,int top=40,int bottom=224){
  const int n=int(list.size()),step=std::min(34,(bottom-top)/std::max(1,n));
  int y=top+(bottom-top-step*n)/2+(step-26)/2;
  for(auto& b:list){p.add(b.first,Widget::control,{74,y,172,26},b.second);y+=step;}
 }
 MenuPage build(const Settings& s,const Context& c)const{
  MenuPage p;p.key=page==Page::none || page==Page::catalogue?0:100+int(page);
  if(!p.key)return p;
  auto tr=[&](const char* en,const char* lt){return std::string(s.tr(en,lt));};
  p.panel=Layer::pause;p.title_y=19;
  switch(page){
  case Page::system:{
   p.title=tr("Game Menu","Žaidimo meniu");
   std::vector<std::pair<int,std::string>> list={{save,tr("Save Game","Išsaugoti")},{load,tr("Load Game","Įkelti")},{options_row,tr("Options","Nustatymai")}};
   if(!c.players.empty())list.push_back({alliances_row,tr("Alliances","Sąjungos")});
   list.push_back({end_mission,tr("End Mission","Baigti misiją")});
   list.push_back({resume,tr("Return (B)","Grįžti (B)")});
   stack(p,list);
   for(auto& w:p.items)w.active=w.id==options_row; // B or START returns to the battle.
   break;
  }
  case Page::mission:
   p.title=tr("End Mission","Baigti misiją");
   stack(p,{{restart,tr("Restart Mission","Kartoti misiją")},{give_up,tr("Surrender","Pasiduoti")},{leave,tr("Exit to Title","Į pradžią")},{previous,tr("Previous (B)","Atgal (B)")}});
   for(auto& w:p.items)w.active=w.id==leave;
   break;
  case Page::surrender:
   p.panel=Layer::end;p.title=tr("Surrender?","Pasiduoti?");p.title_y=64;
   p.add(yes,Widget::control,{74,104,172,26},tr("Surrender","Pasiduoti"));
   p.add(previous,Widget::control,{74,140,172,26},tr("Cancel (B)","Atšaukti (B)")).active=true;
   break;
  case Page::leaving: // The battle is lost unless it has been saved.
   p.panel=Layer::end;p.title=tr("Exit to Title?","Grįžti į pradžią?");p.title_y=64;
   p.add(leave_now,Widget::control,{74,104,172,26},tr("Exit","Išeiti"));
   p.add(previous,Widget::control,{74,140,172,26},tr("Cancel (B)","Atšaukti (B)")).active=true;
   break;
  case Page::alliances:{
   p.title=tr("Alliances","Sąjungos");
   int y=46;
   for(auto n:c.players){
    p.line("Computer "+std::to_string(n),76,y+5,ink::light);
    p.add(ally+int(n),Widget::field,{160,y,86,19},"",c.allied[n]?tr("Ally","Draugas"):tr("Enemy","Priešas"));y+=20;
   }
   p.add(close,Widget::control,{104,194,112,26},"OK");
   break;
  }
  case Page::saves:p=saves.page(100+int(page)*2+int(saves.mode),true);break;
  case Page::options:p=options.page(s,p.key,true,c.new_3ds);break;
  case Page::notice:
   p.panel=Layer::notice;p.title=notice_title;p.title_y=62;
   p.line(notice_text,160,88,ink::light,0,224,4);
   p.add(close,Widget::control,{104,156,112,26},"OK");
   break;
  case Page::dev:{
   p.title="Developer";
   const std::string names[]={"Test scenarios","AI tests",c.auto_camera?"Auto camera: on":"Auto camera: off",c.logging?"CSV log: on":"CSV log: off",
    "Reload current",c.fog?"Fog of war: on":"Fog of war: off"};
   std::vector<std::pair<int,std::string>> list;
   for(int i=0;i<6;++i)list.push_back({dev_first+i,names[i]});
   stack(p,list);break;
  }
  case Page::ai_tests:case Page::scenarios:case Page::legacy:{
   p.panel=Layer::board;p.title_y=24;
   p.title=page==Page::ai_tests?"AI tests":page==Page::scenarios?"Test scenarios":"More scenarios";
   int i=0;
   auto row=[&](const char* label){p.add(rows+i,Widget::row,{24,46+i*16,272,16},label).level=0;++i;};
   if(page==Page::ai_tests)for(auto& t:ai_observer_tests)row(t.label);
   else for(auto& t:scenario_list(page==Page::legacy))row(t.first);
   if(page==Page::scenarios)row("More scenarios...");
   p.buttons({{close,"Back (B)"}});
   break;
  }
  case Page::result:result_page(p,c);break;
  default:break;
  }
  p.rises=page!=Page::result;
  return p;
 }
 // The score table is on the upper screen; only the buttons stay below.
 // Left and right turn its pages until Down moves to the buttons.
 static UiRect result_tab_box(int i){static const int x[]={34,123,190,286},w[]={77,55,84,80};return {x[i],46,w[i],20};}
 void result_page(MenuPage& p,const Context& c)const{
  p.panel=Layer::count;p.tabs=4;p.tab=result_tab;p.tabs_first=true;
  if(c.defeat)p.buttons({{result_first,"Retry"},{result_second,"Load Game"},{result_third,"Missions"}});
  else if(c.save_failed)p.buttons({{result_first,"Retry Save"},{result_second,"Continue"}});
  else p.buttons({{result_first,c.replay_saved?"Replay Saved":"Save Replay"},{result_second,"OK"}});
  for(auto& w:p.items){
   if(!c.defeat && !c.save_failed && w.id==result_first)w.enabled=!c.replay_saved;
   w.active=w.id==(c.defeat || c.save_failed?result_first:result_second);
  }
 }
 bool select_tab(MenuAction a){
  if(a.id<MenuPage::tab_id || a.id>=MenuPage::tab_id+4)return false;
  result_tab=a.id-MenuPage::tab_id;bars=0;return true;
 }
};
}
