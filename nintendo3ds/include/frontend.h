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
#include "menu_page.h"
#include "settings.h"
#include "save_menu.h"
#include "speech_text.h"
#include "lithuanian.h"
#include "../art/orbit.h"
namespace port3ds {
namespace lang=pc::lang;
// Windows of tools/menu_layers.py; drawing and touch share these rectangles.
struct BriefingLayout {
 static UiRect face(unsigned slot){const UiRect slots[]={{25,144,73,67},{39,20,73,67},{134,20,73,67},{222,41,73,67}};return slots[std::min(slot,3u)];}
 static UiRect cancel(){return {121,204,92,26};}
 // Start is written over the planet or the crystal of the room, as on the Mac.
 static UiRect start(unsigned race){return race==0?UiRect{208,97,112,104}:UiRect{208,118,112,84};}
 static int start_x(unsigned race){return race==1?273:266;}
 static int start_y(unsigned race){return race==0?179:race==2?176:161;}
 static UiRect text(){return {38,44,324,168};}
};
// What the custom game screens edit; also kept in last-custom.txt.
struct LobbySetup {
 std::string map;
 unsigned race=1,game_type=0,funds=0,start=0,pace=0;
 std::array<int,lobby_slots> opponents;    // Race per slot, 3 random, -1 off; slot 0 is the player.
 std::array<unsigned,lobby_slots> teams,colors,levels;
 LobbySetup(){opponents.fill(3);teams.fill(1);teams[0]=0;levels.fill(0);for(unsigned i=0;i<lobby_slots;++i)colors[i]=i;}
};
struct Frontend {
 enum class Dialog {none,exit,error,map_list,lobby,briefing,story,load_slots,campaign_missions,episode_complete,options};
 enum Id {
  play_custom=3,options_button=4,load_button=5,start=10,lobby_back=13,close=32,quit_game=33,
  brief_next=110,brief_back=111,brief_previous_mission=112,brief_next_mission=113,brief_start=116,
  mission_start=130,next_episode=140,episode_menu=141,
  episodes=150,page_right=156,page_left=157,mission_rows=170,
  map_filter=820,map_mode,lobby_race=830,lobby_level=840,lobby_team=850,lobby_color=860,lobby_funds=870,lobby_start,lobby_pace,
  map_rows=1000
 };
 enum class Entry {none,name,find};
 Dialog dialog=Dialog::none;
 bool brood=true,play=false,load=false,quit=false,save_failed=false;
 bool campaign_start=false,new_3ds=false;
 Entry entry=Entry::none;      // The caller opens the keyboard and answers with entered().
 std::string load_path;        // A chosen save or replay.
 bool watch=false,load_replays=false;
 std::string save_preview;     // Map picture of the highlighted save, once it has been read.
 std::function<void(unsigned,UiRect)> picture; // Draws a mission on the top screen.
 Settings options;OptionsMenu options_menu;SaveMenu saves;
 MenuUi ui;
 unsigned episode_opening=0, episode_resume=0;
 bool episode_finished=false, campaign_finished=false, bonus_unlocked=false;
 std::vector<unsigned> mission_choices;
 int mission_row=0,mission_top=0;
 static constexpr int visible_missions=5;
 int mission_count()const{return int(mission_choices.size());}
 void select_mission(int row){
  mission_row=std::max(0,std::min(row,mission_count()-1));
  mission_top=std::max(std::min(mission_top,mission_row),std::max(0,mission_row-visible_missions+1));
 }
 const char* tr(const char* en,const char* lt)const{return options.tr(en,lt);}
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
  dialog=Dialog::campaign_missions;mission_row=mission_top=0;
  if(chapter_completed(opening)){
   auto it=std::find(mission_choices.begin(),mission_choices.end(),episode_resume);
   if(it!=mission_choices.end())select_mission(int(it-mission_choices.begin()));
  }
 }
 void open_episode_complete(unsigned index){
  mission=index;const auto& entry=campaign::missions[index];
  brood=entry.brood;campaign_finished=entry.race==(brood?0u:2u);
  dialog=Dialog::episode_complete;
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
 static constexpr float briefing_font=.60f,briefing_width=324.f;
 static constexpr unsigned briefing_rows=9;
 std::string story,location,objectives;SpeechText story_text,briefing_text;
 std::vector<unsigned> briefing_portraits,briefing_times,briefing_groups,briefing_slots;
 std::vector<std::array<unsigned,4>> briefing_cast;
 bool rich_briefing=false,briefing_done=false,briefing_loading=false,briefing_speaking=false;
 unsigned briefing_serial=0;float briefing_elapsed=0;
 int briefing_shown=-1;float briefing_shown_time=0; // The last words stay until somebody speaks.
 float story_time=0,story_tail=0,story_back=0,story_from=0;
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
  if(story_text.empty())story_text.wrap(story,width,measure);
 }
 // Whole lines rise from the lower edge of the text area. A short story rests
 // in the middle and a long one keeps moving; both leave at the top, and then
 // the picture clears. Up and down read it again.
 static constexpr float story_pace=.27f,story_speed=14,story_leave=24,story_skip=300,story_hold=2,story_fade=1.2f;
 float story_height()const{return float(story_text.lines.size())*story_line_height;}
 bool story_short()const{return story_height()<=story_view_height;}
 float story_end()const{return story_short()?(story_view_height+story_height())/2:story_height();}
 float story_gone()const{return story_height()+story_view_height;}
 float story_enter()const{return (story_end()-story_line_height)/story_speed;} // The first line is there at once.
 bool story_typing()const{return story_time<story_enter();}
 float story_lead()const{return std::max(0.f,story_end()-story_from)/story_skip;}
 float story_rest()const{return story_short()?std::max(story_hold,story_text.words*story_pace-story_enter()):0;}
 float story_away()const{return story_short()?story_leave:story_speed;}
 // How far the first line has risen above the lower edge.
 float story_offset()const{
  float at;
  if(story_typing())at=story_line_height+story_speed*story_time;
  else if(story_tail<story_lead())at=story_from+story_skip*story_tail;
  else at=story_end()+std::max(0.f,story_tail-story_lead()-story_rest())*story_away();
  return std::min(story_gone(),at)-story_back;
 }
 float story_shade()const{
  if(story_back>0 || story_typing())return 1;
  const float gone=story_lead()+story_rest()+(story_gone()-story_end())/story_away();
  return 1-std::max(0.f,std::min(1.f,(story_tail-gone)/story_fade));
 }
 void finish_story_text(){story_from=story_offset();story_time=story_enter();story_tail=0;story_back=0;}
 void scroll_story(float delta){
  // Back to where the first lines can be read, and no further.
  const float all=story_offset()+story_back,first=std::min(all,std::min(story_end(),story_view_height));
  story_back=std::max(0.f,std::min(all-first,story_back-delta));
 }
 void begin_briefing(bool entrance=true){dialog=Dialog::briefing;briefing_page=0;briefing_done=briefing.empty();briefing_elapsed=0;briefing_exit=0;briefing_started=false;briefing_shown=-1;briefing_text.clear();briefing_entry=entrance?0:briefing_entry_seconds;++briefing_serial;}
 void replay_briefing(){if(rich_briefing && !briefing_loading && dialog==Dialog::briefing && briefing_ready())begin_briefing(false);}
 void update_presentation(float dt,bool speaking,bool voice_active=false){
  if(dialog==Dialog::story && !story_text.empty() && story_back<=0){
   if(story_typing()){story_time+=dt;if(!story_typing()){story_from=story_end();story_tail=0;}}
   else story_tail+=dt;
  }
  if(!rich_briefing || dialog!=Dialog::briefing)return;
  if(!briefing_ready()){briefing_entry=std::min(briefing_entry_seconds,briefing_entry+dt);return;}
  if(briefing_loading){briefing_exit=std::min(briefing_entry_seconds,briefing_exit+dt);if(briefing_exit>=briefing_entry_seconds)play=true;return;}
  if(briefing_done)return;
  if(speaking)briefing_started=true;
  if(!briefing_started)return;
  briefing_elapsed+=dt;
  if(briefing_shown!=int(briefing_page) && briefing_page<briefing.size()){
   briefing_shown=int(briefing_page);briefing_text.wrap(briefing[briefing_page],0,[](const char*){return 0.f;});
  }
  briefing_shown_time=briefing_elapsed;
  const unsigned ms=briefing_page<briefing_times.size()?briefing_times[briefing_page]:5000;
  const bool continuation=briefing_page+1<briefing_groups.size() && briefing_groups[briefing_page]==briefing_groups[briefing_page+1];
  if(briefing_elapsed>=ms/1000.f && (continuation || (!speaking && !voice_active))){briefing_elapsed=0;briefing_started=false;briefing_shown_time=1e6f;if(++briefing_page>=briefing.size())briefing_done=true;}
 }
 // Seconds between two words of the voice that is playing.
 float briefing_pace()const{const unsigned i=unsigned(std::max(0,briefing_shown));const float ms=i<briefing_times.size()?float(briefing_times[i]):5000.f;return std::max(.001f,ms*.00092f/std::max(1u,briefing_text.words));}
 // Lines that have risen: steady, one more than the text has when the voice ends.
 float briefing_rise()const{return briefing_text.crawl(briefing_shown_time,briefing_pace());}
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


