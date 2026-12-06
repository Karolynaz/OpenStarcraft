#include "game_screen.h"
namespace bwgame { namespace ui {
void log_str(a_string s) { fwrite(s.data(), s.size(), 1, stdout); }
void fatal_error_str(a_string s) { fprintf(stderr, "%s\n", s.c_str()); std::terminate(); }
}}
int main(int argc,char**argv){
  pc::Assets a; if(!a.init(argv[1]))return 1;
  auto p=pc::load_pcx(a.load,argv[2]); printf("%dx%d\n",p.width,p.height);
  int x0=atoi(argv[3]),y0=atoi(argv[4]),n=atoi(argv[5]);
  SDL_Surface* s=SDL_CreateRGBSurfaceWithFormat(0,n,n,32,SDL_PIXELFORMAT_ARGB8888);
  auto* px=(uint32_t*)s->pixels;
  for(int y=0;y<n;++y)for(int x=0;x<n;++x){auto c=p.palette[p.at(std::min(p.width-1,x0+x),std::min(p.height-1,y0+y))];px[y*n+x]=0xff000000u|c.r<<16|c.g<<8|c.b;}
  SDL_SaveBMP(s,argv[6]);
}
