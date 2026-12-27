#pragma once
#include "text_draw.h"
#include <citro2d.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
namespace port3ds {
// Plays every frame of a portrait video (tools/pack_portraits.py): the idle
// clips one after another, or the talking ones. One frame at a time is read
// from the SD card, so the length of a video costs no memory.
class PortraitPlayer {
 static constexpr unsigned width=60,height=56,pixels=width*height;
 FILE* file_=nullptr;
 unsigned id_=~0u,idle_=0,talk_=0,shown_=~0u,slot_=0;
 std::uint16_t palette_[256]{};
 C3D_Tex texture_[2]{};
 void close(){if(file_)std::fclose(file_);file_=nullptr;idle_=talk_=0;shown_=~0u;}
 bool open(const std::string& root,unsigned id){
  if(id==id_)return idle_>0;
  close();id_=id;
  file_=std::fopen((root+"portraits/"+std::to_string(id)+"-full.bin").c_str(),"rb");
  if(!file_)return false;
  char magic[8];std::uint32_t counts[2];
  if(std::fread(magic,1,8,file_)!=8 || std::memcmp(magic,"OB3PF001",8) || std::fread(counts,4,2,file_)!=2 ||
     std::fread(palette_,2,256,file_)!=256 || !counts[0] || counts[0]>400 || counts[1]>400){close();return false;}
  idle_=counts[0];talk_=counts[1];
  return true;
 }
 bool read(unsigned frame){
  if(frame==shown_)return true;
  static std::uint8_t indices[pixels];
  if(std::fseek(file_,long(16+512+frame*pixels),SEEK_SET) || std::fread(indices,1,pixels,file_)!=pixels)return false;
  // The previous GPU frame may still show the other texture.
  C2D_Flush();
  auto& texture=texture_[slot_^1];
  if(!texture.data){
   if(!C3D_TexInit(&texture,64,64,GPU_RGBA5551))return false;
   C3D_TexSetFilter(&texture,GPU_NEAREST,GPU_NEAREST);
  }
  slot_^=1;
  auto* out=static_cast<std::uint16_t*>(texture.data);
  std::memset(out,0,64*64*2);
  for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x){
   const unsigned morton=(x&1)|((y&1)<<1)|((x&2)<<1)|((y&2)<<2)|((x&4)<<2)|((y&4)<<3);
   out[((y/8)*8+x/8)*64+morton]=palette_[indices[y*width+x]];
  }
  C3D_TexFlush(&texture);
  shown_=frame;
  return true;
 }
public:
 PortraitPlayer()=default;
 PortraitPlayer(const PortraitPlayer&)=delete;
 PortraitPlayer& operator=(const PortraitPlayer&)=delete;
 ~PortraitPlayer(){close();for(auto& t:texture_)if(t.data)C3D_TexDelete(&t);}
 // Frame of the whole sequence at a moment; ten frames a second.
 static unsigned frame(unsigned idle,unsigned talk,bool talking,std::uint64_t ms){
  return talking && talk?idle+unsigned(ms/100%talk):unsigned(ms/100%idle);
 }
 bool draw(const std::string& root,unsigned id,bool talking,std::uint64_t ms,float x,float y){
  if(!open(root,id) || !read(frame(idle_,talk_,talking,ms)))return false;
  Tex3DS_SubTexture sub={width,height,0,1,width/64.f,1-height/64.f};
  return C2D_DrawImageAt({&texture_[slot_],&sub},x,y,0,nullptr,1,1);
 }
};
}
