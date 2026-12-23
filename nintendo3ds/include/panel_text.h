#pragma once
#include "ui_art.h"
namespace port3ds {
// Fixed 10px Roboto Bold, native glyph pixels and a 12px line pitch.
inline int panel_width(const UiArt& art,const char* text){int width=0;for(;*text && *text!='\n';++text)width+=int(art.glyph_width('W',static_cast<unsigned char>(*text)));return width;}
inline void panel_text(UiArt& art,const char* text,int x,int y,char color='W',int max_width=145){
 const int start=x;for(;*text;++text){if(*text=='\n'){x=start;y+=12;continue;}const auto ch=static_cast<unsigned char>(*text);const unsigned w=art.glyph_width(color,ch);if(!w)continue;if(x+int(w)>start+max_width){while(*text && *text!='\n')++text;if(!*text)break;--text;continue;}art.draw_glyph(color,ch,x,y);x+=int(w);}
}
}
