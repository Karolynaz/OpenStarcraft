#include "frontend.h"
#include <cassert>
#include <cstdio>
#include <cstring>
int main(int argc,char**argv){using namespace port3ds;assert(argc==2);
 for(unsigned i=0;i<campaign::count;++i){Frontend f;f.base=std::string(argv[1])+"/maps";f.open_briefing(i);
  assert(f.rich_briefing && f.dialog==Frontend::Dialog::story && !f.story.empty() && (!f.location.empty() || campaign::bonus(campaign::missions[i])) && !f.objectives.empty());
  assert(f.briefing.size()==f.briefing_voices.size() && f.briefing.size()==f.briefing_portraits.size() && f.briefing.size()==f.briefing_cast.size() && f.briefing.size()==f.briefing_slots.size());
  if(i==0)assert(f.briefing_cast[0][3]==17 && f.briefing_slots[0]==3);
  f.layout_story([](const char* t){return std::strlen(t)*7.f;},Frontend::story_width);assert(!f.story_text.empty() && f.story_typing() && f.story_shade()==1);
  // Line by line from below, then up and away with the dark layer behind it; the picture stays.
  float offset=0;while(f.story_typing()){f.update_presentation(.1f,false);assert(f.story_offset()>=offset);offset=f.story_offset();}
  for(int n=0;n<4000 && f.story_shade()>0;++n)f.update_presentation(.1f,false);
  assert(f.story_shade()==0 && f.story_offset()==f.story_gone() && !f.play && f.dialog==Frontend::Dialog::story);
  f.scroll_story(-100000);assert(f.story_offset()<=Frontend::story_view_height+.01f && f.story_offset()>=Frontend::story_line_height && f.story_shade()==1);
  f.paginate_briefing([](const char* t){return std::strlen(t)*8.f;},Frontend::briefing_width,Frontend::briefing_rows);
  for(unsigned j=0;j<f.briefing.size();++j){assert(f.briefing_portraits[j]<=110 && f.briefing_slots[j]<=4);for(auto id:f.briefing_cast[j])assert(id<=110);assert(!f.briefing[j].empty());}
  const auto mission=f.mission;
  f.direction(3);f.direction(1);f.move(3,.1f);f.move(-1,.1f);f.move(1,.1f);f.move(-1,.1f);
  assert(f.mission==mission && f.dialog==Frontend::Dialog::story);
  f.confirm();assert(f.dialog==Frontend::Dialog::briefing && f.briefing_page==0 && !f.play);
  assert(!f.briefing_ready());f.activate(Frontend::brief_start);assert(!f.play);
  f.update_presentation(.3f,false);assert(!f.briefing_ready() && f.briefing_elapsed==0);
  f.update_presentation(.4f,false);assert(f.briefing_ready() && f.briefing_elapsed==0);
  // Nothing glows until a key looks for Start; Cancel is the other button.
  f.refresh();assert(f.ui.page.items.size()==2 && f.ui.page.find(Frontend::brief_start) && f.ui.page.find(Frontend::brief_back) && f.ui.hover!=Frontend::brief_start);
  f.update_presentation(2,false);assert(f.briefing_elapsed==0 && !f.briefing_started);
  // Right looks for Start and left for Cancel, in every room.
  f.ui.skip();f.direction(1);assert(f.ui.hover==Frontend::brief_start);f.direction(1);assert(f.ui.hover==Frontend::brief_start);
  f.direction(3);assert(f.ui.hover==Frontend::brief_back);f.direction(3);assert(f.ui.hover==Frontend::brief_back && f.dialog==Frontend::Dialog::briefing);
  for(unsigned n=0;n<2000 && !f.briefing_done;++n){f.briefing_started=true;f.update_presentation(1,false);}
  assert(f.briefing_done && f.briefing_sound()==0 && f.briefing_portrait()==110 && !f.play);
  auto serial=f.briefing_serial;f.replay_briefing();assert(f.briefing_serial!=serial && !f.briefing_done && f.briefing_page==0);
  assert(f.briefing_ready());f.activate(Frontend::brief_start);
  assert(f.briefing_loading && f.campaign_start && !f.play && f.scenario()==campaign::missions[i].scenario);
  f.update_presentation(.3f,false);assert(!f.play && f.briefing_slide()>0);f.back();assert(f.dialog==Frontend::Dialog::briefing);f.update_presentation(.4f,false);assert(f.play && f.briefing_slide()==1);
 }
 Frontend f;f.rich_briefing=true;f.dialog=Frontend::Dialog::briefing;f.briefing_entry=Frontend::briefing_entry_seconds;f.briefing={"a","b"};f.briefing_times={4000,4000};f.briefing_groups={0,0};f.update_presentation(4,true);assert(f.briefing_page==1);f.update_presentation(4,true);assert(!f.briefing_done);f.update_presentation(.1,false);assert(f.briefing_done);
 printf("All %u private presentations: story/scroll/objectives separation/timed dialogue/portrait metadata/replay/start/cancel PASS\n",campaign::count);
}
