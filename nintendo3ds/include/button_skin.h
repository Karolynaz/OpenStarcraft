#pragma once
#include "frontend.h"
#include <3ds.h>
#include <citro2d.h>
#include <algorithm>
#include <cstring>
// Buttons, dialog frame, fields and arrows rendered in Blender by
// tools/menu_buttons.py. One 128 KiB texture serves the menus, the briefing,
// the pause menu and the results. Embedded, so SD cards need no new files.
#ifdef __3DS__
asm(".section .rodata\n.balign 8\n.global button_pixels\nbutton_pixels:\n.incbin \"art/buttons.rgba5551\"\n.text");
#endif
extern "C" const unsigned short button_pixels[];
namespace port3ds {
class ButtonSkin {
 C3D_Tex texture_{};
 bool tried_=false;
 struct Region {int x,y,w,h;};
 bool ready(){
  if(tried_)return texture_.data;
  tried_=true;
  if(!C3D_TexInit(&texture_,256,256,GPU_RGBA5551))return false;
  std::memcpy(texture_.data,button_pixels,256*256*2);
  C3D_TexSetFilter(&texture_,GPU_NEAREST,GPU_NEAREST);
  C3D_TexFlush(&texture_);
  return true;
 }
 void part(Region s,float x,float y,float w,float h,const C2D_ImageTint* tint){
  if(w<=0 || h<=0)return;
  Tex3DS_SubTexture sub={u16(s.w),u16(s.h),s.x/256.f,1-s.y/256.f,(s.x+s.w)/256.f,1-(s.y+s.h)/256.f};
  C2D_DrawImageAt({&texture_,&sub},x,y,0,tint,w/s.w,h/s.h);
 }
 // Corners keep their pixels at every size; only plain edges stretch.
 void slices(Region s,int corner,UiRect r,unsigned alpha=255){
  C2D_ImageTint tint;
  if(alpha<255)C2D_PlainImageTint(&tint,C2D_Color32(255,255,255,alpha),0);
  const auto* t=alpha<255?&tint:nullptr;
  const int cx=std::min(corner,r.w/2),cy=std::min(corner,r.h/2);
  const int sx[]={s.x,s.x+corner,s.x+s.w-cx},sw[]={cx,s.w-2*corner,cx};
  const int sy[]={s.y,s.y+corner,s.y+s.h-cy},sh[]={cy,s.h-2*corner,cy};
  const int dx[]={r.x,r.x+cx,r.x+r.w-cx},dw[]={cx,r.w-2*cx,cx};
  const int dy[]={r.y,r.y+cy,r.y+r.h-cy},dh[]={cy,r.h-2*cy,cy};
  for(int j=0;j<3;++j)for(int i=0;i<3;++i)part({sx[i],sy[j],sw[i],sh[j]},dx[i],dy[j],dw[i],dh[j],t);
 }
public:
 enum Style {steel,gold,flesh};
 enum State {normal,hot,off};
 static Style race(unsigned value){return value==0?flesh:value==2?gold:steel;}
 void clear(){if(texture_.data){C3D_FrameSync();C3D_TexDelete(&texture_);texture_={};}tried_=false;}
 void face(UiRect r,State state=normal,Style style=steel){
  if(ready())slices({1+66*int(state),1+34*int(style),64,32},12,r);
  else C2D_DrawRectSolid(r.x,r.y,0,r.w,r.h,state==hot?C2D_Color32(60,16,12,255):C2D_Color32(6,8,16,255));
 }
 void panel(UiRect r,unsigned alpha=255){
  if(ready())slices({1,104,96,96},32,r,alpha);
  else C2D_DrawRectSolid(r.x,r.y,0,r.w,r.h,C2D_Color32(6,8,16,alpha));
 }
 void field(UiRect r,bool lit=false){if(ready())slices({lit?134:100,104,32,24},4,r);}
 void arrow(float cx,float cy,bool right,bool lit=false){if(ready())part({100+26*(int(right)*2+int(lit)),130,24,24},int(cx)-12,int(cy)-12,24,24,nullptr);}
 // Face plus a centred label that shrinks before it reaches the rim.
 void button(C2D_TextBuf text,UiRect r,const char* label,State state=normal,float size=.50f,Style style=steel){
  face(r,state,style);
  C2D_Text t;C2D_TextParse(&t,text,label);C2D_TextOptimize(&t);
  float w,h;C2D_TextGetDimensions(&t,size,size,&w,&h);
  if(w>r.w-16){size*=(r.w-16)/w;C2D_TextGetDimensions(&t,size,size,&w,&h);}
  const auto color=state==hot?C2D_Color32(214,255,140,255):state==off?C2D_Color32(92,102,116,255):C2D_Color32(126,214,72,255);
  C2D_DrawText(&t,C2D_WithColor,int(r.x+(r.w-w)/2),int(r.y+(r.h-h)/2+1.5f),0,size,size,color);
 }
};
inline ButtonSkin& button_skin(){static ButtonSkin skin;return skin;}
}
