#pragma once
#include "save_format.h"
#include "campaign_catalogue.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <ctime>
#include <cstdlib>
#include <dirent.h>
#include <sys/stat.h>
namespace port3ds {
// Named files under saves/ or replays/. Earlier versions wrote slot1..slot5.
struct SaveSlots {
 struct Slot {bool available=false;SaveInfo info;std::string path,name,error;std::time_t stamp=0;};
 static constexpr unsigned limit=200;
 std::vector<Slot> slots;
 static std::string mission(const SaveInfo& info){
  const auto i=campaign::index(info.scenario);
  if(i>=campaign::count)return "Custom game";
  const auto& m=campaign::missions[i];
  const char* digits=m.key+std::strcspn(m.key,"0123456789");
  unsigned number=unsigned(std::atoi(digits));
  if(!number)return m.title;
  // The original Terran archive reserves 07 and 10 for unreleased maps.
  if(!m.brood && m.race==1)number-=unsigned(number>7)+unsigned(number>10);
  return std::string(m.brood?"BW ":"")+(m.race==0?"Zerg":m.race==2?"Protoss":"Terran")+" mission "+std::to_string(number);
 }
 static bool metadata(const std::string& path,SaveInfo& info){FILE* f=std::fopen(path.c_str(),"rb");if(!f)return false;savegame::Header h;bool ok=std::fread(h.bytes.data(),1,h.bytes.size(),f)==h.bytes.size();std::fclose(f);if(!ok || !h.supported_format())return false;const auto crc=h.field(28);h.field(28,0);if(savegame::hash(2166136261u,h.bytes.data(),h.bytes.size())!=crc)return false;if(h.field(6)>15 && !campaign::scenario(h.field(6)))return false;info=h.info();return true;}
 static std::string title(const std::string& stem){
  return stem.size()==5 && !stem.compare(0,4,"slot") && stem[4]>='1' && stem[4]<='5'?"Slot "+stem.substr(4):stem;
 }
 // FAT forbids a few characters; dots would hide the extension.
 static std::string file_name(const std::string& text){
  std::string out;
  for(char c:text){
   if(static_cast<unsigned char>(c)<32 || std::strchr("\\/:*?\"<>|.",c))c='-';
   if(out.size()<48)out+=c;
  }
  while(!out.empty() && (out.back()==' ' || (static_cast<unsigned char>(out.back())&0xc0)==0xc0))out.pop_back();
  out.erase(0,out.find_first_not_of(' ')==std::string::npos?out.size():out.find_first_not_of(' '));
  return out=="session"?"session-":out;
 }
 static std::string when(const Slot& s,const char* format="%Y-%m-%d %H:%M"){
  char date[40]{};
  if(s.stamp>0)if(const auto* t=std::localtime(&s.stamp))std::strftime(date,sizeof date,format,t);
  return date;
 }
 static std::string played(const SaveInfo& info){
  char text[24];const unsigned sec=unsigned(std::uint64_t(info.frame)*42/1000);
  std::snprintf(text,sizeof text,"%u:%02u:%02u",sec/3600,sec/60%60,sec%60);return text;
 }
 template<class Inspect> void scan(const std::string& folder,Inspect inspect){
  slots.clear();
  std::vector<std::string> stems;
  if(auto* d=opendir(folder.c_str())){
   while(auto* e=readdir(d)){
    std::string n=e->d_name;
    if(n.size()>4 && !n.compare(n.size()-4,4,".bak"))n.resize(n.size()-4);
    if(n.size()<5 || n.compare(n.size()-4,4,".ob3"))continue;
    n.resize(n.size()-4);
    if(n=="session" || std::find(stems.begin(),stems.end(),n)!=stems.end() || stems.size()>=limit)continue;
    stems.push_back(n);
   }
   closedir(d);
  }
  for(const auto& stem:stems){
   Slot s;s.name=title(stem);s.path=folder+stem+".ob3";
   char error[192]{};
   s.available=inspect(s.path.c_str(),s.info,error,sizeof error);
   if(!s.available){
    s.error=error;SaveInfo backup;
    if(inspect((s.path+".bak").c_str(),backup,error,sizeof error)){s.info=backup;s.available=true;s.path+=".bak";}
    else metadata(s.path,s.info);
   }
   struct stat st{};stat(s.path.c_str(),&st);
   s.stamp=s.info.saved_at && s.info.saved_at<4102444800ULL?std::time_t(s.info.saved_at):st.st_mtime;
   slots.push_back(std::move(s));
  }
  std::stable_sort(slots.begin(),slots.end(),[](const Slot& a,const Slot& b){return a.stamp>b.stamp;});
 }
};
}
