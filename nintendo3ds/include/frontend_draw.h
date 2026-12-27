#pragma once
#include "frontend.h"
#include "ui_art.h"
#include "menu_animation.h"
#include "briefing_art.h"
#include "menu_draw.h"
namespace port3ds {
inline void draw_campaign_top(const Frontend& f,BriefingArt& art,C2D_TextBuf text,bool loading=false){
 const auto green=C2D_Color32(104,205,68,255),white=C2D_Color32(183,185,241,255);
 if(f.dialog==Frontend::Dialog::story && !loading){
  art.story_top();
  C2D_DrawRectSolid(0,0,0,400,240,C2D_Color32(0,0,0,185));
  for(unsigned i=0;i<f.story_lines.size();++i){const float y=18+i*Frontend::story_line_height-f.story_scroll;
   if(y>=18 && y+Frontend::story_line_height<=18+Frontend::story_view_height)ui_text(text,f.story_lines[i].c_str(),18,y,Frontend::story_font,green);}
  return;
 }
 if(loading)art.shot();else art.briefing_top();
 C2D_DrawRectSolid(0,0,0,400,240,C2D_Color32(0,0,0,51));
 const unsigned race=campaign::play_race(campaign::missions[f.mission]);
 menu_art().draw(MenuArt::race(Layer::briefing_p,race),0,-int(loading || f.briefing_loading?0:int(240*f.briefing_slide())));
 const auto area=BriefingLayout::text();
 if(loading || f.briefing_loading){menu_art().label({area.x,area.y,area.w,18},"Mission Objectives",ink::heading);ui_limited(text,f.objectives.c_str(),area.x,area.y+28,.56f,area.w,8,white);}
 else if(!f.briefing_ready())return;
 else if(f.briefing_done)ui_centered(text,"Press (Y) to replay briefing",area,.60f,green);
 else if(f.briefing_started && f.briefing_page<f.briefing.size()){
  const auto& value=f.briefing[f.briefing_page];unsigned lines=1;for(char c:value)if(c=='\n')++lines;
  const float height=Frontend::briefing_font*30,overflow=std::max(0.f,lines*height-area.h);
  const float duration=f.briefing_page<f.briefing_times.size()?f.briefing_times[f.briefing_page]/1000.f:5.f;
  const float offset=overflow*std::max(0.f,std::min(1.f,(f.briefing_elapsed-1.5f)/std::max(1.f,duration-3.f)));
  size_t at=0;unsigned row=0;while(at<value.size()){auto end=value.find('\n',at);if(end==std::string::npos)end=value.size();const float y=area.y+row++*height-offset;
   if(y>=area.y && y+height<=area.y+area.h)ui_text(text,value.substr(at,end-at).c_str(),area.x,y,Frontend::briefing_font,white);at=end+1;}
 }
}
inline void draw_campaign_bottom(const Frontend& f,BriefingArt& art,UiArt& menu,C2D_TextBuf text,MenuAnimation& animation,unsigned tick){
 const auto green=C2D_Color32(104,205,68,255);
 if(f.dialog==Frontend::Dialog::story){
  art.story_bottom();
  Frontend layout;layout.story=f.location;layout.layout_story([&](const char* line){auto b=C2D_TextBufNew(160);const auto w=ui_width(b,line,.62f);C2D_TextBufDelete(b);return w;},288);
  const float y=232-std::min(12u,unsigned(layout.story_lines.size()))*18.6f;
  for(unsigned i=0;i<layout.story_lines.size() && i<12;++i)ui_text(text,layout.story_lines[i].c_str(),16,y+i*18.6f,.62f,green);
  return;
 }
 art.room(f,animation,tick);
 // Each window arrives with its own arm; the buttons rise with the console.
 const auto layer=MenuArt::race(Layer::brief_p,campaign::play_race(campaign::missions[f.mission]));
 const float slide=f.briefing_slide();auto& metal=menu_art();
 metal.draw(layer,-int(160*slide),0,{0,113,116,91});   // left window and its arm
 metal.draw(layer,0,-int(130*slide),{0,0,216,113});    // the two hung from above
 metal.draw(layer,int(160*slide),0,{216,0,104,130});
 metal.draw(layer,0,int(60*slide),{0,204,320,36});
 art.portraits(f,animation,tick);
 if(f.briefing_loading){metal.label({0,110,320,20},"Loading",ink::hot);return;}
 for(int id:{int(Frontend::brief_start),int(Frontend::brief_back)}){
  auto r=id==Frontend::brief_start?BriefingLayout::start():BriefingLayout::cancel();r.y+=int(60*slide);
  metal.caption(r,id==Frontend::brief_start?"Start":"Cancel",f.ui.hover==id);
 }
 if(f.briefing_ready()){
  const auto active=f.briefing_slot();
  if(f.briefing_speaking && active<4){const auto r=BriefingLayout::face(active);chamfer({r.x-1,r.y-1,r.w+2,r.h+2},4,ink::bright);}
 }
 if(f.ui.pointer)menu.draw("cursor",f.ui.x,f.ui.y);
}
// ---- Title menu (drawn by code, as on the Mac) ------------------------------
// Content box of each figure video at the 3DS export scale (left, top,
// right, bottom), so all six can be drawn the same height.
struct FigureBox{const char* name;float l,t,r,b;};
inline const FigureBox& title_figure_box(unsigned e){
 static const FigureBox boxes[6]={{"v0_Terr",1,1,74,64},{"v0_Zerg",3,1,62,72},{"v0_Prot",3,2,56,66},{"v1_Prot",11,0,45,77},{"v1_Terr",10,0,44,79},{"v1_Zerg",6,3,55,91}};
 return boxes[e%6];
}
struct OrbitArt {
 C3D_Tex texture{};
 OrbitArt(){
  if(!C3D_TexInit(&texture,512,512,GPU_RGBA5551))return;
  std::memcpy(texture.data,orbit_pixels,512*512*2);
  C3D_TexSetFilter(&texture,GPU_LINEAR,GPU_LINEAR);
  C3D_TexFlush(&texture);
 }
 ~OrbitArt(){if(texture.data){C3D_FrameSync();C3D_TexDelete(&texture);}}
 void draw(orbit::Region a,UiRect r){
  if(!texture.data)return;
  Tex3DS_SubTexture sub={u16(a.w),u16(a.h),(a.x+.5f)/512,1-(a.y+.5f)/512,
   (a.x+a.w-.5f)/512,1-(a.y+a.h-.5f)/512};
  C2D_DrawImageAt({&texture,&sub},r.x,r.y,0,nullptr,float(r.w)/a.w,float(r.h)/a.h);
 }
};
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
  chevron(next?int(306+shift):int(14-shift),86,next,act==int(next?Frontend::page_right:Frontend::page_left)?ink::hot:ink::green);
 }
 // Leaves the game, as the cross of the Mac window does.
 const auto cross=act==Frontend::quit_title?ink::hot:ink::green;
 for(int k=0;k<9;++k){fill(292+k,13+k,2,1,cross);fill(300-k,13+k,2,1,cross);}
}
inline void draw_mission_cards(const Frontend& f,OrbitArt& atlas,C2D_TextBuf){
 // Scissor in the rotated framebuffer; only while the board is at rest.
 for(int j=0;j<f.card_count();++j){
  const int x=f.card_x(j);
  if(x+80<30 || x>290)continue;
  const unsigned id=f.mission_choices[j];const bool active=j==f.cards.first;
  const UiRect r={x,52,80,72};
  atlas.draw(orbit::planet(id),{x+4,56,72,46});
  if(active)fill(x+4,102,72,18,ink::active);
  card(r,false,active || f.ui.hover==Frontend::cards_first+j);
  menu_art().label({x+4,103,72,16},orbit::number(id).c_str(),active?ink::hot:ink::green,0,false);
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
  art.draw("title",0,0);metal.draw(Layer::rim_top);return;
 }
 const int lift=int(240*ui.slide());
 metal.draw(Layer::objectives,0,-lift);
 C2D_ViewTranslate(0,-lift);
 auto body=[&](const std::string& s,int x,int y,int w,unsigned lines,unsigned color,float size=.46f){ui_limited(text,s.c_str(),x,y,size,w,lines,color);};
 if(dialog==D::map_list || dialog==D::lobby){
  if(f.preview.valid && f.preview.width && f.preview.height){
   const float scale=std::min(118.f/f.preview.width,118.f/f.preview.height);
   const int w=int(f.preview.width*scale),h=int(f.preview.height*scale);
   art.draw_preview(46,36,w,h);chamfer({45,35,w+2,h+2},1,ink::red);
   static const char* terrain[]={"Badlands","Space","Installation","Ashworld","Jungle","Desert","Ice","Twilight"};
   const int x=46+w+12,room=354-x;
   body(f.preview.title[0]?f.preview.title:"Untitled",x,34,room,2,ink::hot,.52f);
   const unsigned n=f.preview.players;char line[48];
   auto row=[&](int y,const char* name,const char* value){ui_text(text,name,x,y,.42f,ink::light);ui_text(text,value,x+58,y,.42f,ink::text);};
   std::snprintf(line,sizeof line,n>2?"2-%u":"%u",n);row(72,"Players",line);
   std::snprintf(line,sizeof line,"%u x %u",f.preview.width,f.preview.height);row(88,"Size",line);
   row(104,"Tileset",terrain[f.preview.tileset&7]);
   std::string about=f.preview.description;
   if(!about.compare(0,18,"Suggested Players:")){const auto end=about.find_first_not_of(" 0123456789-+\r\n",18);about=end==std::string::npos?"":about.substr(end);}
   body(about,46,36+h+8,308,(204-36-h-8)/14,ink::light);
  }else body(f.preview.error[0] && f.map_selected()?f.preview.error:"Select a map",46,100,308,4,ink::light,.5f);
  if(dialog==D::map_list){
   const char* help=f.map_query.empty()?(f.favorites_only?"Favorites    X All maps":"Y Star  X Stars  R Random  L Last  SELECT Find"):nullptr;
   const std::string find=help?help:"Find: "+f.map_query+"    B All maps";
   ui_text(text,find.c_str(),200,205,.38f,ink::value,true);
  }
 }else if(dialog==D::load_slots){
  if(const auto* s=f.saves.slot())draw_save_detail(*s,f.preview.valid && !f.save_preview.empty()?&f.preview:nullptr,art,text);
  else ui_text(text,"No saved games",200,105,.52f,ink::light,true);
 }else if(dialog==D::campaign_missions && f.card_count()){
  const unsigned id=f.mission_choices[f.cards.first];
  metal.label({46,34,308,18},campaign::missions[id].title,ink::heading);
  if(f.orbit)f.orbit(id,UiRect{136,58,128,82});
  body(orbit::synopsis(id),50,150,300,4,ink::light,.5f);
 }else if(f.briefing_page<f.briefing.size())
  ui_limited(text,f.briefing[f.briefing_page].c_str(),46,40,Frontend::briefing_font,308,9,C2D_Color32(183,185,241,255));
 C2D_ViewReset();
 metal.draw(Layer::rim_top);
}
inline void draw_frontend(Frontend& f,OrbitArt& atlas,UiArt& art,MenuAnimation& animation,C2D_TextBuf text,unsigned frame){
 using D=Frontend::Dialog;
 fill(0,0,320,240,ink::rgb(0));
 const auto& shown=f.ui.shown();const D dialog=D(std::max(0,shown.key-1));
 const float slide=f.ui.slide();
 // Small questions keep the title behind them, darkened.
 const bool over=dialog==D::exit || dialog==D::error || dialog==D::episode_complete;
 if(dialog==D::none || over)draw_figures(f,animation,frame,over?0:slide);
 if(over)fill(0,0,320,240,C2D_Color32(0,0,0,170));
 draw_menu(f.ui,text,[&]{if(dialog==D::campaign_missions)draw_mission_cards(f,atlas,text);});
 if(f.save_failed)ui_text(text,"Settings could not be saved",160,6,.36f,ink::text,true);
 if(f.ui.pointer)art.draw("cursor",f.ui.x,f.ui.y);
}
}
