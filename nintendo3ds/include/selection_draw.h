#pragma once
#include "selection_info.h"
#include "frontend_draw.h"
#include "graphics.h"
#include "panel_text.h"
#include "hud_layout.h"
#include <string>
namespace port3ds {
inline void draw_unit_bars(const UnitView& u,int cx,int cy,Graphics& graphics,const Engine& engine,float zoom=1){
 const int width=std::min(255,(int(u.bar_width*zoom)-1)/3*3);
 const int x=int(std::lround((u.x-cx)*zoom))-width/2,y=int(std::lround((u.bar_y-cy)*zoom));
 if(width<=0 || x+width<=0 || x>=400 || y+15<=0 || y>=240)return;
 const int rows=1+(u.max_shields>0)+(u.max_energy>0);
 C2D_DrawRectSolid(x-1,y-1,0,width+2,4*rows+1,C2D_Color32(8,12,13,240));
 auto row=[&](int at,int value,int max_value,unsigned color){
  const auto segments=width/3;
  const unsigned filled=3*std::min(segments,std::max(value>0?1:0,(value*segments+max_value/2)/max_value));
  if(filled)graphics.ui_image({0,0,selection_bar_image,color,11},x,at,1,engine,filled);
  if(filled<unsigned(width))graphics.ui_image({0,0,selection_bar_image,0,11},x+int(filled),at,1,engine,width-filled,filled);
 };
 int at=y;
 if(u.max_shields){row(at,u.shields,u.max_shields,4);at+=4;}
 row(at,u.hp,u.max_hp,u.hp*3>=u.max_hp*2?1:u.hp*3>=u.max_hp?2:3);at+=4;
 if(u.max_energy)row(at,u.energy,u.max_energy,5);
}
// Buttons and cells have no box of their own; only the focused one is outlined.
inline void hud_edge(UiRect r,bool lit){if(lit)ui_border(r,ink::hot);}
// Green segments in a thin frame, as in the original console.
inline void draw_progress(int x,int y,int segments,int remaining,int total){
 const int w=segments*3+5,filled=total>0?std::max(0,std::min(segments,(total-remaining)*segments/total)):0;
 fill(x,y,w,9,ink::rgb(0x5b6068));fill(x+1,y+1,w-2,7,ink::rgb(0));
 for(int i=0;i<filled;++i)fill(x+3+i*3,y+3,2,3,ink::rgb(0x29ae25));
}
inline void draw_group_wireframe(const UnitView& u,Graphics& graphics,const Engine& engine,HudLayout::Rect cell){
 const auto frame=engine.unit_wireframe(u.type,u.hp,u.max_hp,u.shields,true);
 if(!graphics.ui_image(frame,cell.x+2,cell.y,frame.image==group_wireframe_image?1.f:.5f,engine))
    graphics.ui_image(engine.command_icon(u.type),cell.x+4,cell.y+3,.8f,engine);
}
// Wireframe and life on the left; name, state and icons beside them.
inline void draw_selection_info(const SelectionInfo& info,Graphics& graphics,const Engine& engine,UiArt& art){
 constexpr int left=80,room=146;
 char text[96];
 auto fraction=[&](int value,int max,int y,char color){
  std::snprintf(text,sizeof text,"%d/%d",value,max);
  panel_text(art,text,42-std::min(64,panel_width(art,text))/2,y,color,66);
 };
 const int wire=info.max_shields?147:151;
 if(!graphics.ui_image(engine.unit_wireframe(info.type,info.hp,info.max_hp,info.shields),10,wire,1,engine))graphics.ui_image(engine.command_icon(info.type),24,wire+15,1,engine);
 if(info.max_shields)fraction(info.shields,info.max_shields,210,'B');
 // Minerals and geysers have no life to show, and no name in the catalogues.
 if(info.max_hp && !info.resource)fraction(info.hp,info.max_hp,info.max_shields?221:218,'G');
 panel_text(art,info.resource?(info.minerals?"Mineral Field":"Vespene Geyser"):info.name,left,156,'Y',room);
 const bool working=info.work!=WorkKind::none;
 // A Carrier keeps its count in view while it builds another Interceptor.
 if(working)std::snprintf(text,sizeof text,"%s",info.work==WorkKind::training?"Training":info.work==WorkKind::research?"Researching":info.work==WorkKind::upgrade?"Upgrading":info.work==WorkKind::morph?"Morphing":info.work==WorkKind::addon?"Building add-on":"Under Construction");
 else if(info.resource)std::snprintf(text,sizeof text,"%s: %d",info.minerals?"Minerals":"Gas",info.resource_left);
 else if(info.space_total)std::snprintf(text,sizeof text,"Passengers: %d  Space: %d/%d",info.passengers,info.space_used,info.space_total);
 else if(info.max_ammo)std::snprintf(text,sizeof text,"%s: %d/%d",info.interceptors?"Interceptors":"Scarabs",info.ammo,info.max_ammo);
 else if(info.max_energy)std::snprintf(text,sizeof text,"Energy: %d/%d",info.energy,info.max_energy);
 else if(info.ground_weapon || info.air_weapon || info.kills)std::snprintf(text,sizeof text,"Kills: %d",info.kills);
 else text[0]=0;
 panel_text(art,text,left,169,'W',room);
 if(working){
  if(info.max_ammo){std::snprintf(text,sizeof text,"%d/%d",info.ammo,info.max_ammo);panel_text(art,text,left+room-panel_width(art,text),169,'W',room);}
  draw_progress(left,184,46,info.remaining,info.total);
  if(info.work==WorkKind::construction)return;  // The command card cancels it.
  const unsigned slots=info.work==WorkKind::training?5:1;
  for(unsigned i=0;i<slots;++i){
   const auto c=ProductionPanel::cell(i);const unsigned icon=i==0?info.work_icon:info.queue[i];
   if(i==0 || i<info.queue_count)graphics.ui_image(engine.command_icon(icon),c.x,c.y+1,.8f,engine);
   else {std::snprintf(text,sizeof text,"%u",i+1);panel_text(art,text,c.x+11,c.y+8,'H',12);}
  }
  return;
 }
 if(info.resource){std::snprintf(text,sizeof text,"Assigned workers: %d",info.assigned);panel_text(art,text,left,182,'W',room);return;}
 if(info.space_total)return;                     // The passengers take the row.
 if((info.max_energy || info.max_ammo) && (info.ground_weapon || info.air_weapon || info.kills)){
  std::snprintf(text,sizeof text,"Kills: %d",info.kills);panel_text(art,text,left,182,'W',room);
 }
 auto badge=[&](HudLayout::Rect c,const char* value){
  const int w=panel_width(art,value);
  fill(c.x+c.w-w-4,c.y+22,w+4,12,ink::rgb(0));panel_text(art,value,c.x+c.w-w-2,c.y+22,'W',34);
 };
 unsigned slot=0;
 for(;slot<info.upgrade_count && slot<4;++slot){
  const auto c=HudLayout::upgrade(slot);
  graphics.ui_image(engine.command_icon(info.upgrades[slot].icon,info.upgrades[slot].level>0),c.x,c.y,1,engine);
  std::snprintf(text,sizeof text,"%d",info.upgrades[slot].level);badge(c,text);
 }
 if(info.carried_powerup && slot<4){const auto c=HudLayout::upgrade(slot);graphics.ui_image(engine.command_icon(info.carried_powerup),c.x,c.y,1,engine);badge(c,"Carry");}
}
}
