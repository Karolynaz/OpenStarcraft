#pragma once
#include "frontend.h"
#include "ui_art.h"
#include "menu_animation.h"
#include "briefing_art.h"
namespace port3ds {
inline void ui_text(C2D_TextBuf buf,const char* text,float x,float y,float size,unsigned color,bool center=false){C2D_Text t;C2D_TextParse(&t,buf,text);C2D_TextOptimize(&t);if(center){float w,h;C2D_TextGetDimensions(&t,size,size,&w,&h);x-=w/2;}C2D_DrawText(&t,C2D_WithColor,x,y,0,size,size,color);}
inline void ui_centered(C2D_TextBuf buf,const char* value,UiRect r,float size,unsigned color){
 C2D_Text t;C2D_TextParse(&t,buf,value);C2D_TextOptimize(&t);float w,h;C2D_TextGetDimensions(&t,size,size,&w,&h);
 C2D_DrawText(&t,C2D_WithColor,r.x+(r.w-w)/2,r.y+(r.h-h)/2+1.5f,0,size,size,color);
}
inline void ui_border(UiRect r,unsigned color){C2D_DrawLine(r.x,r.y,color,r.x+r.w,r.y,color,1,0);C2D_DrawLine(r.x,r.y+r.h,color,r.x+r.w,r.y+r.h,color,1,0);C2D_DrawLine(r.x,r.y,color,r.x,r.y+r.h,color,1,0);C2D_DrawLine(r.x+r.w,r.y,color,r.x+r.w,r.y+r.h,color,1,0);}
inline void briefing_speaker_border(UiRect r){
 const auto red=C2D_Color32(255,0,0,255);const float radius=5;
 C2D_DrawLine(r.x+radius,r.y,red,r.x+r.w-radius,r.y,red,1,0);
 C2D_DrawLine(r.x+radius,r.y+r.h,red,r.x+r.w-radius,r.y+r.h,red,1,0);
 C2D_DrawLine(r.x,r.y+radius,red,r.x,r.y+r.h-radius,red,1,0);
 C2D_DrawLine(r.x+r.w,r.y+radius,red,r.x+r.w,r.y+r.h-radius,red,1,0);
 for(unsigned corner=0;corner<4;++corner){const float cx=r.x+(corner==0 || corner==3?radius:r.w-radius),cy=r.y+(corner<2?radius:r.h-radius);
  const float begin=(corner+2)*1.57079632679f;
  for(unsigned i=0;i<6;++i){const float a=begin+i*1.57079632679f/6,b=begin+(i+1)*1.57079632679f/6;
   C2D_DrawLine(cx+radius*std::cos(a),cy+radius*std::sin(a),red,cx+radius*std::cos(b),cy+radius*std::sin(b),red,1,0);}
 }
}
// Fit readable text by ellipsis/line limits, keeping the font size fixed.
inline float ui_width(C2D_TextBuf buf,const char* value,float size){C2D_TextBufClear(buf);C2D_Text t;C2D_TextParse(&t,buf,value);float w,h;C2D_TextGetDimensions(&t,size,size,&w,&h);return w;}
inline bool ui_fits(const char* value,float size,float width){auto measure=C2D_TextBufNew(256);if(!measure)return false;const bool fit=ui_width(measure,value,size)<=width;C2D_TextBufDelete(measure);return fit;}
// Measure each word once. Split an overlong word on the first line and
// reserve room for the ellipsis on the final line.
template<class Emit>
void ui_wrap(C2D_TextBuf measure,const char* value,float size,float width,unsigned lines,Emit emit){
 const float space=ui_width(measure," ",size);
 for(unsigned row=0;row<lines && *value;++row){
  while(*value==' ' || *value=='\n' || *value=='\r')++value;
  if(!*value)break;
  char line[160]{};
  unsigned used=0;
  float used_width=0;
  while(*value && *value!='\n' && *value!='\r'){
   char word[151]{};
   unsigned length=0;
   while(value[length] && value[length]!=' ' && value[length]!='\n' &&
         value[length]!='\r' && length<150){word[length]=value[length];++length;}
   if(!length){++value;continue;}
   const float word_width=ui_width(measure,word,size);
   if(used && (used_width+space+word_width>width || used+length>=150))break;
   if(used){line[used++]=' ';used_width+=space;}
   if(word_width>width){
    unsigned lo=0,hi=length;
    while(lo<hi){
     unsigned mid=(lo+hi+1)/2;
     const char saved=word[mid];word[mid]=0;
     const bool fits=ui_width(measure,word,size)<=width;
     word[mid]=saved;
     if(fits)lo=mid;else hi=mid-1;
    }
    length=std::max(1u,lo);
   }
   std::memcpy(line+used,word,length);
   used+=length;value+=length;used_width+=word_width;
   if(*value!=' ')break;
   while(*value==' ')++value;
  }
  if(row+1==lines && *value){
   do{
    std::memcpy(line+used,"...",4);
    if(ui_width(measure,line,size)<=width || !used)break;
    --used;
   }while(true);
  }
  emit(line,row);
 }
}
inline void ui_limited(C2D_TextBuf buf,const char* value,float x,float y,float size,float width,unsigned lines,unsigned color){
 auto measure=C2D_TextBufNew(160);if(!measure)return;
 ui_wrap(measure,value,size,width,lines,[&](const char* line,unsigned row){
  ui_text(buf,line,x,y+row*size*30,size,color);
 });
 C2D_TextBufDelete(measure);
}

class CachedHudText {
 C2D_TextBuf buffer_=nullptr,measure_=nullptr;
 std::array<C2D_Text,6> lines_{};
 unsigned count_=0;
 std::string previous_;
public:
 ~CachedHudText(){if(buffer_)C2D_TextBufDelete(buffer_);if(measure_)C2D_TextBufDelete(measure_);}
 void draw(const char* value,float x,float y,float size,unsigned color,bool centered=false,float width=0){
  if(!buffer_)buffer_=C2D_TextBufNew(width?960:64);
  if(!buffer_)return;
  if(width && !measure_)measure_=C2D_TextBufNew(160);
  if(width && !measure_)return;
  if(previous_!=value){
   previous_=value;
   count_=0;
   C2D_TextBufClear(buffer_);
   auto parse=[&](const char* line,unsigned){
    C2D_TextParse(&lines_[count_],buffer_,line);
    C2D_TextOptimize(&lines_[count_++]);
   };
   if(width)ui_wrap(measure_,value,size,width,lines_.size(),parse);
   else parse(value,0);
  }
  for(unsigned i=0;i<count_;++i){
   float w=0,h=0;
   if(centered)C2D_TextGetDimensions(&lines_[i],size,size,&w,&h);
   C2D_DrawText(&lines_[i],C2D_WithColor,x-w/2,y+i*size*30-h/2,0,size,size,color);
  }
 }
};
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
 if(loading)art.frame();else art.text_panel(f);
 const auto area=BriefingLayout::text();
 if(loading || f.briefing_loading){ui_text(text,"Mission objectives",area.x+area.w/2,area.y,.60f,white,true);ui_limited(text,f.objectives.c_str(),area.x,area.y+28,.60f,area.w,7,white);}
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
 const auto green=C2D_Color32(104,205,68,255),bright=C2D_Color32(195,255,146,255);
 if(f.dialog==Frontend::Dialog::story){
  art.story_bottom();
  Frontend layout;layout.story=f.location;layout.layout_story([&](const char* line){auto b=C2D_TextBufNew(160);const auto w=ui_width(b,line,.62f);C2D_TextBufDelete(b);return w;},288);
  const float y=232-std::min(12u,unsigned(layout.story_lines.size()))*18.6f;
  for(unsigned i=0;i<layout.story_lines.size() && i<12;++i)ui_text(text,layout.story_lines[i].c_str(),16,y+i*18.6f,.62f,green);
  return;
 }
 art.room(f,animation,tick);art.portraits(f,animation,tick);
 if(f.briefing_loading){ui_centered(text,"Loading",{0,0,320,240},.65f,green);return;}
 const bool zerg=campaign::play_race(campaign::missions[f.mission])==0;
 const UiRect start={zerg?237:238,zerg?188:190,66,11};
 ui_centered(text,"Start",start,.40f,f.hover==116?bright:green);
 if(f.briefing_ready()){
  ui_centered(text,"Cancel",BriefingLayout::cancel(),.45f,f.hover==111?bright:green);
  const auto active=f.briefing_slot();if(f.briefing_speaking && active<4)briefing_speaker_border(BriefingLayout::face(active));
 }

