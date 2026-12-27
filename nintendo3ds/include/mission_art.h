#pragma once
#include "lz11.h"
#include "ui_art.h"
#include "campaign_catalogue.h"
extern "C" const unsigned char mission_card_data[];
#ifdef __3DS__
asm(".section .rodata\n.balign 8\n.global mission_card_data\nmission_card_data:\n.incbin \"art/mission-cards.bin\"\n.text");
#endif
namespace port3ds {
#include "../art/mission-cards.h"
// The picture of the highlighted mission: the painting of the Mac version, or
// the scene from the campaign package where the Mac shows that one too.
class MissionArt {
 C3D_Tex card_{};UiArt shot_;
 std::string root_,key_;
 enum {none,card,shot} kind_=none;
 void load(const std::string& key){
  key_=key;kind_=none;
  const auto name=key.compare(0,9,"expzerg04")?key:std::string("expzerg04");
  for(const auto& c:mission_cards){
   if(name!=c.key)continue;
   C3D_FrameSync();
   if(!card_.data && !C3D_TexInit(&card_,256,128,GPU_RGB565))return;
   Lz11Reader in(mission_card_data+c.offset,c.size);
   u16 palette[256];std::uint8_t row[200*8];
   if(in.read(reinterpret_cast<std::uint8_t*>(palette),sizeof palette)!=sizeof palette)return;
   auto* out=static_cast<u16*>(card_.data);
   for(unsigned y=0;y<120;y+=8,out+=256*8){
    if(in.read(row,sizeof row)!=sizeof row)return;
    for(unsigned i=0;i<sizeof row;++i)out[i]=palette[row[i]];
   }
   C3D_TexSetFilter(&card_,GPU_NEAREST,GPU_NEAREST);C3D_TexFlush(&card_);
   kind_=card;return;
  }
  if(shot_.load((root_+"campaign/"+key+"-shot.bin").c_str()))kind_=shot;
 }
public:
 explicit MissionArt(std::string root):root_(std::move(root)){}
 ~MissionArt(){if(card_.data){C3D_FrameSync();C3D_TexDelete(&card_);}}
 // Between frames: textures of the last picture may still be in use.
 bool want(unsigned mission){
  if(mission>=campaign::count || key_==campaign::missions[mission].key)return false;
  load(campaign::missions[mission].key);return true;
 }
 void draw(int x,int y){
  if(kind_==card){
   Tex3DS_SubTexture sub={200,120,0,1,200.f/256,1-120.f/128};
   C2D_DrawImageAt({&card_,&sub},x,y,0,nullptr,1,1);
  }else if(kind_==shot){
   unsigned w=256,h=128;shot_.size("shot",w,h);shot_.draw("shot",x,y,200.f/w,120.f/h);
  }
 }
};
}
