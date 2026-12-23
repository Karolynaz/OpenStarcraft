// Campaign opponents: burrowed ambushes, idle burrowing, Lurkers and mining.
#include "engine.h"
#include "bwgame.h"
#include <cassert>
#include <cstdio>
#include <vector>
#undef NDEBUG
#include <assert.h>
using namespace bwgame;
using namespace port3ds;

struct Mission {
	Engine e;
	state* st;
	std::unique_ptr<state_functions> f;
	Mission(const std::string& root,const char* key){
		const auto& m=campaign::missions[campaign::key_index(key)];
		const auto map=root+"/campaign/"+m.key+".chk";
		if(!e.load(root.c_str(),map.c_str(),Scenario(m.scenario))){fprintf(stderr,"%s\n",e.error());std::abort();}
		st=const_cast<state*>(static_cast<const state*>(e.native_state()));
		f=std::make_unique<state_functions>(*st);
	}
	void run(int frames){while(frames--)if(!e.tick()){fprintf(stderr,"%s\n",e.error());std::abort();}}
	std::vector<unit_t*> burrowed(int owner,UnitTypes type){
		std::vector<unit_t*> r;
		for(auto* u:ptr(st->player_units[owner]))if(!f->unit_dying(u) && f->unit_is(u,type) && f->u_burrowed(u))r.push_back(u);
		return r;
	}
	unit_t* place(UnitTypes type,xy pos,int owner=0){return f->trigger_create_unit(f->get_unit_type(type),pos,owner);}
};

int main(int argc,char** argv){
	assert(argc==2);
	const std::string root=argv[1];
	{
		Mission m(root,"terran02");
		auto hidden=m.burrowed(4,UnitTypes::Zerg_Zergling);
		assert(hidden.size()==13);
		m.run(200);
		assert(m.burrowed(4,UnitTypes::Zerg_Zergling).size()==13); // nobody near: stay hidden
		auto pos=hidden[0]->sprite->position;
		for(int i=0;i<6;++i)assert(m.place(UnitTypes::Terran_Marine,pos+xy(48+i*10,48)));
		bool rose=false;
		for(int i=0;i<240 && !rose;++i){m.run(1);rose=m.burrowed(4,UnitTypes::Zerg_Zergling).size()<13;}
		assert(rose);
		puts("ambush: hidden zerglings wait, then rise for intruders");
	}
	{
		Mission m(root,"protoss02");
		const auto before=m.burrowed(6,UnitTypes::Zerg_Hydralisk).size();
		m.run(1200);
		assert(m.burrowed(6,UnitTypes::Zerg_Hydralisk).size()>before);
		for(auto* u:ptr(m.st->player_units[6]))assert(!(m.f->ut_worker(u) && m.f->u_burrowed(u)));
		puts("idle: resting zerg dig in, drones keep working");
	}
	{
		Mission m(root,"expterran08");
		m.run(48);
		// A surfaced Lurker has no attack of its own.
		auto* home=m.burrowed(4,UnitTypes::Zerg_Lurker).at(0);
		auto* lurker=m.place(UnitTypes::Zerg_Lurker,home->sprite->position,4);
		auto* marine=m.place(UnitTypes::Terran_Marine,home->sprite->position+xy(96,0));
		assert(lurker && marine);
		bool burrowed=false;
		for(int i=0;i<200 && !burrowed;++i){m.run(1);burrowed=m.f->u_burrowed(lurker);}
		assert(burrowed);
		puts("lurker: burrows to attack");
	}
	{
		Mission m(root,"expzerg08"); // Terran slot 6 also owns drones
		m.run(2400);
		int workers=0,idle=0;
		for(auto* u:ptr(m.st->player_units[6]))if(m.f->ut_worker(u) && m.f->u_completed(u) && !m.f->unit_dying(u)){
			++workers;
			if(u->order_type->id==Orders::PlayerGuard || u->order_type->id==Orders::Guard)++idle;
		}
		printf("mining: %d workers, %d idle\n",workers,idle);
		assert(workers>=15 && idle<=1);
	}
	puts("PASS");
}
