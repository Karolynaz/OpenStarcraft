#pragma once
#include "menu_page.h"
#include "save_slots.h"
namespace port3ds {
// Load, save and replay lists. The title menu and the pause menu share them.
struct SaveMenu {
 enum Id {rows=600,open=620,cancel,left};
 static constexpr int visible=5;
 enum class Mode {load,save,replays} mode=Mode::load;
 SaveSlots list;
 int selected=0,top=0;
 bool empty()const{return list.slots.empty();}
 const SaveSlots::Slot* slot()const{return selected<int(list.slots.size())?&list.slots[selected]:nullptr;}
 template<class Inspect> void begin(Mode m,const std::string& folder,Inspect inspect){
  mode=m;selected=top=0;list.scan(folder,inspect);
  if(m!=Mode::save)return;
  // Every place can be chosen; the highlight starts on the latest save.
  list.arrange(folder);
  for(int i=1;i<int(list.slots.size());++i)if(list.slots[i].stamp>list.slots[selected].stamp)selected=i;
  top=std::max(0,selected-visible+1);
 }
 MenuPage page(int key,bool in_game)const{
  MenuPage p;p.key=key;p.panel=Layer::board;p.title_y=25;(void)in_game;
  p.title=mode==Mode::save?"Save Game":mode==Mode::replays?"Replays":"Saved Games";
  if(empty())p.line(mode==Mode::replays?"No replays yet":"No saved games",160,98,ink::light,0);
  for(int i=0;i<visible && top+i<int(list.slots.size());++i){
   const auto& s=list.slots[top+i];
   // Replay files start with their own date, which the right column shows.
   const auto& n=s.name;
   const bool dated=n.size()>20 && n[4]=='-' && n[7]=='-' && n[10]==' ' && n[13]=='-' && n[16]=='-' && n[19]==' ';
   auto& w=p.add(rows+i,Widget::row,{24,49+i*25,262,24},dated?n.substr(20):n,s.empty?"Empty":SaveSlots::when(s,"%m-%d %H:%M"));
   w.names.clear();w.active=top+i==selected;w.level=2;w.dim=s.empty || (!s.available && mode!=Mode::save);
  }
  p.top=top;p.bar={296,56,166,visible,std::max(0,int(list.slots.size())-visible)};
  // A opens the highlighted entry, so only saving has a button for it.
  if(mode==Mode::save)p.buttons({{open,"Save"},{cancel,"Cancel (B)"}});
  else if(mode==Mode::load)p.buttons({{left,"Watch Replays"},{cancel,"Cancel (B)"}});
  else p.buttons({{cancel,"Cancel (B)"}});
  return p;
 }
 void follow(int id){if(id>=rows && id<rows+visible && top+id-rows<int(list.slots.size()))selected=top+id-rows;}
 // Returns the id of a button that the caller must handle, or -1.
 int act(MenuAction a){
  if(a.id==MenuPage::scroll_id){
   const int step=a.value-top;top=std::max(0,std::min(std::max(0,int(list.slots.size())-visible),a.value));
   if(selected<top)selected=top;else if(selected>=top+visible)selected=top+visible-1;
   else if(step)selected=std::max(top,std::min(top+visible-1,selected+step));
   return -1;
  }
  if(a.id>=rows && a.id<rows+visible){
   const int index=top+a.id-rows;
   if(index<int(list.slots.size())){if(index==selected && a.value==0)return open;selected=index;}
   return -1;
  }
  return a.id;
 }
};
}
