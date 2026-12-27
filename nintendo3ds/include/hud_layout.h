#pragma once
namespace port3ds {
// Bottom screen in native pixels, shared by rendering and touch routing: the
// minimap and the command card above, the selection and the portrait below.
// Every box fits the openings shared by the three frames of art/hud:
// 9-104 x 14-141, 116-308 x 22-134, 10-227 x 153-233 and 243-309 x 153-233.
struct HudLayout {
 struct Rect {int x,y,w,h;bool hit(int px,int py)const{return px>=x && py>=y && px<x+w && py<y+h;}};
 static constexpr unsigned selection_slots=12;
 static unsigned selection_cards(unsigned total){return total>selection_slots?selection_slots-1:total;}
 static Rect selection(unsigned i){return {11+int(i%6)*36,157+int(i/6)*37,36,33};}
 // Pages of a large squad share the last cell, which shows the rest.
 static unsigned page_first(unsigned page,unsigned total){
  const unsigned cards=selection_cards(total);return total<=cards?0:page%((total+cards-1)/cards)*cards;
 }
 static Rect cargo(unsigned i){return {80+int(i%4)*36,181+int(i/4)*26,34,25};}
 static Rect upgrade(unsigned i){return {79+int(i)*37,196,36,34};}
 static Rect portrait(){return {246,175,60,56};}
 static Rect clock(){return {244,154,64,20};}
 static Rect minimap(){return {11,47,92,92};}
 // Touch only: what the minimap shows, and the alliances.
 static Rect terrain(){return {11,20,44,24};}
 static Rect alliance(){return {59,20,44,24};}
 static const char* skin(unsigned race){return race==0?"hud-zerg.bin":race==2?"hud-protoss.bin":"hud-terran.bin";}
};
}
