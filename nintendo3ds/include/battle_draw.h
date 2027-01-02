#pragma once
#include "graphics.h"
#include "menu_draw.h"
#include "selection_draw.h"
#include "command_grid.h"
#include "tactics.h"
#include "speech_text.h"
namespace port3ds {
// Icon of the "more" button: the red arrow of the menus instead of game art.
constexpr unsigned next_icon=~1u;
// Orders of the command card that the option lists do not offer.
constexpr unsigned order_gather=79,order_repair=34,order_return=90,order_hold=107;
// Overlays of the top screen. World marks follow the camera and the zoom.
inline void draw_oval(float x,float y,float rx,float ry,unsigned color){
 constexpr int parts=40;constexpr float step=6.2831853f/parts;
 for(int i=0;i<parts;++i){const float a=i*step,b=a+step;
  C2D_DrawTriangle(x,y,color,x+std::cos(a)*rx,y+std::sin(a)*ry,color,x+std::cos(b)*rx,y+std::sin(b)*ry,color,0);}
}
inline void draw_marks(const std::vector<Tactics::Mark>& marks,float cx,float cy,int width,int height){
 using M=Tactics::Mark;
 for(auto& m:marks){
  const float x=m.x-cx,y=m.y-cy;
  switch(m.kind){
  case M::disc:draw_oval(x,y,m.w,m.w,(m.color&0xffffffu)|39u<<24);
  // fall through
  case M::ring:{
   if(x+m.w<0 || y+m.w<0 || x-m.w>width || y-m.w>height)break;
   const int parts=std::max(12,std::min(72,m.w/3));const float step=6.2831853f/parts;
   for(int i=0;i<parts;++i){
    if(m.kind==M::ring && i%2)continue;
    const float a=i*step,b=a+step;
    C2D_DrawLine(x+std::cos(a)*m.w,y+std::sin(a)*m.w,m.color,x+std::cos(b)*m.w,y+std::sin(b)*m.w,m.color,1,0);
   }
   break;
  }
  case M::field:if(x+m.w>0 && y+m.h>0 && x-m.w<width && y-m.h<height)draw_oval(x,y,m.w,m.h,m.color);break;
  case M::line:{
   const float dx=m.w-m.x,dy=m.h-m.y,len=std::hypot(dx,dy);
   if(len<1)break;
   for(float d=0;d<len;d+=10){
    const float e=std::min(len,d+6),ax=x+dx*d/len,ay=y+dy*d/len;
    if(ax>-10 && ay>-10 && ax<width+10 && ay<height+10)C2D_DrawLine(ax,ay,m.color,x+dx*e/len,y+dy*e/len,m.color,1.2f,0);
   }
   break;
  }
  case M::area:C2D_DrawRectSolid(x,y,0,m.w,m.h,m.color);break;
  case M::frame:
   C2D_DrawRectSolid(x,y,0,m.w,1,m.color);C2D_DrawRectSolid(x,y+m.h-1,0,m.w,1,m.color);
   C2D_DrawRectSolid(x,y,0,1,m.h,m.color);C2D_DrawRectSolid(x+m.w-1,y,0,1,m.h,m.color);break;
  default:break;
  }
 }
}
// Build cells around the site, fading out over two tiles.
inline void draw_site_grid(const PlacementView& p,float cx,float cy){
 for(int side=0;side<2;++side){
  const int from=(side?p.y:p.x)-64,length=(side?p.height:p.width)+128;
  const int cross=(side?p.x:p.y)-64,span=(side?p.width:p.height)+128;
  for(int line=0;line<=length;line+=32)for(int at=0;at<span;at+=16){
   const int off=std::max({0,64-line,line-(length-64),64-at-8,at+8-(span-64)});
   const unsigned color=0xffdcb9u|unsigned(std::max(4,100-off*3/2))<<24;
   if(side)C2D_DrawRectSolid(cross+at-cx,from+line-cy,0,16,1,color);
   else C2D_DrawRectSolid(from+line-cx,cross+at-cy,0,1,16,color);
  }
 }
}
// A red square closes in on the attacked spot, then a dot keeps blinking.
inline void draw_alert(UiRect r,float x,float y,unsigned age){
 const unsigned red=ink::rgb(0xff3020);
 auto put=[&](float ax,float ay,float w,float h){
  const float x0=std::max(float(r.x),ax),y0=std::max(float(r.y),ay),x1=std::min(float(r.x+r.w),ax+w),y1=std::min(float(r.y+r.h),ay+h);
  if(x1>x0 && y1>y0)C2D_DrawRectSolid(x0,y0,0,x1-x0,y1-y0,red);
 };
 if(age<72){const float s=3+(72-age)*20/72;put(x-s,y-s,2*s,1);put(x-s,y+s,2*s+1,1);put(x-s,y-s,1,2*s);put(x+s,y-s,1,2*s);}
 if(age/6%2==0)put(x-1,y-1,3,3);
}
inline void draw_labels(const std::vector<Tactics::Mark>& marks,float cx,float cy,float zoom,C2D_TextBuf text){
 using M=Tactics::Mark;
 for(auto& m:marks){
  if(m.kind!=M::bar && m.kind!=M::label)continue;
  const float x=std::round((m.x-cx)*zoom),y=std::round((m.y-cy)*zoom);
  if(m.kind==M::bar){
   // The site is drawn smaller; the bar stays centred above it.
   const float left=std::round((m.x+m.w/2.f-cx)*zoom)-m.w/2.f;
   if(left+m.w>0 && left<400 && y>-4 && y<240){fill(left,y,m.w,4,ink::rgb(0x081129));fill(left+1,y+1,m.h,2,m.color);}
   continue;
  }
  if(x<-60 || x>460 || y<22 || y>240)continue;
  const float w=ui_width(text_scratch(),m.text.c_str(),.4f);
  fill(x-w/2-3,y,w+6,12,ink::rgb(0x030712,173));ui_text(text,m.text.c_str(),x,y,.4f,m.color,true);
 }
}
inline void shadow_text(C2D_TextBuf text,const char* s,float x,float y,float size,unsigned color,bool raw=false){
 ui_text(text,s,x+1,y+1,size,ink::rgb(0),false,raw);ui_text(text,s,x,y,size,color,false,raw);
}
// The black box with a red edge that explains a command.
inline void draw_tip(const Tactics::Tip& tip,Graphics& graphics,const Engine& engine,C2D_TextBuf text,int bottom){
 if(tip.empty())return;
 constexpr float size=.46f;constexpr int step=14;
 float width=0;for(auto& l:tip.lines)width=std::max(width,ui_width(text_scratch(),l.c_str(),size));
 std::string values[3];float row=0;
 for(int i=0;i<3;++i){
  if(!tip.cost[i] && !(i==2 && tip.half_supply))continue;
  values[i]=std::to_string(tip.cost[i])+(i==2 && tip.half_supply?".5":"");row+=27+ui_width(text_scratch(),values[i].c_str(),size);
 }
 const char* hint=tip.automatic?"SELECT: automatic on / off":nullptr;
 if(hint)width=std::max(width,ui_width(text_scratch(),hint,.4f));
 const int w=int(std::min(384.f,std::max(width,row)+16)),h=9+step*int(tip.lines.size())+(row>0?step+3:0)+(hint?step-1:0);
 const int x=(400-w)/2,y=bottom-h;
 fill(x,y,w,h,ink::rgb(0xa51b12));fill(x+1,y+1,w-2,h-2,ink::rgb(0));
 int at=y+4;
 for(auto& l:tip.lines){ui_limited(text,l.c_str(),x+8,at,size,w-14,1,&l==&tip.lines.front()?ink::text:ink::rgb(0xc1c6f6));at+=step;}
 if(row>0){
  float left=x+8;
  for(int i=0;i<3;++i)if(!values[i].empty()){
   graphics.ui_image(engine.resource_icon(i),left,at+1,1,engine);
   ui_text(text,values[i].c_str(),left+17,at,size,tip.short_of[i]?ink::rgb(0xff5040):ink::rgb(0xc1c6f6));
   left+=27+ui_width(text_scratch(),values[i].c_str(),size);
  }
  at+=step+2;
 }
 if(hint)ui_text(text,hint,x+8,at,.4f,ink::value);
}
// Idle workers, production and army in the upper left corner, or under the
// portrait of a speaker; control groups at the lower edge.
inline void draw_management(const Tactics& tactics,const Engine& engine,Graphics& graphics,C2D_TextBuf text,int top=3){
 const auto& g=tactics.gameplay();const auto& c=tactics.counts();
 int left=4;
 auto add=[&](const std::string& s,unsigned color,int icon=-1){
  if(icon>=0){graphics.ui_image(engine.command_icon(unsigned(icon)),left,top+1,.36f,engine);left+=16;}
  shadow_text(text,s.c_str(),left,top,.46f,color);
  left+=int(ui_width(text_scratch(),s.c_str(),.46f))+10;
 };
 const auto yellow=ink::rgb(0xf0d050),normal=ink::rgb(0xc1c6f6);
 const unsigned race=engine.snapshot(false,false).human_race;
 if(g[Gameplay::Idle] && c.idle_workers)add(std::to_string(c.idle_workers),yellow,race==0?41:race==2?64:7);
 if(g[Gameplay::Overview] && c.producers)add("Prod "+std::to_string(c.idle_production)+" idle",c.idle_production?yellow:normal);
 if(g[Gameplay::IdleArmy] && c.idle_army)add("Army "+std::to_string(c.idle_army),yellow);
 if(g[Gameplay::Groups]){
  int x=4;
  for(unsigned i=0;i<4;++i)if(const unsigned n=engine.group_size(i)){
   const auto s=std::to_string(n);const int w=int(ui_width(text_scratch(),s.c_str(),.42f))+20;
   // The D-pad direction that recalls this group.
   for(int pass=1;pass>=0;--pass){
    const auto color=pass?ink::rgb(0):yellow;
    if(i==0)for(int k=0;k<4;++k)fill(x+7-k+pass,227+k+pass,2*k+1,1,color);
    else if(i==2)for(int k=0;k<4;++k)fill(x+4+k+pass,229+k+pass,7-2*k,1,color);
    else for(int k=0;k<4;++k)fill((i==1?x+9-k:x+5+k)+pass,230-k+pass,1,2*k+1,color);
   }
   shadow_text(text,s.c_str(),x+15,224,.42f,normal);x+=w+3;
  }
 }
}
inline void draw_notices(const Tactics& tactics,std::uint64_t now,C2D_TextBuf text){
 int y=203;unsigned i=0;
 for(auto& n:tactics.notices()){
  if(i==3 || now>=n.until)break;
  if(n.quiet)continue;
  const int w=std::min(200,int(ui_width(text_scratch(),n.title.c_str(),.44f))+15);
  fill(4,y,w,15,ink::rgb(0x060b17));fill(4,y,2,15,i?ink::rgb(0x5978ae):ink::rgb(0xedb842));
  ui_limited(text,n.title.c_str(),11,y+1,.44f,w-10,1,ink::rgb(0xc1c6f6));y-=17;++i;
 }
}
// Slot that calls every building "of one kind" to work, drawn over a command.
inline void draw_cue(const Tactics::Cue& cue,int x,int y,int w,int h,C2D_TextBuf text){
 if(cue.automatic)fill(x+2,y+h-4,w-4,2,ink::rgb(0x74ef4a));
 if(cue.cooldown<=0 || cue.peak<=0)return;
 const int part=h*cue.cooldown/cue.peak;
 fill(x,y+h-part,w,part,ink::rgb(0x071328,142));
 ui_text(text,std::to_string((cue.cooldown+999)/1000).c_str(),x+w/2.f,y+h/2.f-8,.5f,ink::rgb(0xffffff),true);
}
// Minerals, gas and supply against the right edge. Room is kept by the number
// of digits, so the row does not tremble while the values run.
inline void draw_resources(const Engine& engine,Graphics& graphics,C2D_TextBuf text,const int* values,const char* supply){
 constexpr float size=.46f;
 float right=397;
 for(int i=2;i>=0;--i){
  const std::string value=i==2?std::string(supply):std::to_string(values[i]);
  std::string room=value;for(char& c:room)if(c>='0' && c<='9')c='0';
  const float x=std::floor(right-std::max(ui_width(text_scratch(),room.c_str(),size),ui_width(text_scratch(),value.c_str(),size)));
  shadow_text(text,value.c_str(),x,3,size,ink::rgb(0x50ff50));
  graphics.ui_image(engine.resource_icon(unsigned(i)),x-17,4,1,engine);
  right=x-17-9;
 }
}
// A mission message or a tip: the speaker in the upper left corner and white
// words beside it, one by one, over the open battlefield.
struct RadioView {
 SpeechText words;
 unsigned serial=0;std::uint64_t since=0;float duration=0;
 static constexpr float size=.48f;static constexpr int step=15,rows=4;
 static int left(bool face){return face?74:8;}
 void set(const std::string& value,unsigned id,bool face,unsigned frames,std::uint64_t now){
  if(!words.empty() && id==serial)return;
  serial=id;since=now;
  // "Raynor\nLet's go": the name and the first words share a line.
  std::string line=lang::say(value);
  if(lang::current() && !value.compare(0,14,"TIP\nCircle Pad"))
   line="PATARIMAS\nCircle Pad judina žymeklį. A pasirenka arba įsako, B atšaukia. SELECT pasirenka vienetus ekrane, R+X – armiją, R+Y – darbininkus.";
  const auto name=line.find('\n');
  if(name!=std::string::npos && name && name<=32){
   auto body=line.find_first_not_of(" \n",name);
   const auto label=line.substr(0,line[name-1]==':'?name-1:name);
   line=label+": "+(body==std::string::npos?std::string():line.substr(body));
  }
  std::replace(line.begin(),line.end(),'\n',' ');
  words.wrap(line,float(392-left(face)),[](const char* s){return ui_width(text_scratch(),s,size,true);});
  duration=face?std::max(1.2f,frames*.042f):0;  // Tips are read, not heard.
 }
 void clear(){words.clear();}
 void draw(bool face,std::uint64_t now,C2D_TextBuf text)const{
  if(words.empty())return;
  const float interval=std::max(.001f,duration*.92f/words.words),time=(now-since)/1000000.f;
  const unsigned count=duration>0?words.shown(time,interval):words.words;
  const float scroll=duration>0?words.scroll(time,interval,rows):0;
  const int x=left(face),y=4;
  if(scroll>0)clip_to({0,y,400,rows*step+2},400);
  for(int i=0;i<int(words.lines.size());++i){
   const float at=y+(i-scroll)*step;
   if(at<=y-step || (duration>0 && at>=y+rows*step))continue;
   const auto line=words.visible(i,count);
   if(!line.empty())shadow_text(text,line.c_str(),x,at,size,ink::rgb(0xffffff),true);
  }
  if(scroll>0)clip_off();
 }
};
// The two buttons above the minimap, pixel for pixel as in the Mac console.
inline void draw_map_icon(HudLayout::Rect r,bool alliance,bool active,bool pressed,bool enabled){
 static const char* const peaks[]={
  "          ###               ",
  "         #***#              ",
  "        #*****#    ###      ",
  "       #**##***#  #***#     ",
  "      #**#  #***##*****#    ",
  "     #**#    #***#++#***#   ",
  "    #**#   o  #ooo#+ #ooo#  ",
  "   #oo#   oo+  #ooo#  #ooo# ",
  "  #oo#   ooo++  #ooo#  #oo# ",
  " #oo#   oooo+++  #ooo#  #o# ",
  "#oooooooooooooooooooooooooo#",
  " #++++++++++++++++++++++++# ",
  "  ########################  "};
 static const char* const hands[]={
  " #####     #######     ##### ",
  "#*****#####*******#####*****#",
  "#ooo*#****#ooooooo#***#*oooo#",
  "#ooo*#oo##oooo####oooo#*oooo#",
  "#ooo*#o#ooo##*****#ooo#*oooo#",
  "#ooo*#oo###*ooooooo#oo#*oooo#",
  "#ooo*#ooo#oooo#ooooo#o#*oooo#",
  "#ooo*#o##oo#ooo#ooooo##*oooo#",
  "#ooo*##**#oo#ooo#ooo# #*oooo#",
  "#o*o*##oo*#oo#ooo###  #*oo*o#",
  " ##### #oo*#oo###      ##### ",
  "        #oo*###              ",
  "         ###                 "};
 const auto* art=alliance?hands:peaks;
 const int x=r.x+(r.w-int(std::strlen(art[0])))/2,y=r.y+(r.h-13)/2;
 for(int j=0;j<13;++j)for(int i=0;art[j][i];){
  const char c=art[j][i];int n=1;while(art[j][i+n]==c)++n;
  if(c!=' '){
   const unsigned color=c=='#'?0x06070b:!enabled?(c=='+'?0x24272c:c=='*'?0x5c626c:0x40454d):c=='+'?0x735221:
    c=='*'?(pressed?0xffffff:active?0xfff79c:0xe6ebff):pressed?0xffef62:active?0xffcb32:0x97a0b7;
   fill(x+i,y+j,n,1,ink::rgb(color));
  }
  i+=n;
 }
 hud_edge({r.x,r.y,r.w,r.h},pressed);
}
// Touchable card while nothing is selected.
constexpr unsigned quick_count=4;
inline UiRect quick_cell(unsigned i){return {122+int(i%2)*92,32+int(i/2)*50,90,42};}
inline int quick_hit(int x,int y){for(unsigned i=0;i<quick_count;++i)if(quick_cell(i).hit(x,y))return int(i);return -1;}
inline void draw_quick_card(C2D_TextBuf text,int pressed){
 static const char* names[quick_count][2]={{"Select all","SELECT"},{"Army","R + X"},{"Workers","R + Y"},{"Event","SELECT + B"}};
 for(unsigned i=0;i<quick_count;++i){
  const auto c=quick_cell(i);
  hud_edge(c,pressed==int(i));
  ui_text(text,names[i][0],c.x+c.w/2.f,c.y+4,.46f,ink::rgb(0xffffff),true);
  ui_text(text,names[i][1],c.x+c.w/2.f,c.y+21,.38f,ink::rgb(0xf0d050),true);
 }
}
inline void draw_cargo(const Tactics::Passenger& p,HudLayout::Rect c,Graphics& graphics,const Engine& engine){
 graphics.ui_image(engine.command_icon(p.icon),c.x+5,c.y+1,.68f,engine);
 hud_edge({c.x,c.y,c.w,c.h},p.leaving);
}
}
