#pragma once
#include <array>
#include <string>
#include <vector>
namespace port3ds {
// Final statistics of one player, for the four result tabs.
struct ScoreRow {
 unsigned player=0,race=1,color=0,apm=0;
 std::string name,force;
 std::array<std::array<unsigned,4>,4> tabs{}; // Overview, units, structures, resources.
};
struct ScorePoint {unsigned frame=0;std::array<std::array<unsigned,4>,8> values{};};
struct ScoreTable {
 std::vector<ScoreRow> rows;
 std::vector<ScorePoint> history;
 unsigned interval=120;
 void clear(){rows.clear();history.clear();interval=120;}
 bool due(unsigned frame)const{return history.empty() || frame>=history.back().frame+interval;}
 // Long games keep an even series: thin it and sample half as often.
 void add(const ScorePoint& p){
  if(!history.empty() && p.frame<=history.back().frame)return;
  history.push_back(p);
  if(history.size()<400)return;
  std::size_t n=0;
  for(std::size_t i=0;i<history.size();i+=2)history[n++]=history[i];
  history.resize(n);interval*=2;
 }
 static const char* tab(int i){static const char* n[]={"Overview","Units","Structures","Resources"};return n[i];}
 static const char* header(int tab,int column){
  static const char* n[][4]={{"Units","Structures","Resources","Total"},{"Produced","Kills","Remaining","Score"},
   {"Built","Razed","Remaining","Score"},{"Minerals","Gas","Unspent","Score"}};
  return n[tab][column];
 }
 static const char* chart(int tab){static const char* n[]={"Total score","Active units","Standing structures","Resources collected"};return n[tab];}
 static unsigned color(unsigned i){
  static const unsigned c[]={0xed3627,0x2866fa,0x21bba7,0xab52cd,0xff871c,0xac7153,0xdedede,0xe9cf26,0x319738,0xefb8b8,0x88a2df,0x84e674};
  return c[i%12];
 }
};
}
