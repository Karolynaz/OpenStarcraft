#pragma once
#include "frontend.h"
#include "ui_art.h"
#include "menu_animation.h"
#include "briefing_art.h"
#include "ui_theme.h"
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
inline bool ui_fits(const char* value,float size,float width,C2D_TextBuf measure_in=nullptr){C2D_TextBuf tmp=measure_in?nullptr:C2D_TextBufNew(256);C2D_TextBuf measure=measure_in?measure_in:tmp;if(!measure)return false;const bool fit=ui_width(measure,value,size)<=width;if(tmp)C2D_TextBufDelete(tmp);return fit;}
inline void ui_truncate_line(const char* value,float size,float width,char* out,size_t out_cap){
 if(!out || !out_cap)return;
 out[0]=0;
 if(!value || !value[0])return;
 std::snprintf(out,out_cap,"%s",value);
 C2D_TextBuf tmp=C2D_TextBufNew(256);
 if(!tmp)return;
 if(ui_width(tmp,out,size)>width){
  size_t len=std::strlen(out);
  while(len){
   --len;
   if(out_cap>len+3)std::snprintf(out+len,out_cap-len,"...");
   else out[len]=0;
   if(ui_width(tmp,out,size)<=width)break;
  }
 }
 C2D_TextBufDelete(tmp);
}
inline void ui_limited(C2D_TextBuf buf,const char* value,float x,float y,float size,float width,unsigned lines,unsigned color,C2D_TextBuf measure_in=nullptr){
 C2D_TextBuf tmp=measure_in?nullptr:C2D_TextBufNew(256);C2D_TextBuf measure=measure_in?measure_in:tmp;if(!measure)return;
 const char* at=value;const float line_height=size*30;
 for(unsigned row=0;row<lines && *at;++row){
  while(*at==' ' || *at=='\n' || *at=='\r')++at;
  if(!*at)break;
  char line[160]{};unsigned n=0;
  // Measure word-by-word instead of char-by-char (O(words) vs O(chars^2)).
  while(at[n] && at[n]!='\n' && n<150){
   unsigned end=n;
   if(at[end]==' ')++end;
   while(at[end] && at[end]!='\n' && at[end]!=' ' && end<150)++end;
   std::memcpy(line+n,at+n,end-n);line[end]=0;
   if(ui_width(measure,line,size)<=width){n=end;continue;}
   if(n==0){
    while(n<150 && at[n] && at[n]!='\n'){line[n]=at[n];line[n+1]=0;if(ui_width(measure,line,size)>width){line[n]=0;break;}++n;}
   }else line[n]=0;
   break;
  }
  if(!n){++at;continue;}
  if(row+1==lines && at[n]){while(n && (std::snprintf(line+n,sizeof(line)-n,"..."),ui_width(measure,line,size)>width))line[--n]=0;}
  ui_text(buf,line,x,y+row*line_height,size,color);at+=n;
 }
 if(tmp)C2D_TextBufDelete(tmp);
}
struct CachedTextLines {
 C2D_TextBuf buf=nullptr;
 std::string text;
 std::array<C2D_Text,6> lines{};
 unsigned count=0;float size=0;
 void destroy(){if(buf){C2D_TextBufDelete(buf);buf=nullptr;}text.clear();count=0;}
 void draw(const std::string& value,float x,float y,float font_size,float width,unsigned max_lines,unsigned color,C2D_TextBuf measure){
  if(!buf)buf=C2D_TextBufNew(1024);
  if(!buf){ui_limited(measure,value.c_str(),x,y,font_size,width,max_lines,color,measure);return;}
  if(value!=text || size!=font_size){
   text=value;size=font_size;count=0;C2D_TextBufClear(buf);
   const char* at=text.c_str();const unsigned limit=std::min<unsigned>(max_lines,lines.size());
   for(unsigned row=0;row<limit && *at;++row){
    while(*at==' ' || *at=='\n' || *at=='\r')++at;
    if(!*at)break;
    char line[160]{};unsigned n=0;
    while(at[n] && at[n]!='\n' && n<150){
     unsigned end=n;if(at[end]==' ')++end;
     while(at[end] && at[end]!='\n' && at[end]!=' ' && end<150)++end;
     std::memcpy(line+n,at+n,end-n);line[end]=0;
     if(ui_width(measure,line,font_size)<=width){n=end;continue;}
     if(n==0){while(n<150 && at[n] && at[n]!='\n'){line[n]=at[n];line[n+1]=0;if(ui_width(measure,line,font_size)>width){line[n]=0;break;}++n;}}
     else line[n]=0;
     break;
    }
    if(!n){++at;continue;}
    if(row+1==limit && at[n]){while(n && (std::snprintf(line+n,sizeof(line)-n,"..."),ui_width(measure,line,font_size)>width))line[--n]=0;}
    C2D_TextParse(&lines[count],buf,line);C2D_TextOptimize(&lines[count]);++count;at+=n;
   }
  }
  const float line_height=font_size*30;
  for(unsigned i=0;i<count;++i)C2D_DrawText(&lines[i],C2D_WithColor,x,y+i*line_height,0,font_size,font_size,color);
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
inline void draw_frontend(Frontend& f,UiArt& art,MenuAnimation& animation,C2D_TextBuf text,unsigned frame,float time_sec=0.0f){
 const float anim_time=time_sec>0.0f?time_sec:frame*0.125f;
 const auto green=C2D_Color32(104,195,72,255),bright=C2D_Color32(195,255,146,255),white=C2D_Color32(183,185,241,255),dim=C2D_Color32(76,88,69,255);
 auto label=[&](const char* text_,int id,float x,float y,float size=.40f){ui_text(text,text_,x,y,size,f.hover==id?bright:green,true);};
 auto alpha_color=[](unsigned rgb,float a){const unsigned alpha=std::max(0u,std::min(255u,unsigned(a*255.f)));return (rgb&0x00ffffffu)|(alpha<<24);};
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
 const bool campaign=f.screen==Frontend::Screen::campaign;
 if(campaign){
  const float shift=340*f.slide();
  art.draw("campaign_left",-shift,0);
  art.draw("campaign_right",160+shift,0);
  const int lw=ui_button_width(text,"Load",.50f,118,26);
  const int cw=ui_button_width(text,"Custom play",.50f,118,26);
  const int ow=ui_button_width(text,"Options",.50f,118,26);
  f.layout_title_buttons(ow,lw,cw);

  const auto* eps=Frontend::episodes_table();
  for(unsigned i=0;i<6;++i){
   const float cx=f.episode_center_x(i)-shift,feet=114.f,scale=1.12f;
   if(cx<-56.f || cx>376.f)continue;
   float edge_fade=1.f;
   if(cx<32.f)edge_fade=std::max(0.15f,std::min(0.45f,(cx+30.f)/62.f));
   else if(cx>288.f)edge_fade=std::max(0.15f,std::min(0.45f,(350.f-cx)/62.f));
   const bool selected=f.title_focus==int(i) && f.dialog==Frontend::Dialog::none && edge_fade>0.75f;
   unsigned w=0,h=0;
   if(animation.size("disk",w,h))animation.draw("disk",6,frame,cx-(w*scale)*0.5f,feet-4.f,(selected?1.f:.72f)*edge_fade,scale,scale);
   if(animation.size(eps[i].key,w,h))animation.draw(eps[i].key,i,frame,cx-(w*scale)*0.5f,feet-h*scale,(selected?1.f:.60f)*edge_fade,scale,scale);
   if(selected && animation.size(eps[i].on_key,w,h))animation.draw(eps[i].on_key,7,frame,cx-(w*scale)*0.5f,feet-h*scale,1.f,scale,scale);
   ui_text(text,eps[i].name,cx,130,.54f,alpha_color(selected?bright:green,edge_fade),true);
   ui_text(text,eps[i].subtitle,cx,148,.40f,alpha_color(white,edge_fade),true);
  }
  if(f.dialog==Frontend::Dialog::none && shift<8.f){
   if(f.carousel_target>1.f)draw_scroll_chevron(15.f,82.f,false,anim_time);
   if(f.carousel_target<Frontend::carousel_max_scroll-1.f)draw_scroll_chevron(305.f,82.f,true,anim_time);
  }

  const UiRect r_load{f.btn_load.x-int(shift),f.btn_load.y,f.btn_load.w,f.btn_load.h};
  const UiRect r_custom{f.btn_custom.x+int(shift),f.btn_custom.y,f.btn_custom.w,f.btn_custom.h};
  const UiRect r_options{f.btn_options.x-int(shift),f.btn_options.y,f.btn_options.w,f.btn_options.h};
  draw_scifi_button(text,r_load,"Load",.50f,f.title_focus==11 && f.dialog==Frontend::Dialog::none,anim_time);
  draw_scifi_button(text,r_custom,"Custom play",.50f,f.title_focus==12 && f.dialog==Frontend::Dialog::none,anim_time);
  draw_scifi_button(text,r_options,"Options",.50f,f.title_focus==10 && f.dialog==Frontend::Dialog::none,anim_time);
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
  C2D_DrawRectSolid(0,0,0,320,240,C2D_Color32(0,0,0,175));
  const UiRect dlg=f.dialog==Frontend::Dialog::options?UiRect{12,14,296,212}:UiRect{12,24,296,196};
  draw_scifi_dialog(dlg,anim_time);
  if(f.dialog==Frontend::Dialog::load_slots){
   ui_text(text,"Load Game",160,34,.58f,white,true);
   for(unsigned i=0;i<5;++i){const UiRect r={24,60+int(i)*28,272,24};draw_scifi_button(text,r,(ui_fits(f.load_labels[i].c_str(),.43f,258)?f.load_labels[i]:f.load_short_labels[i]).c_str(),.43f,f.hover==int(120+i),anim_time,f.load_enabled[i]);}
   ui_text(text,"Y: Watch Replay      B: Cancel",160,202,.44f,green,true);
  }
  else if(f.dialog==Frontend::Dialog::options){
   ui_text(text,"Options",160,22,.56f,white,true);
   char v1[24],v2[24],v4[24],v5[24];
   std::snprintf(v1,sizeof v1,"%u%%",f.music_volume);
   std::snprintf(v2,sizeof v2,"%u%%",f.effects_volume);
   const char* zoom_name=f.zoom_mode==0?"100%":f.zoom_mode==1?"80%":f.zoom_mode==2?"75%":"3D Slider";
   std::snprintf(v4,sizeof v4,"%u%%",f.cursor_speed);
   std::snprintf(v5,sizeof v5,"%u%%",f.scroll_speed);
   const char* names[]={"Portraits","Music","Effects","Battle Zoom","Cursor Speed","Scroll Speed"};
   const char* vals[]={f.show_portraits?"ON":"OFF",v1,v2,zoom_name,v4,v5};
   for(unsigned row=0;row<6;++row){
    const auto r=Frontend::options_item_rect(row);
    const bool sel=f.options_row==row;
    C2D_DrawRectSolid(float(r.x),float(r.y),0,float(r.w),float(r.h),C2D_Color32(6,5,8,225));
    draw_sc_1px_box(r,C2D_Color32(220,44,38,sel?255:110),false);
    draw_sc_label_left(text,names[row],float(r.x+8),float(r.y+2),.46f,sel);
    if(sel)ui_text(text,"<",float(r.x+150),float(r.y+1),.48f,bright,true);
    ui_text(text,vals[row],float(r.x+204),float(r.y+2),.46f,sel?bright:green,true);
    if(sel)ui_text(text,">",float(r.x+258),float(r.y+1),.48f,bright,true);
   }
   const int bw=ui_button_width(text,"Back",.47f,96,24);
   draw_scifi_button(text,{160-bw/2,188,bw,22},"Back",.47f,f.options_row==6,anim_time);
  }
  else if(f.dialog==Frontend::Dialog::campaign_missions){
   const auto& episode=campaign::missions[f.episode_opening];
   const char* races[]={"Zerg campaign","Terran campaign","Protoss campaign"};
   ui_text(text,races[episode.race],160,34,.58f,white,true);
   draw_scifi_button(text,Frontend::mission_button(0),f.episode_finished?"Replay opening":"Continue",.49f,f.hover==130,anim_time);
   const auto page=f.mission_page();
   for(unsigned i=0;i<5 && page+i<f.mission_choices.size();++i){
    const auto index=f.mission_choices[page+i];
    const auto row=Frontend::mission_button(i+1);
    const bool hov=f.hover==int(131+i);
    draw_scifi_button(text,row,"",.44f,hov,anim_time);
    char short_title[160]{};
    ui_truncate_line(campaign::missions[index].title,.44f,190.f,short_title,sizeof short_title);
    draw_sc_label_left(text,short_title,float(row.x+8),float(row.y+4),.44f,hov);
    if(f.completed[index])ui_text(text,"Cleared",row.x+229,row.y+4,.36f,white,true);
   }
   if(page)label("<",136,56,201,.42f);
   if(page+5<f.mission_choices.size())label(">",137,264,201,.42f);
   ui_text(text,"B: Back",160,202,.39f,white,true);
  }
  else if(f.dialog==Frontend::Dialog::episode_complete){
   ui_text(text,f.campaign_finished?(f.brood?"Brood War ending":"StarCraft ending"):"Episode complete",160,63,.61f,white,true);
   ui_centered(text,campaign::missions[f.mission].title,{32,94,256,24},.49f,white);
   draw_scifi_button(text,{65,143,190,28},f.campaign_finished?"Campaign Menu":"Next Episode",.50f,f.hover==140,anim_time);
   if(!f.campaign_finished)draw_scifi_button(text,{65,178,190,28},"Campaign Menu",.47f,f.hover==141,anim_time);
  }
  else if(f.dialog==Frontend::Dialog::map_list){
   ui_text(text,"Select map",160,40,.58f,white,true);
   for(unsigned i=0;i<5 && f.scroll+i<f.maps.size();++i){const auto index=f.scroll+i;const auto& name=f.maps[index].name;auto slash=name.find_last_of('/');const auto title=name.substr(slash==std::string::npos?0:slash+1);
    const bool selected=index==f.selected_map;const auto color=f.hover==int(70+i)?bright:selected?white:green;
    if(selected)C2D_DrawRectSolid(24,66+i*24,0,272,23,C2D_Color32(28,42,29,255));
    ui_limited(text,title.c_str(),30,69+i*24,.49f,258,1,color);
   }
   label("<",90,50,195,.52f);draw_scifi_button(text,{112,194,96,22},"Cancel",.46f,f.hover==32,anim_time);label(">",91,270,195,.52f);
  }
  else if(f.dialog==Frontend::Dialog::error){ui_text(text,"Cannot start match",160,51,.50f,white,true);C2D_Text t;C2D_TextParse(&t,text,f.error);C2D_DrawText(&t,C2D_WithColor|C2D_WordWrap,29,85,0,.42f,.42f,white,260.f);draw_scifi_button(text,{116,182,88,22},"OK",.46f,true,anim_time);}
  else if(f.dialog==Frontend::Dialog::unsupported){ui_text(text,f.saved_notice?"Load Saved":"Campaign",160,58,.55f,white,true);ui_text(text,"Available now: Original Terran 1",160,103,.44f,white,true);ui_text(text,"Choose Original in Options.",160,121,.44f,white,true);draw_scifi_button(text,{116,182,88,22},"OK",.46f,true,anim_time);}
  else {
   ui_text(text,"Exit StarCraft?",160,72,.56f,white,true);
   draw_scifi_button(text,{46,170,96,24},"Exit",.46f,f.exit_focus==0,anim_time);
   draw_scifi_button(text,{178,170,96,24},"Cancel",.46f,f.exit_focus==1,anim_time);
  }
 }
 if(!f.cursorless_mode())art.draw("cursor",f.x,f.y);
}
}
