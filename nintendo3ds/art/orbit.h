#pragma once
#include "campaign_catalogue.h"
#include "save_slots.h"
#include <algorithm>
#include <cmath>

// Single tiled RGBA5551 atlas. Embed it with the executable so existing SD
// installations and desktop data folders need no asset migration.
#if defined(__APPLE__) && defined(OPENBW_ENABLE_UI)
asm(".const\n.balign 8\n_orbit_pixels:\n.incbin \"../nintendo3ds/art/orbit.rgba5551\"\n.text");
#elif defined(__3DS__)
asm(".section .rodata\n.balign 8\n.global orbit_pixels\norbit_pixels:\n.incbin \"art/orbit.rgba5551\"\n.text");
#endif
extern "C" const unsigned short orbit_pixels[];
namespace orbit {
struct Region { int x,y,w,h; };
constexpr Region frame{0,0,512,256}, button{0,256,128,32};
inline Region planet(unsigned i) {
 return {int(i%10)*51,288+int(i/10)*32,51,32};
}
struct Carousel {
 int first=0;
 float position=0;
 void select(int index,int count) {
  first=std::max(0,std::min(index,count-1));
 }
 void advance(float dt) {
  position+=(first-position)*std::min(1.f,dt*15);
  if(std::abs(position-first)<.01f)position=float(first);
 }
};
inline std::string save_details(unsigned slot,const port3ds::SaveInfo& info,std::time_t fallback=0) {
 const auto stamp=info.saved_at && info.saved_at<4102444800ULL?std::time_t(info.saved_at):fallback;
 char date[32]{},duration[40]{};
 if(stamp>0){
  if(const auto* local=std::localtime(&stamp))std::strftime(date,sizeof date,"  %Y-%m-%d %H:%M",local);
 }
 const unsigned seconds=uint64_t(info.frame)*42/1000;
 std::snprintf(duration,sizeof duration,"  Played %u:%02u:%02u",seconds/3600,seconds/60%60,seconds%60);
 return "Slot "+std::to_string(slot+1)+date+duration;
}
inline unsigned save_figure(const port3ds::SaveInfo& info) {
 using namespace port3ds::campaign;
 const unsigned i=index(info.scenario);
 const int race=i<count?int(play_race(missions[i])):info.setup.races[0];
 if(i<count && missions[i].brood)return race==2?3:race==1?4:5;
 return race==0?1:race==2?2:0;
}
inline std::string number(unsigned i) {
 using namespace port3ds;
 SaveInfo info{};
 info.scenario=campaign::missions[i].scenario;
 if(info.scenario==campaign::tutorial_scenario)return "Tutorial";
 if(campaign::bonus(campaign::missions[i]))return "Bonus";
 const auto name=SaveSlots::mission(info);
 return "Mission "+name.substr(name.find_last_of(' ')+1);
}
inline const char* synopsis(unsigned i) {
 // Catalogue order includes separate deployments of branching chapters.
 static const char* const lines[]={
 "Mar Sara is under quarantine. Find Raynor and organize a defense for the settlers.",
 "The colonies lie in ruins. Raise a brood to protect the Swarm's newest creation.",
 "The Zerg have reached Aiur. Join Fenix and break the siege at Antioch.",
 "Aiur is falling. Guide the survivors through the warp gate to Shakuras.",
 "The UED fleet arrives at Braxis. Establish a foothold on the ice.",
 "The Overmind is dead. Kerrigan must regain control of the scattered broods.",
 "A distress signal draws Raynor to a remote station cut off by the Zerg.",
 "Carry the chrysalis through the Protoss blockade before the fleet closes in.",
 "Fenix needs a diversion. Draw the Swarm away from its hive clusters.",
 "The colony is surrounded. Hold the line until the evacuation ships arrive.",
 "The chrysalis stirs on Char as a Terran fleet approaches from orbit.",
 "With Antioch in ruins, the Conclave orders a counterattack on the high ground.",
 "Enter a Confederate research facility and recover the files hidden inside.",
 "The Conclave has branded Tassadar a traitor. Track him down on Char.",
 "Kerrigan seeks the secrets of her past aboard a Terran science vessel.",
 "Antiga Prime is ready to revolt. Help the resistance seize the colony.",
 "Zerg have followed the refugees. Secure the ancient temple on Shakuras.",
 "A Confederate flagship has crashed. Reach its crew before the Swarm does.",
 "Mengsk has a plan to break the blockade. Deliver a psi emitter behind enemy lines.",
 "The rebels reach Tarsonis. Clear a path through its orbital defenses.",
 "The Protoss threaten Mengsk's plan. Kerrigan receives orders to intercept them.",
 "The Amerigo holds records of the ghost program. Breach its defenses.",
 "An unseen enemy strikes on Char. Hunt down the dark templar.",
 "A brood has run wild. Destroy it before the chaos spreads.",
 "The dark templar are retreating. Cut off their escape from Char.",
 "The psi disrupter threatens Kerrigan's control. Silence it with help from old enemies.",
 "Kerrigan needs resources for the coming war. Raid the mining colonies.",
 "The uneasy alliance advances on Augustgrad to drive the UED from Korhal.",
 "The alliance assaults Korhal from a new landing zone.",
 "Break through the occupation forces guarding the capital.",
 "Seize the approaches to Augustgrad before reinforcements arrive.",
 "The UED still holds Korhal. Lead the allied broods into the capital.",
 "A final push could return Korhal to Mengsk.",
 "With Korhal secured, Kerrigan turns on her unsuspecting allies.",
 "The UED has found Kerrigan's base. Rally the scattered hives.",
 "A missing matriarch gives Kerrigan leverage over the dark templar.",
 "The young Overmind is vulnerable. Escort the dark templar to its lair.",
 "The Protoss are racing to escape. Stop them before the warp gate closes.",
 "Zeratul follows a mysterious signal to a hidden installation.",
 "Three fleets converge on Char. Kerrigan faces her enemies in orbit.",
 "The Dominion fleet is docked at Dylar. Capture its ships for the UED.",
 "An old enemy returns with news of a weapon that could save Shakuras.",
 "A signal rises from ruined Tarsonis. Recover the lost psi disrupter.",
 "The first crystal lies on frozen Braxis. Reach it before the UED intervenes.",
 "Korhal lies ahead. Choose which of the capital's defenses to disable.",
 "The capital is exposed, but its nuclear silos remain operational.",
 "The emperor's fleet still commands the skies above Augustgrad.",
 "Mengsk has escaped to Aiur. Pursue him through the ruins.",
 "The way to Aiur is open. Secure a landing site for the Swarm.",
 "Tassadar has defied the Conclave. Reach the stranded warriors on Char.",
 "Zeratul is trapped underground. Lead a rescue party into the installation.",
 "Tassadar returns to a divided Aiur. His allies must stand against the Conclave.",
 "The Conclave holds Tassadar. Free him before the Swarm overwhelms Aiur.",
 "Zeratul can strike at the cerebrates. Clear a path through the hives.",
 "The last defenders of Aiur unite for a final assault on the Overmind.",
 "Mengsk has taken power. Break through his defenses and escape Tarsonis.",
 "The Swarm prepares a new home for the Overmind on Aiur.",
 "A new magistrate arrives on Mar Sara. Learn to run a colony before the first alarm.",
 "A UED installation has gone silent. Find out what happened inside.",
 "The UED closes in on the young Overmind. Bring it under control.",
 "A blockade surrounds Braxis. Disable its orbital platforms.",
 "The second crystal waits on Char, deep inside the hive clusters.",
 "A rebellion threatens Shakuras. Stop the insurgents without harming the matriarch.",
 "Both crystals are in place. Defend the temple while it charges."
 };
 static_assert(sizeof(lines)/sizeof(*lines)==port3ds::campaign::count,"Update mission stories");
 return lines[i];
}
}
