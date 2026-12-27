#include "command_grid.h"
#include <cassert>
#include <cstdio>
int main(){using port3ds::CommandGrid;
 for(unsigned n=1;n<=9;++n)for(unsigned i=0;i<n;++i){auto c=CommandGrid::cell(i);assert(CommandGrid::hit(c.x,c.y,n)==int(i));assert(CommandGrid::hit(c.x+35,CommandGrid::badge_y(i)+11,n)==int(i));for(unsigned d=0;d<4;++d)assert(CommandGrid::move(i,d,n)<n);}
 assert(CommandGrid::cell(0).y==28 && CommandGrid::badge_y(0)==55);
 assert(CommandGrid::cell(4).y==81 && CommandGrid::badge_y(4)==108);
 assert(CommandGrid::hit(119,80,9)==-1 && CommandGrid::hit(119,81,9)==4);
 assert(CommandGrid::cell(3).x==230 && CommandGrid::cell(4).x==119 && CommandGrid::cell(8).x==267);
 assert(CommandGrid::hit(118,28,9)==-1 && CommandGrid::hit(155,28,9)==-1);assert(CommandGrid::move(3,2,9)==7 && CommandGrid::move(8,0,9)==3);
 puts("Figma 4+5 cells, badges/touch bounds and uneven-row D-pad navigation PASS");
}
