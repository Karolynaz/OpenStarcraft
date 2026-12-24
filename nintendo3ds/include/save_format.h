#pragma once
#include "campaign_catalogue.h"
#include "skirmish.h"
#include <array>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <string>
#include <functional>
#include <memory>
#include <limits>
#include <ctime>
namespace port3ds {
struct SaveView {float camera_x=0,camera_y=0,cursor_x=200,cursor_y=120;bool auto_camera=false;};
struct SaveInfo {std::uint64_t saved_at=0;unsigned frame=0,scenario=0;bool raw_map=false;MatchSetup setup;SaveView view;};
namespace savegame {
constexpr unsigned header_size=256,record_size=24,max_map=2*1024*1024,max_events=1000000,max_frames=24*60*60*12;
constexpr unsigned legacy_version = 1;
constexpr unsigned format_version = 2;
constexpr unsigned extended_version = 3;
// Rule profiles keep the version used by older command journals. A gameplay
// change that can alter replay needs a new profile and a new version.
constexpr unsigned simulation_version = 1;
constexpr unsigned simulation_field = 31;
constexpr unsigned rules_field = 40;
constexpr unsigned snapshot_size_field = 41;
constexpr unsigned snapshot_version_field = 42;
// 4 and 5 add desktop-only order state; 6 adds the burrowed ambush units that
// the current campaign rules keep on both platforms; 7 adds what recycled unit
// slots hand on to the next unit.
constexpr unsigned snapshot_version = 7;
constexpr unsigned max_snapshot_size = 12 * 1024 * 1024;
constexpr unsigned early_bw_zerg_scenario = 21;
enum class Rules : unsigned { current, early_bw_zerg, authored_hangars, preplaced_hangars, dark_origin_pause, hostile_campaign, hostile_dark_origin, staggered_campaign, staggered_dark_origin, melee_contacts, lively_campaign, lively_dark_origin };
inline unsigned rules_version(Rules rules) {
 // An executable must reject a save when it cannot replay its rule profile.
 if(rules == Rules::lively_dark_origin)return 12;
 if(rules == Rules::lively_campaign)return 11;
 if(rules == Rules::melee_contacts)return 10;
 if(rules == Rules::staggered_dark_origin)return 9;
 if(rules == Rules::staggered_campaign)return 8;
 if(rules == Rules::hostile_dark_origin)return 7;
 if(rules == Rules::hostile_campaign)return 6;
 if(rules == Rules::dark_origin_pause)return 5;
 if(rules == Rules::preplaced_hangars)return 4;
 if(rules == Rules::authored_hangars)return 3;
 return rules == Rules::early_bw_zerg ? 2 : simulation_version;
}
inline bool valid_rules(Rules rules, unsigned scenario) {
 return rules == Rules::melee_contacts || rules == Rules::current || rules == Rules::authored_hangars || rules == Rules::preplaced_hangars ||
        rules == Rules::hostile_campaign || rules == Rules::staggered_campaign || rules == Rules::lively_campaign ||
        ((rules == Rules::dark_origin_pause || rules == Rules::hostile_dark_origin || rules == Rules::staggered_dark_origin || rules == Rules::lively_dark_origin) && scenario == campaign::dark_origin_scenario) ||
        (rules == Rules::early_bw_zerg && scenario == early_bw_zerg_scenario);
}
static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559,
              "Save view requires IEEE-754 binary32");

enum Op:unsigned {select=1,clear,activate,army,workers,store,recall,command,perform,move,cancel,fog,surrender,elapsed,rectangle,similar,deselect_passengers,rectangle_all,similar_all,army_all,workers_all,similar_view,army_view,workers_view,toggle,add_rectangle,cheat,activate_engage,alliance,focus_type,signal,desktop_orders,
#ifdef OPENBW_MAC_LOBBY
member,desktop_edit,desktop_control,last=desktop_control
#else
last=desktop_orders
#endif
};
inline uint32_t get(const unsigned char* p){return uint32_t(p[0])|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24;}
inline void put(unsigned char* p,uint32_t v){for(unsigned i=0;i<4;++i)p[i]=v>>(8*i);}
inline uint32_t hash(uint32_t h,const void* data,size_t n){auto* p=static_cast<const unsigned char*>(data);while(n--){h^=*p++;h*=16777619u;}return h;}
struct Header {
 std::array<unsigned char,header_size> bytes{};
 unsigned field(unsigned i)const{return get(bytes.data()+8+i*4);}void field(unsigned i,unsigned v){put(bytes.data()+8+i*4,v);}
 size_t journal_bytes() const {return field(3)+size_t(field(2))*record_size;}
 bool supported_format() const {
  return std::memcmp(bytes.data(), "OB3SAVE1", 8) == 0 &&
         (field(0) == legacy_version || field(0) == format_version || (lobby_slots==8 && field(0)==extended_version));
 }
 void set_current_version() {
  if(field(0)!=extended_version)field(0, format_version);
  field(simulation_field, simulation_version);
  std::fill(bytes.begin() + 136, bytes.begin() + 168, 0);
 }
 void view(const SaveView& v){float a[]={v.camera_x,v.camera_y,v.cursor_x,v.cursor_y};for(unsigned i=0;i<4;++i){uint32_t b;std::memcpy(&b,&a[i],4);field(9+i,b);}field(13,v.auto_camera);}
 SaveInfo info()const{SaveInfo i;i.saved_at=uint64_t(field(29))|(uint64_t(field(30))<<32);i.frame=field(1);i.scenario=field(6);i.raw_map=field(4);i.setup.enabled=field(14);i.setup.difficulty=AiDifficulty(field(15));i.setup.game_type=field(16);i.setup.observer=field(17);for(unsigned p=0;p<3;++p){i.setup.races[p]=int32_t(field(18+p));i.setup.teams[p]=field(21+p);i.setup.side_difficulty[p]=int32_t(field(24+p));}
  // Extended games use the unused header tail, leaving the original offsets intact.
  if(field(0)==extended_version)for(unsigned p=3;p<lobby_slots;++p){
   i.setup.races[p]=int32_t(field(43+p-3));
   i.setup.teams[p]=field(48+p-3);
   i.setup.side_difficulty[p]=int32_t(field(53+p-3));
  }
  if(field(rules_field)==unsigned(Rules::melee_contacts)){
   i.setup.minerals=field(59);i.setup.start_slot=field(60);i.setup.pace=field(61);
  }
  if(field(58))for(unsigned p=0;p<lobby_slots;++p)i.setup.colors[p]=(field(58)>>(3*p))&7;
  float* a[]={&i.view.camera_x,&i.view.camera_y,&i.view.cursor_x,&i.view.cursor_y};for(unsigned p=0;p<4;++p){auto b=field(9+p);std::memcpy(a[p],&b,4);}i.view.auto_camera=field(13);return i;}
 void setup(const SaveInfo& i){field(6,i.scenario);field(14,i.setup.enabled);field(15,unsigned(i.setup.difficulty));field(16,i.setup.game_type);field(17,i.setup.observer);for(unsigned p=0;p<3;++p){field(18+p,i.setup.races[p]);field(21+p,i.setup.teams[p]);field(24+p,i.setup.side_difficulty[p]);}
  if(i.setup.enabled){
   unsigned palette=0;
   for(unsigned p=0;p<lobby_slots;++p)palette|=(i.setup.colors[p]&7)<<(3*p);
   field(58,palette);
   field(59,i.setup.minerals);field(60,i.setup.start_slot);field(61,i.setup.pace);
  }
  if(i.setup.extended()){
   field(0,extended_version);
   for(unsigned p=3;p<lobby_slots;++p){
    field(43+p-3,i.setup.races[p]);field(48+p-3,i.setup.teams[p]);field(53+p-3,i.setup.side_difficulty[p]);
   }
  }
 }
};
inline Rules rules(const Header& h) {
 if(h.field(0)==legacy_version){
  constexpr char known_build[]="src-57d2ac684dbb34be";
  if(h.field(6)==early_bw_zerg_scenario && !std::memcmp(h.bytes.data()+136,known_build,sizeof known_build))
   return Rules::early_bw_zerg;
  return Rules::current;
 }
 return Rules(h.field(rules_field));
}
inline void set_rules(Header& h,Rules rules) {
 h.field(rules_field,unsigned(rules));
 h.field(simulation_field,rules_version(rules));
}
struct Record {unsigned frame=0,op=0;int a=0,b=0,c=0,d=0;};
inline void encode(const Record& r,unsigned char* b){put(b,r.frame);put(b+4,r.op);put(b+8,r.a);put(b+12,r.b);put(b+16,r.c);put(b+20,r.d);}
inline Record decode(const unsigned char* b){return {get(b),get(b+4),int32_t(get(b+8)),int32_t(get(b+12)),int32_t(get(b+16)),int32_t(get(b+20))};}
inline bool copy(FILE* from,FILE* to,size_t bytes,uint32_t* digest=nullptr){unsigned char buffer[4096];while(bytes){auto n=std::min(bytes,sizeof buffer);if(std::fread(buffer,1,n,from)!=n)return false;if(digest)*digest=hash(*digest,buffer,n);if(to && std::fwrite(buffer,1,n,to)!=n)return false;bytes-=n;}return true;}
struct Reader {
 std::unique_ptr<FILE,decltype(&std::fclose)> file{nullptr,&std::fclose};
 unsigned remaining=0,end_frame=0,digest=0;
 bool legacy=false;
 Record next;
 bool pending=false;

