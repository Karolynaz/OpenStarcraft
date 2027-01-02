#pragma once
#include "ui_art.h"
#include "letters.h"
namespace port3ds {
// Fixed 10px Roboto Bold, native glyph pixels and a 12px line pitch.
inline int panel_width(UiArt& art,const char* text){
 int width=0;
 for(text=lang::shown(text);*text && *text!='\n';){const auto l=next_letter(text);if(l.base)width+=art.glyph_width(l.base,'W');}
 return width;
}
inline void panel_text(UiArt& art,const char* text,int x,int y,char color='W',int max_width=145){
 const int start=x;
 const unsigned tone=color=='Y'?C2D_Color32(190,166,54,255):color=='H'?C2D_Color32(95,100,122,255):C2D_Color32(190,200,245,255);
 for(text=lang::shown(text);*text;){
  const auto l=next_letter(text);
  if(l.base=='\n'){x=start;y+=12;continue;}
  const int width=l.base?art.glyph_width(l.base,color):0;
  if(!width)continue;
  if(x+width>start+max_width){
   while(*text && *text!='\n')++text;
   continue;
  }
  art.draw_glyph(l.base,color,x,y);
  // Capitals fill rows 2 to 8 of the cell, small letters rows 4 to 8.
  if(l.mark)draw_letter_mark(l.mark,x,x+width-1,y+(l.base>='a'?4:2),y+9,false,tone);
  x+=width;
 }
}
}
