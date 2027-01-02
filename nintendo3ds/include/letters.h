#pragma once
#include "lithuanian.h"
#include <3ds.h>
#include <citro2d.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
// Lithuanian letters for fonts that lack them. The plain letter is drawn by its
// font and the caron, macron, dot or ogonek is set in whole pixels around it.
namespace port3ds {
namespace lang=pc::lang;
struct Letter {char base;char mark;}; // mark: v caron, - macron, . dot, o ogonek
// Reads one character. ASCII comes back with no mark, unknown ones as 0.
inline Letter next_letter(const char*& p){
 const unsigned char c=static_cast<unsigned char>(*p++);
 if(c<128)return {char(c),0};
 if(c<192 || (*p&192)!=128)return {0,0};
 unsigned code=c&(c<224?31:15);
 for(int n=c<224?1:2;n && (*p&192)==128;--n)code=code<<6|(static_cast<unsigned char>(*p++)&63);
 switch(code){
 case 0x104:return {'A','o'};case 0x105:return {'a','o'};case 0x10c:return {'C','v'};case 0x10d:return {'c','v'};
 case 0x118:return {'E','o'};case 0x119:return {'e','o'};case 0x116:return {'E','.'};case 0x117:return {'e','.'};
 case 0x12e:return {'I','o'};case 0x12f:return {'i','o'};case 0x160:return {'S','v'};case 0x161:return {'s','v'};
 case 0x172:return {'U','o'};case 0x173:return {'u','o'};case 0x16a:return {'U','-'};case 0x16b:return {'u','-'};
 case 0x17d:return {'Z','v'};case 0x17e:return {'z','v'};
 case 0x201c:case 0x201d:case 0x201e:return {'"',0};case 0x2018:case 0x2019:return {'\'',0};
 case 0x2013:case 0x2014:return {'-',0};
 }
 return {0,0};
}
// The ink of the letter reaches from left to right and top to bottom.
inline void draw_letter_mark(char mark,float left,float right,float top,float bottom,bool big,unsigned color){
 auto dot=[&](float x,float y,float w=1,float h=1){C2D_DrawRectSolid(x,y,0,w,h,color);};
 const float mid=std::floor((left+right)/2),y=std::round(top);
 if(mark=='v'){
  if(big){dot(mid-2,y-4);dot(mid+2,y-4);dot(mid-1,y-3);dot(mid+1,y-3);dot(mid,y-2);}
  else {dot(mid-1,y-3);dot(mid+1,y-3);dot(mid,y-2);}
 }else if(mark=='-')dot(mid-(big?2:1),y-(big?3:2),big?5:4);
 else if(mark=='.')dot(mid-(big?1:0),y-(big?3:2),2,big?2:1);
 else if(mark=='o'){
  const float x=std::round(right)-1,b=std::round(bottom);
  dot(x-1,b);dot(x-1,b+1);dot(x,b+1);if(big)dot(x+1,b+1);
 }
}
// A line of system-font text together with the marks that font cannot draw.
class UiString {
 struct Mark {float pen;char base,mark;};
 C2D_Text text_{};std::array<Mark,40> marks_{};unsigned count_=0;
 struct Ink {float left=1,right=10,top=8,bottom=22,advance=11;bool known=false;};
 static const Ink& ink_of(char c){
  static std::array<Ink,128> table;
  auto& ink=table[static_cast<unsigned char>(c)&127];
  if(ink.known)return ink;
  ink.known=true;
#ifdef __3DS__
  // Look at the glyph itself: the consoles of different regions differ.
  auto* font=fontGetSystemFont();auto* sheets=fontGetGlyphInfo(font);
  fontGlyphPos_s at;fontCalcGlyphPos(&at,font,fontGlyphIndexFromCodePoint(font,static_cast<unsigned char>(c)),GLYPH_POS_CALC_VTXCOORD,1,1);
  ink.advance=at.xAdvance;ink.left=at.xOffset;ink.right=at.xOffset+at.width;
  if(sheets->sheetFmt!=GPU_A4)return ink;
  const auto* pixels=static_cast<const u8*>(fontGetGlyphSheetTex(font,at.sheetIndex));
  const int sw=sheets->sheetWidth,sh=sheets->sheetHeight;
  const int x0=int(at.texcoord.left*sw+.5f),x1=int(at.texcoord.right*sw+.5f),y0=int((1-at.texcoord.top)*sh+.5f),y1=int((1-at.texcoord.bottom)*sh+.5f);
  int l=999,r=-1,t=999,b=-1;
  for(int y=std::max(0,y0);y<std::min(sh,y1);++y)for(int x=std::max(0,x0);x<std::min(sw,x1);++x){
   const int m=(x&1)|((y&1)<<1)|((x&2)<<1)|((y&2)<<2)|((x&4)<<2)|((y&4)<<3);
   const int n=((y/8)*(sw/8)+x/8)*64+m;
   if((pixels[n/2]>>(n&1?4:0)&15)<7)continue;
   l=std::min(l,x-x0);r=std::max(r,x-x0+1);t=std::min(t,y-y0);b=std::max(b,y-y0+1);
  }
  if(r>=0){ink.left=at.vtxcoord.left+l;ink.right=at.vtxcoord.left+r;ink.top=at.vtxcoord.top+t;ink.bottom=at.vtxcoord.top+b;}
#endif
  return ink;
 }
public:
 // `raw` text is already in the chosen language.
 void parse(C2D_TextBuf buf,const char* value,bool raw=false){
  if(!raw)value=lang::shown(value);
  count_=0;
  const char* p=value;
  while(*p && static_cast<unsigned char>(*p)<128)++p;
  if(!*p){C2D_TextParse(&text_,buf,value);C2D_TextOptimize(&text_);return;}
  static std::string plain;plain.clear();
  float pen=0;
  for(p=value;*p;){
   const auto l=next_letter(p);
   if(!l.base)continue;
   if(l.mark && count_<marks_.size())marks_[count_++]={pen,l.base,l.mark};
   pen=l.base=='\n'?0:pen+ink_of(l.base).advance;
   plain+=l.base;
  }
  C2D_TextParse(&text_,buf,plain.c_str());C2D_TextOptimize(&text_);
 }
 float width(float size,float* height=nullptr)const{float w=0,h=0;C2D_TextGetDimensions(&text_,size,size,&w,&h);if(height)*height=h;return w;}
 void draw(float x,float y,float size,unsigned color)const{
  C2D_DrawText(&text_,C2D_WithColor,x,y,0,size,size,color);
  for(unsigned i=0;i<count_;++i){
   const auto& ink=ink_of(marks_[i].base);const float at=x+marks_[i].pen*size;
   draw_letter_mark(marks_[i].mark,at+ink.left*size,at+ink.right*size,y+ink.top*size,y+ink.bottom*size,size>=.58f,color);
  }
 }
};
}