 unsigned race=1,difficulty=0,selected_map=0;
 char error[192]{};
 const char* error_title="Cannot start";Dialog error_back=Dialog::none;
 void fail(const std::string& why,const char* title,Dialog back){std::snprintf(error,sizeof error,"%s",why.c_str());error_title=title;error_back=back;dialog=Dialog::error;}
 MapPreview preview;bool preview_dirty=true;
 std::string directory,base,settings,user_root,asset_root;
 std::string campaign_folder()const{return asset_root.empty()?base+"/../campaign/":asset_root+"campaign/";}
 std::string progress_path()const{return (user_root.empty()?base+"/../":user_root)+"campaign/progress.cfg";}
 struct Map{std::string name;bool folder;std::string root;};std::vector<Map> maps;
 static const char* race_name(unsigned r){return r==0?"Zerg":r==2?"Protoss":"Terran";}
 unsigned scenario()const{if(campaign_start)return campaign::missions[mission].scenario;return race==0?15:race==2?13:4;}
 std::string map_path(unsigned i)const{return i<maps.size()?(maps[i].root.empty()?directory:maps[i].root)+"/"+maps[i].name:"";}
 std::string map_path()const{return campaign_start?campaign_folder()+campaign::missions[mission].key+".chk":map_path(selected_map);}

