#include "frame_pacer.h"
#include <cassert>
#include <cstdio>
int main() {
    port3ds::FramePacer pacer;
    assert(pacer.needs_sync(100,100));pacer.began(101,101);
    // The wait loop runs while too_soon(): before the first frame it must end
    // after one sync (needs_sync stays true then, which hung the first frame).
    {port3ds::FramePacer fresh;assert(fresh.needs_sync(5,5,2) && !fresh.too_soon(5,5,2));fresh.began(5,5);assert(fresh.too_soon(6,6,2) && !fresh.too_soon(7,7,2));}
    assert(pacer.needs_sync(101,101)); // A fast frame must wait.
    assert(pacer.needs_sync(102,101)); // Both displays must advance.
    assert(!pacer.needs_sync(102,102)); // Work already consumed a refresh.
    pacer.began(102,102);assert(pacer.needs_sync(102,102));
    assert(!pacer.needs_sync(106,106)); // A slow frame must not add another wait.
    pacer.began(0xffffffffu,0xffffffffu);assert(!pacer.needs_sync(0,0));
    // Simulate busy/idle CPU work: only one submission per observed pair of
    // display refreshes, including work spanning several display intervals.
    unsigned submissions=0,previous=0;
    port3ds::FramePacer model;model.began(0,0);
    for(unsigned time=0;time<1200;++time) {
        unsigned refresh=time/20;
        if(!model.needs_sync(refresh,refresh)) {
            assert(refresh>previous);previous=refresh;
            ++submissions;model.began(refresh,refresh);
            if(submissions%3==0)time+=43;
        }
    }
    assert(submissions>20 && submissions<60);
    // Interval 2: an even 30 FPS cap that still never waits after slow work.
    port3ds::FramePacer half;half.began(10,10);
    assert(half.needs_sync(11,11,2));
    assert(half.needs_sync(12,11,2)); // Both displays must advance twice.
    assert(!half.needs_sync(12,12,2));
    assert(!half.needs_sync(17,17,2));
    half.began(0xffffffffu,0xffffffffu);assert(half.needs_sync(0,0,2));assert(!half.needs_sync(1,1,2));
    unsigned paced=0,last=0;port3ds::FramePacer even;even.began(0,0);
    for(unsigned refresh=1;refresh<=120;++refresh)
        if(!even.needs_sync(refresh,refresh,2)){assert(refresh-last>=2);last=refresh;++paced;even.began(refresh,refresh);}
    assert(paced==60);
    std::puts("Display pacing / fast-frame cap / missed refresh / dual-screen / wrap / 30 FPS interval PASS");
}
