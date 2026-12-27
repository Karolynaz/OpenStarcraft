#include "hud_layout.h"
#include "command_grid.h"
#include "selection_info.h"
#include "controls.h"
#include "ui_art.h"
#include <atomic>
#include <cassert>
#include <cstdio>
#include <string>
namespace fake {std::atomic<unsigned> queued{0},allocations{0},pauses{0};std::vector<Draw> draws;}
int main(int argc,char**argv){assert(argc==2);using namespace port3ds;
 // Openings shared by the three frames.
 const HudLayout::Rect map={9,14,96,128},card={116,22,193,113},info={10,153,218,81},side={243,153,67,81};
 auto inside=[](HudLayout::Rect r,HudLayout::Rect in){return r.x>=in.x && r.y>=in.y && r.x+r.w<=in.x+in.w && r.y+r.h<=in.y+in.h;};
 for(unsigned i=0;i<12;++i){const auto r=HudLayout::selection(i);assert(inside(r,info));assert(r.hit(r.x+35,r.y+32));assert(!r.hit(r.x+36,r.y));}
 for(unsigned i=1;i<6;++i)assert(HudLayout::selection(i-1).x+36==HudLayout::selection(i).x && HudLayout::selection(i+6).y>=HudLayout::selection(i).y+33);
 for(unsigned i=0;i<5;++i){const auto c=ProductionPanel::cell(i);SelectionInfo busy;busy.valid=busy.own=true;busy.count=1;busy.work=WorkKind::training;busy.queue_count=5;assert(ProductionPanel::hit(c.x+2,c.y+2,busy)==int(i));assert(inside({c.x,c.y,c.w,c.h},info));}
 for(unsigned i=0;i<4;++i)assert(inside(HudLayout::upgrade(i),info));
 for(unsigned i=0;i<8;++i)assert(inside(HudLayout::cargo(i),info));
 assert(HudLayout::selection_cards(12)==12 && HudLayout::selection_cards(13)==11 && HudLayout::selection_cards(200)==11);
 const auto portrait=HudLayout::portrait(),clock=HudLayout::clock(),terrain=HudLayout::terrain(),alliance=HudLayout::alliance();
 assert(inside(portrait,side) && inside(clock,side) && clock.y+clock.h<=portrait.y);
 assert(inside(terrain,map) && inside(alliance,map) && inside(HudLayout::minimap(),map) && terrain.x+terrain.w<=alliance.x && terrain.y+terrain.h<=HudLayout::minimap().y);
 Controls controls;controls.map_size(128,96);auto m=controls.minimap_bounds();const auto box=HudLayout::minimap();
 assert(m.x==box.x && m.y==box.y+11.5f && m.w==92 && m.h==69);assert(!controls.minimap_touch(13,54));assert(controls.minimap_touch(57,93));assert(controls.camera_x==1848 && controls.camera_y==1416);
 for(unsigned race=0;race<3;++race){UiArt art;assert(art.load((std::string(argv[1])+"/ui/"+HudLayout::skin(race)).c_str()));unsigned w=0,h=0;assert(art.size("hud",w,h) && w==320 && h==240);assert(fake::allocations==1);
  for(const char* key:{"key_A","key_X","key_Y","key_R+A","key_R+B","key_L+A"}){assert(art.size(key,w,h) && h==12);assert(w==12 || w==23);}
  assert(art.size("t10_W_41",w,h) && h==13);fake::draws.clear();assert(art.draw("hud",0,0));auto d=fake::draws.back();assert(d.sub.width==320 && d.sub.height==240 && d.sx==1 && d.sy==1);
  for(unsigned i=0;i<9;++i){auto c=CommandGrid::cell(i);assert(c.w==36 && c.h==34);assert(inside({c.x,c.y,c.w,CommandGrid::badge_y(i)+12-c.y},card));}
 }
 assert(fake::allocations==0);puts("Three race HUD pages/native badges; selection/queue/cargo/portrait/map button bounds; aspect-fit minimap and camera touch PASS");
}
