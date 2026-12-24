#pragma once
#include <algorithm>
#include <functional>
#include <cctype>
#include <cmath>
#include <string>
#include <vector>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <sys/stat.h>
#include "map_preview.h"
#include "skirmish.h"
#include "campaign_catalogue.h"
#include "../art/orbit.h"
namespace port3ds {
struct UiRect {int x,y,w,h;bool hit(int px,int py)const{return px>=x && py>=y && px<x+w && py<y+h;}};
// Native-screen geometry supplied by Figma110:789 and107:758.
// Menu buttons: drawing and touch share these rectangles.
struct MenuLayout {
 static UiRect dialog(){return {10,22,300,202};}
 static UiRect ok(){return {105,184,110,28};}
 static UiRect left(){return {36,184,116,28};}
 static UiRect right(){return {168,184,116,28};}
 static UiRect picker(){return {4,4,312,232};}
 static UiRect picker_start(){return {54,195,102,29};}
 static UiRect picker_cancel(){return {164,195,102,29};}
 static UiRect map_previous(){return {24,188,60,25};}
 static UiRect map_cancel(){return {105,188,110,25};}
 static UiRect map_next(){return {236,188,60,25};}
 static UiRect map_row(unsigned i){return {24,62+int(i)*25,272,24};}
 static UiRect option(unsigned i){return {34,76+int(i)*38,252,31};}
 static UiRect episode(unsigned i){return {65,140+int(i)*36,190,30};}
 static UiRect version(unsigned i){return {34,64+int(i)*58,252,54};}
 static UiRect custom(){return {8,24,304,171};}
 static UiRect custom_cancel(){return {18,198,130,30};}
 static UiRect custom_ok(){return {172,198,130,30};}
};
struct BriefingLayout {
 static UiRect face(unsigned slot){const UiRect slots[]={{25,144,73,67},{39,20,73,67},{134,20,73,67},{222,41,73,67}};return slots[std::min(slot,3u)];}
 static UiRect cancel(){return {112,206,96,28};}
 static UiRect start(){return {216,206,96,28};}
 static UiRect text(){return {43,52,340,163};}
};
struct Frontend {
 enum class Screen {campaign,custom};enum class Dialog {none,version,unsupported,exit,error,map_list,briefing,story,load_slots,campaign_missions,episode_complete,options};
 Screen screen=Screen::campaign;Dialog dialog=Dialog::none;
 bool brood=true,play=false,load=false,quit=false,save_failed=false;
 bool saved_notice=false,campaign_start=false;
 std::array<std::string,5> load_labels;std::array<bool,5> load_enabled{};unsigned load_requested_slot=~0u;
 unsigned episode_opening=0, episode_resume=0;
 bool episode_finished=false, campaign_finished=false, bonus_unlocked=false;
 std::vector<unsigned> mission_choices;
 orbit::Carousel cards;
 std::vector<unsigned> slots;
 std::array<SaveInfo,5> slot_info{};
 bool replay_picker=false;
 bool picking()const{return dialog==Dialog::campaign_missions || dialog==Dialog::load_slots;}
 int card_count()const{return int(dialog==Dialog::load_slots?slots.size():mission_choices.size());}
 void begin_picker(Dialog type){
  dialog=type;
  cards={};
  x=109;y=206;hover=130;
 }
 void open_slots(){
  slots.clear();
  for(unsigned i=0;i<5;++i)if(load_enabled[i])slots.push_back(i);
  begin_picker(Dialog::load_slots);
  if(slots.empty()){x=213;hover=32;}
 }
 bool chapter_completed(unsigned mission_index)const{
  for(unsigned i=0;i<campaign::count;++i)
   if(completed[i] && campaign::same_chapter(i,mission_index))return true;
  return false;
 }
 void open_episode(unsigned opening){
  episode_opening=episode_resume=opening;mission_choices.clear();
  const auto& first=campaign::missions[opening];
  unsigned current=opening;
  do {
   if(!chapter_completed(current))break;
   current=campaign::adjacent(current,1);
  } while(current!=opening);
  const auto route=campaign::route_index(next_missions[(first.brood?3:0)+first.race]);
  if(route<campaign::count && !chapter_completed(route) &&
     (route>=current || campaign::bonus(campaign::missions[route])))current=route;
  episode_finished=current==opening && chapter_completed(current);
  episode_resume=current;
  if(!first.brood && first.race==1){
   if(FILE* tutorial=std::fopen((campaign_folder()+"tutorial.brief").c_str(),"rb")){
    std::fclose(tutorial);
    mission_choices.push_back(campaign::index(campaign::tutorial_scenario));
   }
  }
  for(unsigned j=0;j<campaign::count;++j){
   const auto& entry=campaign::missions[j];
   if(entry.scenario==campaign::tutorial_scenario || entry.brood!=first.brood || entry.race!=first.race)continue;
   if(completed[j] || j==episode_resume || (campaign::bonus(entry) && bonus_unlocked))
    mission_choices.push_back(j);
  }
  begin_picker(Dialog::campaign_missions);
  if(chapter_completed(opening)){
   auto it=std::find(mission_choices.begin(),mission_choices.end(),episode_resume);
   if(it!=mission_choices.end())cards.position=cards.first=int(it-mission_choices.begin());
  }
 }
 void open_episode_complete(unsigned index){
  mission=index;const auto& entry=campaign::missions[index];
  brood=entry.brood;campaign_finished=entry.race==(brood?0u:2u);
  dialog=Dialog::episode_complete;x=160;y=157;hover=140;
 }
 void return_from_presentation(){
  const auto& current=campaign::missions[mission];
  open_episode(campaign::opening(current.brood,current.race));
 }
 unsigned mission=0;std::array<bool,campaign::count> completed{};std::array<std::string,6> next_missions{};
 std::vector<std::string> other_completed_missions;
 std::vector<std::string> briefing;std::vector<unsigned> briefing_voices;unsigned briefing_page=0;bool briefing_paginated=false;
 // Shared by pagination and drawing: top-screen text must never be clipped
 // using the old, smaller bottom-screen paragraph dimensions.
 static constexpr float briefing_font=.60f,briefing_width=340.f;
 static constexpr unsigned briefing_rows=9;
 std::string story,location,objectives;std::vector<std::string> story_lines;
 std::vector<unsigned> briefing_portraits,briefing_times,briefing_groups,briefing_slots;
 std::vector<std::array<unsigned,4>> briefing_cast;
 bool rich_briefing=false,briefing_done=false,briefing_loading=false,briefing_speaking=false;
 unsigned briefing_serial=0;float briefing_elapsed=0,story_scroll=0,story_pause=3;
 float briefing_entry=0,briefing_exit=0;bool briefing_started=false;
 float briefing_exit_slide()const{const float t=std::min(1.f,briefing_exit/briefing_entry_seconds),u=1-t;return 1-u*u*u;}
 static constexpr float briefing_entry_seconds=.65f;
 bool briefing_ready()const{return briefing_entry>=briefing_entry_seconds;}
 float briefing_slide()const{if(briefing_loading)return briefing_exit_slide();const float t=std::min(1.f,briefing_entry/briefing_entry_seconds),u=1-t;return u*u*u;}
 static constexpr float story_font=.62f,story_line_height=18.6f;
 static constexpr float story_width=364.f,story_view_height=204.f;
 unsigned briefing_slot()const{return !briefing_done && briefing_page<briefing_slots.size()?briefing_slots[briefing_page]:4;}
 unsigned briefing_portrait()const{return !briefing_done && briefing_page<briefing_portraits.size()?briefing_portraits[briefing_page]:110;}
 bool presentation()const{return dialog==Dialog::story || dialog==Dialog::briefing;}
 static std::string read_text(const std::string& path){std::string value;if(FILE* f=std::fopen(path.c_str(),"rb")){for(unsigned n=0;n<16384;++n){int c=std::fgetc(f);if(c==EOF)break;if(c!='\r')value+=char(c);}std::fclose(f);}return value;}
 void layout_story(const std::function<float(const char*)>& measure,float width){
  if(!story_lines.empty())return;size_t at=0;
  while(at<story.size()){
   if(story[at]=='\n'){story_lines.push_back("");++at;continue;}
   while(at<story.size() && story[at]==' ')++at;if(at>=story.size())break;
   size_t n=0,space=0;std::string line;
   while(at+n<story.size() && story[at+n]!='\n' && n<150){line+=story[at+n];if(measure(line.c_str())>width){line.pop_back();break;}if(story[at+n]==' ')space=n;++n;}
   if(!n){n=1;line=story.substr(at,1);}else if(at+n<story.size() && story[at+n]!='\n' && space){n=space;line=story.substr(at,n);}
   story_lines.push_back(line);at+=n;if(at<story.size() && story[at]=='\n')++at;
  }
 }
 void scroll_story(float delta){story_scroll=std::max(0.f,std::min(std::max(0.f,float(story_lines.size())*story_line_height-story_view_height),story_scroll+delta));story_pause=3;}
 void begin_briefing(bool entrance=true){dialog=Dialog::briefing;x=270;y=194;hover=116;briefing_page=0;briefing_done=briefing.empty();briefing_elapsed=0;briefing_exit=0;briefing_started=false;briefing_entry=entrance?0:briefing_entry_seconds;++briefing_serial;}
 void replay_briefing(){if(rich_briefing && !briefing_loading && dialog==Dialog::briefing && briefing_ready())begin_briefing(false);}
 void update_presentation(float dt,bool speaking,bool voice_active=false){
  if(dialog==Dialog::story){story_pause=std::max(0.f,story_pause-dt);if(!story_pause)story_scroll=std::min(std::max(0.f,float(story_lines.size())*story_line_height-story_view_height),story_scroll+dt*9);}
  if(!rich_briefing || dialog!=Dialog::briefing)return;
  if(!briefing_ready()){briefing_entry=std::min(briefing_entry_seconds,briefing_entry+dt);return;}
  if(briefing_loading){briefing_exit=std::min(briefing_entry_seconds,briefing_exit+dt);if(briefing_exit>=briefing_entry_seconds)play=true;return;}
  if(briefing_done)return;
  if(speaking)briefing_started=true;
  if(!briefing_started)return;
  briefing_elapsed+=dt;
  const unsigned ms=briefing_page<briefing_times.size()?briefing_times[briefing_page]:5000;
  const bool continuation=briefing_page+1<briefing_groups.size() && briefing_groups[briefing_page]==briefing_groups[briefing_page+1];
  if(briefing_elapsed>=ms/1000.f && (continuation || (!speaking && !voice_active))){briefing_elapsed=0;briefing_started=false;if(++briefing_page>=briefing.size())briefing_done=true;}
 }
 unsigned briefing_sound()const{return !briefing_done && briefing_page<briefing_voices.size()?briefing_voices[briefing_page]:0;}
 // The renderer supplies real font widths, so no spoken paragraph is cut by
 // the dialog's line limit. Continuation pages retain the same voice ID.
 void paginate_briefing(const std::function<float(const char*)>& measure,float width,unsigned rows){
  if(briefing_paginated || !rows)return;
  std::vector<std::string> pages;std::vector<unsigned> voices,portraits,times,groups,slots;std::vector<std::array<unsigned,4>> casts;
  for(unsigned i=0;i<briefing.size();++i){const unsigned voice=i<briefing_voices.size()?briefing_voices[i]:0;const auto begin=pages.size();const char* at=briefing[i].c_str();std::string page;unsigned line_count=0;
   while(*at){while(*at==' ' || *at=='\n' || *at=='\r')++at;if(!*at)break;std::string line;unsigned n=0,space=0;
    while(at[n] && at[n]!='\n' && n<150){line+=at[n];if(measure(line.c_str())>width){line.pop_back();break;}if(at[n]==' ')space=n;++n;}
    if(!n){line.assign(1,*at);n=1;}else if(at[n] && at[n]!='\n' && space){n=space;line.assign(at,n);}
    if(!page.empty())page+='\n';page+=line;at+=n;
    if(++line_count==rows && !rich_briefing){pages.push_back(page);voices.push_back(voice);page.clear();line_count=0;}
   }
   if(!page.empty()){pages.push_back(page);voices.push_back(voice);}
   const auto count=pages.size()-begin;
   for(unsigned n=0;n<count;++n){groups.push_back(i);slots.push_back(i<briefing_slots.size()?briefing_slots[i]:3);casts.push_back(i<briefing_cast.size()?briefing_cast[i]:std::array<unsigned,4>{{110,110,110,i<briefing_portraits.size()?briefing_portraits[i]:110}});portraits.push_back(i<briefing_portraits.size()?briefing_portraits[i]:110);const unsigned original=i<briefing_times.size()?briefing_times[i]:5000;times.push_back(std::max(4000u,unsigned(original/std::max(size_t(1),count))));}
  }
  briefing.swap(pages);briefing_voices.swap(voices);briefing_portraits.swap(portraits);briefing_times.swap(times);briefing_groups.swap(groups);briefing_slots.swap(slots);briefing_cast.swap(casts);briefing_page=0;briefing_paginated=true;
 }

