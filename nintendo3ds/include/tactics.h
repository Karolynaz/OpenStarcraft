#pragma once
#include "engine.h"
#include "settings.h"
#include "score_table.h"
#include <functional>
#include <memory>
#include <string>
#include <vector>
namespace port3ds {
// Squad and production helpers of the Mac client (gameplay.h, gameplay_hud.h,
// tooltips.h) without its renderer. Orders still go through the journal.
class Tactics {
public:
 struct Tip {
  std::vector<std::string> lines;int cost[3]{};bool half_supply=false,short_of[3]{};bool automatic=false;
  bool empty()const{return lines.empty();}
 };
 // World coordinates; the renderer applies camera and zoom.
 struct Mark {
  enum Kind : unsigned char {ring,disc,bar,label,line,field,area,frame} kind;
  int x,y,w,h;unsigned color;std::string text;
 };
 // quiet: heard and marked on the minimap, never written on the battlefield.
 struct Notice {std::string title;int x,y;std::uint64_t until;bool quiet=false;};
 struct Cue {bool automatic=false;int cooldown=0,peak=0;}; // Milliseconds.
 struct Counts {unsigned idle_workers=0,idle_army=0,idle_production=0,busy_production=0,producers=0;int workers=0,army=0;};
 explicit Tactics(Engine&);
 ~Tactics();
 // After every load. Replays keep their own rules.
 void attach(bool watching);
 void apply(const Gameplay&);
 const Gameplay& gameplay()const;
 // Messages for the player ("Idle workers: 3"), cleared when read.
 bool message(std::string&);
 bool advise(unsigned code);

 // ---- Selection
 void reset_focus();
 int active_type()const;
 unsigned focused()const;
 bool cycle_type(bool reverse=false);
 void toggle_member(unsigned id);      // Focus one unit, or the whole squad again.
 bool pick_building(int x,int y,bool similar,bool add);
 // An SCV is already working on the unfinished building at this point.
 bool builder_at_work(int x,int y)const;
 bool pick_area(int x,int y,int w,int h,bool add);
 bool whole_army(bool idle=false);
 bool next_idle_worker(int& x,int& y);
 bool all_idle_workers();
 bool idle_production(int& x,int& y);
 bool next_base(int& x,int& y);
 bool next_event(int& x,int& y);
 void limit_buildings();
 bool mixed_types()const;
 // Runs a query as if only the focused unit or type were selected.
 void with(const std::function<void()>&);
 unsigned queue_length(unsigned id)const;
 unsigned worker_type()const;          // Workers in a mixed squad, or 0.

 // ---- Orders
 bool shared_production()const;        // Several buildings act as one.
 unsigned production(MenuOption* out,unsigned capacity);
 bool perform(unsigned code,int x,int y,bool queue,bool march=false);
 bool worker_rally(int x,int y,bool queue);
 bool has_worker_rally()const;
 bool context(int x,int y,bool queue); // Move, attack, gather or rally.
 bool keeps_placing(unsigned code)const;
 bool can_automate(unsigned code)const;
 bool toggle_automatic(unsigned code);
 Cue cue(unsigned code)const;
 bool drop_passenger(unsigned slot);
 struct Passenger {unsigned icon;bool leaving;};
 unsigned passengers(Passenger* out,unsigned capacity)const;
 Tip describe(const MenuOption&)const;
 // The building at its site, the order marker, and fields of Pylon power.
 bool ghost(unsigned type,const PlacementView&,SpriteView& out)const;
 bool marker(int x,int y,std::uint64_t age_us,SpriteView& out)const;
 void power(unsigned placing,std::vector<Mark>& out)const;
 // Ground under the building, free geysers and room for an add-on. Returns
 // why it cannot stand there, or nullptr.
 const char* site(unsigned type,const PlacementView&,std::vector<Mark>& out)const;
 std::string member_line(const UnitView&)const;

 // ---- Every tick and frame
 void tick(std::uint64_t now);
 const std::vector<Notice>& notices()const;
 const Counts& counts()const;
 const std::vector<Mark>& marks()const;   // Worker counts, progress bars, ranges.
 void aim(unsigned code,int x,int y,std::vector<Mark>& out)const;
 void waypoints(std::vector<Mark>& out)const; // Queued orders and rally routes.
 bool allied(unsigned player)const;
 int map_width()const;int map_height()const;

 // ---- Results
 void sample(ScoreTable&,bool final=false)const;
 void score(ScoreTable&,const Snapshot&,const std::string& player,unsigned mission,unsigned actions)const;
private:
 struct Impl;std::unique_ptr<Impl> impl_;
};
}
