#pragma once
#include "engine.h"
#include <algorithm>
#include <cstdint>
#include <deque>
namespace port3ds {
// Mission lines wait for each other, as on the Mac: the words and the face stay
// until the voice ends, even when the trigger has already moved on.
class RadioQueue {
 std::deque<SoundEvent> waiting_;SoundEvent line_;std::uint64_t until_=0,last_=0;
public:
 void clear(){waiting_.clear();line_={};until_=last_=0;}
 // Takes the spoken lines out of the list and returns how many sounds remain.
 unsigned take(SoundEvent* events,unsigned count){
  unsigned left=0;
  for(unsigned i=0;i<count;++i)if(events[i].line)waiting_.push_back(events[i]);else events[left++]=events[i];
  return left;
 }
 // Returns the line to start now, or nullptr. length(id) is in milliseconds,
 // 0 for a voice that is not on the card.
 template<class Length> const SoundEvent* next(std::uint64_t now,bool paused,Length length){
  if(paused && until_>last_)until_+=now-last_;
  last_=now;
  if(paused || now<until_ || waiting_.empty())return nullptr;
  line_=waiting_.front();waiting_.pop_front();
  if(const unsigned ms=length(line_.id))line_.duration=ms;
  until_=now+std::uint64_t(line_.duration)*1000;
  return &line_;
 }
 bool speaking()const{return last_<until_;}
 const SoundEvent& line()const{return line_;}
 // The words of a finished line are not shown again without its voice.
 bool heard(unsigned serial)const{return line_.serial && line_.serial==serial;}
};
}
