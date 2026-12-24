#include "redraw_gate.h"
#undef NDEBUG
#include <cassert>
#include <cstdio>
using namespace port3ds;
int main(){
    RedrawGate g;RedrawGate::View v;std::uint64_t now=1000000;
    assert(g.frame(v,false,now) && g.panel(v,false,now));
    g.drawn(v,true,now);
    assert(!g.frame(v,false,now+16000) && g.frame(v,true,now+16000));
    assert(g.frame(v,false,now+RedrawGate::idle_us));
    auto moved=v;moved.camera_x=1;
    assert(g.frame(moved,false,now+16000) && !g.panel(moved,false,now+16000) && g.panel(moved,false,now+40000));
    auto cursor=v;cursor.cursor_y=3;
    assert(g.frame(cursor,false,now+1) && !g.panel(cursor,false,now+40000));
    auto menu=v;menu.panel=7;assert(g.frame(menu,false,now+1) && g.panel(menu,false,now+1));
    // One idle second at 60 Hz with 24 ticks: every tick is shown, once.
    unsigned frames=0,panels=0,shown=0;std::uint64_t last=~0ull;g.reset();
    for(unsigned i=0;i<60;++i){
        now+=16667;v.revision=i*24/60;
        if(!g.frame(v,false,now))continue;
        const bool p=g.panel(v,false,now);g.drawn(v,p,now);++frames;panels+=p;
        if(last!=v.revision){last=v.revision;++shown;}
    }
    assert(shown==24 && frames==24 && panels>=12 && panels<=24);
    std::printf("redraw gate: PASS (%u frames, %u panels in 60 refreshes)\n",frames,panels);
}
