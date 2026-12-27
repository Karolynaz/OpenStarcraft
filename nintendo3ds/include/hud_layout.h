#pragma once
namespace port3ds {
// Figma 128:869 / 128:991, in native bottom-screen pixels. Shared by
// rendering and touch routing. Every box fits the opening shared by all three
// race skins: rows 18-219 on the left, rows 128-219 for the minimap.
struct HudLayout {
 struct Rect {int x,y,w,h;bool hit(int px,int py)const{return px>=x && py>=y && px<x+w && py<y+h;}};
 static constexpr unsigned selection_slots=12;
 static unsigned selection_cards(unsigned total){return total>selection_slots?selection_slots-1:total;}
 static Rect selection(unsigned i){return {19+int(i%2)*41,20+int(i/2)*33,36,33};}
 // Pages of a large squad share the last cell, which shows the rest.
 static unsigned page_first(unsigned page,unsigned total){
  const unsigned cards=selection_cards(total);return total<=cards?0:page%((total+cards-1)/cards)*cards;
 }
 static Rect cargo(unsigned i){return {19+int(i%4)*20,184+int(i/4)*18,19,17};}
 static Rect upgrade(unsigned i){return {25+int(i%2)*41,146+int(i/2)*37,36,34};}
 static Rect portrait(){return {122,130,60,56};}
 static Rect clock(){return {120,190,64,20};}
 static Rect minimap(){return {208,128,92,92};}
 static const char* skin(unsigned race){return race==0?"hud-zerg.bin":race==2?"hud-protoss.bin":"hud-terran.bin";}
};
}
