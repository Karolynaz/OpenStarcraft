#pragma once
#include "menu_page.h"
#include "letters.h"
#include <citro2d.h>
#include <array>
#include <cstring>
#include <string>
namespace port3ds {
inline void ui_text(C2D_TextBuf buf,const char* text,float x,float y,float size,unsigned color,bool center=false,bool raw=false){
 UiString t;t.parse(buf,text,raw);if(center)x-=t.width(size)/2;t.draw(x,y,size,color);
}
// A piece of a text that was translated as a whole.
inline void ui_line(C2D_TextBuf buf,const char* text,float x,float y,float size,unsigned color){ui_text(buf,text,x,y,size,color,false,true);}
inline void ui_centered(C2D_TextBuf buf,const char* value,UiRect r,float size,unsigned color){
 UiString t;t.parse(buf,value);float h=0;const float w=t.width(size,&h);
 t.draw(r.x+(r.w-w)/2,r.y+(r.h-h)/2+1.5f,size,color);
}
inline void ui_border(UiRect r,unsigned color){C2D_DrawLine(r.x,r.y,color,r.x+r.w,r.y,color,1,0);C2D_DrawLine(r.x,r.y+r.h,color,r.x+r.w,r.y+r.h,color,1,0);C2D_DrawLine(r.x,r.y,color,r.x,r.y+r.h,color,1,0);C2D_DrawLine(r.x+r.w,r.y,color,r.x+r.w,r.y+r.h,color,1,0);}
inline C2D_TextBuf text_scratch(){static C2D_TextBuf buf=C2D_TextBufNew(256);return buf;}
// Fit readable text by ellipsis/line limits, keeping the font size fixed.
inline float ui_width(C2D_TextBuf buf,const char* value,float size,bool raw=false){C2D_TextBufClear(buf);UiString t;t.parse(buf,value,raw);return t.width(size);}
inline bool ui_fits(const char* value,float size,float width){return ui_width(text_scratch(),value,size)<=width;}
// Measure each word once. Split an overlong word on the first line and
// reserve room for the ellipsis on the final line.
template<class Emit>
void ui_wrap(C2D_TextBuf measure,const char* value,float size,float width,unsigned lines,Emit emit){
 const float space=ui_width(measure," ",size);
 for(unsigned row=0;row<lines && *value;++row){
  while(*value==' ' || *value=='\n' || *value=='\r')++value;
  if(!*value)break;
  char line[160]{};
  unsigned used=0;
  float used_width=0;
  while(*value && *value!='\n' && *value!='\r'){
   char word[151]{};
   unsigned length=0;
   while(value[length] && value[length]!=' ' && value[length]!='\n' &&
         value[length]!='\r' && length<150){word[length]=value[length];++length;}
   if(!length){++value;continue;}
   const float word_width=ui_width(measure,word,size,true);
   if(used && (used_width+space+word_width>width || used+length>=150))break;
   if(used){line[used++]=' ';used_width+=space;}
   if(word_width>width){
    unsigned lo=0,hi=length;
    while(lo<hi){
     unsigned mid=(lo+hi+1)/2;
     const char saved=word[mid];word[mid]=0;
     const bool fits=ui_width(measure,word,size,true)<=width;
     word[mid]=saved;
     if(fits)lo=mid;else hi=mid-1;
    }
    length=std::max(1u,lo);
   }
   std::memcpy(line+used,word,length);
   used+=length;value+=length;used_width+=word_width;
   if(*value!=' ')break;
   while(*value==' ')++value;
  }
  if(row+1==lines && *value){
   do{
    std::memcpy(line+used,"...",4);
    if(ui_width(measure,line,size,true)<=width || !used)break;
    --used;
   }while(true);
  }
  emit(line,row);
 }
}
inline void ui_limited(C2D_TextBuf buf,const char* value,float x,float y,float size,float width,unsigned lines,unsigned color){
 const std::string whole=lang::shown(value);
 ui_wrap(text_scratch(),whole.c_str(),size,width,lines,[&](const char* line,unsigned row){
  ui_line(buf,line,x,y+row*size*30,size,color);
 });
}

class CachedHudText {
 C2D_TextBuf buffer_=nullptr,measure_=nullptr;
 std::array<UiString,6> lines_{};
 unsigned count_=0;
 std::string previous_;int language_=0;
public:
 ~CachedHudText(){if(buffer_)C2D_TextBufDelete(buffer_);if(measure_)C2D_TextBufDelete(measure_);}
 void draw(const char* value,float x,float y,float size,unsigned color,bool centered=false,float width=0){
  if(!buffer_)buffer_=C2D_TextBufNew(width?960:64);
  if(!buffer_)return;
  if(width && !measure_)measure_=C2D_TextBufNew(160);
  if(width && !measure_)return;
  if(previous_!=value || language_!=lang::current()){
   previous_=value;language_=lang::current();
   count_=0;
   C2D_TextBufClear(buffer_);
   auto parse=[&](const char* line,unsigned){
    lines_[count_++].parse(buffer_,line,true);
   };
   const std::string whole=lang::shown(value);
   if(width)ui_wrap(measure_,whole.c_str(),size,width,lines_.size(),parse);
   else parse(whole.c_str(),0);
  }
  for(unsigned i=0;i<count_;++i){
   float w=0,h=0;
   if(centered)w=lines_[i].width(size,&h);
   lines_[i].draw(x-w/2,y+i*size*30-h/2,size,color);
  }
 }
};
}
