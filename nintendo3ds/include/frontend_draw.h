#pragma once
#include "frontend.h"
#include "ui_art.h"
#include "menu_animation.h"
#include "briefing_art.h"
#include "menu_draw.h"
namespace port3ds {
// Lines that are wholly outside are skipped; partial ones are cut at the edge.
inline void draw_speech(const SpeechText& speech,unsigned count,float offset,UiRect area,float step,float size,unsigned color,C2D_TextBuf text){
 clip_to(area,400);
 for(int i=0;i<int(speech.lines.size());++i){
  const float y=area.y+i*step-offset;
  if(y+step<=area.y || y>=area.y+area.h)continue;
  const auto line=speech.visible(i,count);
  if(!line.empty())ui_text(text,line.c_str(),area.x,y,size,color);
 }
 clip_off();
}
inline void draw_campaign_top(const Frontend& f,BriefingArt& art,C2D_TextBuf text,bool loading=false){
 const auto green=C2D_Color32(104,205,68,255),white=C2D_Color32(183,185,241,255);
 if(f.dialog==Frontend::Dialog::story && !loading){
  art.story_top();
  const float shade=f.story_shade();
  if(shade>0)C2D_DrawRectSolid(0,0,0,400,240,C2D_Color32(0,0,0,u8(185*shade)));
  draw_speech(f.story_text,f.story_typing()?f.story_text.shown(f.story_time,Frontend::story_pace):f.story_text.words,f.story_offset(),
   {18,18,376,int(Frontend::story_view_height)},Frontend::story_line_height,Frontend::story_font,green,text);
  return;
 }
 if(loading)art.shot();else art.briefing_top();
 C2D_DrawRectSolid(0,0,0,400,240,C2D_Color32(0,0,0,51));
 const unsigned race=campaign::play_race(campaign::missions[f.mission]);
 menu_art().draw(MenuArt::race(Layer::briefing_p,race),0,-int(loading || f.briefing_loading?0:int(240*f.briefing_slide())));
 const auto area=BriefingLayout::text();
 if(loading || f.briefing_loading){menu_art().label({area.x,area.y,area.w,18},"Mission Objectives",ink::heading);ui_limited(text,f.objectives.c_str(),area.x,area.y+28,.56f,area.w,8,white);}
 else if(!f.briefing_ready())return;
 else if(!f.briefing_text.empty()){
  constexpr float step=Frontend::briefing_font*30;const int rows=int(area.h/step);const float pace=f.briefing_pace();
  draw_speech(f.briefing_text,f.briefing_text.shown(std::min(f.briefing_shown_time,1e5f),pace),f.briefing_text.scroll(std::min(f.briefing_shown_time,1e5f),pace,rows)*step,
   {area.x,area.y,area.w+8,int(rows*step)},step,Frontend::briefing_font,white,text);
 }
}
inline void draw_campaign_bottom(const Frontend& f,BriefingArt& art,C2D_TextBuf text,MenuAnimation& animation,unsigned tick){
 const auto green=C2D_Color32(104,205,68,255);
 if(f.dialog==Frontend::Dialog::story){
  art.story_bottom();
  SpeechText place;place.wrap(f.location,288,[](const char* line){return ui_width(text_scratch(),line,.62f);});
  const float y=232-std::min(12u,unsigned(place.lines.size()))*18.6f;
  for(unsigned i=0;i<place.lines.size() && i<12;++i)ui_text(text,place.lines[i].c_str(),16,y+i*18.6f,.62f,green);
  return;
 }
 art.room(f,animation,tick);
 // Each window arrives with its own arm; the button rises from the lower edge.
 const auto race=campaign::play_race(campaign::missions[f.mission]);
 const auto layer=MenuArt::race(Layer::brief_p,race);
 const float slide=f.briefing_slide();auto& metal=menu_art();
 metal.draw(layer,-int(160*slide),0,{0,113,113,107});  // left window and its arm
 metal.draw(layer,0,-int(130*slide),{0,0,216,113});    // the two hung from above
 metal.draw(layer,int(160*slide),0,{216,0,104,130});
 metal.draw(layer,0,int(60*slide),{113,196,116,44});
 art.portraits(f,animation,tick);
 if(f.briefing_loading){metal.label({0,110,320,20},"Loading",ink::hot);return;}
 if(f.briefing_ready()){
  // Start stands on the planet, with a dark edge around every letter.
  const UiRect r={BriefingLayout::start_x(race)-40,BriefingLayout::start_y(race)-8,80,16};
  for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx)if(dx || dy)metal.label({r.x+dx,r.y+dy,r.w,r.h},"Start",ink::rgb(0));
  metal.caption(r,"Start",f.ui.hover==Frontend::brief_start);
 }
 auto cancel=BriefingLayout::cancel();cancel.y+=int(60*slide);
 metal.caption(cancel,"Cancel",f.ui.hover==Frontend::brief_back);
 if(f.briefing_ready()){
  const auto active=f.briefing_slot();
  if(f.briefing_speaking && active<4){const auto r=BriefingLayout::face(active);chamfer({r.x-1,r.y-1,r.w+2,r.h+2},4,ink::bright);}
 }
}
// ---- Title menu (drawn by code, as on the Mac) ------------------------------
// Content box of each figure video at the 3DS export scale (left, top,
// right, bottom), so all six can be drawn the same height.
struct FigureBox{const char* name;float l,t,r,b;};
inline const FigureBox& title_figure_box(unsigned e){
 static const FigureBox boxes[6]={{"v0_Terr",1,1,74,64},{"v0_Zerg",3,1,62,72},{"v0_Prot",3,2,56,66},{"v1_Prot",11,0,45,77},{"v1_Terr",10,0,44,79},{"v1_Zerg",6,3,55,91}};
 return boxes[e%6];
}
inline void draw_figures(const Frontend& f,MenuAnimation& animation,unsigned frame,float leave){
 const float shift=340*leave,e_pos=f.eased_page();
 const int act=f.ui.hover;
 for(unsigned e=0;e<6;++e){
  const unsigned slot=e%3;
  const float cx=Frontend::episode_center(slot)+(float(e/3)-e_pos)*320+(slot==2?shift:slot==0?-shift:0);
  if(cx<-55 || cx>375)continue;
  const bool hover=act==int(Frontend::episodes+e);
  const float feet=118-(slot==1?240*leave:0),height=94;
  const auto& box=title_figure_box(e);const float s=height/(box.b-box.t);
  unsigned w=0,h=0;
  // Match draw_pedestal on Mac. Feet overlap the back of the ring.
  if(animation.size("disk",w,h))animation.draw("disk",6,frame,cx-34,feet-15,hover?1.f:.84f,68.f/w,26.f/h);
  if(animation.size(box.name,w,h)){
   // Anchor: bottom centre of the video frame, as on the original screen.
   const float ax=cx-((box.l+box.r)/2-w/2.f)*s,ay=feet+3+(h-box.b)*s;
   animation.draw(box.name,e,frame,ax-w*s/2,ay-h*s,hover?1.f:.55f,s,s);
   if(hover){char on[40];std::snprintf(on,sizeof on,"%sOn",box.name);unsigned ow=0,oh=0;if(animation.size(on,ow,oh)){
    // The hover video reaches past the figure: clip it to the figure's
    // column. The bottom framebuffer is rotated (240x320), hence the swap.
    const int x0=std::max(0,int(cx)-52),x1=std::min(320,int(cx)+52);
    C2D_Flush();C3D_SetScissor(GPU_SCISSOR_NORMAL,0,320-x1,240,320-x0);
    animation.draw(on,7,frame,ax-ow*s/2,ay-oh*s,1,s,s);
    C2D_Flush();C3D_SetScissor(GPU_SCISSOR_DISABLE,0,0,0,0);}}
  }
  static const char* roman[]={"I","II","III","IV","V","VI"};
  const unsigned race=Frontend::episode_race(e);
  const char* name=race==0?f.tr("Zerg","Zergai"):race==2?f.tr("Protoss","Protosai"):f.tr("Terran","Teranai");
  menu_art().caption({int(cx)-46,int(feet)+12,92,16},name,hover);
  char episode[32];std::snprintf(episode,sizeof episode,"%s%s",f.tr("Episode ","Epizodas "),roman[e]);
  menu_art().label({int(cx)-46,int(feet)+27,92,16},episode,ink::rgb(0xb4c0f8),0,false);
 }
 for(unsigned next=0;next<2;++next){
  const float a=next?1-e_pos:e_pos;if(a<.5f)continue;
  chevron(next?int(306+shift):int(14-shift),86,next,ink::arrow);
 }
}
inline void draw_frontend_top(const Frontend& f,UiArt& art,C2D_TextBuf text){
 using D=Frontend::Dialog;
 auto& metal=menu_art();
 fill(0,0,400,240,ink::rgb(0));
 const auto& ui=f.ui;
 const int shown=ui.shown().key-1;
 const D dialog=D(std::max(0,shown));
 const bool detail=dialog==D::map_list || dialog==D::lobby || dialog==D::load_slots || dialog==D::campaign_missions || (dialog==D::briefing && !f.rich_briefing);
 if(!detail){
  art.draw("title",0,0);return;
 }
 const int lift=int(240*ui.slide());
 metal.draw(Layer::objectives,0,-lift);
 C2D_ViewTranslate(0,-lift);
 auto body=[&](const std::string& s,int x,int y,int w,unsigned lines,unsigned color,float size=.46f){ui_limited(text,s.c_str(),x,y,size,w,lines,color);};
 if(dialog==D::map_list || dialog==D::lobby){
  if(f.preview.valid && f.preview.width && f.preview.height){
   const float scale=std::min(126.f/f.preview.width,126.f/f.preview.height);
   const int w=int(f.preview.width*scale),h=int(f.preview.height*scale);
   art.draw_preview(36,26,w,h);chamfer({35,25,w+2,h+2},1,ink::red);
   static const char* terrain[]={"Badlands","Space","Installation","Ashworld","Jungle","Desert","Ice","Twilight"};
   const int x=36+w+12,room=364-x;
   body(f.preview.title[0]?f.preview.title:"Untitled",x,24,room,2,ink::hot,.52f);
   const unsigned n=f.preview.players;char line[48];
   auto row=[&](int y,const char* name,const char* value){ui_text(text,name,x,y,.42f,ink::light);ui_text(text,value,x+58,y,.42f,ink::text);};
   std::snprintf(line,sizeof line,n>2?"2-%u":"%u",n);row(66,"Players",line);
   std::snprintf(line,sizeof line,"%u x %u",f.preview.width,f.preview.height);row(84,"Size",line);
   row(102,"Tileset",terrain[f.preview.tileset&7]);
   std::string about=f.preview.description;
   if(!about.compare(0,18,"Suggested Players:")){const auto end=about.find_first_not_of(" 0123456789-+\r\n",18);about=end==std::string::npos?"":about.substr(end);}
   body(about,36,26+h+8,328,(208-26-h-8)/14,ink::light);
  }else body(f.preview.error[0] && f.map_selected()?f.preview.error:"Select a map",36,100,328,4,ink::light,.5f);
  if(dialog==D::map_list){
   const char* help=f.map_query.empty()?(f.favorites_only?"Favorites    X All maps":"Y Star  X Stars  R Random  L Last  SELECT Find"):nullptr;
   const std::string find=help?help:"Find: "+f.map_query+"    B All maps";
   ui_text(text,find.c_str(),200,211,.38f,ink::value,true);
  }
 }else if(dialog==D::load_slots){
  if(const auto* s=f.saves.slot())draw_save_detail(*s,f.preview.valid && !f.save_preview.empty()?&f.preview:nullptr,art,text);
  else ui_text(text,"No saved games",200,105,.52f,ink::light,true);
 }else if(dialog==D::campaign_missions && f.mission_count()){
  const unsigned id=f.mission_choices[f.mission_row];
  if(f.picture)f.picture(id,UiRect{120,28,160,96});
  chamfer({119,27,162,98},1,ink::red);
  if(!metal.type(campaign::missions[id].title,36,132,ink::hot))ui_text(text,campaign::missions[id].title,36,132,.52f,ink::hot);
  body(orbit::synopsis(id),36,154,328,4,ink::light,.46f);
 }else if(f.briefing_page<f.briefing.size())
  ui_limited(text,f.briefing[f.briefing_page].c_str(),36,30,Frontend::briefing_font,328,10,C2D_Color32(183,185,241,255));
 C2D_ViewReset();
}
inline void draw_frontend(Frontend& f,MenuAnimation& animation,C2D_TextBuf text,unsigned frame){
 using D=Frontend::Dialog;
 fill(0,0,320,240,ink::rgb(0));
 const auto& shown=f.ui.shown();const D dialog=D(std::max(0,shown.key-1));
 const float slide=f.ui.slide();
 // Small questions keep the title behind them, darkened.
 const bool over=dialog==D::exit || dialog==D::error || dialog==D::episode_complete;
 if(dialog==D::none || over)draw_figures(f,animation,frame,over?0:slide);
 if(over)fill(0,0,320,240,C2D_Color32(0,0,0,170));
 draw_menu(f.ui,text,[]{});
 if(f.save_failed)ui_text(text,"Settings could not be saved",160,6,.36f,ink::text,true);
}
}
