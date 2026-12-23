#pragma once
#include "ui_art.h"
namespace port3ds {
// Fixed 10px Roboto Bold, native glyph pixels and a 12px line pitch.
inline int panel_width(UiArt& art,const char* text){
 int width=0;
 for(;*text && *text!='\n';++text)width+=art.glyph_width(*text,'W');
 return width;
}
inline void panel_text(UiArt& art,const char* text,int x,int y,char color='W',int max_width=145){
 const int start=x;
 for(;*text;++text){
  if(*text=='\n'){x=start;y+=12;continue;}
  const unsigned width=art.glyph_width(*text,color);
  if(!width)continue;
  if(x+int(width)>start+max_width){
   while(*text && *text!='\n')++text;
   if(!*text)break;
   --text;continue;
  }
  art.draw_glyph(*text,color,x,y);
  x+=width;
 }
}
}