 // ---- Custom game: folders, filters, favourites and the lobby ------------
 struct MapRow {std::string path;int file;};
 std::vector<MapRow> browser;
 std::string folder,map_query;
 std::vector<std::string> favorites;
 bool favorites_only=false;
 unsigned capacity_filter=0,filter_next=0;
 std::vector<int> player_counts;
 int map_row=0,map_top=0,lobby_tab=0,configured_map=-1;
 LobbySetup setup;
 static constexpr int visible_maps=5;
 static bool read_lines(const std::string& path,std::vector<std::string>& out){
  out.clear();FILE* f=std::fopen(path.c_str(),"r");if(!f)return false;
  char line[300];while(std::fgets(line,sizeof line,f)){std::string s=line;while(!s.empty() && (s.back()=='\n' || s.back()=='\r'))s.pop_back();if(!s.empty())out.push_back(s);}
  std::fclose(f);return true;
 }
 static std::string lower(std::string s){for(char& c:s)c=char(std::tolower(static_cast<unsigned char>(c)));return s;}
 bool favorite(const std::string& name)const{return std::find(favorites.begin(),favorites.end(),name)!=favorites.end();}
 bool flat()const{return capacity_filter || favorites_only || !map_query.empty();}
 bool listed(unsigned i)const{
  return (!favorites_only || favorite(maps[i].name)) && (map_query.empty() || lower(maps[i].name).find(map_query)!=std::string::npos);
 }
 // Folder entries end in '/'. Any filter searches all folders at once.
 void browse(const std::string& path){
  folder=flat()?"":path;browser.clear();filter_next=0;map_top=map_row=0;
  if(!folder.empty())browser.push_back({"..",-1});
  if(flat()){
   if(!capacity_filter)for(unsigned i=0;i<maps.size();++i)if(listed(i))browser.push_back({maps[i].name,int(i)});
  }else{
   std::string last;
   for(const auto& m:maps)if(!m.name.compare(0,folder.size(),folder)){
    const auto end=m.name.find('/',folder.size());
    if(end==std::string::npos || m.name.substr(0,end+1)==last)continue;
    last=m.name.substr(0,end+1);browser.push_back({last,-1});
   }
   for(unsigned i=0;i<maps.size();++i)if(!maps[i].name.compare(0,folder.size(),folder) && maps[i].name.find('/',folder.size())==std::string::npos)
    browser.push_back({maps[i].name,int(i)});
  }
  int row=-1;
  for(int i=0;i<int(browser.size());++i)if(browser[i].file==int(selected_map))row=i;
  if(row<0)for(int i=0;i<int(browser.size()) && row<0;++i)if(browser[i].file>=0)row=i;
  select_row(std::max(0,row));
 }
 void select_row(int row){
  if(browser.empty()){map_row=map_top=0;preview.valid=false;return;}
  map_row=std::max(0,std::min(row,int(browser.size())-1));
  map_top=std::max(std::min(map_top,map_row),map_row-visible_maps+1);
  if(browser[map_row].file>=0 && (browser[map_row].file!=int(selected_map) || !preview.valid)){
   selected_map=unsigned(browser[map_row].file);preview_dirty=true;
  }
 }
 bool map_selected()const{return map_row<int(browser.size()) && browser[map_row].file>=0;}
 // Player counts are read from the maps, so the filter fills a few rows per frame.
 template<class Count> void filter_step(Count count,unsigned steps=2){
  if(!capacity_filter || dialog!=Dialog::map_list)return;
  player_counts.resize(maps.size(),-1);
  while(filter_next<maps.size() && steps){
   const unsigned i=filter_next++;
   if(!listed(i))continue;
   if(player_counts[i]<0){player_counts[i]=int(count(map_path(i)));--steps;}
   if(player_counts[i]!=int(capacity_filter))continue;
   const bool first=browser.empty();browser.push_back({maps[i].name,int(i)});
   if(first)select_row(0);
  }
 }
 void show_maps(){dialog=Dialog::map_list;campaign_start=false;if(browser.empty() && !flat()){
   const auto slash=configured_map>=0 && selected_map<maps.size()?maps[selected_map].name.find_last_of('/'):std::string::npos;
   browse(slash==std::string::npos?"":maps[selected_map].name.substr(0,slash+1));}}
 void show_lobby(){
  if(!preview.valid || selected_map>=maps.size())return;
  if(configured_map!=int(selected_map)){
   configured_map=int(selected_map);setup.start=0;
   for(unsigned p=1;p<lobby_slots;++p)if(setup.opponents[p]<0 && p<slots())setup.opponents[p]=3;
  }
  lobby_tab=0;dialog=Dialog::lobby;
 }
 unsigned slots()const{return preview.valid?std::min(lobby_slots,std::max(1u,preview.players)):1;}
 MatchSetup match(unsigned seed)const{
  MatchSetup m;if(campaign_start)return m;
  static const unsigned amounts[]={50,200,500,1000};
  m.enabled=true;m.game_type=setup.game_type;
  if(m.game_type==0)m.teams=setup.teams;
  if(m.game_type!=2){m.minerals=amounts[setup.funds&3];m.start_slot=setup.start<slots()?setup.start:0;m.pace=setup.pace;}
  m.colors=setup.colors;
  auto random=[&]{seed=seed*1664525u+1013904223u;return int((seed>>16)%3);};
  m.races.fill(-1);m.races[0]=setup.race==3?random():int(setup.race);
  for(unsigned p=0;p<lobby_slots;++p)m.side_difficulty[p]=int(setup.levels[p]);
  for(unsigned p=1;p<slots();++p)m.races[p]=setup.opponents[p]==3?random():setup.opponents[p];
  m.difficulty=setup.levels[1]?AiDifficulty::medium:AiDifficulty::easy;
  return m;
 }
 void remember_custom()const{
  FILE* f=std::fopen((user_root+"last-custom.txt").c_str(),"w");if(!f)return;
  std::fprintf(f,"%s\n%u %u %u %u %u",setup.map.c_str(),setup.race,setup.game_type,setup.funds,setup.start,setup.pace);
  for(unsigned p=0;p<lobby_slots;++p)std::fprintf(f," %d %u %u %u",setup.opponents[p],setup.teams[p],setup.colors[p],setup.levels[p]);
  std::fclose(f);
 }
 bool restore_custom(){
  FILE* f=std::fopen((user_root+"last-custom.txt").c_str(),"r");if(!f)return false;
  LobbySetup s;char name[300]={};
  bool ok=std::fgets(name,sizeof name,f) && std::fscanf(f,"%u%u%u%u%u",&s.race,&s.game_type,&s.funds,&s.start,&s.pace)==5 &&
   s.race<=3 && s.game_type<=2 && s.funds<=3 && s.start<8 && s.pace<=2;
  for(unsigned p=0;ok && p<lobby_slots;++p)ok=std::fscanf(f,"%d%u%u%u",&s.opponents[p],&s.teams[p],&s.colors[p],&s.levels[p])==4 &&
   s.opponents[p]>=-1 && s.opponents[p]<=3 && s.teams[p]<8 && s.colors[p]<8 && s.levels[p]<2;
  std::fclose(f);
  s.map=name;while(!s.map.empty() && (s.map.back()=='\n' || s.map.back()=='\r'))s.map.pop_back();
  const auto it=std::find_if(maps.begin(),maps.end(),[&](const Map& m){return m.name==s.map;});
  if(!ok || it==maps.end())return false;
  capacity_filter=0;favorites_only=false;map_query.clear();
  selected_map=unsigned(it-maps.begin());setup=s;configured_map=int(selected_map);preview_dirty=true;
  const auto slash=s.map.find_last_of('/');browse(slash==std::string::npos?"":s.map.substr(0,slash+1));
  return true;
 }
 enum class MapKey {star,stars,random,last,find};
 void map_key(MapKey key,unsigned seed=0){
  if(dialog!=Dialog::map_list)return;
  if(key==MapKey::find){entry=Entry::find;return;}
  if(key==MapKey::last){restore_custom();return;}
  if(key==MapKey::star){
   if(!map_selected())return;
   const auto& name=maps[selected_map].name;
   if(favorite(name))favorites.erase(std::remove(favorites.begin(),favorites.end(),name),favorites.end());else favorites.push_back(name);
   if(FILE* f=std::fopen((user_root+"favorite-maps.txt").c_str(),"w")){for(auto& n:favorites)std::fprintf(f,"%s\n",n.c_str());std::fclose(f);}
   return;
  }
  if(key==MapKey::stars){favorites_only=!favorites_only;browse("");return;}
  std::vector<int> files;for(int i=0;i<int(browser.size());++i)if(browser[i].file>=0)files.push_back(i);
  if(!files.empty())select_row(files[seed%files.size()]);
 }
 void entered(const std::string& text){
  if(entry==Entry::name && !text.empty()){options.name=text.substr(0,24);save();}
  if(entry==Entry::find){map_query=lower(text.substr(0,40));browse("");}
  entry=Entry::none;
 }

