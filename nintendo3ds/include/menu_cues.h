#pragma once
#include <3ds.h>
#include <cstring>

// Private builds can embed the four original, locally extracted Mac UI cues.
// Channels 0..8 belong to gameplay and are suspended by the pause menu.
#ifdef MENU_CUES
asm(".section .rodata\n.balign 4\n.global menu_pcm\nmenu_pcm:\n.incbin \"local-data/menu.pcm\"\n.global menu_pcm_end\nmenu_pcm_end:\n.text");
extern "C" const u8 menu_pcm[],menu_pcm_end[];
#endif
namespace port3ds {
struct MenuCues {
 enum Sound { click,hover,enter,leave };
 ndspWaveBuf waves[4]{};
 u8* data=nullptr;
 void init(bool ready){
#ifdef MENU_CUES
  if(!ready)return;
  const auto size=uintptr_t(menu_pcm_end)-uintptr_t(menu_pcm);
  if(size>512*1024)return;
  size_t offsets[4],pos=0;
  for(unsigned i=0;i<4;i++){
   if(pos+4>size)return;
   u32 n;std::memcpy(&n,menu_pcm+pos,4);pos+=4;
   if(!n || n>size-pos)return;
   offsets[i]=pos;waves[i].nsamples=n;pos+=(n+3)&~3u;
  }
  data=(u8*)linearAlloc(size);
  if(!data)return;
  std::memcpy(data,menu_pcm,size);DSP_FlushDataCache(data,size);
  for(unsigned i=0;i<4;i++){
   waves[i].data_vaddr=data+offsets[i];
   ndspChnReset(16+i);ndspChnSetRate(16+i,22050);
   ndspChnSetFormat(16+i,NDSP_FORMAT_MONO_PCM8);
  }
#endif
 }
 void play(Sound cue,unsigned volume){
  if(!data || !volume)return;
  const unsigned ch=16+cue;
  ndspChnWaveBufClear(ch);
  float mix[12]={};mix[0]=mix[1]=volume*(cue==hover?.0028f:cue==click?.0075f:.0055f);
  ndspChnSetMix(ch,mix);
  auto& w=waves[cue];w.status=NDSP_WBUF_FREE;w.next=nullptr;
  ndspChnWaveBufAdd(ch,&w);
 }
 void clear(){
  if(!data)return;
  for(int i=16;i<20;++i)ndspChnWaveBufClear(i);
  linearFree(data);data=nullptr;
 }
};
}
