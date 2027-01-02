#pragma once
#include "menu_page.h"
#include <cstdint>
#include <cstdio>
#include <cstring>
namespace port3ds {
// The same choices as the Mac client. Indices follow its settings file.
struct Gameplay {
 enum Key { Production, Batch, SmartCast, Subgroups, Workers, Idle, Army, Groups, Cooldowns, Range, Grid, Traffic, Labels, Overview,
  Split, Routes, Construction, Alerts, Progress, Aim, GridKeys, Rapid, Transport,
  Repair, Cast, Replace, Train, Heal, Siege, IdleArmy, Sort, Danger, Overkill, Balance, Count };
 static const char* label(int i){
  static const char* labels[]={"Multi-building production","Train five at once","Smart casting","Cycle unit types","Worker counts",
   "Idle workers","Select whole army","Control group bar","Ability cooldowns","Defense range","Placement grid","Squad movement","Command badges",
   "Production overview","Separate Drone rally","Rally waypoints","Distribute construction","Event notifications","Building progress",
   "Spell area and range","","","Transport unloading","SCV auto repair","Ability auto-cast","Replace lost workers","Repeat training",
   "Prioritize wounded","Tank positioning","Idle army button","","Target nearby threats","Avoid overkill","Balance workers"};
  return labels[i];
 }
 static constexpr std::uint64_t standard=((1ull<<Repair)-1) & ~((1ull<<GridKeys)|(1ull<<Rapid));
 std::uint64_t flags=standard;
 unsigned health=0,movement=1; // 0 Classic, 1 Improved, 2 Modern; the Mac default
 static const char* movements(int i){static const char* names[]={"Classic","Improved","Modern"};return names[i];}
 static const char* bars(int i){static const char* names[]={"Selected","Damaged only","Always","Never"};return names[i];}
 bool operator[](Key key)const{return flags>>key&1;}
 // Bits of Engine::control(automation).
 unsigned automation()const{
  static const Key keys[]={Split,Repair,Cast,Replace,Train,Heal,Siege,Danger,Overkill,Balance};
  unsigned bits=0;
  for(unsigned i=0;i<10;++i)if((*this)[keys[i]])bits|=1u<<i;
  return bits;
 }
};
struct Settings {
 unsigned language=0,music=100,effects=100,speed=6,pointer=3,scroll=3,frame_rate=0;
 bool portraits=true,auto_replay=false,fast_cpu=true;
 std::string name="Player";
 Gameplay gameplay;
 const char* tr(const char* en,const char* lt)const{return language==1?lt:en;}
 static const char* speed_name(unsigned s){
  static const char* n[]={"Slowest","Slower","Slow","Normal","Fast","Faster","Fastest"};
  return n[std::min(6u,s)];
 }
 // Milliseconds of one game tick, as in the original.
 static unsigned tick_ms(unsigned s){static const unsigned ms[]={167,111,83,67,56,48,42};return ms[std::min(6u,s)];}
 std::uint64_t game_time(std::uint64_t elapsed)const{return speed>=6?elapsed:elapsed*42/tick_ms(speed);}
 static float rate(unsigned level){return .4f+.2f*level;} // 1 at the default level 3
 // Unknown lines belong to the frontend.
 bool read(const char* line){
  char key[24];unsigned long long v;
  if(!std::strncmp(line,"name=",5)){
   std::string n=line+5;while(!n.empty() && (n.back()=='\n' || n.back()=='\r'))n.pop_back();
   if(!n.empty() && n!="Player1")name=n.substr(0,24);
   return true;
  }
  if(std::sscanf(line,"%23[^=]=%llu",key,&v)!=2)return false;
  const std::string k=key;const auto bounded=[&](unsigned limit){return unsigned(std::min<unsigned long long>(v,limit));};
  if(k=="portraits")portraits=v!=0;
  else if(k=="music")music=bounded(100);
  else if(k=="effects")effects=bounded(100);
  else if(k=="language")language=v==1;
  else if(k=="speed")speed=bounded(6);
  else if(k=="pointer")pointer=bounded(6);
  else if(k=="scroll")scroll=bounded(6);
  else if(k=="framerate")frame_rate=bounded(2);
  else if(k=="autoreplay")auto_replay=v!=0;
  else if(k=="fastcpu")fast_cpu=v!=0;
  else if(k=="gameplay")gameplay.flags=v&((1ull<<Gameplay::Count)-1);
  else if(k=="healthbars")gameplay.health=bounded(3);
  else if(k=="movement")gameplay.movement=bounded(2);
  else return false;
  return true;
 }
 bool write(FILE* f)const{
  return std::fprintf(f,"name=%s\nportraits=%u\nmusic=%u\neffects=%u\nlanguage=%u\nspeed=%u\npointer=%u\nscroll=%u\nframerate=%u\nautoreplay=%u\nfastcpu=%u\ngameplay=%llu\nhealthbars=%u\nmovement=%u\n",
   name.c_str(),portraits?1:0,music,effects,language,speed,pointer,scroll,frame_rate,auto_replay?1:0,fast_cpu?1:0,
   static_cast<unsigned long long>(gameplay.flags),gameplay.health,gameplay.movement)>0;
 }
};
// The Options window, in the title menu and in a mission.
class OptionsMenu {
 Settings original_;
 int tab_=0,top_=0;
 struct Row {const char* heading;int key;};
 static const std::vector<Row>& rows(){
  using G=Gameplay;
  static const std::vector<Row> list={
   {"Economy and production",-1},{nullptr,G::Production},{nullptr,G::Batch},{nullptr,G::Workers},{nullptr,G::Idle},{nullptr,G::Overview},
   {nullptr,G::Construction},{nullptr,G::Split},{nullptr,G::Routes},
   {"Combat",-1},{nullptr,G::SmartCast},{nullptr,G::Aim},{nullptr,G::Traffic},{nullptr,G::Range},{nullptr,G::Cooldowns},{nullptr,G::Transport},
   {"Controls",-1},{nullptr,G::Army},{nullptr,G::Subgroups},
   {"Interface",-1},{nullptr,G::Labels},{nullptr,G::Groups},{nullptr,G::Grid},{nullptr,G::Progress},{nullptr,G::Alerts},{nullptr,G::IdleArmy},{nullptr,G::Count},
   {"Optional automation",-1},{nullptr,G::Repair},{nullptr,G::Cast},{nullptr,G::Replace},{nullptr,G::Train},{nullptr,G::Heal},
   {nullptr,G::Siege},{nullptr,G::Danger},{nullptr,G::Overkill},{nullptr,G::Balance}};
  return list;
 }
public:
 // Section names stand clear of the entries above and below them.
 static constexpr int view=124,row=17,heading=27;
 static int height(int i){return !rows()[i].heading?row:i?heading:heading-7;}
 static int last_top(){int t=int(rows().size()),h=0;while(t>0 && h+height(t-1)<=view)h+=height(--t);return t;}
 static int row_of(int key){for(int i=0;i<int(rows().size());++i)if(!rows()[i].heading && rows()[i].key==key)return i;return -1;}
 void reveal(int key){
  const int at=row_of(key);if(at<0)return;
  // The name of a section appears together with its first entry.
  const int first=at && rows()[at-1].heading?at-1:at;
  if(first<top_){top_=first;return;}
  int h=0;for(int i=top_;i<=at;++i)h+=height(i);
  while(h>view)h-=height(top_++);
 }
 enum Id {speed=700,pointer,scroll,music,effects,frame_rate,portraits,fast_cpu,language,name,auto_replay,cheat,developer,
  defaults=730,ok,cancel,first=750};
 enum class Result {none,changed,closed,cancelled,name,cheat,developer};
 void begin(const Settings& s,int tab=0){original_=s;tab_=tab;top_=0;}
 int tab()const{return tab_;}
 MenuPage page(const Settings& s,int key,bool in_game,bool new_3ds)const{
  MenuPage p;p.key=key;p.panel=Layer::options;
  auto tr=[&](const char* en,const char* lt){return s.tr(en,lt);};
  const char* names[]={tr("Game","Žaidimas"),tr("Speed","Greitis"),tr("Sound","Garsas"),tr("Video","Vaizdas"),tr("Profile","Profilis")};
  p.add_selector(names,tab_);
  // The contents keep clear of the red line on every side.
  constexpr int left=28,right=292,wide=right-left,first_y=42;
  auto slider=[&](int id,int y,const char* label,std::string value,unsigned level,int steps){
   p.line(label,left,y,ink::text);p.line(value,right,y,ink::light,1);
   auto& w=p.add(id,Widget::slider,{left,y+13,wide,18},"",value);w.level=int(level);w.steps=steps;
  };
  auto field=[&](int id,int y,const char* label,std::vector<std::string> names,int level){
   auto& w=p.add(id,Widget::field,{right-142,y,142,22},label,names.at(level));w.names=std::move(names);w.level=level;
   p.line(label,left,y+4,ink::text);
  };
  auto check=[&](int id,int y,std::string label,bool on,bool enabled=true){
   auto& w=p.add(id,Widget::check,{left,y,wide,18},std::move(label));w.active=on;w.enabled=enabled;
  };
  if(tab_==0){
   const auto& list=rows();
   int y=first_y;
   for(int i=top_;i<int(list.size()) && y+height(i)<=first_y+view;y+=height(i++)){
    const auto& row=list[i];
    if(row.heading){p.line(row.heading,left,y+height(i)-20,ink::section,-1,0,1,TextLine::caption);continue;}
    const int key=row.key;const auto& g=s.gameplay;
    std::string label=key==Gameplay::Count?"Health bars":Gameplay::label(key);
    auto& w=p.add(first+key,key==Gameplay::Count || key==Gameplay::Traffic?Widget::row:Widget::check,{left,y,242,OptionsMenu::row},label);
    if(key==Gameplay::Count)w.value=Gameplay::bars(g.health);
    else if(key==Gameplay::Traffic)w.value=Gameplay::movements(g.movement);
    else w.active=g[Gameplay::Key(key)];
   }
   auto next=[&](int i,int step){while(i>=0 && i<int(list.size()) && list[i].heading)i+=step;return i>=0 && i<int(list.size())?first+list[i].key:-1;};
   int last=top_,h=0;while(last<int(list.size()) && h+height(last)<=view)h+=height(last++);
   p.above=next(top_-1,-1);p.below=next(last,1);
   p.top=top_;p.bar={right-6,first_y+6,first_y+view-6,7,last_top()};
  }else if(tab_==1){
   slider(speed,44,tr("Game Speed","Žaidimo greitis"),Settings::speed_name(s.speed),s.speed,6);
   slider(pointer,88,tr("Pointer Speed","Žymeklio greitis"),std::to_string(s.pointer+1),s.pointer,6);
   slider(scroll,132,tr("Edge Scroll Speed","Slinkimo greitis"),std::to_string(s.scroll+1),s.scroll,6);
  }else if(tab_==2){
   slider(music,50,tr("Music","Muzika"),std::to_string(s.music)+"%",s.music/10,10);
   slider(effects,108,tr("Sound Effects","Garso efektai"),std::to_string(s.effects)+"%",s.effects/10,10);
   for(int y:{83,141}){p.line(tr("off","išjungta"),left,y,ink::light,-1,0,1,TextLine::small);p.line(tr("max","didžiausia"),right,y,ink::light,1,0,1,TextLine::small);}
  }else if(tab_==3){
   field(frame_rate,48,tr("Frame Rate","Kadrai"),{"Auto","60 FPS","30 FPS"},int(s.frame_rate));
   check(portraits,84,tr("Unit portraits","Vienetų portretai"),s.portraits);
   check(fast_cpu,110,tr("New 3DS full speed (804 MHz)","New 3DS visas greitis (804 MHz)"),s.fast_cpu && new_3ds,new_3ds);
   p.line(tr("3D slider zooms the battlefield.","3D slankiklis keičia mastelį."),left,144,ink::light,-1,0,1,TextLine::small);
  }else{
   field(language,46,tr("Language","Kalba"),{"English","Lietuvių"},int(s.language));
   p.line(tr("Name","Vardas"),left,78,ink::text);
   p.add(name,Widget::field,{right-142,74,142,22},"",s.name);
   check(auto_replay,104,tr("Auto-save replays","Automatiškai saugoti įrašus"),s.auto_replay);
   if(in_game){
    p.add(cheat,Widget::field,{left,134,126,24},"",tr("Cheat code...","Kodas..."));
    p.add(developer,Widget::field,{right-126,134,126,24},"",tr("Developer...","Kūrėjui..."));
   }
  }
  p.buttons({{defaults,tr("Default","Numatyti")},{ok,tr("OK","Gerai")},{cancel,tr("Cancel (B)","Atšaukti (B)")}});
  return p;
 }
 Result act(Settings& s,MenuAction a){
  const auto level=unsigned(std::max(0,a.value));
  if(a.id>=MenuPage::tab_id && a.id<MenuPage::tab_id+5){tab_=a.id-MenuPage::tab_id;top_=0;return Result::none;}
  if(a.id==MenuPage::scroll_id){top_=std::max(0,std::min(last_top(),a.value));return Result::none;}
  if(a.id==MenuPage::reveal_id){reveal(a.value-first);return Result::none;}
  if(a.id>=first && a.id<=first+Gameplay::Count){
   const int key=a.id-first;auto& g=s.gameplay;
   if(key==Gameplay::Count)g.health=(g.health+1)%4;
   else if(key==Gameplay::Traffic)g.movement=(g.movement+1)%3;
   else g.flags^=1ull<<key;
   return Result::changed;
  }
  switch(a.id){
  case speed:s.speed=std::min(6u,level);return Result::changed;
  case pointer:s.pointer=std::min(6u,level);return Result::changed;
  case scroll:s.scroll=std::min(6u,level);return Result::changed;
  case music:s.music=std::min(10u,level)*10;return Result::changed;
  case effects:s.effects=std::min(10u,level)*10;return Result::changed;
  case frame_rate:s.frame_rate=std::min(2u,level);return Result::changed;
  case portraits:s.portraits=!s.portraits;return Result::changed;
  case fast_cpu:s.fast_cpu=!s.fast_cpu;return Result::changed;
  case language:s.language=level==1;return Result::changed;
  case auto_replay:s.auto_replay=!s.auto_replay;return Result::changed;
  case name:return Result::name;
  case cheat:return Result::cheat;
  case developer:return Result::developer;
  case defaults:{const auto keep=s.name;const auto lang=s.language;s=Settings{};s.name=keep;s.language=lang;return Result::changed;}
  case ok:return Result::closed;
  case cancel:s=original_;return Result::cancelled;
  default:return Result::none;
  }
 }
};
}