 // ---- Title: six episodes, three at a time ---------------------------------
 unsigned page=0;float page_pos=0;
 static unsigned episode_race(unsigned e){static const unsigned r[]={1,0,2,2,1,0};return r[e%6];}
 static int episode_center(unsigned slot){return 160+(int(slot%3)-1)*93;}
 static UiRect episode_rect(unsigned slot){return {episode_center(slot)-46,20,92,146};}
 float eased_page()const{const float t=std::max(0.f,std::min(1.f,page_pos));return t*t*(3-2*t);}
 void advance(float dt){
  ui.advance(dt);
  page_pos=page_pos<page?std::min(float(page),page_pos+dt/.38f):std::max(float(page),page_pos-dt/.38f);
 }
 void scan(){
  preview_dirty=true;
  maps.clear();selected_map=0;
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
  if(FILE* f=std::fopen(settings.c_str(),"r")){unsigned v,r;if(std::fscanf(f,"OPENBW_PROFILE1\nversion=%u\nrace=%u",&v,&r)==2){brood=v==1;race=r<3?r:1;}char line[192];while(std::fgets(line,sizeof line,f)){unsigned value;if(std::sscanf(line,"difficulty=%u",&value)==1)difficulty=value==1?1:0;else options.read(line);}std::fclose(f);}else save();page=brood?1:0;page_pos=float(page);scan();
  setup.race=race;setup.levels.fill(difficulty);read_lines(user_root+"favorite-maps.txt",favorites);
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
  const bool ok=std::fprintf(f,"OPENBW_PROFILE1\nversion=%u\nrace=%u\ndifficulty=%u\n",brood?1:0,race,difficulty)>0 && options.write(f);
  const bool closed=std::fclose(f)==0;save_failed=!ok || !closed || std::rename(temp.c_str(),settings.c_str())!=0;
 }
 void open_briefing(unsigned index){mission=index;briefing.clear();briefing_voices.clear();briefing_portraits.clear();briefing_times.clear();briefing_groups.clear();briefing_cast.clear();briefing_slots.clear();story.clear();story_text.clear();briefing_text.clear();briefing_shown=-1;location.clear();objectives.clear();rich_briefing=briefing_done=briefing_loading=false;story_time=story_tail=story_back=story_from=0;briefing_elapsed=0;briefing_page=0;++briefing_serial;briefing_paginated=false;const auto path=campaign_folder()+campaign::missions[mission].key+".brief";FILE* file=std::fopen(path.c_str(),"rb");
    if(!file){std::snprintf(error,sizeof error,"Mission data for \"%s\" (%s) is missing. Prepare the campaign package again.",campaign::missions[mission].title,campaign::missions[mission].key);dialog=Dialog::error;return;}
    std::string page;for(unsigned n=0;n<16384;++n){int c=std::fgetc(file);if(c==EOF){if(!page.empty())briefing.push_back(page);break;}if(c=='\f'){briefing.push_back(page);page.clear();}else if(c=='\r'){}else if(c>=32 || c=='\n')page+=char(c);}std::fclose(file);
    if(briefing.empty()){std::snprintf(error,sizeof error,"Campaign briefing is empty.");dialog=Dialog::error;return;}
    lang::spoken().path=campaign_folder()+"lithuanian.txt";
    for(auto& p:briefing)p=lang::say(p);
    briefing_voices.assign(briefing.size(),0);if(FILE* voices=std::fopen((path+"-audio").c_str(),"r")){for(auto& id:briefing_voices){unsigned value=0;if(std::fscanf(voices,"%u",&value)!=1)break;if(value>=1200 && value<2300)id=value;}std::fclose(voices);}
    const auto stem=campaign_folder()+campaign::missions[mission].key;
    story=lang::say(read_text(stem+".intro"));location.clear();
    {const auto place=read_text(stem+".location");
     for(std::size_t at=0;at<place.size();){const auto end=std::min(place.find('\n',at),place.size());location+=(at?"\n":"")+lang::say(place.substr(at,end-at));at=end+1;}}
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
    dialog=rich_briefing?Dialog::story:Dialog::briefing;
 }

