#pragma once
#include "menu_art.h"
#include "text_draw.h"
#include "save_slots.h"
#include "map_preview.h"
#include "../art/orbit.h"
#include "ui_art.h"
namespace port3ds {
// Orbitron when it has the glyphs and fits, otherwise the system font.
inline void menu_label(C2D_TextBuf text,UiRect r,const std::string& s,bool lit,bool enabled=true,bool large=true){
 const int w=MenuArt::width(s.c_str());
 if(!large && w>=0 && MenuArt::width(s.c_str(),false)<=r.w-4){menu_art().caption(r,s.c_str(),lit,enabled,false);return;}
 if(w>=0 && (w<=r.w-6 || MenuArt::width(s.c_str(),false)<=r.w-4)){menu_art().caption({r.x+2,r.y,r.w-4,r.h},s.c_str(),lit,enabled);return;}
 ui_centered(text,s.c_str(),r,.42f,!enabled?ink::off:lit?ink::hot:ink::green);
}
inline void draw_widget(const Widget& w,bool lit,C2D_TextBuf text,bool large=true){
 const auto r=w.box;
 switch(w.kind){
 case Widget::area:break;
 case Widget::control:menu_art().control(r);menu_label(text,r,w.label,lit,w.enabled);break;
 case Widget::button:menu_label(text,r,w.label,lit,w.enabled,large);break;
 case Widget::tab:menu_art().caption(r,w.label.c_str(),lit,w.enabled,false);break;
 case Widget::field:{
  field(r,false,lit);
  const bool list=!w.names.empty();
  const float size=r.h<17?.40f:.46f;const float y=r.y+(r.h-30*size)/2;
  ui_limited(text,w.value.c_str(),r.x+7,y,size,r.w-(list?26:12),1,lit?ink::hot:ink::rgb(0x73c141));
  if(list)triangle_down(r.x+r.w-12,r.y+r.h/2-2,ink::rgb(0xdeb908));
  break;
 }
 case Widget::slider:slider_line({r.x,r.y+9,r.w,0},w.level,w.steps,lit);break;
 case Widget::check:
  check_box(r.x,r.y+(r.h-14)/2,w.active,lit);
  ui_text(text,w.label.c_str(),r.x+22,r.y+(r.h-14)/2,.46f,!w.enabled?ink::off:lit?ink::rgb(0xffffff):ink::rgb(0xc7d4fa));
  break;
 case Widget::row:
  if(w.active || lit)field(r,w.active,lit);
  if(w.level==2){ // Saves: name and date, then the mission.
   ui_limited(text,w.label.c_str(),r.x+7,r.y+4,.46f,r.w-(w.value.empty()?14:98),1,w.dim?(w.active?ink::light:ink::off):w.active?ink::hot:lit?ink::rgb(0xd5e5ff):ink::rgb(0xb5ccf7));
   if(!w.value.empty()){const float width=ui_width(text_scratch(),w.value.c_str(),.42f);ui_text(text,w.value.c_str(),r.x+r.w-7-width,r.y+5,.42f,w.dim?(w.active?ink::light:ink::off):w.active?ink::rgb(0xbaff67):ink::rgb(0xf0f4ff));}
  }else if(w.level==3){ // Missions: number and name in two columns.
   const auto color=w.active?ink::hot:lit?ink::rgb(0xd5e5ff):ink::rgb(0xb5ccf7);
   ui_text(text,w.label.c_str(),r.x+7,r.y+(r.h-14)/2,.46f,color);
   ui_limited(text,w.value.c_str(),r.x+88,r.y+(r.h-14)/2,.46f,r.w-94,1,w.active?ink::hot:ink::rgb(0xf0f4ff));
  }else{
   int x=r.x+7;
   if(w.level==1){fill(x+1,r.y+5,7,3,ink::rgb(0xffdf22));fill(x,r.y+7,15,9,ink::folder);x+=21;}
   const float room=r.w-14-(x-r.x-7)-(w.value.empty()?0:104);
   ui_limited(text,w.label.c_str(),x,r.y+(r.h-14)/2,.46f,room,1,w.active?ink::hot:lit?ink::rgb(0xd5e5ff):w.level==1?ink::rgb(0x73c141):ink::rgb(0xb8c5f7));
   if(!w.value.empty()){const float width=ui_width(text_scratch(),w.value.c_str(),.46f);ui_text(text,w.value.c_str(),r.x+r.w-7-width,r.y+(r.h-14)/2,.46f,ink::value);}
  }
  break;
 }
}
inline void draw_page_text(const MenuPage& p,C2D_TextBuf text){
 for(const auto& t:p.text){
  if(t.style==TextLine::title || t.style==TextLine::caption){
   const int w=MenuArt::width(t.value.c_str());
   if(w>=0){menu_art().type(t.value.c_str(),t.align<0?t.x:t.align?t.x-w:t.x-w/2,t.y,t.color);continue;}
  }
  const float size=t.style==TextLine::small?.42f:.48f;
  if(t.width && t.align<=0){
   if(t.align<0)ui_limited(text,t.value.c_str(),t.x,t.y,size,t.width,t.lines,t.color);
   else {const float w=std::min(float(t.width),ui_width(text_scratch(),t.value.c_str(),size));ui_limited(text,t.value.c_str(),t.x-w/2,t.y,size,t.width,t.lines,t.color);}
  }else if(t.align>0)ui_text(text,t.value.c_str(),t.x-ui_width(text_scratch(),t.value.c_str(),size),t.y,size,t.color);
  else ui_text(text,t.value.c_str(),t.x,t.y,size,t.color,t.align==0);
 }
}
inline void draw_popup(const MenuUi& ui,C2D_TextBuf text){
 const auto* w=ui.page.find(ui.popup);if(!w)return;
 const auto r=ui.popup_box();
 fill(r.x,r.y,r.w,r.h,ink::rgb(0x030303));field(r,false,true);
 for(int i=0;i<int(w->names.size());++i){
  const int y=r.y+4+int(i*MenuUi::row_height);const bool lit=i==ui.popup_row;
  if(lit)fill(r.x+3,y,r.w-6,MenuUi::row_height,ink::active);
  disc(r.x+13,y+8,5,ink::rgb(0x980a05));disc(r.x+13,y+8,4,ink::rgb(0x030303));
  if(i==w->level)disc(r.x+13,y+8,2,ink::rgb(0xfffa52));
  ui_text(text,w->names[i].c_str(),r.x+23,y+2,.44f,lit?ink::hot:ink::rgb(0x73c141));
 }
}
// The chosen tab; brighter while the keys act on it.
inline void tab_fill(UiRect r,int lift,bool focused){
 const auto color=focused?ink::rgb(0x7a0b08):ink::tab;const int y=r.y+lift;
 for(int k=0;k<4;++k)fill(r.x+5-k,y+2+k,r.w-10+2*k,1,color);
 fill(r.x+1,y+6,r.w-2,r.h-6,color);
}
// "< (Profile)" and "(Speed) >" beside the single tab, above the window.
inline void draw_selector(const MenuPage& p){
 auto& metal=menu_art();
 constexpr int middle=12;
 for(int id:{MenuPage::previous_tab,MenuPage::next_tab}){
  const auto* w=p.find(id);if(!w)continue;
  const bool right=id==MenuPage::next_tab;
  const std::string name="("+w->label+")";const int width=MenuArt::width(name.c_str(),false);
  // Name and arrow together stand in the middle of the space beside the tab.
  const int all=width+14,x=w->box.x+(w->box.w-all)/2;
  metal.type(name.c_str(),right?x:x+14,middle-7,ink::green,false);
  chevron(right?x+all-3:x+3,middle,right,ink::arrow,5);
 }
}
// Panel and contents move together; the footer has a motion of its own.
template<class Extra> void draw_menu(const MenuUi& ui,C2D_TextBuf text,Extra extra){
 const auto& p=ui.shown();
 if(!p.key)return;
 auto& metal=menu_art();
 const float slide=ui.slide();
 const float lift=p.rises?(ui.phase==MenuUi::leaving?-240:240)*slide:-200*slide;
 const float drop=p.rises?lift:60*slide;
 if(p.panel!=Layer::count){
  metal.draw(p.panel,0,int(lift));
  for(auto& w:p.items)if(w.kind==Widget::tab && w.active)tab_fill(w.box,int(lift),ui.on_tabs);
 }
 C2D_ViewTranslate(0,int(lift));
 if(!p.title.empty()){
  const int w=MenuArt::width(p.title.c_str());
  if(w>=0)metal.type(p.title.c_str(),p.title_x-w/2,p.title_y,ink::heading);else ui_text(text,p.title.c_str(),p.title_x,p.title_y,.52f,ink::heading,true);
 }
 extra();
 draw_page_text(p,text);
 const int hover=ui.popup>=0?-1:ui.hover;
 draw_selector(p);
 for(auto& w:p.items)if(w.kind!=Widget::button)draw_widget(w,ui.phase!=MenuUi::leaving && (w.kind==Widget::tab?w.active:w.id==hover),text);
 draw_scroll(p.bar,p.top);
 C2D_ViewReset();
 if(p.footer!=Layer::count){
  // Separate buttons come from their own sides, a joined row from below.
  const bool apart=p.footer==Layer::footer2;
  const auto place=[&](bool right){return apart?UiRect{int(170*slide)*(right?1:-1),0,0,0}:UiRect{0,int(drop),0,0};};
  if(!apart)metal.draw(p.footer,0,184+int(drop));
  else for(auto& w:p.items)if(w.kind==Widget::button){const bool right=w.box.x>=160;metal.draw(p.footer,place(right).x,184,{right?160:0,0,160,240});}
  // Neighbours keep one letter size: the small one when any label needs it.
  bool large=true;
  for(auto& w:p.items)if(w.kind==Widget::button && MenuArt::width(w.label.c_str())>w.box.w-14)large=false;
  for(auto& w:p.items)if(w.kind==Widget::button){
   const auto at=place(w.box.x>=160);
   C2D_ViewTranslate(at.x,at.y);
   draw_widget(w,ui.phase!=MenuUi::leaving && w.id==hover,text,large);
   C2D_ViewReset();
  }
 }
 if(ui.popup>=0)draw_popup(ui,text);
}
inline void draw_save_detail(const SaveSlots::Slot& s,const MapPreview* map,UiArt& art,C2D_TextBuf text){
 const unsigned id=campaign::index(s.info.scenario);const bool mission=id<campaign::count;
 int x=36,room=328;
 if(map && map->width && map->height){
  const float scale=122.f/std::max(map->width,map->height);
  const int w=int(map->width*scale),h=int(map->height*scale);
  art.draw_preview(36,26,w,h);chamfer({35,25,w+2,h+2},1,ink::red);x+=w+12;room=364-x;
 }
 ui_limited(text,s.name.c_str(),x,24,.56f,room,2,ink::hot);
 auto row=[&](int y,const char* name,const std::string& value){ui_text(text,name,x,y,.42f,ink::light);ui_limited(text,value.c_str(),x+52,y,.42f,room-52,1,ink::text);};
 row(68,"Mission",mission?campaign::missions[id].title:map && map->title[0]?map->title:"Custom game");
 row(88,"Saved",SaveSlots::when(s));
 row(108,"Played",SaveSlots::played(s.info));
 if(!s.available)ui_limited(text,s.error.c_str(),36,160,.44f,328,3,ink::rgb(0xffafa5));
 else ui_limited(text,mission?orbit::synopsis(id):map?map->description:"",36,160,.46f,328,4,ink::light);
}
// The small plate shown while a mission or a save is read.
inline void draw_loading(const char* label){
 auto& metal=menu_art();
 fill(82,92,156,56,ink::panel);
 metal.draw(Layer::loading);
 metal.type(label,160-MenuArt::width(label)/2,114,ink::heading);
}
}
