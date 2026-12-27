#pragma once
#include <citro2d.h>
#include <vector>
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <cstdint>
namespace port3ds {
// Menu art is released before the simulation/atlas allocation peak. The HUD
// alone remains resident during a match (256 KiB of linear RAM).
class UiArt {
 struct Entry{char name[40];unsigned page,x,y,w,h;};
 C3D_Tex preview_{};bool preview_ready_=false;
 std::vector<Entry> entries_;std::vector<C3D_Tex> pages_;unsigned width_=0,height_=0;
 std::array<std::array<const Entry*,128>,4> glyphs_{};
 std::array<std::array<const Entry*,9>,2> command_badges_{};
 static unsigned glyph_color(char color){return color=='W' || color=='H' || color=='Y'?0:color=='G'?1:color=='B'?2:3;}
 const Entry* glyph(unsigned char code,char color) const {
  return code<128?glyphs_[glyph_color(color)][code]:nullptr;
 }
 bool draw_entry(const Entry& e,float x,float y,float sx,float sy,float brightness,const C2D_ImageTint* colour=nullptr){
  Tex3DS_SubTexture sub={static_cast<u16>(e.w),static_cast<u16>(e.h),e.x/float(width_),1-e.y/float(height_),
                       (e.x+e.w)/float(width_),1-(e.y+e.h)/float(height_)};
  C2D_ImageTint tint;C2D_PlainImageTint(&tint,C2D_Color32(0,0,0,255),1-brightness);if(colour){tint=*colour;brightness=0;}
  return C2D_DrawImageAt({&pages_[e.page],&sub},x,y,0,brightness<1?&tint:nullptr,sx,sy);
 }
 const Entry* find(const char* name)const{
  const auto entry=std::lower_bound(entries_.begin(),entries_.end(),name,
     [](const Entry& candidate,const char* key){return std::strcmp(candidate.name,key)<0;});
  return entry!=entries_.end() && !std::strcmp(entry->name,name)?&*entry:nullptr;
 }
public:
 ~UiArt(){clear();}
 void clear(){if(preview_.data){C3D_FrameSync();C3D_TexDelete(&preview_);preview_={};preview_ready_=false;}if(!pages_.empty())C3D_FrameSync();for(auto& p:pages_)if(p.data)C3D_TexDelete(&p);pages_.clear();entries_.clear();glyphs_={};command_badges_={};}
 bool load(const char* path){
  clear();FILE* f=std::fopen(path,"rb");if(!f)return false;
  char magic[8];unsigned header[4];bool ok=std::fread(magic,1,8,f)==8 && !std::memcmp(magic,"OB3UI001",8) && std::fread(header,4,4,f)==4;
  if(ok)ok=((header[0]==512 && (header[1]==256 || header[1]==512)) || ((header[0]==256 || header[0]==128) && header[1]==128)) && header[2]>0 && header[2]<=9 && header[3]<=256;
  if(ok){width_=header[0];height_=header[1];entries_.resize(header[3]);ok=std::fread(entries_.data(),sizeof(Entry),entries_.size(),f)==entries_.size();}
  if(ok)for(const auto& e:entries_)if(!std::memchr(e.name,0,40) || e.page>=header[2] || !e.w || !e.h || e.x+e.w>width_ || e.y+e.h>height_)ok=false;
  if(ok)std::stable_sort(entries_.begin(),entries_.end(),[](const Entry& a,const Entry& b){return std::strcmp(a.name,b.name)<0;});
  if(ok)for(const auto& entry:entries_){
   const auto* name=entry.name;
   if(std::strlen(name)!=8 || std::memcmp(name,"t10_",4) || name[5]!='_')continue;
   const auto hex=[](char c){return c>='0' && c<='9'?c-'0':c>='a' && c<='f'?c-'a'+10:16;};
   const auto code=hex(name[6])*16+hex(name[7]);
   if(code<128 && hex(name[7])<16)glyphs_[glyph_color(name[4])][code]=&entry;
  }
  if(ok){
   static const char* const names[2][9]={
    {"key_A","key_R+A","key_R+B","key_L+A","key_X","key_Y","key_L+X","key_L+Y","key_L+R"},
    {"key_X","key_Y","key_L+A","key_L+B","key_L+X","key_L+Y","key_R+X","key_R+Y","key_L+R"}
   };
   for(unsigned mode=0;mode<2;++mode)for(unsigned i=0;i<9;++i)command_badges_[mode][i]=find(names[mode][i]);
  }
  if(ok){pages_.resize(header[2]);for(auto& p:pages_){if(!C3D_TexInit(&p,width_,height_,GPU_RGBA5551)){ok=false;break;}if(std::fread(p.data,2,width_*height_,f)!=width_*height_){ok=false;break;}C3D_TexSetFilter(&p,GPU_NEAREST,GPU_NEAREST);C3D_TexSetWrap(&p,GPU_CLAMP_TO_EDGE,GPU_CLAMP_TO_EDGE);C3D_TexFlush(&p);}}
  if(ok)ok=std::fgetc(f)==EOF;std::fclose(f);if(!ok)clear();return ok;
 }
 void preview(const std::uint16_t* pixels){
  C3D_FrameSync();if(!preview_.data && !C3D_TexInit(&preview_,128,128,GPU_RGBA5551))return;
  auto* out=static_cast<std::uint16_t*>(preview_.data);for(unsigned y=0;y<128;++y)for(unsigned x=0;x<128;++x){const unsigned m=(x&1)|((y&1)<<1)|((x&2)<<1)|((y&2)<<2)|((x&4)<<2)|((y&4)<<3);out[((y/8)*16+x/8)*64+m]=pixels[y*128+x];}
  C3D_TexSetFilter(&preview_,GPU_NEAREST,GPU_NEAREST);C3D_TexSetWrap(&preview_,GPU_CLAMP_TO_EDGE,GPU_CLAMP_TO_EDGE);C3D_TexFlush(&preview_);preview_ready_=true;
 }
 bool draw_preview(float x,float y,float w,float h){if(!preview_ready_)return false;Tex3DS_SubTexture sub={128,128,0,1,1,0};return C2D_DrawImageAt({&preview_,&sub},x,y,0,nullptr,w/128,h/128);}
 bool size(const char* name,unsigned& w,unsigned& h)const{if(const auto* e=find(name)){w=e->w;h=e->h;return true;}return false;}
 void draw_command_badge(bool production,unsigned index,float center,float y){
  if(index<9)if(const auto* entry=command_badges_[production][index])
   draw_entry(*entry,center-int(entry->w)/2,y,1,1,1);
 }
 unsigned glyph_width(unsigned char code,char color) const {
  const auto* entry=glyph(code,color);return entry?entry->w:0;
 }
 void draw_glyph(unsigned char code,char color,float x,float y){
  const auto* entry=glyph(code,color);if(!entry)return;
  if(color!='Y'){draw_entry(*entry,x,y,1,1,color=='H'?.5f:1);return;}
  // Names of units: gold over the shades of the white letters.
  C2D_ImageTint tint;C2D_PlainImageTint(&tint,C2D_Color32(255,222,72,255),1);
  C2D_SetTintMode(C2D_TintLuma);draw_entry(*entry,x,y,1,1,1,&tint);C2D_SetTintMode(C2D_TintSolid);
 }
 bool draw(const char* name,float x,float y,float sx=1,float sy=1,float brightness=1){
  const auto* entry=find(name);
  return entry && draw_entry(*entry,x,y,sx,sy,brightness);
 }
};
}
