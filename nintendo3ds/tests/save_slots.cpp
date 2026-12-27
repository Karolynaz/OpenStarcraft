#include "engine.h"
#include "save_slots.h"
#include <cassert>
#include <unistd.h>
#include <utime.h>
#include <fstream>
using namespace port3ds;
int main(int argc,char**argv){assert(argc==3);const std::string dir="/tmp/sc3ds-five-slots-"+std::to_string(getpid())+"/";assert(!mkdir(dir.c_str(),0700));assert(!mkdir((dir+"saves").c_str(),0700));SaveInfo trump;trump.scenario=34;assert(SaveSlots::mission(trump)=="Terran mission 7");SaveInfo amerigo;amerigo.scenario=35;assert(SaveSlots::mission(amerigo)=="Zerg mission 5");SaveInfo templar;templar.scenario=36;assert(SaveSlots::mission(templar)=="Zerg mission 6");SaveInfo culling;culling.scenario=37;assert(SaveSlots::mission(culling)=="Zerg mission 7");SaveInfo eye;eye.scenario=38;assert(SaveSlots::mission(eye)=="Zerg mission 8");SaveInfo fire;fire.scenario=39;assert(SaveSlots::mission(fire)=="BW Zerg mission 2");SaveSlots slots;auto scan=[&](){slots.scan(dir+"saves/",Engine::inspect_save);};scan();assert(slots.slots.empty());const auto file=[&](unsigned i){return dir+"saves/slot"+std::to_string(i+1)+".ob3";};const auto named=[&](unsigned i)->const SaveSlots::Slot&{for(auto& s:slots.slots)if(s.name=="Slot "+std::to_string(i+1))return s;assert(false);return slots.slots[0];};
 SaveInfo late;
 late.scenario=unsigned(Scenario::protoss_campaign_7);
 assert(SaveSlots::mission(late)=="Protoss mission 7");
 late.scenario=unsigned(Scenario::protoss_campaign_8);
 assert(SaveSlots::mission(late)=="Protoss mission 8");
 late.scenario=unsigned(Scenario::terran_campaign_10);
 assert(SaveSlots::mission(late)=="Terran mission 10");
 Engine engine;assert(engine.load(argv[1],argv[2],Scenario(17)));assert(engine.start_recording((dir+"saves/session").c_str()));SaveView view;std::array<uint32_t,5> hashes;std::array<unsigned,5> frames;
 std::tm time{};time.tm_year=126;time.tm_mon=9;time.tm_mday=28;time.tm_hour=22;time.tm_min=24;time.tm_isdst=-1;const auto stamp=std::mktime(&time);utimbuf times{stamp,stamp};
 for(unsigned i=0;i<5;++i){for(unsigned n=0;n<24*(i+1);++n){assert(engine.tick());SoundEvent out[256];engine.drain_sounds(out,256);}frames[i]=engine.frame();hashes[i]=engine.state_digest();view.camera_x=i*50;assert(engine.save_game(file(i).c_str(),view,stamp));assert(!utime(file(i).c_str(),&times));}
 scan();assert(slots.slots.size()==5);for(unsigned i=0;i<5;++i){const auto& s=named(i);assert(s.available && s.info.frame==frames[i] && s.info.saved_at==std::uint64_t(stamp));assert(SaveSlots::mission(s.info)=="Zerg mission 1" && SaveSlots::when(s)=="2026-10-28 22:24");
  Engine restored;SaveView loaded;assert(restored.load_save(argv[1],s.path.c_str(),(dir+"replay"+std::to_string(i)).c_str(),(dir+"map"+std::to_string(i)).c_str(),loaded));assert(restored.state_digest()==hashes[i] && loaded.camera_x==i*50);
 }
 // Overwrite one slot; damage only its primary and prove recovery from its own backup.
 assert(engine.save_game(file(2).c_str(),view));{std::fstream f(file(2),std::ios::in|std::ios::out|std::ios::binary);f.seekp(-1,std::ios::end);f.put('\xff');}scan();assert(named(2).available && named(2).path.find(".bak")!=std::string::npos && named(2).info.frame==frames[2]);
 // A different-simulation save remains described instead of pretending the slot is empty.
 {const auto path=file(3);std::fstream f(path,std::ios::in|std::ios::out|std::ios::binary);savegame::Header h;f.read((char*)h.bytes.data(),h.bytes.size());h.field(savegame::simulation_field,savegame::simulation_version+1);h.field(28,0);h.field(28,savegame::hash(2166136261u,h.bytes.data(),h.bytes.size()));f.seekp(0);f.write((char*)h.bytes.data(),h.bytes.size());}scan();assert(!named(3).available && !named(3).error.empty() && SaveSlots::mission(named(3).info)=="Zerg mission 1");
 assert(SaveSlots::file_name("A/b: c?.x ")=="A-b- c--x" && SaveSlots::file_name("session")!="session" && SaveSlots::file_name("   ").empty());
 // A named save sorts before older ones.
 assert(engine.save_game((dir+"saves/Zoja.ob3").c_str(),view,stamp+90000));scan();assert(slots.slots.size()==6 && slots.slots[0].name=="Zoja");
 puts("5 real campaign save slots: independent states, timestamp labels, exact replay, per-slot backup and different-simulation metadata PASS");
}