 menu.draw("cursor",f.x,f.y);
}
inline void draw_frontend_top(const Frontend& f,UiArt& art,C2D_TextBuf text){
 if(f.dialog==Frontend::Dialog::briefing){
  art.draw("custom_top",0,0);
  C2D_DrawRectSolid(8,8,0,384,224,C2D_Color32(4,8,14,245));
  art.draw("frame_top",8,8,.96f,224.f/240);
  const auto white=C2D_Color32(183,185,241,255);
  ui_text(text,"Mission briefing",200,22,.60f,white,true);
  if(f.briefing_started && f.briefing_page<f.briefing.size())ui_limited(text,f.briefing[f.briefing_page].c_str(),26,56,Frontend::briefing_font,Frontend::briefing_width,Frontend::briefing_rows,white);
  return;
 }
 if(f.screen==Frontend::Screen::campaign){art.draw("title",0,0);return;}
 art.draw("custom_top",0,0);const float slide=420*f.slide();
 // One continuous backing covers text and map, inside a padded metal frame.
 C2D_DrawRectSolid(12-slide,12,0,376,216,C2D_Color32(6,10,20,220));
 art.draw("frame_top",12-slide,12,.94f,.90f);
 const auto white=C2D_Color32(183,185,241,255),green=C2D_Color32(104,205,68,255);
 ui_limited(text,f.preview.title[0]?f.preview.title:"Map preview",26-slide,30,.62f,156,2,white);
 char info[60];std::snprintf(info,sizeof info,"Players: %u",f.preview.players);ui_text(text,info,26-slide,71,.54f,green);
 ui_limited(text,f.preview.valid?f.preview.description:f.preview.error,26-slide,98,.52f,156,5,white);
 std::snprintf(info,sizeof info,"Size: %ux%u",f.preview.width,f.preview.height);ui_text(text,info,26-slide,194,.49f,white);
 if(f.preview.valid){const float ratio=f.preview.width/float(f.preview.height),w=ratio>=1?176:176*ratio,h=ratio>=1?176/ratio:176;
  const float x=196+(176-w)/2-slide,y=32+(176-h)/2;
  art.draw_preview(x,y,w,h);ui_border({int(x)-1,int(y)-1,int(w)+2,int(h)+2},C2D_Color32(150,35,24,255));
 }
}
// ---- Title menu (drawn by code, as on the Mac) ------------------------------
inline unsigned ui_mix(unsigned a,unsigned b,float t){t=std::max(0.f,std::min(1.f,t));auto ch=[&](int s){return unsigned(float(a>>s&255)*(1-t)+float(b>>s&255)*t+.5f)<<s;};return ch(0)|ch(8)|ch(16)|ch(24);}
inline void ui_polyline(const float* p,unsigned n,unsigned c,float w,bool closed=false){for(unsigned i=0;i+1<n;++i)C2D_DrawLine(p[2*i],p[2*i+1],c,p[2*i+2],p[2*i+3],c,w,0);if(closed && n>2)C2D_DrawLine(p[2*n-2],p[2*n-1],c,p[0],p[1],c,w,0);}
// Convex polygon, coloured from `top` to `bottom` between y0 and y1.
inline void ui_fill(const float* p,unsigned n,unsigned top,unsigned bottom,float y0,float y1){
 auto c=[&](float y){return ui_mix(top,bottom,(y-y0)/std::max(1.f,y1-y0));};
 for(unsigned i=1;i+1<n;++i)C2D_DrawTriangle(p[0],p[1],c(p[1]),p[2*i],p[2*i+1],c(p[2*i+1]),p[2*i+2],p[2*i+3],c(p[2*i+3]),0);
}
// Ellipse ring from line segments; `gaps` cuts it into segments.
inline void ui_ring(float cx,float cy,float rx,float ry,unsigned c,float w,bool gaps=false){
 const unsigned n=36;
 for(unsigned i=0;i<n;++i){if(gaps && i%3==2 && (i<6 || i>16))continue;const float a=i*6.2831853f/n,b=(i+1)*6.2831853f/n;
  C2D_DrawLine(cx+rx*std::cos(a),cy+ry*std::sin(a),c,cx+rx*std::cos(b),cy+ry*std::sin(b),c,w,0);}
}
inline void title_chamfer(UiRect r,float cut,float* p){const float x0=r.x,y0=r.y,x1=r.x+r.w,y1=r.y+r.h;const float v[12]={x0+cut,y0,x1,y0,x1,y1-cut,x1-cut,y1,x0,y1,x0,y0+cut};std::memcpy(p,v,sizeof v);}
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
 void button(C2D_TextBuf text,UiRect r,const char* name,bool hot){
  draw(orbit::button,r);
  const auto bright=C2D_Color32(145,206,105,255);
  float size=.43f;
  C2D_Text label;C2D_TextParse(&label,text,name);
  float w,h;C2D_TextGetDimensions(&label,size,size,&w,&h);
  size*=std::min(1.f,(r.w-13)/w);
  C2D_TextGetDimensions(&label,size,size,&w,&h);
  const float x=r.x+(r.w-w)/2,y=r.y+(r.h-h)/2+1;
  C2D_DrawText(&label,C2D_WithColor,x,y,0,size,size,hot?bright:C2D_Color32(85,155,57,255));
  if(!hot)ui_text(text,std::string(name,(unsigned char)*name<128?1:2).c_str(),x,y,size,bright);
 }
};
inline void draw_picker(const Frontend& f,OrbitArt& atlas,MenuAnimation& animation,C2D_TextBuf text,unsigned frame){
 const bool load=f.dialog==Frontend::Dialog::load_slots;
 const auto light=C2D_Color32(184,209,248,255),green=C2D_Color32(145,206,105,255);
 const auto red=C2D_Color32(220,61,24,255);
 atlas.draw(orbit::frame,{0,0,320,240});
 std::string heading=f.replay_picker?"Load Replay":"Load Game";
 if(!load){
  const auto& m=campaign::missions[f.episode_opening];
  const char* roman[]={"I","II","III","IV","V","VI"};
  heading=std::string(Frontend::race_name(m.race))+" - Episode "+roman[f.episode_opening];
 }
 ui_text(text,heading.c_str(),160,17,.54f,light,true);
 const int at=f.cards.first;
 if(!f.card_count())ui_text(text,"No saved games",160,91,.48f,light,true);
 else {
  C2D_Flush();C3D_SetScissor(GPU_SCISSOR_NORMAL,0,32,240,288);
  for(int j=0;j<f.card_count();++j){
   int x=33+int((j-f.cards.position)*86);
   if(x+81<32 || x>=288)continue;
   const unsigned id=load?f.slots[j]:f.mission_choices[j];
   C2D_DrawRectSolid(x,44,0,80,74,C2D_Color32(9,16,30,255));
   if(load){
    const auto& box=title_figure_box(orbit::save_figure(f.slot_info[id]));
    float scale=std::min(70.f/(box.r-box.l),51.f/(box.b-box.t));
    animation.draw(box.name,j,frame,x+40-(box.l+box.r)*scale/2,98-box.b*scale,1,scale,scale);
   }else atlas.draw(orbit::planet(id),{x+1,45,78,52});
   std::string label=load?"Slot "+std::to_string(id+1):orbit::number(id);
   ui_text(text,label.c_str(),x+40,99,.38f,j==at?green:light,true);
   ui_border({x,44,80,74},j==at?red:C2D_Color32(62,78,99,255));
  }
  C2D_Flush();C3D_SetScissor(GPU_SCISSOR_DISABLE,0,0,0,0);
  if(at)ui_text(text,"<",20,68,.65f,red,true);
  if(at+1<f.card_count())ui_text(text,">",300,68,.65f,red,true);
  const unsigned id=load?f.slots[at]:f.mission_choices[at];
  const auto title=load?SaveSlots::mission(f.slot_info[id]):std::string(campaign::missions[id].title);
  ui_limited(text,title.c_str(),32,124,.46f,260,1,green);
  ui_limited(text,load?f.load_labels[id].c_str():orbit::synopsis(id),32,144,.37f,258,3,light);
 }
 const auto wire=C2D_Color32(58,63,73,255);
 const float left[]={7,190,38,190,52,207,60,207};
 const float right[]={313,190,282,190,268,207,260,207};
 if(f.card_count())ui_polyline(left,4,wire,1);
 ui_polyline(right,4,wire,1);
 if(f.card_count())atlas.button(text,{60,194,94,26},load?(f.replay_picker?"Watch":"Load"):"Start",f.hover==130);
 atlas.button(text,{166,194,94,26},"Cancel",f.hover==32);
}
inline void draw_title_menu(Frontend& f,UiArt& art,MenuAnimation& animation,C2D_TextBuf text,unsigned frame){
 const float shift=340*f.slide();
 art.draw("campaign_left",-shift,0);
 art.draw("campaign_right",160+shift,0);
 const auto green=C2D_Color32(103,182,52,255),bright=C2D_Color32(181,241,104,255);
 const auto lavender=C2D_Color32(180,192,248,255);
 const int act=f.dialog==Frontend::Dialog::none?f.hover:-1;
 const float e_pos=f.eased_page();
 for(unsigned e=0;e<6;++e){
  const unsigned slot=e%3;
  const float cx=Frontend::episode_center(slot)+(float(e/3)-e_pos)*320+(slot==2?shift:slot==0?-shift:0);
  if(cx<-55 || cx>375)continue;
  const bool hover=act==int(150+e);
  const float feet=116,height=94;
  const auto& box=title_figure_box(e);const float s=height/(box.b-box.t);
  unsigned w=0,h=0;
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
  // All three platforms sample the same frame and texture slot.
  if(animation.size("disk",w,h))animation.draw("disk",6,frame,cx-w*.56f,feet-h*.5f,.94f,1.12f,1);
  static const char* roman[]={"I","II","III","IV","V","VI"};
  const unsigned race=Frontend::episode_race(e);
  const char* name=race==0?f.tr("Zerg","Zergai"):race==2?f.tr("Protoss","Protosai"):f.tr("Terran","Teranai");
  ui_text(text,name,cx,feet+12,.51f,hover?bright:green,true);
  char episode[32];std::snprintf(episode,sizeof episode,"%s%s",f.tr("Episode ","Epizodas "),roman[e]);
  ui_text(text,episode,cx,feet+28,.44f,lavender,true);
 }
 for(unsigned next=0;next<2;++next){
  const float a=next?1-e_pos:e_pos;if(a<.02f)continue;
  const bool h=act==(next?156:157);const float x=next?306+shift:14-shift,s=next?1.f:-1.f,y=86;
  const float arrow[]={x-3*s,y-8,x+4*s,y,x-3*s,y+8};
  ui_polyline(arrow,3,C2D_Color32(h?255:174,39,9,unsigned(255*a)),2);
 }
 const char* labels[]={f.tr("Load Saved","Įkelti"),f.tr("Play Custom","Pasirinktinis žaidimas"),f.tr("Options","Nustatymai")};
 const int ids[]={5,3,4};
 for(unsigned i=0;i<3;++i){
  auto r=f.title_buttons[i];
  r.x+=int(i==0?-shift:shift);
  art.draw("title_button",r.x,r.y,r.w/136.f,r.h/24.f);
  if(i==0){
   // Layer the beveled arm underneath the metal end caps.
   const float arm[]={1-shift,191,22-shift,207,75-shift,207,96-shift,186,107-shift,186};
   ui_polyline(arm,5,C2D_Color32(18,18,21,255),16);
   ui_polyline(arm,5,C2D_Color32(72,73,78,255),11);
   ui_polyline(arm,5,C2D_Color32(43,44,47,255),9);
   ui_polyline(arm,5,C2D_Color32(28,29,30,255),4);
   art.draw("title_leg_left",r.x-13,r.y+2);
   art.draw("title_leg_right",1-shift,186);
   art.draw("title_leg_bottom",32-shift,201,1.3f,1);
  }else if(i==1)art.draw("title_leg_bottom",r.x+r.w/2-13,r.y+r.h);
  else art.draw("title_leg_right",r.x+r.w-6,r.y+2);
  const float size=i==1 && f.language?.32f:.46f;
  ui_centered(text,labels[i],r,size,act==ids[i]?bright:green);
 }
}
inline void draw_frontend(Frontend& f,OrbitArt& atlas,UiArt& art,MenuAnimation& animation,C2D_TextBuf text,unsigned frame){
 // Title-menu palette: teal labels lighting up mint, lavender text.
 const auto green=C2D_Color32(122,180,164,255),bright=C2D_Color32(140,255,214,255),white=C2D_Color32(190,190,240,255),dim=C2D_Color32(74,90,86,255);
 auto label=[&](const char* text_,int id,float x,float y,float size=.40f){ui_text(text,text_,x,y,size,f.hover==id?bright:green,true);};
 if(f.dialog==Frontend::Dialog::briefing){
  // The touch screen owns navigation; objectives and speech live only above.
  art.draw("custom_bottom",0,0);
  C2D_DrawRectSolid(14,24,0,292,164,C2D_Color32(4,8,14,235));
  art.draw("frame_top",14,24,292.f/400,164.f/240);
  ui_limited(text,campaign::missions[f.mission].title,47,63,.65f,226,3,white);
  if(campaign::adjacent(f.mission,1)!=f.mission){label("<",112,26,38,.62f);label(">",113,294,38,.62f);}
  char page[48];std::snprintf(page,sizeof page,"%u / %u",f.briefing_page+1,unsigned(f.briefing.size()));
  ui_text(text,page,160,151,.58f,white,true);
  for(unsigned i=0;i<2;++i){const UiRect r={i?178:18,198,124,28};
   C2D_DrawRectSolid(r.x,r.y,0,r.w,r.h,C2D_Color32(4,8,15,245));
   art.draw(i?"custom_ok":"custom_cancel",i?178:0,198);
   ui_centered(text,i?(f.briefing_page+1<f.briefing.size()?"Next (A)":"Begin (A)"):"Back (B)",r,.56f,f.hover==int(i?110:111)?bright:green);
  }
  art.draw("cursor",f.x,f.y);return;
 }
 if(f.picking()){draw_picker(f,atlas,animation,text,frame);art.draw("cursor",f.x,f.y);return;}
 const bool campaign=f.screen==Frontend::Screen::campaign;
 if(campaign){
  draw_title_menu(f,art,animation,text,frame);
 }else{
  art.draw("custom_bottom",0,0);
  const float shift=340*f.slide();
  const int panel_x=14-int(shift);
  C2D_DrawRectSolid(panel_x,24,0,292,166,C2D_Color32(8,10,19,235));art.draw("custom_panel",panel_x,24);
  const char* labels[]={"Game Type","Map","Player","AI1","AI2","Difficulty"};const char* types[]={"Melee","Free for all","Use Map Settings"};

  char map_name[38]{};std::snprintf(map_name,sizeof map_name,"%.27s",f.preview.title[0]?f.preview.title:f.selected_map<f.maps.size()?f.maps[f.selected_map].name.c_str():"No maps");
  const char* values[]={types[f.game_type],map_name,Frontend::race_name(f.race),f.ai_name(0),f.ai_name(1),f.difficulty?"Medium":"Easy"};
  if(f.game_type==2)for(unsigned row=2;row<Frontend::row_count;++row)values[row]="Map setting";
  for(unsigned i=0;i<Frontend::row_count;++i){const bool enabled=f.custom_row_enabled(i);const auto color=enabled?green:dim;
   ui_text(text,labels[i],35-shift,Frontend::row_y(i),.50f,white);
   ui_text(text,"<",123-shift,Frontend::row_y(i)-1,.58f,f.hover==int(40+i*2)?bright:color,true);
   ui_limited(text,values[i],141-shift,Frontend::row_y(i),.52f,132,1,color);
   ui_text(text,">",288-shift,Frontend::row_y(i)-1,.58f,f.hover==int(41+i*2)?bright:color,true);
  }
  for(unsigned i=0;i<2;++i){const float x=(i?178:18)+(i?shift:-shift);
   C2D_DrawRectSolid(x,196,0,124,28,C2D_Color32(4,8,15,230));
   art.draw(i?"custom_ok":"custom_cancel",(i?178:0)+(i?shift:-shift),196);
   ui_centered(text,i?"OK":"Cancel",{int(x),196,124,28},.59f,f.hover==int(i?10:13)?bright:green);
  }

 }
 if(f.save_failed)ui_text(text,"Settings could not be saved",160,16,.32f,white,true);
 if(f.dialog!=Frontend::Dialog::none){
  C2D_DrawRectSolid(0,0,0,320,240,C2D_Color32(0,0,0,150));
  {float p[12];title_chamfer({14,30,292,188},10,p);ui_fill(p,6,C2D_Color32(4,6,10,250),C2D_Color32(4,6,10,250),30,218);ui_polyline(p,6,C2D_Color32(40,84,80,255),1.4f,true);
   C2D_DrawRectSolid(110,30,0,100,2,C2D_Color32(44,240,170,255));C2D_DrawRectSolid(108,29,0,104,5,C2D_Color32(44,240,170,40));}
  if(f.dialog==Frontend::Dialog::episode_complete){
   ui_text(text,f.campaign_finished?(f.brood?"Brood War ending":"StarCraft ending"):"Episode complete",160,63,.61f,white,true);
   ui_centered(text,campaign::missions[f.mission].title,{32,94,256,24},.49f,white);
   label(f.campaign_finished?"Campaign Menu":"Next Episode",140,160,150,.50f);
   if(!f.campaign_finished)label("Campaign Menu",141,160,185,.47f);
  }
  else if(f.dialog==Frontend::Dialog::map_list){
   ui_text(text,"Select map",160,40,.58f,white,true);
   for(unsigned i=0;i<5 && f.scroll+i<f.maps.size();++i){const auto index=f.scroll+i;const auto& name=f.maps[index].name;auto slash=name.find_last_of('/');const auto title=name.substr(slash==std::string::npos?0:slash+1);
    const bool selected=index==f.selected_map;const auto color=f.hover==int(70+i)?bright:selected?white:green;
    if(selected)C2D_DrawRectSolid(24,66+i*24,0,272,23,C2D_Color32(28,42,29,255));
    ui_limited(text,title.c_str(),30,69+i*24,.49f,258,1,color);
   }
   label("<",90,50,195,.52f);label("Cancel",32,160,195,.47f);label(">",91,270,195,.52f);
  }
  else if(f.dialog==Frontend::Dialog::options){ui_text(text,f.tr("Options","Nustatymai"),160,43,.55f,white,true);
   char row[64];std::snprintf(row,sizeof row,"%s: %s",f.tr("Language","Kalba"),f.language==1?"Lietuvių":"English");
   if(f.hover==161)ui_border({34,78,252,30},bright);ui_centered(text,row,{34,78,252,30},.50f,f.hover==161?bright:green);
   label("Load Replay",162,160,121,.49f);label("OK",32,160,185,.45f);}
  else if(f.dialog==Frontend::Dialog::version){ui_text(text,"Select Game",160,43,.55f,white,true);art.draw("logo_sc",37,63);label("Original",30,160,108,.42f);art.draw("logo_bw",37,123);label("Expansion",31,160,173,.42f);label("Cancel",32,160,194);}
  else if(f.dialog==Frontend::Dialog::error){ui_text(text,"Cannot start match",160,51,.50f,white,true);C2D_Text t;C2D_TextParse(&t,text,f.error);C2D_DrawText(&t,C2D_WithColor|C2D_WordWrap,29,85,0,.42f,.42f,white,260.f);label("OK",32,160,185,.45f);}
  else if(f.dialog==Frontend::Dialog::unsupported){ui_text(text,f.saved_notice?"Load Saved":"Campaign",160,58,.55f,white,true);ui_text(text,"Available now: Original Terran 1",160,103,.44f,white,true);ui_text(text,"Choose Original in Options.",160,121,.44f,white,true);label("OK",32,160,185,.45f);}
  else {ui_text(text,"Exit StarCraft?",160,78,.55f,white,true);label("Exit",33,95,176,.45f);label("Cancel",32,225,176,.45f);}
 }
 art.draw("cursor",f.x,f.y);
}
}