 std::vector<std::string> team_names()const{
  std::vector<std::string> names;
  for(int i=1;i<=8;++i)names.push_back(tr("Team ","Kom. ")+std::to_string(i));
  return names;
 }
 // ---- What each window contains -------------------------------------------
 MenuPage build()const{
  const int key=int(dialog)+1;
  MenuPage p;p.key=key;
  switch(dialog){
  case Dialog::none:{
   for(unsigned i=0;i<3;++i)p.add(episodes+int(page*3+i),Widget::area,episode_rect(i),"");
   // The arrows only tell where more figures are; the stylus may press them.
   p.add(page?page_left:page_right,Widget::area,page?UiRect{0,54,20,64}:UiRect{300,54,20,64},"").keys=false;
   p.buttons({{load_button,tr("Load","Įkelti")},{play_custom,tr("Custom","Žaisti")},{options_button,tr("Options","Nustatymai")}});
   p.remember=true;
   break;
  }
  case Dialog::campaign_missions:{
   const auto& m=campaign::missions[episode_opening];
   static const char* roman[]={"I","II","III","IV","V","VI"};
   p.panel=Layer::board;p.title=std::string(race_name(m.race))+" - Episode "+roman[episode_opening%6];p.title_y=25;
   for(int i=0;i<visible_missions && mission_top+i<mission_count();++i){
    const unsigned id=mission_choices[mission_top+i];
    auto& w=p.add(mission_rows+i,Widget::row,{24,49+i*25,262,24},orbit::number(id),campaign::missions[id].title);
    w.active=mission_top+i==mission_row;w.level=3;
   }
   p.top=mission_top;p.bar={296,56,166,visible_missions,std::max(0,mission_count()-visible_missions)};
   p.buttons({{close,"Cancel (B)"}}); // A starts the highlighted mission.
   break;
  }
  case Dialog::load_slots:p=saves.page(key,false);break;
  case Dialog::map_list:{
   p.panel=Layer::board;p.title="Select map";p.title_y=22;
   std::vector<std::string> sizes={"All sizes"};for(int n=2;n<=8;++n)sizes.push_back(std::to_string(n)+" players");
   auto& size=p.add(map_filter,Widget::field,{24,41,134,20},"",sizes[capacity_filter?capacity_filter-1:0]);size.names=sizes;size.level=capacity_filter?int(capacity_filter)-1:0;
   const std::vector<std::string> modes={"Melee","Free For All","Use Map Settings"};
   auto& mode=p.add(map_mode,Widget::field,{162,41,134,20},"",modes[setup.game_type]);mode.names=modes;mode.level=int(setup.game_type);
   for(int i=0;i<visible_maps && map_top+i<int(browser.size());++i){
    const auto& b=browser[map_top+i];
    std::string name=b.file<0?(b.path==".."?"..":b.path.substr(folder.size(),b.path.size()-folder.size()-1)):b.path.substr(b.path.find_last_of('/')+1);
    if(b.file>=0){const auto dot=name.find_last_of('.');if(dot!=std::string::npos)name.resize(dot);if(favorite(b.path))name="* "+name;}
    auto& w=p.add(map_rows+i,Widget::row,{24,66+i*22,262,21},name);
    w.active=map_top+i==map_row;w.level=b.file<0?1:0;
   }
   if(browser.empty())p.line(capacity_filter && filter_next<maps.size()?"Searching...":"No maps found",155,112,ink::light,0);
   p.top=map_top;p.bar={296,73,167,visible_maps,std::max(0,int(browser.size())-visible_maps)};
   p.buttons({{start,"Next"},{close,"Cancel (B)"}});
   p.items[p.items.size()-2].enabled=!map_selected() || preview.valid;
   break;
  }
  case Dialog::lobby:lobby_page(p);break;
  case Dialog::options:p=options_menu.page(options,key,false,new_3ds);break;
  case Dialog::episode_complete:{
   p.panel=Layer::end;p.title=campaign_finished?(brood?"Brood War complete":"StarCraft complete"):"Episode complete";p.title_y=58;
   p.line(campaign::missions[mission].title,160,84,ink::light,0,180);
   p.add(next_episode,Widget::control,{72,116,176,26},campaign_finished?"Campaign Menu":"Next Episode");
   if(!campaign_finished)p.add(episode_menu,Widget::control,{72,150,176,26},"Campaign Menu");
   break;
  }
  case Dialog::briefing:
   if(rich_briefing){
    if(briefing_loading)break;
    p.quiet=true;
    p.add(brief_start,Widget::area,BriefingLayout::start(campaign::play_race(campaign::missions[mission])),"Start");
    p.add(brief_back,Widget::button,BriefingLayout::cancel(),"Cancel (B)");
   }else{
    p.panel=Layer::board;p.title=campaign::missions[mission].title;p.title_y=25;
    p.line(objectives.empty()?orbit::synopsis(mission):objectives,28,60,ink::light,-1,264,6);
    p.line(std::to_string(briefing_page+1)+" / "+std::to_string(briefing.size()),160,160,ink::text,0);
    p.buttons({{brief_next,briefing_page+1<briefing.size()?"Next":"Begin"},{brief_back,"Back (B)"}});
   }
   break;
  case Dialog::story:break;
  case Dialog::error:
   p.panel=Layer::notice;p.title=error_title;p.title_y=62;
   p.line(error,48,84,ink::light,-1,224,4,TextLine::small);p.add(close,Widget::control,{104,156,112,26},"OK");
   break;
  case Dialog::exit:
   p.panel=Layer::notice;p.title=tr("Exit StarCraft?","Išeiti iš žaidimo?");p.title_y=84;
   p.add(quit_game,Widget::control,{48,144,108,26},tr("Exit","Išeiti"));p.add(close,Widget::control,{164,144,108,26},tr("Cancel (B)","Atšaukti (B)")).active=true;
   break;
  }
  return p;
 }
 // Computers first; the player stands last, right above Start.
 int row_y(unsigned p)const{const int step=slots()>6?15:19;return p?51+int(p-1)*step:51+int(slots()-1)*step+(slots()>1?4:0);}
 void lobby_page(MenuPage& p)const{
  p.panel=Layer::lobby;p.title="Lobby";p.title_x=54;p.title_y=5;
  p.buttons({{start,"Start"},{lobby_back,"Back (B)"}});
  if(setup.game_type==2){
   p.add_tabs({"Players","Rules",tr("Teams","Pusės")},106,-1);for(auto& w:p.items)if(w.kind==Widget::tab)w.enabled=false;
   p.tabs=0;
   p.line("Use Map Settings",160,56,ink::heading,0,0,1,TextLine::title);
   p.line(preview.title,160,84,ink::hot,0,264);
   p.line("This scenario controls players, races, teams and AI.",32,112,ink::light,-1,256,3);
   return;
  }
  p.add_tabs({"Players","Rules",tr("Teams","Pusės")},106,lobby_tab);
  auto field=[&](int id,UiRect r,std::vector<std::string> names,int level){
   auto& w=p.add(id,Widget::field,r,"",names.at(unsigned(level)));w.names=std::move(names);w.level=level;
   w.active=id==lobby_race || (lobby_tab==2 && id==(setup.game_type?lobby_color:lobby_team)); // Where the highlight starts.
  };
  if(lobby_tab==1){
   std::vector<std::string> starts;for(unsigned i=1;i<=slots();++i)starts.push_back("Position "+std::to_string(i));
   p.line("Starting minerals",28,48,ink::light);field(lobby_funds,{156,44,136,22},{"50","200","500","1000"},int(setup.funds));
   p.line("Player start",28,78,ink::light);field(lobby_start,{156,74,136,22},starts,int(std::min(setup.start,slots()-1)));
   p.line("Computer strategy",28,108,ink::light);field(lobby_pace,{156,104,136,22},{"Standard","Early pressure","Build up"},int(setup.pace));
   static const char* strategy[]={"Standard timing for each difficulty.","Earlier attacks and shorter breaks between waves.","More workers and larger, later attack waves."};
   p.line(strategy[setup.pace],28,140,ink::light,-1,264,2,TextLine::small);
   return;
  }
  const bool sides=lobby_tab==2;const int h=slots()>6?15:18;
  if(!sides || !setup.game_type)p.line(sides?"Team":"Race",124,36,ink::light,-1,0,1,TextLine::small);
  p.line(sides?"Color":"Difficulty",216,36,ink::light,-1,0,1,TextLine::small);
  for(unsigned i=0;i<slots();++i){
   const int y=row_y(i);const bool closed=i && setup.opponents[i]<0;
   p.line(i?"Computer "+std::to_string(i):options.name,26,y+(h-13)/2,closed?ink::off:ink::text,-1,92,1,TextLine::small);
   if(!sides){
    std::vector<std::string> races={"Zerg","Terran","Protoss","Random"};if(i)races.push_back("Off");
    field(lobby_race+int(i),{120,y,90,h},races,closed?4:i?setup.opponents[i]:int(setup.race));
    if(i && !closed)field(lobby_level+int(i),{214,y,80,h},{"Easy","Normal"},int(setup.levels[i]));
   }else if(closed)p.line("Off",124,y+(h-13)/2,ink::light,-1,0,1,TextLine::small);
   else{
    if(setup.game_type)p.line("Solo",124,y+(h-13)/2,ink::light,-1,0,1,TextLine::small);
    else field(lobby_team+int(i),{120,y,90,h},team_names(),int(setup.teams[i]));
    field(lobby_color+int(i),{214,y,80,h},{"Red","Blue","Teal","Purple","Orange","Brown","White","Yellow"},int(setup.colors[i]));
   }
  }
 }
 // ---- Actions ---------------------------------------------------------------
 void activate(int id,int value=0){activate(MenuAction{id,value});}
 void activate(MenuAction a){
  const int id=a.id;
  if(id<0)return;
  switch(dialog){
  case Dialog::none:
   if(id==load_button){load=true;load_replays=false;}
   else if(id==play_custom)show_maps();
   else if(id==options_button){options_menu.begin(options);dialog=Dialog::options;}
   else if(id==page_right || id==page_left)page=id==page_right;
   else if(id>=episodes && id<episodes+6){
    const unsigned e=unsigned(id-episodes);brood=e>=3;page=e/3;save();
    open_episode(campaign::opening(brood,episode_race(e)));
   }
   return;
  case Dialog::campaign_missions:
   if(id==close)dialog=Dialog::none;
   else if(!mission_count())return;
   else if(id==mission_start)open_briefing(mission_choices[mission_row]);
   else if(id==MenuPage::scroll_id){
    const int step=a.value-mission_top;
    mission_top=std::max(0,std::min(std::max(0,mission_count()-visible_missions),a.value));
    if(step)mission_row=std::max(mission_top,std::min(mission_top+visible_missions-1,mission_row+step));
   }else if(id>=mission_rows && id<mission_rows+visible_missions && mission_top+id-mission_rows<mission_count()){
    const int row=mission_top+id-mission_rows;
    if(row==mission_row)open_briefing(mission_choices[row]);else select_mission(row);
   }
   return;
  case Dialog::load_slots:{
   const int button=saves.act(a);
   if(button==SaveMenu::cancel)back();
   else if(button==SaveMenu::left){load=true;load_replays=true;}
   else if(button==SaveMenu::open && saves.slot() && !saves.slot()->available)fail(saves.slot()->error,"Cannot open",Dialog::load_slots);
   else if(button==SaveMenu::open && saves.slot()){load_path=saves.slot()->path;watch=saves.mode==SaveMenu::Mode::replays;}
   return;
  }
  case Dialog::map_list:
   if(id==close)dialog=Dialog::none;
   else if(id==map_filter){capacity_filter=a.value?unsigned(a.value)+1:0;browse("");}
   else if(id==map_mode)setup.game_type=unsigned(a.value);
   else if(id==MenuPage::scroll_id){
    const int step=a.value-map_top;map_top=std::max(0,std::min(std::max(0,int(browser.size())-visible_maps),a.value));
    if(step)select_row(std::max(map_top,std::min(map_top+visible_maps-1,map_row+step)));
   }else if(id>=map_rows && id<map_rows+visible_maps){
    const int row=map_top+id-map_rows;
    if(row>=int(browser.size()))return;
    select_row(row);
    // A map is chosen here and confirmed with Next.
    if(browser[row].file<0)open_folder();else ui.focus(start);
   }else if(id==start){if(map_selected())show_lobby();else open_folder();}
   return;
  case Dialog::lobby:lobby_action(a);return;
  case Dialog::options:
   switch(options_menu.act(options,a)){
   case OptionsMenu::Result::closed:case OptionsMenu::Result::cancelled:save();dialog=Dialog::none;break;
   case OptionsMenu::Result::name:entry=Entry::name;break;
   case OptionsMenu::Result::changed:save();break;
   default:break;
   }
   return;
  case Dialog::episode_complete:
   if(id==next_episode && !campaign_finished){
    const unsigned current_race=campaign::missions[mission].race;
    const unsigned next_race=brood?(current_race==2?1:0):(current_race==1?0:2);
    open_episode(campaign::opening(brood,next_race));
   }else if(id==next_episode || id==episode_menu)dialog=Dialog::none;
   return;
  case Dialog::story:
   if(id==brief_previous_mission || id==brief_next_mission)open_briefing(campaign::adjacent(mission,id==brief_previous_mission?-1:1));
   else if(id==brief_next)begin_briefing();else if(id==brief_back)return_from_presentation();
   return;
  case Dialog::briefing:
   if(rich_briefing){
    if(briefing_loading)return;
    if(id==brief_back)return_from_presentation();
    else if(briefing_ready() && id==brief_start){briefing_loading=true;briefing_exit=0;campaign_start=true;play=false;}
    return;
   }
   if(id==brief_previous_mission || id==brief_next_mission)open_briefing(campaign::adjacent(mission,id==brief_previous_mission?-1:1));
   else if(id==brief_next){if(briefing_page+1<briefing.size()){++briefing_page;briefing_started=false;}else {dialog=Dialog::none;campaign_start=true;play=true;}}
   else if(id==brief_back)back();
   return;
  case Dialog::exit:if(id==quit_game)quit=true;else if(id==close)dialog=Dialog::none;return;
  case Dialog::error:if(id==close)back();return;
  }
 }
 void open_folder(){
  if(browser.empty())return;
  auto path=browser[map_row].path;
  if(path==".."){path=folder.substr(0,folder.size()-1);const auto slash=path.find_last_of('/');path=slash==std::string::npos?"":path.substr(0,slash+1);}
  browse(path);
 }
 void lobby_action(MenuAction a){
  const int id=a.id;const unsigned v=unsigned(std::max(0,a.value));
  if(id==lobby_back){dialog=Dialog::map_list;return;}
  if(id==start){
   if(!preview.valid || selected_map>=maps.size())return;
   setup.map=maps[selected_map].name;race=setup.race<3?setup.race:1;difficulty=setup.levels[lobby_slots>1?1:0];
   remember_custom();save();play=true;return;
  }
  if(id>=MenuPage::tab_id && id<MenuPage::tab_id+3){lobby_tab=id-MenuPage::tab_id;return;}
  if(id==lobby_funds)setup.funds=std::min(3u,v);
  else if(id==lobby_start)setup.start=std::min(slots()-1,v);
  else if(id==lobby_pace)setup.pace=std::min(2u,v);
  else if(id>=lobby_race && id<lobby_race+int(lobby_slots)){
   const unsigned p=unsigned(id-lobby_race);
   if(p)setup.opponents[p]=v>=4?-1:int(v);else setup.race=std::min(3u,v);
  }else if(id>=lobby_level && id<lobby_level+int(lobby_slots))setup.levels[unsigned(id-lobby_level)]=std::min(1u,v);
  else if(id>=lobby_team && id<lobby_team+int(lobby_slots))setup.teams[unsigned(id-lobby_team)]=std::min(7u,v);
  else if(id>=lobby_color && id<lobby_color+int(lobby_slots)){
   const unsigned p=unsigned(id-lobby_color);
   for(auto& c:setup.colors)if(c==v)c=setup.colors[p];
   setup.colors[p]=std::min(7u,v);
  }
 }
 // ---- Input ------------------------------------------------------------------
 void refresh(){ui.show(build());}
 // held: the direction of the D-pad or the stick, -1 while neither is pushed.
 void move(int held,float dt){
  const int d=ui.keys.step(held,dt);
  if(d>=0)direction(unsigned(d));
  advance(dt);
 }
 void touch(int x,int y,bool held=false){activate(ui.touch(x,y,held));}
 void direction(unsigned d){
  if(dialog==Dialog::story){if(d==0 || d==2)scroll_story(d==0?-story_line_height:story_line_height);return;}
  if(dialog==Dialog::none && (d==1 || d==3) && ui.popup<0 && ui.hover>=episodes && ui.hover<episodes+6){
   // Past the third figure the row slides to the other expansion.
   const int e=std::max(0,std::min(5,ui.hover-episodes+(d==1?1:-1)));
   if(e==ui.hover-episodes)return;
   if(unsigned(e)/3!=page){page=unsigned(e)/3;refresh();}
   ui.focus(episodes+e);ui.cue=3;return;
  }
  if(dialog==Dialog::briefing && !rich_briefing && (d==1 || d==3) && ui.hover!=brief_next && ui.hover!=brief_back){activate(d==1?brief_next_mission:brief_previous_mission);return;}
  // Cancel stands on the left and Start on the right in all three rooms.
  if(dialog==Dialog::briefing && rich_briefing && (d==1 || d==3)){
   const int to=d==1?int(brief_start):int(brief_back);
   if(ui.ready() && briefing_ready() && !briefing_loading && ui.hover!=to){ui.focus(to);ui.cue=3;}
   return;
  }
  const int from=ui.hover;
  activate(ui.direction(d));
  // The highlight is the choice in lists: one A then opens it.
  if(ui.popup>=0 || ui.hover==from)return;
  if(dialog==Dialog::map_list && ui.hover>=map_rows && ui.hover<map_rows+visible_maps){const int row=map_top+ui.hover-map_rows;if(row<int(browser.size()) && row!=map_row)select_row(row);}
  if(dialog==Dialog::campaign_missions && ui.hover>=mission_rows && ui.hover<mission_rows+visible_missions)select_mission(mission_top+ui.hover-mission_rows);
  if(dialog==Dialog::load_slots)saves.follow(ui.hover);
 }
 void shoulder(bool right){activate(ui.shoulder(right));}
 void confirm(){
  if(dialog==Dialog::story){if(story_typing())finish_story_text();else activate(brief_next);return;}
  activate(ui.confirm());
 }
 void back(){
  if(ui.close_popup() || briefing_loading)return;
  if(rich_briefing && presentation()){return_from_presentation();return;}
  if(dialog==Dialog::error){dialog=error_back;error_back=Dialog::none;error_title="Cannot start";return;}
  if(dialog==Dialog::briefing && briefing_page){--briefing_page;return;}
  if(dialog==Dialog::map_list && flat()){favorites_only=false;map_query.clear();capacity_filter=0;browse("");return;}
  if(dialog==Dialog::map_list && !folder.empty()){map_row=0;open_folder();return;}
  if(dialog==Dialog::options){activate(OptionsMenu::cancel);return;}
  if(dialog==Dialog::load_slots && saves.mode==SaveMenu::Mode::replays){load=true;load_replays=false;return;}
  if(dialog==Dialog::briefing){return_from_presentation();return;}
  dialog=dialog==Dialog::none?Dialog::exit:dialog==Dialog::lobby?Dialog::map_list:Dialog::none;
 }
};
}
