#pragma once
#include "graphics.h"
#include "menu_draw.h"
#include "selection_draw.h"
#include "command_grid.h"
#include "tactics.h"
namespace port3ds {
// Overlays of the top screen. World marks follow the camera and the zoom.
inline void draw_oval(float x,float y,float rx,float ry,unsigned color){
 constexpr int parts=40;constexpr float step=6.2831853f/parts;
 for(int i=0;i<parts;++i){const float a=i*step,b=a+step;
  C2D_DrawTriangle(x,y,color,x+std::cos(a)*rx,y+std::sin(a)*ry,color,x+std::cos(b)*rx,y+std::sin(b)*ry,color,0);}
}
inline void draw_marks(const std::vector<Tactics::Mark>& marks,float cx,float cy,int width,int height,C2D_TextBuf text){
 using M=Tactics::Mark;
 for(auto& m:marks){
  const float x=m.x-cx,y=m.y-cy;
  switch(m.kind){
  case M::disc:draw_oval(x,y,m.w,m.w,(m.color&0xffffffu)|39u<<24);
  // fall through
  case M::ring:{
   if(x+m.w<0 || y+m.w<0 || x-m.w>width || y-m.w>height)break;
   const int parts=std::max(12,std::min(72,m.w/3));const float step=6.2831853f/parts;
   for(int i=0;i<parts;++i){
    if(m.kind==M::ring && i%2)continue;
    const float a=i*step,b=a+step;
    C2D_DrawLine(x+std::cos(a)*m.w,y+std::sin(a)*m.w,m.color,x+std::cos(b)*m.w,y+std::sin(b)*m.w,m.color,1,0);
   }
   break;
  }
  case M::field:if(x+m.w>0 && y+m.h>0 && x-m.w<width && y-m.h<height)draw_oval(x,y,m.w,m.h,m.color);break;
  case M::bar:if(x+m.w>0 && x<width && y>-4 && y<height){fill(x,y,m.w,4,ink::rgb(0x081129));fill(x+1,y+1,m.h,2,m.color);}break;
  case M::line:{
   const float dx=m.w-m.x,dy=m.h-m.y,len=std::hypot(dx,dy);
   if(len<1)break;
   for(float d=0;d<len;d+=10){
    const float e=std::min(len,d+6),ax=x+dx*d/len,ay=y+dy*d/len;
    if(ax>-10 && ay>-10 && ax<width+10 && ay<height+10)C2D_DrawLine(ax,ay,m.color,x+dx*e/len,y+dy*e/len,m.color,1.2f,0);
   }
   break;
  }
  case M::label:{
   if(x<-60 || x>width+60 || y<22 || y>height)break;
   const float w=ui_width(text_scratch(),m.text.c_str(),.4f);
   fill(x-w/2-3,y,w+6,12,ink::rgb(0x030712,173));ui_text(text,m.text.c_str(),x,y,.4f,m.color,true);
   break;
  }
  }
 }
}
inline void shadow_text(C2D_TextBuf text,const char* s,float x,float y,float size,unsigned color){
 ui_text(text,s,x+1,y+1,size,ink::rgb(0));ui_text(text,s,x,y,size,color);
}
// The black box with a red edge that explains a command.
inline void draw_tip(const Tactics::Tip& tip,Graphics& graphics,const Engine& engine,C2D_TextBuf text,int bottom){
 if(tip.empty())return;
 constexpr float size=.46f;constexpr int step=14;
 float width=0;for(auto& l:tip.lines)width=std::max(width,ui_width(text_scratch(),l.c_str(),size));
 std::string values[3];float row=0;
 for(int i=0;i<3;++i){
  if(!tip.cost[i] && !(i==2 && tip.half_supply))continue;
  values[i]=std::to_string(tip.cost[i])+(i==2 && tip.half_supply?".5":"");row+=27+ui_width(text_scratch(),values[i].c_str(),size);
 }
 const char* hint=tip.automatic?"SELECT: automatic on / off":nullptr;
 if(hint)width=std::max(width,ui_width(text_scratch(),hint,.4f));
 const int w=int(std::min(384.f,std::max(width,row)+16)),h=9+step*int(tip.lines.size())+(row>0?step+3:0)+(hint?step-1:0);
 const int x=(400-w)/2,y=bottom-h;
 fill(x,y,w,h,ink::rgb(0xa51b12));fill(x+1,y+1,w-2,h-2,ink::rgb(0));
 int at=y+4;
 for(auto& l:tip.lines){ui_limited(text,l.c_str(),x+8,at,size,w-14,1,&l==&tip.lines.front()?ink::text:ink::rgb(0xc1c6f6));at+=step;}
 if(row>0){
  float left=x+8;
  for(int i=0;i<3;++i)if(!values[i].empty()){
   graphics.ui_image(engine.resource_icon(i),left,at+1,1,engine);
   ui_text(text,values[i].c_str(),left+17,at,size,tip.short_of[i]?ink::rgb(0xff5040):ink::rgb(0xc1c6f6));
   left+=27+ui_width(text_scratch(),values[i].c_str(),size);
  }
  at+=step+2;
 }
 if(hint)ui_text(text,hint,x+8,at,.4f,ink::value);
}
// Idle workers, production and army on the right; control groups on the left.
inline void draw_management(const Tactics& tactics,const Engine& engine,Graphics& graphics,C2D_TextBuf text){
 const auto& g=tactics.gameplay();const auto& c=tactics.counts();
 auto chip=[&](int x,int w){fill(x,223,w,15,ink::rgb(0x385576));fill(x+1,224,w-2,13,ink::rgb(0x070e19));};
 int right=396;
 auto add=[&](const std::string& s,unsigned color,int icon=-1){
  const int w=int(ui_width(text_scratch(),s.c_str(),.42f))+8+(icon>=0?14:0);right-=w;chip(right,w);
  if(icon>=0)graphics.ui_image(engine.command_icon(unsigned(icon)),right+2,225,.32f,engine);
  ui_text(text,s.c_str(),right+4+(icon>=0?14:0),224,.42f,color);right-=3;
 };
 const auto yellow=ink::rgb(0xf0d050),normal=ink::rgb(0xc1c6f6);
 const unsigned race=engine.snapshot(false,false).human_race;
 if(g[Gameplay::Idle] && c.idle_workers)add(std::to_string(c.idle_workers),yellow,race==0?41:race==2?64:7);
 if(g[Gameplay::Overview] && c.producers)add("Prod "+std::to_string(c.idle_production)+" idle",c.idle_production?yellow:normal);
 if(g[Gameplay::IdleArmy] && c.idle_army)add("Army "+std::to_string(c.idle_army),yellow);
 if(g[Gameplay::Groups]){
  int x=4;
  for(unsigned i=0;i<4;++i)if(const unsigned n=engine.group_size(i)){
   const auto s=std::to_string(n);const int w=int(ui_width(text_scratch(),s.c_str(),.42f))+20;chip(x,w);
   // The D-pad direction that recalls this group.
   if(i==0)for(int k=0;k<4;++k)fill(x+7-k,227+k,2*k+1,1,yellow);
   else if(i==2)for(int k=0;k<4;++k)fill(x+4+k,229+k,7-2*k,1,yellow);
   else for(int k=0;k<4;++k)fill(i==1?x+9-k:x+5+k,230-k,1,2*k+1,yellow);
   ui_text(text,s.c_str(),x+15,224,.42f,normal);x+=w+3;
  }
 }
}
inline void draw_notices(const Tactics& tactics,std::uint64_t now,C2D_TextBuf text){
 int y=203;unsigned i=0;
 for(auto& n:tactics.notices()){
  if(i==3 || now>=n.until)break;
  const int w=std::min(200,int(ui_width(text_scratch(),n.title.c_str(),.44f))+15);
  fill(4,y,w,15,ink::rgb(0x060b17));fill(4,y,2,15,i?ink::rgb(0x5978ae):ink::rgb(0xedb842));
  ui_limited(text,n.title.c_str(),11,y+1,.44f,w-10,1,ink::rgb(0xc1c6f6));y-=17;++i;
 }
}
// Slot that calls every building "of one kind" to work, drawn over a command.
inline void draw_cue(const Tactics::Cue& cue,int x,int y,int w,int h,C2D_TextBuf text){
 if(cue.automatic)fill(x+2,y+h-4,w-4,2,ink::rgb(0x74ef4a));
 if(cue.cooldown<=0 || cue.peak<=0)return;
 const int part=h*cue.cooldown/cue.peak;
 fill(x,y+h-part,w,part,ink::rgb(0x071328,142));
 ui_text(text,std::to_string((cue.cooldown+999)/1000).c_str(),x+w/2.f,y+h/2.f-8,.5f,ink::rgb(0xffffff),true);
}
// Touchable card while nothing is selected.
constexpr unsigned quick_count=9;
inline void draw_quick_card(const Tactics& tactics,const Engine&,Graphics&,C2D_TextBuf text,int pressed){
 static const char* names[quick_count][2]={{"All","SELECT"},{"Army","R+X"},{"Workers","R+Y"},{"Event","S+B"},
  {"Idle","S+X"},{"Whole","S+Y"},{"Prod.","S+L"},{"Base","S+R"},{"Resting",""}};
 static const char* second[quick_count]={"units","on screen","on screen","last","worker","army","idle","next","army"};
 (void)tactics;
 for(unsigned i=0;i<quick_count;++i){
  const auto c=CommandGrid::cell(i);
  fill(c.x,c.y,36,34,ink::rgb(0x09152c));
  hud_edge({c.x,c.y,36,34},pressed==int(i));
  const float a=std::min(.34f,.34f*34/std::max(1.f,ui_width(text_scratch(),names[i][0],.34f)));
  const float b=std::min(.3f,.3f*34/std::max(1.f,ui_width(text_scratch(),second[i],.3f)));
  ui_text(text,names[i][0],c.x+18,c.y+2,a,ink::rgb(0xffffff),true);
  ui_text(text,second[i],c.x+18,c.y+11,b,ink::rgb(0xc1c6f6),true);
  if(*names[i][1]){const float k=std::min(.32f,.32f*34/std::max(1.f,ui_width(text_scratch(),names[i][1],.32f)));ui_text(text,names[i][1],c.x+18,c.y+22,k,ink::rgb(0xf0d050),true);}
 }
}
inline void draw_cargo(const Tactics::Passenger& p,HudLayout::Rect c,Graphics& graphics,const Engine& engine){
 graphics.ui_image(engine.command_icon(p.icon),c.x+1,c.y,.48f,engine);
 hud_edge({c.x,c.y,c.w,c.h},p.leaving);
}
}