 unsigned race=1,speed=4,game_type=0,subtype=0,scroll=0,selected_map=0;
 std::array<unsigned,2> ai{{3,3}};
 unsigned difficulty=0;bool show_portraits=true;unsigned music_volume=100,effects_volume=100;
 static constexpr unsigned row_count=6;
 bool custom_row_enabled(unsigned row)const{return row<2 || (game_type!=2 && (row<3 || row==5 || ai_available(row-3)));}
 static int row_y(unsigned row){return 51+int(row)*23;}
 char error[192]{};
 bool leaving=false;Screen destination=Screen::campaign;
 MapPreview preview;bool preview_dirty=true;float transition=1;
 float x=160,y=214;int hover=-1;
 std::string directory,base,settings,user_root,asset_root;
 std::string campaign_folder()const{return asset_root.empty()?base+"/../campaign/":asset_root+"campaign/";}
 std::string progress_path()const{return (user_root.empty()?base+"/../":user_root)+"campaign/progress.cfg";}
 struct Map{std::string name;bool folder;std::string root;};std::vector<Map> maps;
 static const char* race_name(unsigned r){return r==0?"Zerg":r==2?"Protoss":"Terran";}
 unsigned scenario()const{if(campaign_start)return campaign::missions[mission].scenario;return race==0?15:race==2?13:4;}
 unsigned capacity()const{return preview.valid?std::min(3u,preview.players):0;}
 bool ai_available(unsigned i)const{return capacity()>i+1;}
 const char* ai_name(unsigned i)const{return !ai_available(i) || ai[i]==4?"Off":ai[i]==3?"Random":race_name(ai[i]);}
 std::string map_path()const{if(campaign_start)return campaign_folder()+campaign::missions[mission].key+".chk";return selected_map<maps.size()?(maps[selected_map].root.empty()?directory:maps[selected_map].root)+"/"+maps[selected_map].name:"";}
 MatchSetup match(unsigned seed)const{MatchSetup m;if(campaign_start)return m;m.enabled=true;m.game_type=game_type;if(game_type==0)m.teams={{0,1,1}};m.difficulty=difficulty?AiDifficulty::medium:AiDifficulty::easy;m.races[0]=int(race);for(unsigned i=0;i<2;++i){seed=seed*1664525u+1013904223u;m.races[i+1]=!ai_available(i) || ai[i]==4?-1:ai[i]==3?int((seed>>16)%3):int(ai[i]);}return m;}
 // Title menu (Screen::campaign): the six
 // episodes three at a time (the chevrons slide to the other three) and
 // Load / Play Custom / Options. Ids: episodes 150-155, chevrons 156/157,
 // Load 5, Play Custom 3, Options 4.
 unsigned page=0,language=0;float page_pos=0;
 std::array<UiRect,3> title_buttons{{{16,186,86,30},{106,186,108,30},{218,186,86,30}}};
 const char* tr(const char* en,const char* lt)const{return language==1?lt:en;}
 static unsigned episode_race(unsigned e){static const unsigned r[]={1,0,2,2,1,0};return r[e%6];}
 static int episode_center(unsigned slot){return 160+(int(slot%3)-1)*93;}
 static UiRect episode_rect(unsigned slot){return {episode_center(slot)-49,20,98,146};}
 static UiRect chevron_rect(bool next){return next?UiRect{288,54,32,64}:UiRect{0,54,32,64};}
 float eased_page()const{const float t=std::max(0.f,std::min(1.f,page_pos));return t*t*(3-2*t);}
 void navigate(Screen to){if(leaving || transition<1 || screen==to)return;destination=to;leaving=true;transition=1;}
 void advance(float dt){
  cards.advance(dt);
  page_pos=page_pos<page?std::min(float(page),page_pos+dt/.38f):std::max(float(page),page_pos-dt/.38f);
  if(leaving){transition=std::max(0.f,transition-dt/.38f);if(transition<.00001f){screen=destination;leaving=false;transition=0;if(screen==Screen::custom)preview_dirty=true;}}
  else transition=std::min(1.f,transition+dt/.38f);
 }
 float slide()const{float left=1-transition;return left*left*left;}
 void scan(){
  preview_dirty=true;
  maps.clear();scroll=selected_map=0;
  std::function<void(const std::string&,const std::string&,unsigned)> visit=[&](const std::string& root,const std::string& prefix,unsigned depth){
   if(depth>8 || maps.size()>=256)return;
   if(auto* d=opendir((root+"/"+prefix).c_str())){while(auto* e=readdir(d)){
    std::string n=e->d_name;if(n.empty() || n[0]=='.')continue;struct stat st{};const auto relative=prefix+n;
    if(stat((root+"/"+relative).c_str(),&st))continue;
    if(S_ISDIR(st.st_mode)){visit(root,relative+"/",depth+1);continue;}
    const auto dot=n.find_last_of('.');std::string ext=dot==std::string::npos?"":n.substr(dot);for(auto& c:ext)c=char(std::tolower(static_cast<unsigned char>(c)));
    if(S_ISREG(st.st_mode) && (ext==".scx" || ext==".scm" || ext==".chk") && maps.size()<256){
     const auto existing=std::find_if(maps.begin(),maps.end(),[&](const Map& map){return map.name==relative;});
     if(existing==maps.end())maps.push_back({relative,false,root});
    }
   }closedir(d);}
  };visit(directory,"",0);if(directory!=base)visit(base,"",0);
  std::sort(maps.begin(),maps.end(),[](const Map& a,const Map& b){return a.folder!=b.folder?a.folder>b.folder:a.name<b.name;});
 }
 void init(const char* root,const char* userdata=nullptr){asset_root=root;base=asset_root+"maps";directory=base;user_root=userdata?userdata:root;settings=user_root+"player1.cfg";
  // Installed bundles keep authored assets read-only; user-added custom maps
  // and all profile/progress files remain on the SD card.
  if(userdata){const auto custom=user_root+"maps";if(auto* dir=opendir(custom.c_str())){closedir(dir);directory=custom;}}
  if(FILE* f=std::fopen(settings.c_str(),"r")){unsigned v,r;if(std::fscanf(f,"OPENBW_PROFILE1\nversion=%u\nrace=%u",&v,&r)==2){brood=v==1;race=r<3?r:1;}char line[128];while(std::fgets(line,sizeof line,f)){unsigned value;if(std::sscanf(line,"difficulty=%u",&value)==1)difficulty=value==1?1:0;if(std::sscanf(line,"portraits=%u",&value)==1)show_portraits=value!=0;if(std::sscanf(line,"music=%u",&value)==1)music_volume=std::min(100u,value);if(std::sscanf(line,"effects=%u",&value)==1)effects_volume=std::min(100u,value);if(std::sscanf(line,"language=%u",&value)==1)language=value==1?1:0;}std::fclose(f);}else save();page=brood?1:0;page_pos=float(page);scan();
  if(FILE* progress=std::fopen(progress_path().c_str(),"r")){
   char line[80];
   while(std::fgets(line,sizeof line,progress)){
    std::string entry=line;
    while(!entry.empty() && (entry.back()=='\n' || entry.back()=='\r'))entry.pop_back();
    if(entry=="dark-origin-unlocked=1")bonus_unlocked=true;
    else if(entry.compare(0,5,"next=")==0){
     const auto route=entry.substr(5);
     const auto episode=campaign::key_episode(route);
     if(episode<next_missions.size())next_missions[episode]=route;
    }else if(entry.size()>2 && entry.compare(entry.size()-2,2,"=1")==0){
     const auto key=entry.substr(0,entry.size()-2);
     const auto index=key=="terran"?0u:campaign::key_index(key);
     if(index<campaign::count)completed[index]=true;
     else if(campaign::key_episode(key)<next_missions.size() &&
             std::find(other_completed_missions.begin(),other_completed_missions.end(),key)==other_completed_missions.end())
      other_completed_missions.push_back(key);
    }
   }
   std::fclose(progress);
  }
 }
 bool complete_mission(unsigned scenario,const std::string& filename){
  const auto i=campaign::index(scenario);
  if(i>=campaign::count)return false;
  auto done=completed;
  auto routes=next_missions;
  done[i]=true;
  const auto& entry=campaign::missions[i];
  const auto episode=(entry.brood?3:0)+entry.race;
  const auto next=campaign::next_after(i,filename);
  const auto selected_bonus=campaign::index(campaign::dark_origin_scenario);
  const auto saved_route=campaign::route_index(routes[episode]);
  const bool unlocked=bonus_unlocked || campaign::route_index(routes[3])==selected_bonus ||
    (scenario==campaign::reckoning_scenario && next==selected_bonus);
  // Keep the episode's furthest resume point when an older save or another
  // deployment of a completed chapter is played again.
  if(scenario!=campaign::tutorial_scenario && !chapter_completed(i) &&
     (saved_route>=campaign::count || saved_route<=i) &&
     (!campaign::bonus(entry) || saved_route==i))
   routes[episode]=next<campaign::count?campaign::missions[next].key:"";
  const auto path=progress_path(),temp=path+".tmp";
  FILE* out=std::fopen(temp.c_str(),"w");
  if(!out)return false;
  bool ok=std::fprintf(out,"OPENBW_CAMPAIGN1\n")>0;
  for(unsigned j=0;j<done.size();++j)
   ok=(std::fprintf(out,"%s=%u\n",campaign::missions[j].key,done[j]?1:0)>0)&&ok;
  for(const auto& key:other_completed_missions)ok=(std::fprintf(out,"%s=1\n",key.c_str())>0)&&ok;
  for(const auto& route:routes)if(!route.empty())ok=(std::fprintf(out,"next=%s\n",route.c_str())>0)&&ok;
  if(unlocked)ok=(std::fprintf(out,"dark-origin-unlocked=1\n")>0)&&ok;
  const bool closed=std::fclose(out)==0;
  if(!ok || !closed || std::rename(temp.c_str(),path.c_str()))return false;
  completed=done;
  next_missions=routes;
  bonus_unlocked=unlocked;
  return true;
 }
 void save(){
  const auto temp=settings+".tmp";FILE* f=std::fopen(temp.c_str(),"w");if(!f){save_failed=true;return;}
  const bool ok=std::fprintf(f,"OPENBW_PROFILE1\nversion=%u\nrace=%u\nname=Player1\ndifficulty=%u\nportraits=%u\nmusic=%u\neffects=%u\nlanguage=%u\n",brood?1:0,race,difficulty,show_portraits?1:0,music_volume,effects_volume,language)>0;
  const bool closed=std::fclose(f)==0;save_failed=!ok || !closed || std::rename(temp.c_str(),settings.c_str())!=0;
 }
 void stick(int dx,int dy,float dt){
  if(dialog==Dialog::story){if(std::abs(dy)>20)scroll_story(-dy*dt);advance(dt);return;}
  auto axis=[](int v){return std::abs(v)<=20?0.f:std::copysign(std::min(1.f,(std::abs(v)-20)/136.f),float(v));};x=std::max(0.f,std::min(319.f,x+axis(dx)*190*dt));y=std::max(0.f,std::min(239.f,y-axis(dy)*190*dt));advance(dt);hover=hit(int(x),int(y));}
 int hit(int px,int py)const{
  if(leaving || transition<1)return -1;
  if(picking()){
   if(MenuLayout::picker_cancel().hit(px,py))return 32;
   if(!card_count())return -1;
   if(MenuLayout::picker_start().hit(px,py))return 130;
   if(py<43 || py>119)return -1;
   if(px<32)return cards.first?136:-1;
   if(px>=288)return cards.first+1<card_count()?137:-1;
   const int index=int(std::floor(cards.position+(px-32)/86.f));
   return index<card_count()?170+index:-1;
  }
  if(dialog==Dialog::episode_complete){
   if(MenuLayout::episode(0).hit(px,py))return 140;
   if(!campaign_finished && MenuLayout::episode(1).hit(px,py))return 141;
   return -1;
  }
  if(dialog==Dialog::story)return -1;
  if(dialog==Dialog::briefing && rich_briefing){if(!briefing_ready())return -1;if(BriefingLayout::cancel().hit(px,py))return 111;if(BriefingLayout::start().hit(px,py))return 116;const bool zerg=campaign::play_race(campaign::missions[mission])==0;return UiRect{208,zerg?97:118,112,zerg?143:122}.hit(px,py)?116:-1;}
  if(dialog==Dialog::briefing){if(campaign::adjacent(mission,1)!=mission){if(UiRect{15,30,24,24}.hit(px,py))return 112;if(UiRect{281,30,24,24}.hit(px,py))return 113;}if(UiRect{178,198,124,28}.hit(px,py))return 110;return UiRect{18,198,124,28}.hit(px,py)?111:-1;}
  if(dialog==Dialog::map_list){
   for(unsigned i=0;i<5;++i)if(scroll+i<maps.size() && MenuLayout::map_row(i).hit(px,py))return 70+i;
   if(MenuLayout::map_previous().hit(px,py))return 90;if(MenuLayout::map_next().hit(px,py))return 91;
   return MenuLayout::map_cancel().hit(px,py)?32:-1;
  }
  if(dialog==Dialog::version){if(MenuLayout::version(0).hit(px,py))return 30;if(MenuLayout::version(1).hit(px,py))return 31;if(MenuLayout::ok().hit(px,py))return 32;return -1;}
  if(dialog==Dialog::unsupported || dialog==Dialog::error)return MenuLayout::ok().hit(px,py)?32:-1;
  if(dialog==Dialog::exit){if(MenuLayout::left().hit(px,py))return 33;return MenuLayout::right().hit(px,py)?32:-1;}
  if(dialog==Dialog::options){if(MenuLayout::option(1).hit(px,py))return 162;if(MenuLayout::option(0).hit(px,py))return 161;return MenuLayout::ok().hit(px,py)?32:-1;}
  if(screen==Screen::campaign){
   static const int ids[]={5,3,4};for(unsigned i=0;i<3;++i)if(title_buttons[i].hit(px,py))return ids[i];
   if(page_pos!=float(page))return -1;
   if(chevron_rect(page==0).hit(px,py))return page==0?156:157;
   for(unsigned i=0;i<3;++i)if(episode_rect(i).hit(px,py))return int(150+page*3+i);
  }else{
   if(transition<1)return -1;

   for(unsigned row=0;row<row_count;++row){if(!custom_row_enabled(row))continue;
    if(UiRect{112,row_y(row)-3,23,20}.hit(px,py))return 40+row*2;
    if(UiRect{277,row_y(row)-3,23,20}.hit(px,py))return 41+row*2;
    if(UiRect{139,row_y(row)-3,135,20}.hit(px,py))return row==1?60:41+row*2;
   }
   if(MenuLayout::custom_cancel().hit(px,py))return 13;
   if(MenuLayout::custom_ok().hit(px,py))return 10;
  }return -1;
 }
 void open_briefing(unsigned index){mission=index;briefing.clear();briefing_voices.clear();briefing_portraits.clear();briefing_times.clear();briefing_groups.clear();briefing_cast.clear();briefing_slots.clear();story.clear();story_lines.clear();location.clear();objectives.clear();rich_briefing=briefing_done=briefing_loading=false;story_scroll=0;story_pause=3;briefing_elapsed=0;briefing_page=0;++briefing_serial;briefing_paginated=false;const auto path=campaign_folder()+campaign::missions[mission].key+".brief";FILE* file=std::fopen(path.c_str(),"rb");
    if(!file){std::snprintf(error,sizeof error,"Mission data for \"%s\" (%s) is missing. Prepare the campaign package again.",campaign::missions[mission].title,campaign::missions[mission].key);dialog=Dialog::error;return;}
    std::string page;for(unsigned n=0;n<16384;++n){int c=std::fgetc(file);if(c==EOF){if(!page.empty())briefing.push_back(page);break;}if(c=='\f'){briefing.push_back(page);page.clear();}else if(c=='\r'){}else if(c>=32 || c=='\n')page+=char(c);}std::fclose(file);
    if(briefing.empty()){std::snprintf(error,sizeof error,"Campaign briefing is empty.");dialog=Dialog::error;return;}
    briefing_voices.assign(briefing.size(),0);if(FILE* voices=std::fopen((path+"-audio").c_str(),"r")){for(auto& id:briefing_voices){unsigned value=0;if(std::fscanf(voices,"%u",&value)!=1)break;if(value>=1200 && value<2300)id=value;}std::fclose(voices);}
    const auto stem=campaign_folder()+campaign::missions[mission].key;
    story=read_text(stem+".intro");location=read_text(stem+".location");
    if(!story.empty()){if(FILE* meta=std::fopen((stem+".brief-info").c_str(),"r")){
      std::vector<std::string> spoken;std::vector<unsigned> voices;bool valid=true;FILE* cast_file=std::fopen((stem+".brief-cast").c_str(),"r");
      for(unsigned i=0;i<briefing.size();++i){unsigned type,portrait,ms;if(std::fscanf(meta,"%u%u%u",&type,&portrait,&ms)!=3){valid=false;break;}
       std::array<unsigned,4> cast{{110,110,110,portrait}};unsigned slot=3;
       if(cast_file && std::fscanf(cast_file,"%u%u%u%u%u",&cast[0],&cast[1],&cast[2],&cast[3],&slot)!=5){valid=false;break;}
       if(type==4){if(!objectives.empty())objectives+='\n';objectives+=briefing[i];}
       else {briefing_cast.push_back(cast);briefing_slots.push_back(slot);spoken.push_back(briefing[i]);voices.push_back(briefing_voices[i]);briefing_portraits.push_back(portrait);briefing_times.push_back(std::max(4000u,std::min(ms,120000u)));}}
      if(cast_file)std::fclose(cast_file);std::fclose(meta);if(valid){briefing.swap(spoken);briefing_voices.swap(voices);rich_briefing=true;}
    }}
    briefing_started=false;
    dialog=rich_briefing?Dialog::story:Dialog::briefing;x=240;y=215;if(rich_briefing)hover=-1;
 }
 void activate(int id){
  if(id<0 || leaving || transition<1)return;
  if(picking()){
   if(id==32){back();return;}
   if(dialog==Dialog::load_slots && id>=120 && id<125 && load_enabled[id-120]){
    load_requested_slot=id-120;
    return;
   }
   if(!card_count())return;
   if(id==130){
    if(dialog==Dialog::load_slots)load_requested_slot=slots[cards.first];
    else open_briefing(mission_choices[cards.first]);
   }else if(id==136 || id==137)cards.select(cards.first+(id==136?-1:1),card_count());
   else if(id>=170 && id<170+card_count())cards.select(id-170,card_count());
   return;
  }
  if(dialog==Dialog::episode_complete){
   if(id==140 && !campaign_finished){
    const unsigned current_race=campaign::missions[mission].race;
    const unsigned next_race=brood?(current_race==2?1:0):(current_race==1?0:2);
    open_episode(campaign::opening(brood,next_race));
   }
   else if(id==140 || id==141)dialog=Dialog::none;
   return;
  }
  if(dialog==Dialog::story){if(id==112 || id==113)open_briefing(campaign::adjacent(mission,id==112?-1:1));else if(id==115 || id==110)begin_briefing();else if(id==111)return_from_presentation();return;}
  if(dialog==Dialog::briefing && rich_briefing){if(briefing_loading)return;if(id==111)return_from_presentation();else if(briefing_ready() && id==116){briefing_loading=true;briefing_exit=0;campaign_start=true;play=false;}return;}
  if(dialog==Dialog::briefing){if(id==112 || id==113){open_briefing(campaign::adjacent(mission,id==112?-1:1));return;}if(id==110){if(briefing_page+1<briefing.size()){++briefing_page;briefing_started=false;}else {dialog=Dialog::none;campaign_start=true;play=true;}}else if(id==111)back();return;}
  if(dialog==Dialog::map_list){if(id>=70 && id<75 && scroll+unsigned(id-70)<maps.size()){selected_map=scroll+unsigned(id-70);preview_dirty=true;dialog=Dialog::none;}else if(id==90 || id==91){if(id==90)scroll=scroll>=5?scroll-5:0;else if(scroll+5<maps.size())scroll+=5;}else if(id==32)dialog=Dialog::none;return;}
  if(dialog==Dialog::options){if(id==162){replay_picker=true;load=true;}else if(id==161){language=1-language;save();}else if(id==32)dialog=Dialog::none;return;}
  if(dialog!=Dialog::none){if(dialog==Dialog::version && (id==30 || id==31)){brood=id==31;save();dialog=Dialog::none;}else if(id==33 && dialog==Dialog::exit)quit=true;else if(id==32)dialog=Dialog::none;return;}
  if(screen==Screen::campaign){if(id==5){replay_picker=false;load=true;}else if(id>=150 && id<156){
   const unsigned e=unsigned(id-150);brood=e>=3;save();
   open_episode(campaign::opening(brood,episode_race(e)));
  }else if(id==156 || id==157){page=id==156?1:0;const auto r=episode_rect(1);x=float(r.x+r.w/2);y=float(r.y+r.h/2);}
  else if(id==3){campaign_start=false;navigate(Screen::custom);}else if(id==4){dialog=Dialog::options;x=160;y=93;hover=161;}}
  else if(id==60){scroll=selected_map/5*5;dialog=Dialog::map_list;x=160;y=77+(selected_map-scroll)*24;}
  else if(id>=40 && id<52)adjust(unsigned(id-40)/2,id%2?1:-1);
  else if(id==10 && preview.valid && selected_map<maps.size() && !maps[selected_map].folder){save();play=true;}
  else if(id==13)navigate(Screen::campaign);

 }
 void adjust(unsigned row,int direction){
  auto cycle=[&](unsigned value,unsigned count){return (value+count+direction)%count;};
  if(!custom_row_enabled(row))return;
  if(row==0)game_type=cycle(game_type,3);
  else if(row==1){
   if(maps.empty())return;unsigned index=selected_map;
   for(unsigned n=0;n<maps.size();++n){index=cycle(index,unsigned(maps.size()));if(!maps[index].folder){selected_map=index;preview_dirty=true;break;}}
  }else if(row==2){race=cycle(race,3);save();}
  else if(row<5 && ai_available(row-3))ai[row-3]=cycle(ai[row-3],5);
  else if(row==5){difficulty=cycle(difficulty,2);save();}
 }
 void direction(unsigned direction){
  if(picking()){
   if(!card_count()){x=215;y=209;hover=32;return;}
   if(direction==1 || direction==3)activate(direction==1?137:136);
   else if(direction==2 && y>180){cards.select(0,card_count());x=72;y=80;hover=131;return;}
   x=105;y=209;hover=130;return;
  }
  if(dialog==Dialog::options){
   int row=hover==162?1:hover==32?2:0;
   row=(row+(direction==0 || direction==3?2:1))%3;
   x=160;y=row==0?91:row==1?129:198;hover=hit(int(x),int(y));return;
  }
  if(dialog==Dialog::episode_complete){if(!campaign_finished){const bool first=y<175;x=160;y=first?191:155;hover=first?141:140;}return;}
  if(dialog==Dialog::story){if(direction==0 || direction==2)scroll_story(direction==0?-36:36);return;}
  if(dialog==Dialog::briefing && rich_briefing)return;
  if(dialog==Dialog::briefing && (direction==1 || direction==3)){activate(direction==1?113:112);return;}
  if(screen==Screen::custom && dialog==Dialog::map_list && !leaving && transition==1){
   if(maps.empty())return;
   if(direction==1 || direction==3){activate(direction==1?91:90);x=160;y=74;}
   else {unsigned row=y<62 || y>=187?0:unsigned(y-62)/25;unsigned index=std::min(scroll+row,unsigned(maps.size()-1));index=(index+maps.size()+(direction==0?-1:1))%maps.size();scroll=index/5*5;x=160;y=74+(index-scroll)*25;}
   hover=hit(int(x),int(y));return;
  }
  if(screen==Screen::campaign && dialog==Dialog::none && !leaving && transition==1){
   // Title menu: left/right along the episodes (sliding to the other page)
   // or the buttons, up/down between the two rows.
   static const int order[]={5,3,4};
   int at=-1;for(int i=0;i<3;++i)if(hover==order[i])at=i;
   auto focus=[&](UiRect r){x=float(r.x+r.w/2);y=float(r.y+r.h/2);};
   const unsigned episode=hover>=150 && hover<156?unsigned(hover-150):page*3+1;
   if(direction==1 || direction==3){const int d=direction==1?1:-1;
    if(at>=0)focus(title_buttons[std::max(0,std::min(2,at+d))]);
    else {const int e=std::max(0,std::min(5,int(episode)+d));page=unsigned(e)/3;focus(episode_rect(unsigned(e)%3));}
   }else if(direction==2){
    if(at<0)focus(title_buttons[episode%3]);
   }else if(direction==0 && at>=0){
    focus(episode_rect(unsigned(at)));
   }
   hover=hit(int(x),int(y));return;
  }
  if(screen!=Screen::custom || dialog!=Dialog::none || leaving || transition<1)return;
  unsigned row=0;float distance=999;
  for(unsigned i=0;i<row_count;++i)if(std::abs(y-row_y(i))<distance){distance=std::abs(y-row_y(i));row=i;}
  if(direction==1 || direction==3)adjust(row,direction==1?1:-1);
  else {do{row=(row+row_count+(direction==0?-1:1))%row_count;}while(!custom_row_enabled(row));x=208;y=row_y(row);}hover=hit(int(x),int(y));
 }
 void confirm(){if(picking() && (hover==131 || hover==170+cards.first)){activate(130);return;}activate(dialog==Dialog::story?115:hit(int(x),int(y)));}
 void back(){if(dialog==Dialog::load_slots && replay_picker){dialog=Dialog::options;return;}if(briefing_loading)return;if(rich_briefing && presentation()){return_from_presentation();return;}if(dialog==Dialog::briefing && briefing_page){--briefing_page;return;}if(leaving || transition<1)return;if(dialog!=Dialog::none)dialog=Dialog::none;else if(screen==Screen::custom)navigate(Screen::campaign);else dialog=Dialog::exit;}
};
}
