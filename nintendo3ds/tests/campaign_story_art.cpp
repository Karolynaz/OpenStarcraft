// Host GPU contract: both story crops are native-size and their texture pages
// are freed before briefing. This does not claim to emulate the physical GPU.
#include <citro2d.h>
#include <string>
#include <cassert>
#include <cstdio>
#include "briefing_art.h"
namespace fake {
std::atomic<unsigned> queued{0},allocations{0},pauses{0};
std::vector<Draw> draws;
}
int main(int argc,char**argv){
 assert(argc==2);using namespace port3ds;
 for(unsigned mission=0;mission<campaign::count;++mission){
  Frontend f;f.base=std::string(argv[1])+"maps";f.open_briefing(mission);
  assert(f.rich_briefing && f.dialog==Frontend::Dialog::story);
  BriefingArt art;assert(art.sync(f,argv[1]));
  fake::draws.clear();assert(art.story_top() && art.story_bottom());
  assert(fake::draws.size()==2);
  for(unsigned i=0;i<2;++i){const auto& draw=fake::draws[i];
   assert(draw.x==0 && draw.y==0 && draw.sx==1 && draw.sy==1);
   assert(draw.sub.width==(i?320:400) && draw.sub.height==240);
  }
  f.begin_briefing();assert(art.sync(f,argv[1]));
  MenuAnimation empty_animation;
  fake::draws.clear();art.room(f,empty_animation,0);
  assert(fake::draws.size()==1 && fake::draws[0].sub.width==320 && fake::draws[0].sub.height==240); // The metal is drawn by the menu art.
  f.update_presentation(Frontend::briefing_entry_seconds,false);
  assert(f.briefing_ready() && f.briefing_slide()==0);
  fake::draws.clear();art.portraits(f,empty_animation,1);
  unsigned expected_faces=0;for(auto portrait:f.briefing_cast.at(f.briefing_page))if(portrait<110)++expected_faces;assert(fake::draws.size()==expected_faces);
  for(const auto& face:fake::draws){
   assert(face.sub.width==60 && face.sub.height==56 && face.sx==64.f/60 && face.sy==64.f/56);
   bool found=false;for(unsigned i=0;i<4;++i){const auto r=BriefingLayout::face(i);found=found || (face.x==r.x+(r.w-64)/2.f && face.y==r.y+(r.h-64)/2.f);}
   assert(found && face.sx>0 && face.sy>0); // Native Figma rectangle, never mirrored.
  }
  fake::draws.clear();assert(art.briefing_top());
  assert(fake::draws.size()==1 && fake::draws[0].sub.width==400 && fake::draws[0].sub.height==240 && fake::draws[0].sx==1 && fake::draws[0].sy==1);
  assert(!art.story_top() && !art.story_bottom());
  art.release_room();assert(!art.briefing_top());fake::draws.clear();art.shot();
  assert(fake::draws.size()==1 && fake::draws[0].sub.width==128 && fake::draws[0].sub.height==128);
  art.loading_bottom();assert(fake::draws.size()==2 && fake::draws[1].sub.width==128 && fake::draws[1].sx==2.5f && fake::draws[1].sy==240.f/128);
  // Both loading photos share one texture; no additional linear allocation.
  assert(fake::allocations==1);
  art.clear();assert(fake::allocations==0);
 }
 printf("All %u native-sized dual-screen story crops, release before briefing, bounded loading textures and cleanup PASS\n",campaign::count);
}
