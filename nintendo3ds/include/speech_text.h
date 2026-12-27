#pragma once
#include <algorithm>
#include <string>
#include <vector>
namespace port3ds {
// Prose that arrives word by word in the battle, by rising lines elsewhere. Lines are wrapped before anything is
// shown, so a word never jumps; once the area is full it scrolls line by line.
struct SpeechText {
 std::vector<std::string> lines;
 std::vector<unsigned> starts;      // Words that come before each line.
 unsigned words=0;
 void clear(){lines.clear();starts.clear();words=0;}
 bool empty()const{return !words;}
 template<class Measure> void wrap(const std::string& value,float width,Measure measure){
  clear();
  for(std::size_t at=0;at<=value.size();){
   const auto end=std::min(value.find('\n',at),value.size());
   std::string line;bool first=true;
   auto put=[&]{lines.push_back(line);line.clear();};
   for(std::size_t i=at;i<end;){
    while(i<end && (value[i]==' ' || value[i]=='\r'))++i;
    std::size_t stop=i;while(stop<end && value[stop]!=' ' && value[stop]!='\r')++stop;
    if(stop==i)break;
    const auto word=value.substr(i,stop-i);
    if(first)starts.push_back(words);
    else if(measure((line+" "+word).c_str())>width){put();starts.push_back(words);first=true;}
    line+=(first?"":" ")+word;first=false;++words;i=stop;
   }
   if(first)starts.push_back(words);  // An empty line between paragraphs.
   put();
   if(end==value.size())break;
   at=end+1;
  }
  while(!lines.empty() && lines.back().empty()){lines.pop_back();starts.pop_back();}
 }
 unsigned shown(float time,float interval)const{return std::min(words,1u+unsigned(std::max(0.f,time)/interval));}
 // Index of the line that holds the last shown word.
 int line(unsigned count)const{return int(std::lower_bound(starts.begin(),starts.end(),count)-starts.begin())-1;}
 // Lines above the area, with the arrival of a new line eased in.
 float scroll(float time,float interval,int rows)const{
  if(!words)return 0;
  const int at=line(shown(time,interval));
  const auto above=[&](int n){return float(std::max(0,n+1-rows));};
  if(at<1)return above(at);
  const int before=line(starts[at]);
  const float part=std::min(1.f,std::max(0.f,(time-starts[at]*interval)/std::min(.26f,interval)));
  return above(before)+(above(at)-above(before))*part;
 }
 // Whole lines moving up from the lower edge while the words are spoken.
 float crawl(float time,float interval)const{
  const float n=float(lines.size());
  return n<1?0:1+n*std::min(1.f,std::max(0.f,time)/std::max(.001f,words*interval));
 }
 std::string visible(int index,unsigned count)const{
  const auto& s=lines[index];
  if(index+1<int(lines.size())?count>=starts[index+1]:count>=words)return s;
  if(count<=starts[index])return "";
  std::size_t end=0;
  for(unsigned n=starts[index];n<count;++n){
   end=s.find(' ',n==starts[index]?0:end+1);
   if(end==std::string::npos)return s;
  }
  return s.substr(0,end);
 }
};
}
