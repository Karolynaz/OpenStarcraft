#pragma once
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>
// One description of a menu: what is drawn, touched and reached with the
// D-pad. Rendering is in menu_draw.h; host tests use this file alone.
namespace port3ds {
#include "../art/menu-layers.h"
namespace ink {
constexpr unsigned rgb(unsigned v,unsigned a=255){return (v>>16&255)|(v&0xff00)|(v&255)<<16|a<<24;}
constexpr unsigned green=rgb(0x62ac30),letter=rgb(0xa4de64),hot=rgb(0xb7f36b),off=rgb(0x59604e);
constexpr unsigned heading=rgb(0xecefff),light=rgb(0xadbdec),text=rgb(0xe6edff),value=rgb(0x9adb57);
constexpr unsigned red=rgb(0x890907),bright=rgb(0xff160b),steel=rgb(0x494345),yellow=rgb(0xfff34c);
constexpr unsigned panel=rgb(0x02030a),tab=rgb(0x310807),active=rgb(0x270807),folder=rgb(0xeac609);
constexpr unsigned section=rgb(0xbbec80);
}
struct UiRect {int x,y,w,h;bool hit(int px,int py)const{return px>=x && py>=y && px<x+w && py<y+h;}};
struct ScrollBar {int x=0,top=0,bottom=0,rows=0,limit=0;};
struct Widget {
 // button: drawn metal below it; control: brings its own metal; area: touch only.
 enum Kind : unsigned char {button,control,tab,field,slider,check,row,area};
 int id=-1;Kind kind=button;UiRect box{};
 std::string label,value;
 bool enabled=true,active=false;
 int level=0,steps=0;
 std::vector<std::string> names; // Choices of a drop-down field.
};
struct TextLine {
 enum Style : unsigned char {body,small,title,caption};
 std::string value;int x=0,y=0;unsigned color=0;Style style=body;
 int width=0;unsigned lines=1;int align=0; // -1 left, 0 centre, 1 right
};
struct MenuPage {
 int key=0;
 Layer panel=Layer::count,footer=Layer::count;
 bool rises=false;  // In-game windows enter from below and leave upwards.
 bool rims=true;
 std::string title;int title_x=160,title_y=0;
 std::vector<Widget> items;
 std::vector<TextLine> text;
 ScrollBar bar;int top=0;
 int tabs=0,tab=0; // Tabs have ids tab_id..tab_id+tabs-1.
 static constexpr int tab_id=900,scroll_id=990;
 const Widget* find(int id)const{for(auto& w:items)if(w.id==id)return &w;return nullptr;}
 Widget& add(int id,Widget::Kind kind,UiRect box,std::string label,std::string value=""){
  Widget w;w.id=id;w.kind=kind;w.box=box;w.label=std::move(label);w.value=std::move(value);
  items.push_back(std::move(w));return items.back();
 }
 void line(std::string value,int x,int y,unsigned color,int align=-1,int width=0,unsigned lines=1,TextLine::Style style=TextLine::body){
  TextLine t;t.value=std::move(value);t.x=x;t.y=y;t.color=color;t.align=align;t.width=width;t.lines=lines;t.style=style;text.push_back(std::move(t));
 }
 // Geometry of the rendered layers; see TABS and FOOTERS in tools/menu_layers.py.
 static UiRect footer_box(unsigned i,unsigned count){
  static const int spans[3][3][2]={{{104,216},{0,0},{0,0}},{{42,154},{166,278},{0,0}},{{14,104},{115,205},{216,306}}};
  const auto& s=spans[count-1][i];return {s[0],194,s[1]-s[0],28};
 }
 void buttons(std::initializer_list<std::pair<int,std::string>> list){
  const unsigned count=unsigned(list.size());unsigned i=0;
  footer=count==1?Layer::footer1:count==2?Layer::footer2:Layer::footer3;
  for(auto& b:list){add(b.first,Widget::button,footer_box(i,count),b.second);++i;}
 }
 static UiRect tab_box(unsigned i,unsigned count,int first){
  const float pitch=(308-first)/float(count);
  const int x=int(std::lround(first+i*pitch));
  return {x,16,int(std::lround(first+(i+1)*pitch))-12-x,20};
 }
 // `widths` replaces the equal division when the names differ a lot in length.
 void add_tabs(std::initializer_list<const char*> names,int first,int chosen,const int* widths=nullptr){
  tabs=int(names.size());tab=chosen;int i=0,x=first;
  for(auto name:names){
   auto box=tab_box(i,tabs,first);
   if(widths){box.x=x;box.w=widths[i];x+=widths[i]+12;}
   add(tab_id+i,Widget::tab,box,name).active=i==chosen;++i;
  }
 }
};
struct MenuAction {int id=-1,value=0;};
// Pointer, focus, drop-downs and the entry/exit motion shared by all menus.
class MenuUi {
public:
 enum Phase {idle,leaving,entering};
 float x=160,y=120;int hover=-1;bool pointer=false;
 MenuPage page,old;
 int popup=-1,popup_row=0; // Id of the open drop-down.
 Phase phase=idle;float time=1;
 int cue=0; // 1 enter, 2 leave, 3 hover: read and cleared by the caller.
 static constexpr float in_seconds=.46f,out_seconds=.25f,row_height=17;
 // Same dialog: refresh in place. Another one: old leaves first.
 void show(MenuPage next){
  if(next.key!=page.key){
   popup=-1;
   if(phase!=leaving && page.key && !(phase==entering && time<.1f)){old=page;phase=leaving;time=0;cue=2;}
   else if(phase!=leaving){phase=entering;time=0;cue=1;}
   if(!next.key && phase==entering)phase=idle;
   page=std::move(next);focus_default();
  }else page=std::move(next);
  const int now=hit(int(x),int(y));
  if(now!=hover){hover=now;if(now>=0 && phase==idle && !cue)cue=3;}
 }
 void skip(){phase=idle;time=1;}
 void advance(float dt){
  if(phase==leaving){time+=dt/out_seconds;if(time>=1){phase=page.key?entering:idle;time=page.key?0:1;old={};if(page.key)cue=1;}}
  else if(phase==entering){time=std::min(1.f,time+dt/in_seconds);if(time>=1)phase=idle;}
 }
 bool ready()const{return phase==idle || (phase==entering && time>.55f);}
 // 1 while outside, 0 at rest.
 float slide()const{
  if(phase==leaving){const float t=std::min(1.f,time);return t*t*t;}
  if(phase==entering){const float u=1-time;return u*u*u;}
  return 0;
 }
 const MenuPage& shown()const{return phase==leaving?old:page;}
 void focus_default(){
  const Widget* best=nullptr;
  for(auto& w:page.items){
   if(!w.enabled || w.kind==Widget::tab)continue;
   if(w.active){best=&w;break;}
   if(!best)best=&w;
  }
  if(best)focus(*best);
 }
 void focus(const Widget& w){x=w.box.x+w.box.w/2.f;y=w.box.y+w.box.h/2.f;hover=w.id;pointer=false;}
 void focus(int id){if(auto* w=page.find(id))focus(*w);}
 UiRect popup_box()const{
  const auto* w=page.find(popup);if(!w)return {};
  const int h=int(row_height*w->names.size())+8;
  int top=w->box.y+w->box.h;
  if(top+h>236)top=w->box.y-h>=2?w->box.y-h:std::max(2,236-h);
  return {w->box.x,top,w->box.w,h};
 }
 int hit(int px,int py)const{
  if(popup>=0)return -1;
  for(auto& w:page.items)if(w.enabled && w.box.hit(px,py))return w.id;
  return -1;
 }
 void stick(int dx,int dy,float dt,float speed=190){
  auto axis=[](int v){return std::abs(v)<=20?0.f:std::copysign(std::min(1.f,(std::abs(v)-20)/136.f),float(v));};
  const float ax=axis(dx),ay=axis(dy);
  if(ax==0 && ay==0)return;
  pointer=true;
  x=std::max(0.f,std::min(319.f,x+ax*speed*dt));y=std::max(0.f,std::min(239.f,y-ay*speed*dt));
  if(popup>=0){popup_at(int(x),int(y));return;}
  const int now=hit(int(x),int(y));
  if(now!=hover){hover=now;if(now>=0)cue=3;}
 }
 bool popup_at(int px,int py){
  const auto box=popup_box();
  if(!box.hit(px,py))return false;
  const auto* w=page.find(popup);
  const int row=int((py-box.y-4)/row_height);
  popup_row=std::max(0,std::min(int(w->names.size())-1,row));
  return true;
 }
 // held: the stylus keeps dragging a slider or the scroll bar.
 MenuAction touch(int px,int py,bool held=false){
  if(!ready())return {};
  if(held && popup>=0)return {};
  pointer=false;x=float(px);y=float(py);
  if(popup>=0){
   const int id=popup;const bool inside=popup_at(px,py);
   popup=-1;hover=-1;
   return inside?MenuAction{id,popup_row}:MenuAction{};
  }
  const auto& b=page.bar;
  if(b.limit>0 && px>=b.x-9 && px<=b.x+9 && py>=b.top && py<b.bottom){
   if(!held && py<b.top+9)return {MenuPage::scroll_id,std::max(0,page.top-1)};
   if(!held && py>=b.bottom-9)return {MenuPage::scroll_id,std::min(b.limit,page.top+1)};
   const float t=(py-b.top-20)/std::max(1.f,float(b.bottom-b.top-40));
   return {MenuPage::scroll_id,std::max(0,std::min(b.limit,int(std::lround(t*b.limit))))};
  }
  hover=hit(px,py);
  const auto* w=page.find(hover);
  if(!w || (held && w->kind!=Widget::slider))return {};
  return press(*w,px);
 }
 MenuAction confirm(){
  if(!ready())return {};
  if(popup>=0){const int id=popup;popup=-1;return {id,popup_row};}
  const auto* w=page.find(pointer?hit(int(x),int(y)):hover);
  return w && w->enabled?press(*w,-1):MenuAction{};
 }
 bool close_popup(){if(popup<0)return false;popup=-1;return true;}
 MenuAction direction(unsigned d){
  if(!ready())return {};
  if(popup>=0){
   const auto* w=page.find(popup);const int n=int(w->names.size());
   if(d==0 || d==2)popup_row=(popup_row+(d==0?n-1:1))%n;
   return {};
  }
  const auto* at=page.find(hover);
  if(!at || !at->enabled){focus_default();cue=3;return {};}
  if(at->kind==Widget::slider && (d==1 || d==3)){
   const int level=std::max(0,std::min(at->steps,at->level+(d==1?1:-1)));
   return level==at->level?MenuAction{}:MenuAction{at->id,level};
  }
  if((at->kind==Widget::row || at->kind==Widget::area) && page.bar.limit>0 && (d==0 || d==2)){
   // Scroll when the focus is on the first or last visible row.
   bool beyond=false;
   for(auto& w:page.items)if(w.kind==at->kind && w.enabled && (d==2?w.box.y>at->box.y:w.box.y<at->box.y))beyond=true;
   const int top=page.top+(d==2?1:-1);
   if(!beyond && top>=0 && top<=page.bar.limit)return {MenuPage::scroll_id,top};
  }
  const Widget* best=nullptr;float cost=1e9f;
  const float cx=at->box.x+at->box.w/2.f,cy=at->box.y+at->box.h/2.f;
  for(auto& w:page.items){
   if(!w.enabled || &w==at || w.kind==Widget::tab)continue;
   const float dx=w.box.x+w.box.w/2.f-cx,dy=w.box.y+w.box.h/2.f-cy;
   const float along=d==0?-dy:d==1?dx:d==2?dy:-dx;
   if(along<4)continue;
   // Distance outside the column or row of the current widget.
   const float side=d==0 || d==2?
    std::max(0,std::max(w.box.x-(at->box.x+at->box.w),at->box.x-(w.box.x+w.box.w))):
    std::max(0,std::max(w.box.y-(at->box.y+at->box.h),at->box.y-(w.box.y+w.box.h)));
   if((d==1 || d==3) && side>0)continue;
   const float centre=std::abs(d==0 || d==2?dx:dy);
   const float value=along+side*3+centre*.3f;
   if(value<cost){cost=value;best=&w;}
  }
  if(best){focus(*best);cue=3;}
  else if((d==1 || d==3) && at->kind==Widget::field && !at->names.empty()){
   const int n=int(at->names.size());return {at->id,(at->level+(d==1?1:n-1))%n};
  }
  return {};
 }
 MenuAction shoulder(bool right){
  if(!ready() || popup>=0 || page.tabs<2)return {};
  return {MenuPage::tab_id+(page.tab+(right?1:page.tabs-1))%page.tabs,0};
 }
private:
 MenuAction press(const Widget& w,int px){
  if(w.kind==Widget::slider){
   if(px<0)return {w.id,(w.level+1)%(w.steps+1)};
   const float t=(px-w.box.x-9)/std::max(1.f,float(w.box.w-18));
   return {w.id,std::max(0,std::min(w.steps,int(std::lround(t*w.steps))))};
  }
  if(!w.names.empty()){popup=w.id;popup_row=w.level;return {};}
  return {w.id,0};
 }
};
}
