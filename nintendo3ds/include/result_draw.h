#pragma once
#include "frontend_draw.h"
#include "pause_menu.h"
#include "result_art.h"
namespace port3ds {
// The text fits between the title and the lower edge of the frame.
class MissionObjectivesPanel {
 std::string value_;
 std::vector<std::string> lines_;
 float size_=.56f;
 void layout(const std::string& value){
  value_=value;
  for(size_=.56f;;size_*=.9f){
   lines_.clear();
   size_t at=0;
   while(at<value.size()){
    while(at<value.size() && (value[at]==' ' || value[at]=='\r' || value[at]=='\n'))++at;
    if(at==value.size())break;
    size_t end=at,space=at;
    while(end<value.size() && value[end]!='\n' && value[end]!='\r' && end-at<240){
     if(ui_width(text_scratch(),value.substr(at,end-at+1).c_str(),size_,true)>328)break;
     if(value[end]==' ')space=end;
     ++end;
    }
    if(end<value.size() && value[end]!='\n' && value[end]!='\r' && value[end]!=' ' && space>at)end=space;
    if(end==at)++end;
    lines_.push_back(value.substr(at,end-at));
    at=end;
   }
   if(lines_.size()*30.f*size_<=166.f || size_<.3f)break;
  }
 }
public:
 void draw(const std::string& english,C2D_TextBuf text,int shift){
  const std::string value=lang::say(english);
  menu_art().draw(Layer::objectives,0,-shift);
  C2D_ViewTranslate(0,-shift);
  menu_art().label({36,21,328,18},"Mission Objectives",ink::heading);
  if(value_!=value)layout(value);
  for(unsigned i=0;i<lines_.size();++i)
   ui_line(text,lines_[i].c_str(),36,50+30.f*size_*i,size_,ink::text);
  C2D_ViewReset();
 }
};
inline std::string elapsed_time(unsigned frame){
 const unsigned s=unsigned(std::uint64_t(frame)*42/1000);char v[24];
 std::snprintf(v,sizeof v,"%02u:%02u:%02u",s/3600,s/60%60,s%60);return v;
}
inline void draw_scores(const PauseMenu& menu,const ScoreTable& table,bool chart,C2D_TextBuf text){
 const int tab=menu.result_tab;
 if(chart && table.history.size()>1){
  const int l=136,r=362,base=200,h=112;
  ui_text(text,ScoreTable::chart(tab),36,71,.46f,ink::text);
  unsigned top=4; // Four whole grid steps even for tiny counts.
  for(auto& p:table.history)for(auto& row:table.rows)top=std::max(top,p.values[row.player&7][tab]);
  for(int j=0;j<=4;++j){
   const int y=base-j*h/4;fill(l,y,r-l,1,ink::rgb(0x384354));
   ui_text(text,std::to_string(std::uint64_t(top)*j/4).c_str(),l+1,y-12,.38f,ink::light);
  }
  const unsigned first=table.history.front().frame,span=std::max(1u,table.history.back().frame-first);
  int y=90;
  for(auto& row:table.rows){
   const auto color=ink::rgb(ScoreTable::color(row.color));
   fill(36,y+3,6,6,color);ui_limited(text,row.name.c_str(),46,y,.42f,84,1,ink::text);y+=15;
   float x0=l,y0=base;
   const auto step=1+table.history.size()/113; // Two pixels per segment.
   for(std::size_t i=0;i<table.history.size();i+=step){
    const auto& p=table.history[i+step<table.history.size()?i:table.history.size()-1];
    const float x=l+float(p.frame-first)*(r-l)/span,v=base-float(p.values[row.player&7][tab])*h/top;
    if(i)C2D_DrawLine(x0,y0,color,x,v,color,1.5f,0);
    x0=x;y0=v;
   }
  }
  for(int i=0;i<=3;++i){
   const unsigned t=(first+std::uint64_t(i)*span/3)*42/1000;char stamp[16];std::snprintf(stamp,sizeof stamp,"%u:%02u",t/60,t%60);
   ui_text(text,stamp,l+i*(r-l)/3-(i==3?14:i?4:-8),205,.38f,ink::light,true);
  }
  return;
 }
 constexpr int start=186,column=50,total=start+3*column+4;
 for(int c=0;c<4;++c)ui_text(text,ScoreTable::header(tab,c),c<3?start+c*column+column/2-2:total,70,.34f,c<3?ink::light:ink::text,c<3);
 unsigned peak[3]={1,1,1};
 for(auto& row:table.rows)for(int c=0;c<3;++c)peak[c]=std::max(peak[c],row.tabs[tab][c]);
 const float grown=menu.bars*(2-menu.bars);
 const int pitch=std::min(24,134/std::max(1,int(table.rows.size())));
 for(int i=0;i<int(table.rows.size());++i){
  const auto& row=table.rows[i];const int y=86+i*pitch;
  const auto rgb=ScoreTable::color(row.color),color=ink::rgb(rgb);
  fill(32,y,2,14,color);
  ui_limited(text,row.name.c_str(),39,y,.44f,76,1,ink::text);
  ui_limited(text,row.force.c_str(),116,y+2,.36f,start-120,1,ink::light);
  if(row.player==0 && row.apm && pitch>=22)ui_text(text,("APM "+std::to_string(row.apm)).c_str(),39,y+12,.32f,ink::light);
  for(int c=0;c<3;++c){
   const int x=start+c*column,w=column-5;const unsigned value=row.tabs[tab][c];
   const int filled=int(std::lround((w-2)*grown*value/peak[c]));
   for(int j=0;j<12;j+=2){
    const float k=.85f-.52f*j/11;
    fill(x+1,y+1+j,filled,2,C2D_Color32(u8((rgb>>16&255)*k),u8((rgb>>8&255)*k),u8((rgb&255)*k),255));
   }
   chamfer({x,y,w,14},2,color);
   ui_text(text,std::to_string(value).c_str(),x+w/2,y+1,.38f,ink::text,true);
  }
  const auto sum=std::to_string(row.tabs[tab][3]);
  ui_text(text,sum.c_str(),total,y,sum.size()>5?.38f:.44f,ink::text);
 }
}
inline void draw_result_top(ResultArt& art,const Snapshot& state,const PauseMenu& menu,const PauseMenu::Context& c,const ScoreTable& table,C2D_TextBuf text){
 art.top();
 auto& metal=menu_art();
 // The table hangs from the upper edge and leaves with the buttons.
 const bool result=menu.ui.shown().tabs_first;
 const int lift=result?int(240*menu.ui.slide()):240;
 if(lift<240){
  C2D_ViewTranslate(0,-lift);
  fill(0,0,400,44,ink::rgb(0,170));
  metal.draw(Layer::results);
  metal.label({0,8,400,18},c.result_title.c_str(),ink::heading);
  ui_text(text,("Elapsed Time: "+elapsed_time(state.frame)).c_str(),200,26,.42f,ink::light,true);
  ui_text(text,c.chart?"(Y) Table":"(Y) Graph",20,10,.42f,ink::hot);
  if(c.defeat || c.save_failed){
   const char* hint=c.replay_saved?"Replay saved":"(X) Save replay";
   ui_text(text,hint,380-ui_width(text_scratch(),hint,.42f),10,.42f,ink::hot);
  }
  static const char* names[]={"Overview","Units","Structures","Resources"};
  for(int i=0;i<4;++i){
   const auto r=PauseMenu::result_tab_box(i);const bool chosen=i==menu.result_tab;
   if(chosen)tab_fill(r,0,menu.ui.on_tabs);
   metal.caption(r,names[i],chosen,true,false);
  }
  draw_scores(menu,table,c.chart,text);
  if(c.save_failed)ui_text(text,"Campaign progress could not be saved",200,228,.42f,ink::rgb(0xffafa5),true);
  C2D_ViewReset();
 }
}
inline void draw_result_bottom(ResultArt& art,const PauseMenu& menu,C2D_TextBuf text){
 art.bottom();
 draw_menu(menu.ui,text,[]{});
}
}
