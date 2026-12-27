#include "radio_queue.h"
#include <cassert>
#include <cstdio>
using namespace port3ds;
int main(){RadioQueue q;SoundEvent e[4];e[0].id=5;e[1].id=1300;e[1].line=7;e[1].duration=2000;e[1].serial=1;e[2].id=6;e[3].id=1301;e[3].line=8;e[3].duration=1000;e[3].serial=2;
auto len=[](unsigned id){return id==1300?3000u:0u;};
assert(q.take(e,4)==2 && e[0].id==5 && e[1].id==6);
auto* l=q.next(1000000,false,len);assert(l && l->line==7 && q.speaking());
assert(!q.next(3900000,false,len) && q.speaking());          // The next one waits.
assert(!q.next(6000000,true,len) && !q.next(6050000,false,len) && q.speaking()); // Pause does not eat the voice.
l=q.next(6200000,false,len);assert(l && l->line==8 && l->duration==1000 && q.heard(2) && !q.heard(1)); // No voice: its written length.
assert(!q.next(7200000,false,len) && !q.speaking());q.clear();assert(!q.heard(2));
puts("Mission lines wait, survive pause and keep their words until the voice ends PASS");}
