// Lithuanian: lookups, letters that every font can show, and button widths.
#include "frontend.h"
#include "pause_menu.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <sstream>
using namespace port3ds;
static int advance(unsigned code,bool large){
 #include "../art/menu-font.h"
 if(code>=32 && code<127)return advances[large][code-32];
 for(int i=0;extra[i];++i)if(extra[i]==code)return advances[large][95+i];
 return -1;
}
static int width(const std::string& english,bool large){
 const std::string s=lang::shown(english.c_str());int w=0;
 for(std::size_t i=0;i<s.size();){
  unsigned c=static_cast<unsigned char>(s[i++]);
  if(c>=224){c=(c&15)<<12|(s[i]&63)<<6|(s[i+1]&63);i+=2;}else if(c>=192)c=(c&31)<<6|(s[i++]&63);
  const int a=advance(c,large);if(a<0)return -1;w+=a;
 }
 return w;
}
static void check(const MenuPage& p){
 for(auto& w:p.items)if(w.kind==Widget::button || w.kind==Widget::control || w.kind==Widget::tab){
  // A tab may set its letters one pixel closer.
  const int n=width(w.label,false)-(w.kind==Widget::tab?int(w.label.size())-1:0);
  if(width(w.label,false)<0 || n>w.box.w){std::printf("page %d: \"%s\" is %d wide in %d\n",p.key,lang::shown(w.label.c_str()),n,w.box.w);assert(false);}
 }
 if(!p.title.empty())assert(width(p.title,true)>0 && width(p.title,true)<300);
}
int main(int argc,char** argv){
 assert(argc==2);
 const std::string campaign=std::string(argv[1])+"/campaign/";
 assert(lang::tr("Save Game")=="Save Game" && lang::say("Raynor has been killed.")=="Raynor has been killed.");
 lang::spoken().path=campaign+"lithuanian.txt";
 lang::current()=1;
 assert(lang::tr("Kills: 12")=="Nukauta: 12" && lang::tr("SCV  (S)")=="SCV  (S)" && lang::tr("Gather  (G)")=="Rinkti  (G)");
 assert(lang::tr("Spawning Pool complete")=="Spawning Pool: baigta" && lang::tr("Psionic Storm (75 energy)")=="Psionic Storm (energijos: 75)");
 assert(lang::tr("Terran - Episode IV")=="Teranai – IV epizodas" && lang::tr("Hydralisk Requires:")=="Hydralisk – reikia:");
 assert(!std::strcmp(lang::shown("Loading 45%"),"Kraunama 45%") && !std::strcmp(lang::shown("My own save"),"My own save"));
 // Every letter of the dictionary has a glyph in the menu font.
 for(auto& e:lang::lithuanian()){
  std::string text;for(char c:e.second)if(c!='@')text+=c;
  if(width(text,true)<0){std::printf("no glyph: %s\n",e.second.c_str());assert(false);}
 }
 // Buttons, tabs and titles of all windows.
 Settings settings;settings.language=1;
 PauseMenu pause;PauseMenu::Context context;context.players={1,2,3};
 using P=PauseMenu::Page;
 for(P page:{P::system,P::alliances,P::mission,P::surrender,P::leaving,P::dev,P::result,P::saves}){pause.page=page;check(pause.build(settings,context));}
 pause.options.begin(settings,0);pause.page=P::options;
 for(int tab=0;tab<5;++tab){pause.options.act(settings,{MenuPage::tab_id+tab,0});check(pause.build(settings,context));}
 Frontend f;f.options.language=1;f.base=std::string(argv[1])+"/maps";
 using D=Frontend::Dialog;
 for(D d:{D::none,D::exit,D::error,D::map_list,D::campaign_missions})if(d!=D::campaign_missions){f.dialog=d;check(f.build());}
 f.dialog=D::lobby;f.preview.valid=true;f.preview.players=4;
 for(int tab=0;tab<3;++tab){f.lobby_tab=tab;check(f.build());}
 // Stories, places and briefings of all missions.
 unsigned texts=0;
 auto known=[&](const std::string& s){std::string out;if(s.find_first_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ")==std::string::npos)return;
  if(!lang::spoken().find(lang::text_key(s),out) || out.empty()){std::printf("untranslated: %.80s\n",s.c_str());assert(false);}++texts;};
 for(unsigned i=0;i<campaign::count;++i){
  auto read=[&](const char* end){std::ifstream in(campaign+campaign::missions[i].key+end,std::ios::binary);std::string s((std::istreambuf_iterator<char>(in)),{});return s;};
  known(read(".intro"));
  std::istringstream places(read(".location"));for(std::string l;std::getline(places,l);)known(l);
  std::string page;for(char c:read(".brief")+"\f")if(c=='\f'){known(page);page.clear();}else page+=c;
 }
 std::printf("%u campaign texts, %u labels, every letter and button width PASS\n",texts,unsigned(lang::lithuanian().size()));
}