 bool advance(){
  pending=false;
  if(!remaining)return true;
  unsigned char bytes[record_size];
  if(std::fread(bytes,1,sizeof bytes,file.get())!=sizeof bytes)return false;
  next=decode(bytes);
  --remaining;
  pending=true;
  return true;
 }
};
class Writer {
 FILE* file_=nullptr;public:unsigned events=0,depth=0;Header header;std::string path;bool failed=false;
 ~Writer(){close();}void close(){if(file_)std::fclose(file_);file_=nullptr;events=depth=0;failed=false;}
 bool active()const{return file_ && !failed;}bool flush(){if(!active())return false;if(std::fflush(file_)){failed=true;return false;}return true;}
 // An empty desktop session name requests a private journal, automatically
 // discarded on close. A save or replay explicitly exports its contents.
 FILE* create_session(const char* name){
#ifdef OPENBW_MAC_LOBBY
  if(!*name)return std::tmpfile();
#endif
  return std::fopen(name,"wb+");
 }
#ifdef OPENBW_MAC_LOBBY
 // Count the whole match, including commands restored from a saved game.
 unsigned player_actions(){
  if(!flush() || std::fseek(file_,header_size+header.field(3),SEEK_SET))return 0;
  unsigned actions=0;
  unsigned char bytes[record_size];
  for(unsigned i=0;i<events && std::fread(bytes,1,record_size,file_)==record_size;++i){
   const auto op=decode(bytes).op;
   if(op!=cheat && op!=elapsed && op!=fog && op!=surrender)++actions;
  }
  if(std::fseek(file_,0,SEEK_END))failed=true;
  return actions;
 }
#endif
 bool export_records(FILE* out,size_t length,uint32_t* checksum){
  if(!flush() || std::fseek(file_,header_size,SEEK_SET))return false;
  bool ok=copy(file_,out,length,checksum);
  if(std::fseek(file_,0,SEEK_END))failed=true;
  return ok && !failed;
 }
 bool open(const char* name,const Header& h,FILE* map){close();header=h;path=name;file_=create_session(name);if(!file_)return false;failed=std::fwrite(h.bytes.data(),1,header_size,file_)!=header_size || !copy(map,file_,h.field(3));if(failed){close();return false;}return true;}
 bool clone(const char* save,const char* session,const Header& h){close();FILE* in=std::fopen(save,"rb");if(!in)return false;file_=create_session(session);bool ok=file_ && copy(in,file_,header_size+h.journal_bytes());std::fclose(in);if(!ok){close();return false;}header=h;events=h.field(2);path=session;return true;}
 void append(const Record& r){if(!active())return;if(events>=max_events || r.frame>max_frames){failed=true;return;}unsigned char b[record_size];encode(r,b);if(std::fwrite(b,1,sizeof b,file_)!=sizeof b)failed=true;else ++events;}
 struct Guard {Writer& w;Guard(Writer& writer,Record r):w(writer){if(w.depth++==0)w.append(r);}~Guard(){--w.depth;}};
};
}
}
