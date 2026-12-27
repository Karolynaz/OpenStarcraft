#include "frontend.h"
#include "engine.h"
#include "pause_menu.h"
#include "result_screen.h"
#include <cassert>
#include <cstring>
#include <fstream>
#include <unistd.h>
using namespace port3ds;
// Every widget must fit the bottom screen, answer to its own centre and
// leave its neighbours alone.
static void check_page(const MenuPage& p){
 assert(p.key);
 for(auto& w:p.items){
  assert(w.box.x>=0 && w.box.y>=0 && w.box.x+w.box.w<=320 && w.box.y+w.box.h<=240 && w.box.w>0 && w.box.h>0);
  for(auto& o:p.items)if(&o!=&w && o.enabled && w.enabled && o.kind!=Widget::area && w.kind!=Widget::area)
   if(!(w.box.x+w.box.w<=o.box.x || o.box.x+o.box.w<=w.box.x || w.box.y+w.box.h<=o.box.y || o.box.y+o.box.h<=w.box.y)){std::printf("overlap: page %d widgets %d and %d\n",p.key,w.id,o.id);assert(false);}
 }
 MenuUi ui;ui.show(p);ui.skip();
 for(auto& w:p.items)if(w.enabled && w.kind!=Widget::area)assert(ui.hit(w.box.x+w.box.w/2,w.box.y+w.box.h/2)==w.id);
}
static void settle(Frontend& f){for(int i=0;i<8;++i){f.refresh();f.advance(.2f);}f.refresh();}
static void tap(Frontend& f,int id){settle(f);const auto* w=f.ui.page.find(id);assert(w && w->enabled);f.touch(w->box.x+w->box.w/2,w->box.y+w->box.h/2);}
int main(){
 using D=Frontend::Dialog;using P=PauseMenu::Page;
 // ---- Pause pages
 {
  PauseMenu pause;PauseMenu::Context context;Settings settings;
  for(unsigned p=1;p<lobby_slots;++p)context.players.push_back(p);
  assert(!PauseMenu::overlay(P::none) && !PauseMenu::overlay(P::catalogue) && !pause.build(settings,context).key);
  for(P page:{P::system,P::alliances,P::mission,P::surrender,P::leaving,P::dev,P::ai_tests,P::scenarios,P::legacy,P::result,P::notice,P::saves}){
   pause.page=page;assert(PauseMenu::overlay(page));
   const auto built=pause.build(settings,context);check_page(built);assert(built.rises==(page!=P::result));
  }
  pause.options.begin(settings,0);pause.page=P::options;
  for(int tab=0;tab<5;++tab){pause.options.act(settings,{MenuPage::tab_id+tab,0});check_page(pause.build(settings,context));}
  context.defeat=true;pause.page=P::result;check_page(pause.build(settings,context));
  assert(pause.build(settings,context).find(PauseMenu::result_third));
  P page=P::legacy;
  for(P next:{P::scenarios,P::dev,P::options,P::system,P::none}){page=PauseMenu::back(page);assert(page==next);}
  assert(PauseMenu::back(P::ai_tests)==P::dev && PauseMenu::back(P::surrender)==P::mission && PauseMenu::back(P::leaving)==P::mission && PauseMenu::back(P::result)==P::result);
  // The highlight waits on Options, and on Exit to Title behind a question.
  pause.page=P::system;pause.ui.show(pause.build(settings,context));pause.ui.skip();
  assert(pause.ui.confirm().id==PauseMenu::options_row);
  assert(pause.ui.direction(0).id<0 && pause.ui.confirm().id==PauseMenu::load);
  const auto shows=[&](P p){pause.page=p;pause.ui=MenuUi{};pause.ui.show(pause.build(settings,context));pause.ui.skip();return pause.ui.confirm().id;};
  assert(shows(P::mission)==PauseMenu::leave && shows(P::leaving)==PauseMenu::previous && shows(P::surrender)==PauseMenu::previous);
 }
 // ---- Menu controller: motion, drop-downs, sliders, scrolling
 {
  MenuPage p;p.key=7;
  auto& list=p.add(1,Widget::field,{20,40,100,22},"","B");list.names={"A","B","C"};list.level=1;
  auto& bar=p.add(2,Widget::slider,{20,90,200,20},"");bar.steps=6;bar.level=3;
  MenuUi ui;ui.show(p);assert(ui.phase==MenuUi::entering && ui.cue==1 && ui.slide()==1);
  assert(ui.touch(30,50).id<0); // Nothing answers while the panel is far away.
  ui.advance(1);assert(ui.phase==MenuUi::idle && ui.slide()==0);
  assert(ui.touch(30,50).id<0 && ui.popup==1 && ui.popup_row==1);
  const auto box=ui.popup_box();assert(box.y+box.h<=240);
  const auto picked=ui.touch(box.x+20,box.y+4+int(MenuUi::row_height*2)+3);assert(picked.id==1 && picked.value==2 && ui.popup<0);
  const auto slid=ui.touch(211,99);assert(slid.id==2 && slid.value==6);
  ui.focus(2);assert(ui.direction(3).value==2);
  MenuPage other;other.key=8;other.add(3,Widget::control,{60,60,100,26},"OK");
  ui.show(other);assert(ui.phase==MenuUi::leaving && ui.shown().key==7);ui.advance(.3f);assert(ui.phase==MenuUi::entering && ui.shown().key==8);
  ui.show(MenuPage{});ui.advance(1);ui.advance(1);assert(!ui.shown().key);
 }
 // ---- Keys: a held direction repeats; one wide tab, lists that follow
 {
  assert(MenuKeys::direction(false,false,false,false,20,-40)==-1 && MenuKeys::direction(false,false,false,false,20,90)==0);
  assert(MenuKeys::direction(false,false,false,false,-120,30)==3 && MenuKeys::direction(false,false,true,false)==2);
  MenuKeys keys;int steps=0;for(int i=0;i<60;++i)steps+=keys.step(2,1/60.f)==2;
  assert(steps>=7 && steps<=9 && keys.step(-1,1/60.f)==-1 && keys.step(0,1/60.f)==0);
  Settings settings;OptionsMenu menu;menu.begin(settings);MenuUi ui;
  const auto show=[&]{const auto p=menu.page(settings,1,false,false);ui.show(p);ui.skip();check_page(ui.page);};
  const auto act=[&](MenuAction a){if(a.id>=0)menu.act(settings,a);show();};
  show();assert(ui.page.tabs==5 && ui.page.tab==0 && ui.page.bar.limit>0);
  int seen=0;for(int i=0;i<80;++i){const int before=ui.hover;act(ui.direction(2));assert(ui.hover>=0);seen+=ui.hover!=before;}
  assert(ui.page.top==ui.page.bar.limit || ui.page.find(OptionsMenu::ok));assert(seen>30);
  for(int i=0;i<120 && !ui.on_tabs;++i)act(ui.direction(0));
  assert(ui.on_tabs && ui.page.top==0);
  act(ui.direction(3));assert(ui.page.tab==4 && ui.on_tabs);act(ui.direction(1));assert(ui.page.tab==0);
  act(ui.shoulder(true));assert(ui.page.tab==1);act(ui.shoulder(false));assert(ui.page.tab==0);
  ui.direction(2);assert(!ui.on_tabs && ui.hover>=0);
 }
 {
  SpeechText speech;speech.wrap("one two three four\nfive six",9,[](const char* s){return float(std::strlen(s));});
  assert(speech.lines==std::vector<std::string>({"one two","three","four","five six"}) && speech.words==6);
  assert(speech.visible(0,1)=="one" && speech.visible(0,2)=="one two" && speech.visible(1,2).empty() && speech.visible(3,5)=="five");
  assert(speech.scroll(0,1,2)==0 && speech.scroll(99,1,2)==2 && speech.shown(99,1)==6);
  // Rising lines: the first is there at once, and one row is free at the end.
  assert(speech.crawl(0,1)==1 && speech.crawl(3,1)==3 && speech.crawl(99,1)==5 && SpeechText{}.crawl(1,1)==0);
 }
 Frontend pagination;pagination.briefing={"one two three four five six seven eight nine ten eleven twelve"};pagination.briefing_voices={1400};pagination.paginate_briefing([](const char* text){return float(std::strlen(text));},12,2);assert(pagination.briefing.size()==4 && pagination.briefing_voices==std::vector<unsigned>({1400,1400,1400,1400}));std::string joined;for(const auto& page:pagination.briefing){assert(std::count(page.begin(),page.end(),'\n')<2);if(!joined.empty())joined+=' ';joined+=page;}std::replace(joined.begin(),joined.end(),'\n',' ');assert(joined=="one two three four five six seven eight nine ten eleven twelve");

 char tmp[]="/tmp/openbw-menu-XXXXXX";const char* d=mkdtemp(tmp);assert(d);const std::string root=std::string(d)+"/";
 for(auto name:{"maps","maps/folder","campaign"})mkdir((root+name).c_str(),0700);
 for(auto name:{"maps/test.scx","maps/folder/nested.scm","maps/no.txt"})std::ofstream(root+name).put('x');
 for(unsigned i=0;i<6;++i)std::ofstream(root+"maps/zz"+std::to_string(i)+".scx").put('x');
 for(unsigned i=0;i<ai_observer_tests.size();++i){
  const auto watch=ai_observer_tests[i].match();assert(watch.enabled && watch.observer && watch.races[0]>=0);
  if(i==3)assert(watch.teams[1]==watch.teams[2] && watch.teams[0]!=watch.teams[1] && watch.races[2]==0);
  else assert(watch.races[0]==watch.races[1] && watch.races[2]==-1);
 }
 Frontend f;f.init(root.c_str());settle(f);check_page(f.ui.page);
 assert(f.brood && f.race==1 && f.maps.size()==8 && f.dialog==D::none);
 f.activate(Frontend::episodes);assert(f.dialog==D::campaign_missions && !f.brood && f.mission_count()==1);settle(f);check_page(f.ui.page);
 f.activate(Frontend::mission_start);assert(f.dialog==D::error);settle(f);check_page(f.ui.page);f.back(); // No briefing file yet.
 {std::ofstream brief(root+"campaign/terran01.brief");brief<<"Objectives\fBriefing";}
 {std::ofstream brief(root+"campaign/terran02.brief");brief<<"Second mission";}
 {std::ofstream voices(root+"campaign/terran01.brief-audio");voices<<"0\n1400\n";}
 {Frontend next;next.init(root.c_str());next.open_briefing(0);assert(next.dialog==D::briefing && next.briefing.size()==2);settle(next);check_page(next.ui.page);
  next.activate(Frontend::brief_next);assert(next.briefing_page==1 && !next.play);next.back();assert(next.briefing_page==0);
  next.activate(Frontend::brief_next);next.activate(Frontend::brief_next);assert(next.play && next.campaign_start);
  assert(next.complete_mission(next.scenario(),""));
  Frontend later;later.init(root.c_str());later.open_episode(campaign::opening(false,1));assert(later.completed[0] && later.episode_resume!=0);
  std::remove(later.progress_path().c_str());}
 Frontend episodes;episodes.init(root.c_str());
 episodes.open_episode_complete(campaign::index(55));
 assert(episodes.dialog==Frontend::Dialog::episode_complete && !episodes.campaign_finished);
 episodes.activate(Frontend::next_episode);assert(episodes.dialog==Frontend::Dialog::campaign_missions && episodes.episode_opening==campaign::opening(false,0));
 episodes.open_episode_complete(campaign::index(56));episodes.activate(Frontend::next_episode);
 assert(episodes.episode_opening==campaign::opening(false,2));
 episodes.open_episode_complete(campaign::index(52));
 assert(episodes.campaign_finished);episodes.activate(Frontend::next_episode);assert(episodes.dialog==Frontend::Dialog::none);
 episodes.open_episode_complete(campaign::index(unsigned(Scenario::bw_protoss_campaign_8)));
 assert(episodes.brood && !episodes.campaign_finished);
 episodes.activate(Frontend::next_episode);assert(episodes.episode_opening==campaign::opening(true,1));
 episodes.open_episode_complete(campaign::index(unsigned(Scenario::bw_terran_campaign_8)));
 episodes.activate(Frontend::next_episode);assert(episodes.episode_opening==campaign::opening(true,0));
 episodes.open_episode_complete(campaign::index(campaign::omega_scenario));
 assert(episodes.brood && episodes.campaign_finished);
 episodes.activate(Frontend::next_episode);assert(episodes.dialog==Frontend::Dialog::none);
 assert(episodes.complete_mission(22,"Terran03.scx"));
 assert(episodes.complete_mission(16,"Terran02.scx"));
 assert(episodes.next_missions[1]=="terran03");
 const auto patriots_blood=campaign::index(unsigned(Scenario::bw_terran_campaign_7));
 const auto beast=campaign::index(unsigned(Scenario::bw_terran_campaign_8));
 const auto brood_terran=campaign::opening(true,1);
 const auto ground_zero=campaign::key_index("expterran05a");
 const auto birds=campaign::key_index("expterran05b");
 const auto emperors_flight=campaign::key_index("expterran06");
 assert(ground_zero<campaign::count && birds<campaign::count && emperors_flight<campaign::count);
 assert(ResultScreen::next_mission(unsigned(Scenario::bw_terran_campaign_4),true,"Terran05a.scx")==ground_zero);
 assert(ResultScreen::next_mission(unsigned(Scenario::bw_terran_campaign_4),true,"Terran05b.scx")==birds);
 // A provisional self-route or bad filename must not strand a victory.
 assert(ResultScreen::next_mission(unsigned(Scenario::bw_terran_campaign_4),true,"Terran04.scx")==ground_zero);
 assert(ResultScreen::next_mission(unsigned(Scenario::bw_terran_campaign_4),true,"Terran99.scx")==ground_zero);
 assert(ResultScreen::next_mission(unsigned(Scenario::bw_terran_campaign_4),true,"Zerg04.scx")==ground_zero);
 assert(ResultScreen::next_mission(53,true,"")==campaign::key_index("terran11"));
 assert(ResultScreen::next_mission(campaign::missions[ground_zero].scenario,true,"Terran06.scx")==emperors_flight);
 assert(ResultScreen::next_mission(campaign::missions[ground_zero].scenario,true,"")==emperors_flight);
 assert(ResultScreen::next_mission(campaign::missions[birds].scenario,true,"Terran06.scx")==emperors_flight);
 const auto brood_zerg=campaign::opening(true,0);
 const auto korhal_a=campaign::index(unsigned(Scenario::bw_zerg_campaign_4a));
 const auto korhal_f=campaign::index(unsigned(Scenario::bw_zerg_campaign_4f));
 const auto true_colors=campaign::index(campaign::true_colors_scenario);
 const auto reckoning=campaign::index(campaign::reckoning_scenario);
 const auto dark_origin=campaign::index(campaign::dark_origin_scenario);
 const auto omega=campaign::index(campaign::omega_scenario);
 assert(ResultScreen::next_mission(unsigned(Scenario::bw_zerg_campaign_3),true,"Zerg04f.scx")==korhal_f);
 assert(ResultScreen::next_mission(unsigned(Scenario::bw_zerg_campaign_3),true,"Zerg04.scx")==korhal_a);
 for(unsigned version=korhal_a;version<=korhal_f;++version){
  assert(campaign::same_chapter(version,korhal_a));
  const auto filename=std::string("Zerg04")+char('a'+version-korhal_a)+".scx";
  assert(ResultScreen::next_mission(unsigned(Scenario::bw_zerg_campaign_3),true,filename)==version);
  assert(ResultScreen::next_mission(campaign::missions[version].scenario,true,"")==true_colors);
 }
 const Scenario late_zerg[]={Scenario::bw_zerg_campaign_5,Scenario::bw_zerg_campaign_6,
     Scenario::bw_zerg_campaign_7,Scenario::bw_zerg_campaign_8,Scenario::bw_zerg_campaign_9};
 for(unsigned i=1;i<sizeof late_zerg/sizeof *late_zerg;++i)
  assert(ResultScreen::next_mission(unsigned(late_zerg[i-1]),true,"")==campaign::index(unsigned(late_zerg[i])));
 assert(campaign::adjacent(reckoning,1)==omega);
 assert(campaign::race(campaign::dark_origin_scenario)==2);
 assert(ResultScreen::next_mission(campaign::reckoning_scenario,true,"Zerg10.scx")==omega);
 assert(ResultScreen::next_mission(campaign::reckoning_scenario,true,"Bonus.scx")==dark_origin);
 assert(ResultScreen::next_mission(campaign::dark_origin_scenario,true,"Zerg10.scx")==omega);
 assert(ResultScreen::finale(campaign::omega_scenario));
 const unsigned chapter_counts[2][3]={{10,10,10},{10,8,8}};
 for(unsigned expansion=0;expansion<2;++expansion)for(unsigned race=0;race<3;++race){
  auto chapter=campaign::opening(expansion!=0,race);
  unsigned visited=0;
  while(chapter<campaign::count){
   const auto& entry=campaign::missions[chapter];
   assert(entry.brood==(expansion!=0) && entry.race==race && !campaign::bonus(entry));
   assert(++visited<=chapter_counts[expansion][race]);
   const auto next=ResultScreen::next_mission(entry.scenario,true,"");
   assert(ResultScreen::finale(entry.scenario)==(next>=campaign::count));
   chapter=next;
  }
  assert(visited==chapter_counts[expansion][race]);
 }

 Frontend zerg_route;
 zerg_route.init(root.c_str());
 for(unsigned j=brood_zerg;j!=reckoning;j=campaign::adjacent(j,1))zerg_route.completed[j]=true;
 zerg_route.open_episode(brood_zerg);
 assert(zerg_route.episode_resume==reckoning);
 assert(std::find(zerg_route.mission_choices.begin(),zerg_route.mission_choices.end(),dark_origin)==zerg_route.mission_choices.end());
 assert(zerg_route.complete_mission(campaign::reckoning_scenario,"Bonus.scx"));
 zerg_route.open_episode(brood_zerg);
 assert(zerg_route.episode_resume==dark_origin);
 assert(zerg_route.complete_mission(campaign::dark_origin_scenario,"Zerg10.scx"));
 zerg_route.open_episode(brood_zerg);
 assert(zerg_route.episode_resume==omega);
 zerg_route.completed[reckoning]=zerg_route.completed[dark_origin]=false;
 zerg_route.bonus_unlocked=false;
 assert(zerg_route.complete_mission(campaign::reckoning_scenario,"Zerg10.scx"));
 assert(!zerg_route.bonus_unlocked);
 assert(zerg_route.complete_mission(campaign::reckoning_scenario,"Bonus.scx"));
 Frontend secret_replay;
 secret_replay.init(root.c_str());
 secret_replay.open_episode(brood_zerg);
 assert(secret_replay.episode_resume==omega && secret_replay.bonus_unlocked);
 assert(std::find(secret_replay.mission_choices.begin(),secret_replay.mission_choices.end(),dark_origin)!=secret_replay.mission_choices.end());
 assert(secret_replay.complete_mission(campaign::dark_origin_scenario,"Zerg10.scx"));
 assert(secret_replay.next_missions[3]=="expzerg10");
 Frontend branch;
 for(unsigned i=brood_terran;i!=ground_zero;i=campaign::adjacent(i,1))branch.completed[i]=true;
 branch.next_missions[4]="expterran05b";
 branch.open_episode(brood_terran);
 assert(branch.episode_resume==birds);
 branch.completed[birds]=true;
 branch.next_missions[4].clear();
 branch.open_episode(brood_terran);
 assert(branch.episode_resume==emperors_flight && !branch.completed[ground_zero]);
 branch.completed[birds]=false;
 branch.completed[ground_zero]=true;
 branch.open_episode(brood_terran);
 assert(branch.episode_resume==emperors_flight && !branch.completed[birds]);
 branch.next_missions[4]="expterran05b";
 branch.open_episode(brood_terran);
 assert(branch.episode_resume==emperors_flight);

 // An imported win on the other variant cannot rewind a later resume target.
 branch.user_root=root;
 branch.completed[birds]=true;
 branch.completed[ground_zero]=false;
 branch.next_missions[4]="expterran08";
 assert(branch.complete_mission(campaign::missions[ground_zero].scenario,"Terran06.scx"));
 assert(branch.completed[ground_zero] && branch.next_missions[4]=="expterran08");
 Frontend imported;imported.init(root.c_str());
 imported.open_episode(brood_terran);
 assert(imported.episode_resume==beast);
 // Finishing a late mission from a portable save may have no earlier profile.
 imported.brood=true;
 assert(imported.complete_mission(unsigned(Scenario::bw_protoss_campaign_5),""));
 Frontend restored_route;restored_route.init(root.c_str());
 restored_route.open_episode(campaign::opening(true,2));
 assert(restored_route.episode_resume==campaign::index(unsigned(Scenario::bw_protoss_campaign_6)));

 assert(patriots_blood<campaign::count && beast<campaign::count);
 assert(campaign::adjacent(campaign::index(unsigned(Scenario::bw_terran_campaign_6)),1)==patriots_blood);
 assert(campaign::adjacent(patriots_blood,1)==beast);
 assert(ResultScreen::next_mission(unsigned(Scenario::bw_terran_campaign_6),true,"")==patriots_blood);
 assert(ResultScreen::next_mission(unsigned(Scenario::bw_terran_campaign_7),true,"")==beast);
 assert(ResultScreen::next_mission(unsigned(Scenario::bw_terran_campaign_7),false,"")==~0u);
 {std::ofstream brief(root+"campaign/expterran07.brief");brief<<"Reactor override";}
 {std::ofstream brief(root+"campaign/expterran08.brief");brief<<"Bring medics to the beacons.";}
 for(unsigned j=brood_terran, n=0;j!=patriots_blood && n<campaign::count;j=campaign::adjacent(j,1),++n)
  episodes.completed[j]=true;
 episodes.brood=true;
 episodes.open_episode(brood_terran);
 assert(episodes.episode_resume==patriots_blood && !episodes.episode_finished);
 episodes.activate(130);
 assert(episodes.dialog==Frontend::Dialog::briefing && episodes.mission==patriots_blood);
 episodes.activate(110);
 assert(episodes.play && episodes.scenario()==unsigned(Scenario::bw_terran_campaign_7));
 assert(episodes.complete_mission(episodes.scenario(),""));
 episodes.play=false;
 episodes.open_episode(brood_terran);
 assert(episodes.episode_resume==beast && !episodes.episode_finished);
 episodes.activate(130);
 assert(episodes.dialog==Frontend::Dialog::briefing && episodes.mission==beast);
 episodes.activate(110);
 assert(episodes.play && episodes.scenario()==unsigned(Scenario::bw_terran_campaign_8));
 assert(episodes.complete_mission(episodes.scenario(),""));
 Frontend terran_progress;
 terran_progress.init(root.c_str());
 terran_progress.open_episode(brood_terran);
 assert(terran_progress.completed[patriots_blood] && terran_progress.completed[beast] && terran_progress.episode_finished);
 std::remove((root+"campaign/expterran07.brief").c_str());
 std::remove((root+"campaign/expterran08.brief").c_str());
 const auto brood_protoss=campaign::opening(true,2);
 const auto return_to_char_id=unsigned(Scenario::bw_protoss_campaign_6);
 const auto return_to_char=campaign::index(return_to_char_id);
 assert(return_to_char<campaign::count);
 const auto uraj=unsigned(Scenario::bw_protoss_campaign_4);
 const auto braxis=campaign::index(unsigned(Scenario::bw_protoss_campaign_5));
 assert(braxis<campaign::count && campaign::adjacent(campaign::index(uraj),1)==braxis);
 assert(ResultScreen::next_mission(uraj,true,"")==braxis);
 assert(ResultScreen::next_mission(campaign::missions[braxis].scenario,true,"")==return_to_char);
 {std::ofstream brief(root+"campaign/expprotoss06.brief");brief<<"Recover the Khalis crystal.";}
 Frontend protoss_progress;
 protoss_progress.init(root.c_str());
 for(unsigned j=brood_protoss,n=0;j!=return_to_char && n<campaign::count;j=campaign::adjacent(j,1),++n)
  protoss_progress.completed[j]=true;
 protoss_progress.brood=true;
 protoss_progress.open_episode(brood_protoss);
 assert(protoss_progress.episode_resume==return_to_char);
 protoss_progress.activate(130);
 assert(protoss_progress.dialog==Frontend::Dialog::briefing && protoss_progress.mission==return_to_char);
 protoss_progress.activate(110);
 assert(protoss_progress.play && protoss_progress.scenario()==return_to_char_id);
 const auto insurgent=campaign::index(unsigned(Scenario::bw_protoss_campaign_7));
 assert(insurgent<campaign::count && campaign::adjacent(return_to_char,1)==insurgent);
 assert(ResultScreen::next_mission(return_to_char_id,true,"Protoss07.scx")==insurgent);
 assert(ResultScreen::next_mission(return_to_char_id,true,"")==insurgent);
 const auto countdown=campaign::key_index("expprotoss08");
 assert(countdown<campaign::count && campaign::adjacent(insurgent,1)==countdown);
 assert(ResultScreen::next_mission(campaign::missions[insurgent].scenario,true,"")==countdown);
 std::remove((root+"campaign/expprotoss06.brief").c_str());

 // ---- Title and custom games
 f.activate(Frontend::episodes+4);settle(f);
 assert(f.dialog==D::campaign_missions && f.brood);f.back();
 tap(f,Frontend::play_custom);assert(f.dialog==D::map_list);settle(f);check_page(f.ui.page);
 assert(f.browser.size()==8 && f.browser[0].path=="folder/" && f.browser[0].file<0);
 // Folder in, and back out with B.
 f.activate(Frontend::map_rows);assert(f.folder=="folder/" && f.browser.size()==2 && f.map_selected() && f.preview_dirty);
 f.back();assert(f.dialog==D::map_list && f.folder.empty());
 f.ui.skip();settle(f);f.ui.focus(Frontend::map_rows+1);
 const auto first=f.selected_map;f.direction(2);assert(f.map_row==2 && f.selected_map!=first); // The highlight is the choice.
 for(int i=0;i<6;++i){f.refresh();f.direction(2);}
 assert(f.map_row==7 && f.map_top==3);
 // Filters look into every folder.
 f.activate(Frontend::map_filter,3);assert(f.capacity_filter==4 && f.browser.empty());
 for(int i=0;i<8;++i)f.filter_step([&](const std::string& path){return path.find("nested")!=std::string::npos?4u:2u;});
 assert(f.browser.size()==1 && f.browser[0].path=="folder/nested.scm");
 f.back();assert(!f.capacity_filter && f.dialog==D::map_list);
 f.map_key(Frontend::MapKey::find);assert(f.entry==Frontend::Entry::find);f.entered("ZZ3");
 assert(f.browser.size()==1 && f.browser[0].path=="zz3.scx");
 f.map_key(Frontend::MapKey::star);f.back();f.map_key(Frontend::MapKey::stars);assert(f.browser.size()==1);
 {Frontend again;again.init(root.c_str());assert(again.favorites==std::vector<std::string>({"zz3.scx"}));}
 f.map_key(Frontend::MapKey::star);f.map_key(Frontend::MapKey::stars);
 for(unsigned seed=0;seed<20;++seed){f.map_key(Frontend::MapKey::random,seed);assert(f.map_selected());}
 // Without a readable map there is no lobby.
 f.preview.valid=false;f.activate(Frontend::start);assert(f.dialog==D::map_list);
 // A marks the map and moves to Next; Up goes back to the same map.
 f.preview.valid=true;f.preview.players=8;settle(f);
 {const int row=f.map_row;f.ui.focus(Frontend::map_rows+row-f.map_top);f.confirm();
  assert(f.dialog==D::map_list && f.map_row==row && f.ui.hover==Frontend::start);
  f.refresh();f.direction(0);assert(f.ui.hover==Frontend::map_rows+row-f.map_top && f.map_row==row);f.confirm();f.refresh();f.confirm();}
 assert(f.dialog==D::lobby && f.slots()==lobby_slots);
 // The player's race is chosen first; Start is right below it.
 settle(f);assert(f.ui.hover==Frontend::lobby_race);
 for(unsigned p=1;p<lobby_slots;++p)assert(f.row_y(p)<f.row_y(0));
 f.direction(2);assert(f.ui.hover==Frontend::start);f.direction(1);assert(f.ui.hover==Frontend::lobby_back);
 f.direction(0);assert(f.ui.hover==Frontend::lobby_race);f.direction(0);assert(f.ui.hover==Frontend::lobby_race+int(lobby_slots)-1);
 for(int tab=0;tab<3;++tab){f.activate(MenuPage::tab_id+tab);settle(f);check_page(f.ui.page);}
 f.activate(MenuPage::tab_id);
 assert(f.match(123).enabled && f.match(123).races[1]>=0 && f.match(123).races[1]<3);
 f.activate(Frontend::lobby_race+1,4);assert(f.match(123).races[1]==-1);
 f.activate(Frontend::lobby_race+1,2);f.activate(Frontend::lobby_level+1,1);
 auto m=f.match(1);assert(m.races[1]==2 && m.difficulty==AiDifficulty::medium && m.side_difficulty[1]==1);
 for(unsigned race=0;race<3;++race){f.activate(Frontend::lobby_race,int(race));assert(f.match(1).races[0]==int(race));}
 f.activate(Frontend::lobby_funds,2);assert(f.match(1).minerals==500);
 f.activate(Frontend::lobby_color+1,int(f.setup.colors[0]));assert(f.setup.colors[0]!=f.setup.colors[1]);
 f.setup.game_type=1;assert(f.match(1).teams[0]!=f.match(1).teams[1]);
 f.setup.game_type=2;assert(f.match(1).minerals==50);settle(f);assert(!f.ui.page.find(Frontend::lobby_race));
 f.setup.game_type=0;f.preview.players=2;for(unsigned p=2;p<lobby_slots;++p)assert(f.match(1).races[p]==-1);
 f.activate(Frontend::start);assert(f.play);f.play=false;
 {Frontend again;again.init(root.c_str());assert(again.restore_custom());assert(again.maps[again.selected_map].name==f.maps[f.selected_map].name && again.setup.funds==2 && again.setup.opponents[1]==2);}
 f.back();assert(f.dialog==D::map_list);f.back();assert(f.dialog==D::none);
 // ---- Title keys: the row slides to the other expansion
 f.page=0;f.page_pos=0;settle(f);f.ui.focus(Frontend::episodes+2);
 f.direction(1);assert(f.page==1 && f.ui.hover==Frontend::episodes+3);
 f.direction(3);assert(f.page==0 && f.ui.hover==Frontend::episodes+2);
 tap(f,Frontend::page_right);assert(f.page==1);settle(f);assert(!f.ui.page.find(Frontend::page_right));
 tap(f,Frontend::page_left);assert(f.page==0);settle(f);assert(!f.ui.page.find(Frontend::page_left));
 f.back();assert(f.dialog==D::exit);settle(f);check_page(f.ui.page);f.confirm();assert(f.dialog==D::none);
 f.back();tap(f,Frontend::quit_game);assert(f.quit);f.quit=false;f.dialog=D::none;
 // ---- Options and their file
 tap(f,Frontend::options_button);assert(f.dialog==D::options);
 for(int tab=0;tab<5;++tab){f.activate(MenuPage::tab_id+tab);settle(f);check_page(f.ui.page);}
 f.activate(OptionsMenu::language,1);f.activate(OptionsMenu::cancel);assert(f.options.language==0 && f.dialog==D::none);
 f.activate(Frontend::options_button);f.activate(OptionsMenu::language,1);f.activate(OptionsMenu::ok);assert(f.options.language==1 && f.dialog==D::none);
 f.options.music=30;f.options.effects=60;f.options.portraits=false;f.options.name="Zoja";f.options.gameplay.flags^=1ull<<Gameplay::Train;f.save();
 {Frontend again;again.init(root.c_str());const auto& o=again.options;
  assert(o.music==30 && o.effects==60 && !o.portraits && o.name=="Zoja" && o.language==1 && o.gameplay.flags==f.options.gameplay.flags);}
 // ---- Saved games
 tap(f,Frontend::load_button);assert(f.load && !f.load_replays && !f.play);f.load=false;
 mkdir((root+"saves").c_str(),0700);
 for(int i=0;i<7;++i)std::ofstream(root+"saves/game "+std::to_string(i)+".ob3").put('x');
 std::ofstream(root+"saves/session.ob3").put('x');
 f.saves.begin(SaveMenu::Mode::load,root+"saves/",[](const char* path,SaveInfo& info,char*,std::size_t){info.scenario=16;return !std::strstr(path,"game 3");});
 f.dialog=D::load_slots;settle(f);check_page(f.ui.page);assert(f.saves.list.slots.size()==7);
 f.direction(2);assert(f.saves.selected==1);
 for(int i=0;i<9;++i){f.refresh();f.direction(2);}
 assert(f.saves.selected==6 && f.saves.top==2);
 int locked=-1;for(int i=0;i<7;++i)if(f.saves.list.slots[i].name=="game 3")locked=i;
 f.saves.selected=locked;settle(f);assert(!f.ui.page.find(SaveMenu::open) && f.ui.page.find(SaveMenu::left));
 // A save that cannot be opened says why and comes back to the list.
 f.saves.top=std::min(locked,2);settle(f);f.ui.focus(SaveMenu::rows+locked-f.saves.top);f.confirm();
 assert(f.dialog==D::error && f.load_path.empty());settle(f);check_page(f.ui.page);f.confirm();assert(f.dialog==D::load_slots);
 f.saves.selected=(locked+1)%7;f.activate(SaveMenu::open);
 assert(!f.watch && f.load_path==f.saves.slot()->path);
 // ---- Ten places to save in: used ones keep their number, empty ones wait
 {
  const auto readable=[](const char* path,SaveInfo& info,char*,std::size_t){info.scenario=16;FILE* file=std::fopen(path,"r");if(file)std::fclose(file);return file!=nullptr;};
  const auto folder=root+"saves/";const auto there=[&](const std::string& n){struct stat st{};return !stat((folder+n).c_str(),&st);};
  const auto write=[](const std::string& path){std::ofstream(path).put('y');return true;};
  std::ofstream(folder+"slot2.ob3").put('x');
  SaveMenu menu;menu.begin(SaveMenu::Mode::save,folder,readable);check_page(menu.page(9,true));
  auto& slots=menu.list.slots;assert(slots.size()==SaveSlots::places && slots[1].name=="Slot 2" && !slots[1].empty);
  assert(slots[8].empty && slots[9].empty && slots[8].name=="Slot 9");
  menu.selected=8;menu.top=5;const auto page=menu.page(9,true);
  assert(page.find(SaveMenu::rows+3)->dim && page.find(SaveMenu::rows+3)->value=="Empty" && !page.find(SaveMenu::rows)->dim && page.find(SaveMenu::open)->label=="Save");
  assert(menu.list.store(folder,8,"Zoja",write)=="Zoja" && there("Zoja.ob3"));
  assert(menu.list.store(folder,9,"zoja",write)=="zoja 2" && there("zoja 2.ob3") && there("Zoja.ob3")); // Nobody else's file is touched.
  assert(menu.list.store(folder,1,"Slot 2",write)=="Slot 2" && there("slot2.ob3"));
  assert(menu.list.store(folder,8,"Nova",[](const std::string&){return false;}).empty() && there("Zoja.ob3")); // A failed save keeps the old one.
  assert(menu.list.store(folder,8,"Nova",write)=="Nova" && there("Nova.ob3") && !there("Zoja.ob3"));
  menu.begin(SaveMenu::Mode::save,folder,readable);
  assert(slots.size()==10 && slots[8].name=="Nova" && slots[9].name=="zoja 2" && slots[1].name=="Slot 2");
  assert(menu.list.store(folder,8,"",write)=="Slot 9" && there("Slot 9.ob3") && !there("Nova.ob3"));
  std::ofstream(folder+"more.ob3").put('x');std::ofstream(folder+"extra.ob3").put('x');
  menu.begin(SaveMenu::Mode::save,folder,readable);assert(slots.size()==12 && slots[8].name=="Slot 9"); // More files than places: all stay in reach.
  for(auto name:{"slot2.ob3","Slot 9.ob3","zoja 2.ob3","more.ob3","extra.ob3","slots.txt"})assert(!std::remove((folder+name).c_str()));
 }
 for(int i=0;i<7;++i)std::remove((root+"saves/game "+std::to_string(i)+".ob3").c_str());
 std::remove((root+"saves/session.ob3").c_str());rmdir((root+"saves").c_str());
 for(unsigned i=0;i<6;++i)std::remove((root+"maps/zz"+std::to_string(i)+".scx").c_str());
 for(auto name:{"maps/test.scx","maps/no.txt","maps/folder/nested.scm","player1.cfg","favorite-maps.txt","last-custom.txt","campaign/terran01.brief","campaign/terran01.brief-audio","campaign/terran02.brief"})std::remove((root+name).c_str());
 std::remove(f.progress_path().c_str());
 for(auto name:{"maps/folder","maps","campaign"})rmdir((root+name).c_str());
 rmdir(d);
 puts("Pause pages + menu controller + campaign routes + map browser + lobby + options + saves PASS");
}
