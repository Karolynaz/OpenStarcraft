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
     if(ui_width(text_scratch(),value.substr(at,end-at+1).c_str(),size_)>308)break;
     if(value[end]==' ')space=end;
     ++end;
    }
    if(end<value.size() && value[end]!='\n' && value[end]!='\r' && value[end]!=' ' && space>at)end=space;
    if(end==at)++end;
    lines_.push_back(value.substr(at,end-at));
    at=end;
   }
   if(lines_.size()*30.f*size_<=136.f || size_<.3f)break;
  }
 }
public:
 void draw(const std::string& value,C2D_TextBuf text,int shift){
  menu_art().draw(Layer::objectives,0,-shift);
  C2D_ViewTranslate(0,-shift);
  menu_art().label({46,30,308,18},"Mission Objectives",ink::heading);
  if(value_!=value)layout(value);
  for(unsigned i=0;i<lines_.size();++i)
   ui_text(text,lines_[i].c_str(),46,56+30.f*size_*i,size_,ink::text);
  C2D_ViewReset();
 }
};
inline std::string elapsed_time(unsigned frame){
 const unsigned s=unsigned(std::uint64_t(frame)*42/1000);char v[24];
 std::snprintf(v,sizeof v,"%02u:%02u:%02u",s/3600,s/60%60,s%60);return v;
}
inline void draw_result_top(ResultArt& art,const Snapshot& state,const PauseMenu& menu,const PauseMenu::Context& c,C2D_TextBuf text){
 art.top();
 auto& metal=menu_art();
 fill(0,196,400,44,ink::rgb(0,150));
 metal.label({0,201,400,18},c.result_title.c_str(),ink::heading);
 ui_text(text,("Elapsed Time: "+elapsed_time(state.frame)).c_str(),200,218,.42f,ink::light,true);
 ui_text(text,c.chart?"Y: Table":"Y: Graph",22,218,.42f,ink::hot);
 if(c.defeat || c.save_failed)ui_text(text,c.replay_saved?"Replay saved":"X: Save replay",300,218,.42f,ink::hot);
 if(c.save_failed)ui_text(text,"Campaign progress could not be saved",200,180,.46f,ink::rgb(0xffafa5),true);
 (void)menu;
 metal.draw(Layer::rim_top);
}
inline void draw_scores(const PauseMenu& menu,const ScoreTable& table,bool chart,C2D_TextBuf text){
 const int tab=menu.result_tab;
 if(chart && table.history.size()>1){
  const int l=96,r=292,base=158,h=92;
  ui_text(text,ScoreTable::chart(tab),24,41,.44f,ink::text);
  unsigned top=4; // Four whole grid steps even for tiny counts.
  for(auto& p:table.history)for(auto& row:table.rows)top=std::max(top,p.values[row.player&7][tab]);
  for(int j=0;j<=4;++j){
   const int y=base-j*h/4;fill(l,y,r-l,1,ink::rgb(0x384354));
   ui_text(text,std::to_string(std::uint64_t(top)*j/4).c_str(),l+1,y-11,.34f,ink::light);
  }
  const unsigned first=table.history.front().frame,span=std::max(1u,table.history.back().frame-first);
  int y=60;
  for(auto& row:table.rows){
   const auto color=ink::rgb(ScoreTable::color(row.color));
   fill(24,y+3,6,6,color);ui_limited(text,row.name.c_str(),34,y,.38f,60,1,ink::text);y+=14;
   float x0=l,y0=base;
   const auto step=1+table.history.size()/98; // Two pixels per segment.
   for(std::size_t i=0;i<table.history.size();i+=step){
    const auto& p=table.history[i+step<table.history.size()?i:table.history.size()-1];
    const float x=l+float(p.frame-first)*(r-l)/span,v=base-float(p.values[row.player&7][tab])*h/top;
    if(i)C2D_DrawLine(x0,y0,color,x,v,color,1.5f,0);
    x0=x;y0=v;
   }
  }
  for(int i=0;i<=3;++i){
   const unsigned t=(first+std::uint64_t(i)*span/3)*42/1000;char stamp[16];std::snprintf(stamp,sizeof stamp,"%u:%02u",t/60,t%60);
   ui_text(text,stamp,l+i*(r-l)/3-(i==3?14:i?4:-8),161,.36f,ink::light,true);
  }
  return;
 }
 constexpr int start=102,column=46;
 const int total=start+3*column+4;
 for(int c=0;c<4;++c)ui_text(text,ScoreTable::header(tab,c),c<3?start+c*column+column/2-2:total,40,.36f,c<3?ink::light:ink::text,c<3);
 unsigned peak[3]={1,1,1};
 for(auto& row:table.rows)for(int c=0;c<3;++c)peak[c]=std::max(peak[c],row.tabs[tab][c]);
 const float grown=menu.bars*(2-menu.bars);
 for(int i=0;i<PauseMenu::visible_scores && menu.score_top+i<int(table.rows.size());++i){
  const auto& row=table.rows[menu.score_top+i];const int y=53+i*25;
  const auto rgb=ScoreTable::color(row.color),color=ink::rgb(rgb);
  fill(20,y+2,2,20,color);
  ui_limited(text,row.name.c_str(),26,y,.42f,start-30,1,ink::text);
  const auto note=row.force+(row.player==0 && row.apm?"  APM "+std::to_string(row.apm):"");
  ui_limited(text,note.c_str(),26,y+12,.34f,start-30,1,ink::light);
  for(int c=0;c<3;++c){
   const int x=start+c*column,w=column-5;const unsigned value=row.tabs[tab][c];
   const int filled=int(std::lround((w-2)*grown*value/peak[c]));
   for(int j=0;j<14;j+=2){
    const float k=.85f-.52f*j/13;
    fill(x+1,y+4+j,filled,2,C2D_Color32(u8((rgb>>16&255)*k),u8((rgb>>8&255)*k),u8((rgb&255)*k),255));
   }
   chamfer({x,y+3,w,16},2,color);
   ui_text(text,std::to_string(value).c_str(),x+w/2,y+5,.38f,ink::text,true);
  }
  const auto sum=std::to_string(row.tabs[tab][3]);
  ui_text(text,sum.c_str(),total,y+4,sum.size()>5?.38f:.44f,ink::text);
 }
}
inline void draw_result_bottom(ResultArt& art,const PauseMenu& menu,const PauseMenu::Context& c,const ScoreTable& table,C2D_TextBuf text){
 art.bottom();
 draw_menu(menu.ui,text,[&]{if(menu.ui.shown().panel==Layer::results)draw_scores(menu,table,c.chart,text);});
}
}
