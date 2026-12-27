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
constexpr unsigned section=rgb(0xbbec80),arrow=rgb(0x8fd34f);
}
struct UiRect {int x,y,w,h;bool hit(int px,int py)const{return px>=x && py>=y && px<x+w && py<y+h;}};
struct ScrollBar {int x=0,top=0,bottom=0,rows=0,limit=0;};
struct Widget {
 // button: drawn metal below it; control: brings its own metal; area: touch only.
 enum Kind : unsigned char {button,control,tab,field,slider,check,row,area};
 int id=-1;Kind kind=button;UiRect box{};
 std::string label,value;
 bool enabled=true,active=false;
 bool keys=true; // false: an indicator that only the stylus can press.
 bool dim=false; // A list entry that is empty or cannot be opened.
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
 std::string title;int title_x=160,title_y=0;
 std::vector<Widget> items;
 std::vector<TextLine> text;
 ScrollBar bar;int top=0;
 int tabs=0,tab=0; // Tabs have ids tab_id..tab_id+tabs-1.
 int above=-1,below=-1; // Next list entries hidden over and under the visible ones.
 bool quiet=false;      // Nothing is highlighted before the first key.
 bool tabs_first=false; // The highlight starts on the tabs.
 bool remember=false;   // Coming back finds the highlight where it was.
 static constexpr int tab_id=900,previous_tab=910,next_tab=911,tabs_ok=912,scroll_id=990,reveal_id=991;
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
  static const int spans[2][3][2]={{{10,142},{178,310},{0,0}},{{8,103},{113,207},{217,312}}};
  const auto& s=spans[count>2][count==1?1:i];return {s[0],192,s[1]-s[0],26};
 }
 // Two buttons stand apart, each on its own leg; a single one is the right one.
 void buttons(std::initializer_list<std::pair<int,std::string>> list){
  const unsigned count=unsigned(list.size());unsigned i=0;
  footer=count>2?Layer::footer3:Layer::footer2;
  for(auto& b:list){add(b.first,Widget::button,footer_box(i,count),b.second);++i;}
 }
 static UiRect tab_box(unsigned i,unsigned count,int first){
  const float pitch=(316-first)/float(count);
  const int x=int(std::lround(first+i*pitch));
  return {x,8,int(std::lround(first+(i+1)*pitch))-12-x,22};
 }
 // One tab, as wide as the longest name, between the names of its neighbours.
 static UiRect selector_box(){return {118,8,84,22};}
 template<int N> void add_selector(const char* const (&names)[N],int chosen){
  tabs=N;tab=chosen;
  add(previous_tab,Widget::area,{4,2,106,24},names[(chosen+N-1)%N]).keys=false;
  add(next_tab,Widget::area,{210,2,106,24},names[(chosen+1)%N]).keys=false;
  auto& w=add(tab_id+chosen,Widget::tab,selector_box(),names[chosen]);w.active=true;w.keys=false;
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
// One step of the D-pad or the left stick; a held direction repeats.
struct MenuKeys {
 int last=-1;float wait=0;
 static int direction(bool up,bool right,bool down,bool left,int dx=0,int dy=0){
  if(up)return 0;
  if(right)return 1;
  if(down)return 2;
  if(left)return 3;
  if(std::max(std::abs(dx),std::abs(dy))<70)return -1;
  return std::abs(dx)>std::abs(dy)?(dx>0?1:3):dy>0?0:2;
 }
 int step(int held,float dt){
  if(held!=last){last=held;wait=.36f;return held;}
  if(held<0 || (wait-=dt)>0)return -1;
  wait=.09f;return held;
 }
};
// Focus, drop-downs and the entry/exit motion shared by all menus.
class MenuUi {
 int x_=160,y_=120,wanted_=-1;
 std::vector<std::pair<int,int>> last_;
public:
 enum Phase {idle,leaving,entering};
 int hover=-1;bool on_tabs=false;
 MenuPage page,old;
 int popup=-1,popup_row=0; // Id of the open drop-down.
 Phase phase=idle;float time=1;
 int cue=0; // 1 enter, 2 leave, 3 hover: read and cleared by the caller.
 MenuKeys keys;
 static constexpr float in_seconds=.46f,out_seconds=.25f,row_height=17;
 // Same dialog: refresh in place. Another one: old leaves first.
 void show(MenuPage next){
  if(next.key!=page.key){
   popup=-1;
   if(page.remember){
    auto it=std::find_if(last_.begin(),last_.end(),[&](const std::pair<int,int>& v){return v.first==page.key;});
    if(it==last_.end())last_.push_back({page.key,hover});else it->second=hover;
   }
   if(phase!=leaving && page.key && !(phase==entering && time<.1f)){old=page;phase=leaving;time=0;cue=2;}
   else if(phase!=leaving){phase=entering;time=0;cue=1;}
   if(!next.key && phase==entering)phase=idle;
   page=std::move(next);hover=wanted_=-1;on_tabs=page.tabs_first && page.tabs>1;
   if(!on_tabs && !page.quiet)focus_default();
   if(page.remember)for(auto& v:last_)if(v.first==page.key)focus(v.second);
   return;
  }
  page=std::move(next);
  if(page.tabs<2)on_tabs=false;
  if(wanted_>=0 && page.find(wanted_)){focus(wanted_);wanted_=-1;}
  if(on_tabs || hover<0)return;
  const auto* w=page.find(hover);
  if(w && w->enabled)return;
  hover=hit(x_,y_);
  if(hover<0)focus_default();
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
   if(!w.enabled || !w.keys || w.kind==Widget::tab)continue;
   if(w.active && w.kind!=Widget::check){best=&w;break;}
   if(!best)best=&w;
  }
  if(best)focus(*best);
 }
 void focus(const Widget& w){x_=w.box.x+w.box.w/2;y_=w.box.y+w.box.h/2;hover=w.id;on_tabs=false;}
 void focus(int id){if(auto* w=page.find(id))if(w->enabled)focus(*w);}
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
  x_=px;y_=py;
  if(popup>=0){
   const int id=popup;const bool inside=popup_at(px,py);
   popup=-1;
   return inside?MenuAction{id,popup_row}:MenuAction{};
  }
  const auto& b=page.bar;
  if(b.limit>0 && px>=b.x-9 && px<=b.x+9 && py>=b.top && py<b.bottom){
   if(!held && py<b.top+9)return {MenuPage::scroll_id,std::max(0,page.top-1)};
   if(!held && py>=b.bottom-9)return {MenuPage::scroll_id,std::min(b.limit,page.top+1)};
   const float t=(py-b.top-20)/std::max(1.f,float(b.bottom-b.top-40));
   return {MenuPage::scroll_id,std::max(0,std::min(b.limit,int(std::lround(t*b.limit))))};
  }
  const auto* w=page.find(hit(px,py));
  if(!w || (held && w->kind!=Widget::slider))return {};
  if(w->kind==Widget::tab)on_tabs=true;
  else if(w->keys)focus(*w);
  x_=px;y_=py;
  return press(*w,px);
 }
 MenuAction confirm(){
  if(!ready())return {};
  if(popup>=0){const int id=popup;popup=-1;return {id,popup_row};}
  if(on_tabs)return {MenuPage::tabs_ok,0};
  const auto* w=page.find(hover);
  if(!w){focus_default();cue=3;return {};}
  return w->enabled?press(*w,-1):MenuAction{};
 }
 bool close_popup(){if(popup<0)return false;popup=-1;return true;}
 MenuAction direction(unsigned d){
  if(!ready())return {};
  if(popup>=0){
   const auto* w=page.find(popup);const int n=int(w->names.size());
   if(d==0 || d==2)popup_row=(popup_row+(d==0?n-1:1))%n;
   return {};
  }
  if(on_tabs){
   if(d==1 || d==3){cue=3;return shoulder(d==1);}
   if(d==2){on_tabs=false;focus_default();if(hover<0)on_tabs=true;else cue=3;}
   return {};
  }
  const auto* at=page.find(hover);
  if(!at || !at->enabled){focus_default();cue=3;return {};}
  if(at->kind==Widget::slider && (d==1 || d==3)){
   const int level=std::max(0,std::min(at->steps,at->level+(d==1?1:-1)));
   return level==at->level?MenuAction{}:MenuAction{at->id,level};
  }
  if(at->kind==Widget::row || at->kind==Widget::area || at->kind==Widget::check){
   // The list follows the highlight past its first and last visible entry.
   bool beyond=false;
   if(d==0 || d==2)for(auto& w:page.items)
    if((w.kind==Widget::row || w.kind==Widget::check || w.kind==at->kind) && w.enabled && w.keys && (d==2?w.box.y>at->box.y:w.box.y<at->box.y))beyond=true;
   const int next=d==0?page.above:d==2?page.below:-1;
   if(!beyond && next>=0){wanted_=next;cue=3;return {MenuPage::reveal_id,next};}
   const int top=page.top+(d==2?1:-1);
   if(!beyond && at->kind!=Widget::check && page.above<0 && page.below<0 && page.bar.limit>0 && (d==0 || d==2) && top>=0 && top<=page.bar.limit){cue=3;return {MenuPage::scroll_id,top};}
  }
  // From the buttons back to the chosen entry of the list, not the nearest one.
  if(at->kind==Widget::button && d==0)for(auto& w:page.items)
   if((w.kind==Widget::row || w.kind==Widget::field) && w.active && w.enabled){focus(w);cue=3;return {};}
  const Widget* best=nullptr;float cost=1e9f;
  const float cx=at->box.x+at->box.w/2.f,cy=at->box.y+at->box.h/2.f;
  for(auto& w:page.items){
   if(!w.enabled || !w.keys || &w==at || w.kind==Widget::tab)continue;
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
  // Down to a pair of buttons means the first one: Start, Next or Save.
  if(best && d==2 && best->kind==Widget::button && at->kind!=Widget::button && page.footer==Layer::footer2)
   for(auto& w:page.items)if(w.kind==Widget::button && w.enabled){best=&w;break;}
  if(best){focus(*best);cue=3;}
  else if(d==0 && page.tabs>1){on_tabs=true;hover=-1;cue=3;}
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
  if(w.id==MenuPage::previous_tab || w.id==MenuPage::next_tab)return shoulder(w.id==MenuPage::next_tab);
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
