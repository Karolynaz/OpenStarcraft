#pragma once
#include <array>
#include <cstdint>
#include <cstddef>
namespace port3ds {
// Expands LZ11 in order through a 4 KiB window, so a menu layer never needs a
// second full-size buffer while a mission holds most of the heap.
class Lz11Reader {
 const std::uint8_t* in_;
 const std::uint8_t* end_;
 std::array<std::uint8_t,4096> window_{};
 std::size_t left_=0,at_=0;
 unsigned flags_=0,bits_=0,copy_=0,distance_=0;
 bool ok_=false;
 unsigned byte(){if(in_==end_){ok_=false;return 0;}return *in_++;}
public:
 Lz11Reader(const std::uint8_t* data,std::size_t size):in_(data),end_(data+size){
  if(size<4 || data[0]!=0x11)return;
  left_=data[1]|data[2]<<8|std::size_t(data[3])<<16;
  in_+=4;ok_=true;
 }
 std::size_t remaining()const{return left_;}
 bool ok()const{return ok_;}
 // Writes up to count bytes and returns how many were produced.
 std::size_t read(std::uint8_t* out,std::size_t count){
  std::size_t n=0;
  while(n<count && left_ && ok_){
   if(!copy_){
    if(!bits_){flags_=byte();bits_=8;}
    const bool match=flags_&0x80;
    flags_<<=1;--bits_;
    if(match){
     const unsigned a=byte(),b=byte();
     unsigned high;
     if(a>>4==0){const unsigned c=byte();copy_=((a&15)<<4|b>>4)+17;high=b&15;distance_=(high<<8|c)+1;}
     else if(a>>4==1){const unsigned c=byte(),d=byte();copy_=((a&15)<<12|b<<4|c>>4)+273;high=c&15;distance_=(high<<8|d)+1;}
     else {copy_=(a>>4)+1;distance_=((a&15)<<8|b)+1;}
     if(!ok_)break;
     continue;
    }
    const auto v=std::uint8_t(byte());
    if(!ok_)break;
    window_[at_++&4095]=out[n++]=v;--left_;
    continue;
   }
   const auto v=window_[(at_-distance_)&4095];
   window_[at_++&4095]=out[n++]=v;--left_;--copy_;
  }
  return n;
 }
};
}
