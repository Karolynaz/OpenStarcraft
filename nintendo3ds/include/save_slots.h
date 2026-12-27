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
 struct Slot {bool available=false,empty=false;SaveInfo info;std::string path,name,error,stem;std::time_t stamp=0;};
 static constexpr unsigned limit=200,places=10;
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
   Slot s;s.stem=stem;s.name=title(stem);s.path=folder+stem+".ob3";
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
 // ---- Ten numbered places of the save window. Which file stands where is kept
 // in slots.txt; files it does not know take the free places, newest first.
 static std::string lower(std::string s){for(char& c:s)if(c>='A' && c<='Z')c+=32;return s;}
 void arrange(const std::string& folder){
  std::vector<Slot> out(places);std::vector<bool> used(slots.size());
  auto put=[&](std::size_t place,const std::string& stem){
   if(place>=out.size() || !out[place].stem.empty())return;
   for(std::size_t i=0;i<slots.size();++i)if(!used[i] && slots[i].stem==stem){used[i]=true;out[place]=slots[i];return;}
  };
  if(FILE* f=std::fopen((folder+"slots.txt").c_str(),"r")){
   char line[160];
   while(std::fgets(line,sizeof line,f)){
    char* stem=nullptr;const auto place=std::strtoul(line,&stem,10);
    std::string s=stem;while(!s.empty() && (s.back()=='\n' || s.back()=='\r'))s.pop_back();
    if(place && s.size()>1)put(place-1,s.substr(1));
   }
   std::fclose(f);
  }
  for(unsigned i=0;i<5;++i)put(i,"slot"+std::to_string(i+1));
  std::size_t next=0;
  for(std::size_t i=0;i<slots.size();++i)if(!used[i]){
   while(next<out.size() && !out[next].stem.empty())++next;
   if(next<out.size())out[next]=slots[i];else out.push_back(slots[i]);
  }
  for(std::size_t i=0;i<out.size();++i)if(out[i].stem.empty()){out[i].empty=true;out[i].name="Slot "+std::to_string(i+1);}
  slots.swap(out);
 }
 bool remember(const std::string& folder)const{
  const auto path=folder+"slots.txt",temp=path+".tmp";
  FILE* f=std::fopen(temp.c_str(),"w");if(!f)return false;
  for(std::size_t i=0;i<slots.size();++i)if(!slots[i].stem.empty())std::fprintf(f,"%u %s\n",unsigned(i+1),slots[i].stem.c_str());
  if(std::fclose(f))return false;
  std::remove(path.c_str());return !std::rename(temp.c_str(),path.c_str());
 }
 // Saves into a place under the typed name. The file that stood there is
 // removed only once the new one has been written. Returns the name, or "".
 template<class Save> std::string store(const std::string& folder,std::size_t place,const std::string& typed,Save save){
  if(place>=slots.size())return "";
  auto& s=slots[place];
  std::string name=file_name(typed),stem=s.stem;
  if(name.empty())name="Slot "+std::to_string(place+1);
  const bool same=!stem.empty() && (name==s.name || lower(name)==lower(stem));
  if(!same){
   const auto taken=[&](const std::string& n){
    for(std::size_t i=0;i<slots.size();++i)if(i!=place && !slots[i].empty && (lower(slots[i].stem)==lower(n) || lower(slots[i].name)==lower(n)))return true;
    return false;
   };
   stem=name;for(int n=2;taken(stem);++n)stem=name+" "+std::to_string(n);
  }
  if(!save(folder+stem+".ob3"))return "";
  if(!same && !s.stem.empty())for(const char* end:{".ob3",".ob3.bak"})std::remove((folder+s.stem+end).c_str());
  // The card ignores the case of letters, so such a change is only a rename.
  if(same && name!=s.name && !std::rename((folder+stem+".ob3").c_str(),(folder+name+".ob3").c_str()))stem=name;
  s.stem=stem;s.name=title(stem);s.path=folder+stem+".ob3";s.empty=false;s.available=true;
  remember(folder);
  return s.name;
 }
};
}
