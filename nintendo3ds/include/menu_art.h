#pragma once
#include "lz11.h"
#include "menu_page.h"
#include "lithuanian.h"
#include <3ds.h>
#include <citro2d.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
// The metal comes from tools/menu_layers.py: the Mac materials, bevels and
// lights, rendered at native size for these two screens. Thin red lines,
// sliders and arrows are drawn here, as in mac/source/menus.h.
extern "C" const unsigned char menu_font_pixels[],menu_layer_data[];
#ifdef __3DS__
asm(".section .rodata\n.balign 8\n.global menu_font_pixels\nmenu_font_pixels:\n.incbin \"art/menu-font.a8\"\n"
    ".balign 8\n.global menu_layer_data\nmenu_layer_data:\n.incbin \"art/menu-layers.bin\"\n.text");
#endif
namespace port3ds {
class MenuArt {
 // Layers live in video memory, which the game does not use for textures.
 // Missing ones are requested while drawing and unpacked before the next frame.
 struct Slot {C3D_Tex tex{};unsigned used=0;bool wanted=false,failed=false;};
 std::array<Slot,unsigned(Layer::count)> slots_{};
 C3D_Tex font_{};
 void* staging_=nullptr;
 unsigned clock_=1;
 bool pending_=false;
 static unsigned power(unsigned v){unsigned n=8;while(n<v)n*=2;return n;}
 bool evict(){
  Slot* oldest=nullptr;
  for(auto& s:slots_)if(s.tex.data && s.used+1<clock_ && (!oldest || s.used<oldest->used))oldest=&s;
  if(!oldest)return false;
  C3D_TexDelete(&oldest->tex);oldest->tex={};
  return true;
 }
 bool unpack(unsigned id){
  const auto& info=layer_table[id];
  auto& tex=slots_[id].tex;
  const unsigned w=power(info.w),h=power(info.h),row=info.w*32;
  while(!C3D_TexInitVRAM(&tex,w,h,GPU_RGBA8))if(!evict())return false;
  if(!staging_)staging_=linearAlloc(16*1024);
  if(!staging_){C3D_TexDelete(&tex);tex={};return false;}
  C3D_TexSetFilter(&tex,GPU_NEAREST,GPU_NEAREST);
  Lz11Reader in(menu_layer_data+info.offset,info.size);
  auto* out=static_cast<std::uint8_t*>(tex.data);
  // One strip of 8x8 tiles at a time; the rest of the texture is never sampled.
  for(int y=0;y<info.h;y+=8,out+=w*32){
   if(in.read(static_cast<std::uint8_t*>(staging_),row)!=row){C3D_TexDelete(&tex);tex={};return false;}
   GSPGPU_FlushDataCache(staging_,row);
   C3D_SyncTextureCopy(static_cast<u32*>(staging_),0,reinterpret_cast<u32*>(out),0,row,8);
  }
  return true;
 }
 static int decode(const unsigned char*& p){
  #include "../art/menu-font.h"
  unsigned c=*p++;
  if(c>=192 && c<224 && (*p&192)==128)c=((c&31)<<6)|(*p++&63);
  else if(c>=224 && (*p&192)==128 && (p[1]&192)==128){c=((c&15)<<12)|((p[0]&63)<<6)|(p[1]&63);p+=2;}
  if(c>=32 && c<127)return int(c)-32;
  for(int i=0;extra[i];++i)if(extra[i]==c)return 95+i;
  return -1;
 }
 static int advance(bool large,int id){
  #include "../art/menu-font.h"
  return advances[large][id];
 }
public:
 enum Style {steel,gold,flesh};
 static unsigned pick(unsigned race){return race==0?2u:race==2?0u:1u;} // p, t, z order in the enum
 static Layer race(Layer first,unsigned race){return Layer(unsigned(first)+pick(race));}
 ~MenuArt(){}
 bool ready(Layer id)const{return slots_[unsigned(id)].tex.data;}
 void want(Layer id){auto& s=slots_[unsigned(id)];s.used=clock_;if(!s.tex.data && !s.failed)s.wanted=pending_=true;}
 // Call between frames. Returns true when the picture gained a layer.
 bool service(unsigned limit=2){
  ++clock_;
  if(!pending_)return false;
  C3D_FrameSync();
  pending_=false;
  bool changed=false;
  for(unsigned i=0;i<slots_.size();++i){
   auto& s=slots_[i];
   if(!s.wanted)continue;
   if(!limit){pending_=true;break;}
   --limit;s.wanted=false;s.used=clock_;
   if(unpack(i))changed=true;else s.failed=true;
  }
  if(changed)C2D_Prepare();
  return changed;
 }
 void preload(std::initializer_list<Layer> list){for(auto id:list)want(id);service(unsigned(list.size()));}
 void clear(){
  C3D_FrameSync();
  for(auto& s:slots_){if(s.tex.data)C3D_TexDelete(&s.tex);s=Slot{};}
  if(font_.data){C3D_TexDelete(&font_);font_={};}
  if(staging_){linearFree(staging_);staging_=nullptr;}
  pending_=false;
 }
 // Coordinates are those of the full screen that the layer was rendered for.
 bool draw(Layer id,float dx=0,float dy=0,UiRect clip={0,0,400,240},float sx=1,unsigned alpha=255){
  want(id);
  auto& s=slots_[unsigned(id)];
  if(!s.tex.data)return false;
  const auto& info=layer_table[unsigned(id)];
  const int x0=std::max(int(info.x),clip.x),y0=std::max(int(info.y),clip.y);
  const int x1=std::min(info.x+info.w,clip.x+clip.w),y1=std::min(info.y+info.h,clip.y+clip.h);
  if(x1<=x0 || y1<=y0)return true;
  const float w=s.tex.width,h=s.tex.height;
  Tex3DS_SubTexture sub={u16(x1-x0),u16(y1-y0),(x0-info.x)/w,1-(y0-info.y)/h,(x1-info.x)/w,1-(y1-info.y)/h};
  C2D_ImageTint tint;
  if(alpha<255)C2D_PlainImageTint(&tint,C2D_Color32(255,255,255,alpha),0);
  C2D_DrawImageAt({&s.tex,&sub},x0+dx,y0+dy,0,alpha<255?&tint:nullptr,sx,1);
  return true;
 }
 // The metal button of the pause console at any width.
 void control(UiRect r){
  // The face covers 4..116 x 2..26 of the 120x28 render.
  const float left=r.x-4,top=r.y+(r.h-24)/2-2;
  const int middle=r.w+8-60;
  draw(Layer::control,left,top,{0,0,30,32});
  draw(Layer::control,left,top,{30,0,60,32},middle/60.f);
  draw(Layer::control,left+r.w+8-120,top,{90,0,30,32});
 }
 static int width(const char* str,bool large=true){return span(pc::lang::shown(str),large);}
 // Text that is already in the chosen language.
 static int span(const char* str,bool large){
  auto p=reinterpret_cast<const unsigned char*>(str);
  int w=0;
  while(*p){const int id=decode(p);if(id<0)return -1;w+=advance(large,id);}
  return w;
 }
 // Orbitron, as on the Mac. Returns false when the text has other glyphs.
 bool type(const char* str,int x,int y,unsigned color,bool large=true,unsigned first=0,int tight=0){
  str=pc::lang::shown(str);
  if(span(str,large)<0)return false;
  if(!font_.data){
   if(!C3D_TexInit(&font_,256,256,GPU_A8))return false;
   std::memcpy(font_.data,menu_font_pixels,256*256);
   C3D_TexSetFilter(&font_,GPU_NEAREST,GPU_NEAREST);C3D_TexFlush(&font_);
  }
  auto p=reinterpret_cast<const unsigned char*>(str);
  bool initial=first!=0;
  while(*p){
   const int id=decode(p);
   C2D_ImageTint tint;C2D_PlainImageTint(&tint,initial?first:color,1);initial=false;
   const int u=id%16*16,v=id/16*16+(large?128:0);
   Tex3DS_SubTexture sub={16,16,u/256.f,1-v/256.f,(u+16)/256.f,1-(v+16)/256.f};
   if(id)C2D_DrawImageAt({&font_,&sub},x-1,y,0,&tint,1,1);
   x+=advance(large,id)-tight;
  }
  return true;
 }
 // Centred label with the lighter first letter of the original menus.
 bool label(UiRect r,const char* str,unsigned color,unsigned first=0,bool large=true){
  int w=width(str,large);
  if(w<0)return false;
  if(large && w>r.w){large=false;w=width(str,false);}
  // Letters move one pixel closer rather than cross the edge of a tab.
  int tight=0;
  int letters=-1;
  for(auto p=pc::lang::shown(str);*p;++p)letters+=(*p&192)!=128;
  while(!large && w>r.w-6 && tight<(w>r.w?2:1)){++tight;w-=letters;}
  return type(str,r.x+(r.w-w)/2,r.y+(r.h-16)/2-(large?0:1),color,large,first,tight);
 }
 void caption(UiRect r,const char* str,bool lit,bool enabled=true,bool large=true){
  label(r,str,!enabled?ink::off:lit?ink::hot:ink::green,enabled && !lit?ink::letter:0,large);
 }
};
inline MenuArt& menu_art(){static MenuArt art;return art;}

// ---- Lines and small controls ----------------------------------------------
inline void fill(float x,float y,float w,float h,unsigned color){if(w>0 && h>0)C2D_DrawRectSolid(x,y,0,w,h,color);}
// One-pixel outline with cut corners; rectangles keep it exact on both screens.
inline void chamfer(UiRect r,int cut,unsigned color,int thick=1){
 fill(r.x+cut,r.y,r.w-2*cut,thick,color);fill(r.x+cut,r.y+r.h-thick,r.w-2*cut,thick,color);
 fill(r.x,r.y+cut,thick,r.h-2*cut,color);fill(r.x+r.w-thick,r.y+cut,thick,r.h-2*cut,color);
 for(int i=0;i<cut;++i){
  const int a=cut-1-i;
  fill(r.x+i,r.y+a,thick,1,color);fill(r.x+r.w-i-thick,r.y+a,thick,1,color);
  fill(r.x+i,r.y+r.h-1-a,thick,1,color);fill(r.x+r.w-i-thick,r.y+r.h-1-a,thick,1,color);
 }
}
inline void chamfer_fill(UiRect r,int cut,unsigned color){
 fill(r.x,r.y+cut,r.w,r.h-2*cut,color);
 for(int i=0;i<cut;++i){fill(r.x+cut-i,r.y+i,r.w-2*(cut-i),1,color);fill(r.x+cut-i,r.y+r.h-1-i,r.w-2*(cut-i),1,color);}
}
// The double edge of the Mac cards: a steel rim, a dark gap, one red line.
inline void card(UiRect r,bool active,bool lit){
 const UiRect inner={r.x+3,r.y+3,r.w-6,r.h-6};
 if(active)chamfer_fill(inner,2,ink::active);
 chamfer(r,3,ink::steel,1);chamfer(inner,2,lit || active?ink::bright:ink::red);
}
// The plain chamfered field of the drop-downs and list rows.
inline void field(UiRect r,bool active,bool lit){
 if(active)chamfer_fill(r,3,ink::active);
 chamfer(r,3,lit || active?ink::bright:ink::red);
}
// Limits drawing to a rectangle of a screen `width` pixels wide. The frame
// buffers are rotated, hence the swapped axes.
inline void clip_to(UiRect r,int width){
 C2D_Flush();
 C3D_SetScissor(GPU_SCISSOR_NORMAL,240-(r.y+r.h),width-(r.x+r.w),240-r.y,width-r.x);
}
inline void clip_off(){C2D_Flush();C3D_SetScissor(GPU_SCISSOR_DISABLE,0,0,0,0);}
inline void triangle_down(int cx,int y,unsigned color){for(int k=0;k<5;++k)fill(cx-5+k,y+k,10-2*k,1,color);}
inline void triangle_side(int cx,int cy,bool right,unsigned color,int size=8){
 for(int k=0;k<size;++k)fill(right?cx+size/2-1-k:cx-size/2+k,cy-k,1,2*k+1,color);
}
// A chevron of two strokes: the page arrows of the title.
inline void chevron(int cx,int cy,bool right,unsigned color,int half=9){
 for(int k=-half;k<=half;++k){const int off=(half-std::abs(k))*2/3;fill(right?cx-3+off:cx+3-off,cy+k,2,1,color);}
}
// Small discs by rows, so that both screens show the same round shape.
inline void disc(int cx,int cy,int r,unsigned color){
 for(int y=-r;y<r;++y){const int half=int(std::lround(std::sqrt(r*r-(y+.5f)*(y+.5f))));fill(cx-half,cy+y,2*half,1,color);}
}
inline void check_box(int x,int y,bool on,bool lit){
 chamfer({x,y,14,14},2,lit?ink::bright:ink::red,2);
 if(on)fill(x+4,y+4,6,6,ink::yellow);
}
inline void slider_line(UiRect r,int level,int count,bool lit){
 const int cy=r.y;
 fill(r.x,cy-1,r.w,2,lit?ink::bright:ink::red);
 for(int j=0;j<=count;++j){
  const bool active=j==level;const int px=r.x+9+int(std::lround(j*(r.w-18)/float(count)));
  const int radius=active?7:4;
  disc(px,cy,radius,lit?ink::bright:ink::red);
  disc(px,cy,radius-1,ink::rgb(0x171934));
  if(active)disc(px,cy,4,ink::rgb(0xfffa52));
 }
}
inline void draw_scroll(ScrollBar b,int at){
 if(b.limit<=0)return;
 // Hollow arrow heads, as on the Mac.
 const auto red=ink::rgb(0xff1006);
 for(int k=0;k<7;++k){fill(b.x-k/2-1,b.top+k,1,1,red);fill(b.x+(k+1)/2+1,b.top+k,1,1,red);fill(b.x-k/2-1,b.bottom-1-k,1,1,red);fill(b.x+(k+1)/2+1,b.bottom-1-k,1,1,red);}
 fill(b.x-4,b.top+7,10,1,red);fill(b.x-4,b.bottom-8,10,1,red);
 const int a=b.top+9,z=b.bottom-9;
 fill(b.x,a,1,z-a,ink::rgb(0x780805));
 const int y=a+(z-a-22)*at/b.limit;
 chamfer_fill({b.x-5,y,11,22},3,ink::rgb(0x120304));chamfer({b.x-5,y,11,22},3,ink::rgb(0xff1006));
}
}
