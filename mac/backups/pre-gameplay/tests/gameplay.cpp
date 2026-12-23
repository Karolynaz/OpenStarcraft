// Desktop engine checks. Use an isolated directory for journals and saves.
#include "engine.h"
#include <cassert>
#include <cstdio>
using namespace port3ds;

static void duel(const char* root, const std::string& map, int level, int a, int b, unsigned start) {
	MatchSetup m;
	m.enabled=m.observer=true;
	m.start_slot=start;
	m.races[0]=a;
	m.races[1]=b;
	m.side_difficulty[0]=m.side_difficulty[1]=level;
	m.difficulty=AiDifficulty(level);
	Engine e;
	assert(e.load(root,map.c_str(),Scenario::ai_battle,&m));
	for(unsigned i=0;i<36000;++i) {
		assert(e.tick());
		if(i%24==0 && e.snapshot().winner>=0)break;
	}
	auto s=e.snapshot();
	std::printf("%s start%u level%d %d vs %d frame%u winner%d\n",map.c_str(),start,level,a,b,e.frame(),s.winner);
	std::fflush(stdout);
	assert(s.winner>=0);
}

int main(int argc,char** argv) {
	assert(argc==3);
	const char* root=argv[1];
	const std::string maps=std::string(root)+"/maps/", tmp=std::string(argv[2])+"/";
	Engine e;
	MatchSetup setup;
	setup.enabled=true;
	setup.difficulty=AiDifficulty::medium;
	setup.minerals=200;
	setup.start_slot=1;
	setup.pace=1;
	for(unsigned i=0;i<8;++i)setup.races[i]=(i+1)%3;
	assert(e.load(root,(maps+"Original/StarCraft/(8)The Hunters.scm").c_str(),Scenario::versus_ai,&setup));
	assert(e.start_recording((tmp+"journal").c_str()));
	assert(!e.request_help(320,320));
	for(int i=1;i<=12000;++i) {
		assert(e.tick());
		if(i==100)assert(e.set_alliance(1,true));
		if(i==6000)assert(e.request_help(1536,1536)>0);
		if(i==8000)assert(e.set_alliance(1,false));
		if(i!=6500 && i!=12000)continue;
		SaveView view;
		assert(e.save_game((tmp+"match").c_str(),view));
		Engine restored;
		assert(restored.load_save(root,(tmp+"match").c_str(),(tmp+"journal2").c_str(),(tmp+"map").c_str(),view));
		assert(e.state_digest()==restored.state_digest());
		std::printf("Eight players, frame %u restored\n",e.frame());
	}
	for(unsigned start:{0u,1u})for(auto map:{"probe.scx","Original/StarCraft/(4)Lost Temple.scm"})
		for(int level:{1,0})for(int a:{1,2,0})for(int b:{0,2,1})duel(root,maps+map,level,a,b,start);
}
