#pragma once
#include <array>
#include <string>
namespace port3ds {
#ifdef OPENBW_MAC_LOBBY
constexpr unsigned lobby_slots=8;
#else
constexpr unsigned lobby_slots=3;
#endif
constexpr unsigned ai_unit_budget=56;
enum class AiDifficulty : unsigned { easy, medium };
// Console-friendly, deterministic pacing. Native costs and sight rules apply.
struct AiProfile {
 unsigned workers,army,budget,think_frames,first_attack,wave_delay,wave_size;
};
inline AiProfile ai_profile(AiDifficulty d){return d==AiDifficulty::easy?AiProfile{8,14,42,24,24*60*6,24*60,8}:AiProfile{14,24,56,12,24*60*3,24*35,16};}
struct MatchSetup {
 bool enabled=false;
 AiDifficulty difficulty=AiDifficulty::easy;
 bool observer=false;
 unsigned minerals=50,start_slot=0,pace=0; // 0 standard, 1 pressure, 2 buildup
 std::array<unsigned,lobby_slots> teams=[] {
  std::array<unsigned,lobby_slots> t{};
  for(unsigned i=0;i<lobby_slots;++i)t[i]=i;
  return t;
 }();
 std::array<unsigned,lobby_slots> colors=teams;
 // -1 follows the ordinary lobby difficulty; observer fixtures can mix levels.
 std::array<int,lobby_slots> side_difficulty=defaults();
 unsigned game_type=0; // 0 melee, 1 free-for-all, 2 use map settings.
 // Native race IDs: Zerg=0, Terran=1, Protoss=2; -1 closes a slot.
 std::array<int,lobby_slots> races=defaults(true);
 static std::array<int,lobby_slots> defaults(bool play=false){
  std::array<int,lobby_slots> a{};a.fill(-1);
  if(play)a[0]=a[1]=1;
  return a;
 }
 // Closes every other slot, whatever the size of the lobby.
 void sides(int first,int second,int third=-1){races.fill(-1);races[0]=first;races[1]=second;races[2]=third;}
 bool extended() const {
  for(unsigned p=0;p<lobby_slots;++p)if(races[p]>=0 && (p>=3 || teams[p]>=3))return true;
  return false;
 }
};

struct AiObserverTest {
 const char* label;
 unsigned scenario;
 int race;
 bool mixed=false;

 std::string map_path(const std::string& maps) const {
  return maps+(mixed?"/AI/three-islands.scm":"/AI/islands.scm");
 }

 MatchSetup match() const {
  MatchSetup m;
  m.enabled=m.observer=true;
  m.difficulty=AiDifficulty::medium;
  m.races[0]=m.races[1]=race;
  if(mixed){
   m.races[0]=1;m.races[1]=2;m.races[2]=0;
   m.teams[2]=1;
   m.side_difficulty[0]=1;m.side_difficulty[1]=m.side_difficulty[2]=0;
  }
  return m;
 }
};
constexpr std::array<AiObserverTest,4> ai_observer_tests{{
 {"Terran island AI vs AI",5,1},
 {"Protoss island AI vs AI",12,2},
 {"Zerg island AI vs AI",14,0},
 {"Medium vs 2 Easy (all races)",5,1,true},
}};
}
