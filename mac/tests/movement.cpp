// Compare the movement modes on art/Movement-Test.chk under equal conditions.
//   movement-test DATA MAP [check] [modes]
// Prints travel time, blocked units and the cost of a simulated frame.
#include "engine.h"
#include "bwgame.h"
#include <unistd.h>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <set>
using namespace bwgame;
using namespace port3ds;

static const char* mode_name(unsigned m){return m==0?"classic":m==2?"improved":"modern";}
static unsigned order_code(Orders o){return option_code(OptionKind::order,unsigned(o));}
static std::uint64_t now_us(){return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();}

struct Yard {
	Engine e;
	state* st;
	std::unique_ptr<state_functions> f;
	int x0,y0;
	struct Track { xy pos; unsigned still=0; };
	std::map<unsigned,Track> tracks;
	std::set<unsigned> blocked;
	unsigned blocked_frames=0,ticks=0;
	std::uint64_t cost=0,worst=0;
	Yard(const char* root,const char* map,unsigned mode,int c,int r,unsigned seed,unsigned automation=0,const char* session=nullptr):x0((1+c*42)*32),y0((1+r*24)*32){
		MatchSetup s;
		s.enabled=true;s.game_type=2;
		s.races[0]=1;
		if(!e.load(root,map,Scenario::versus_ai,&s)){fprintf(stderr,"%s\n",e.error());std::abort();}
		if(session)e.start_recording(session);
		e.enable_desktop_orders();
		if(!e.desktop_edit(Engine::movement_mode,mode)){fprintf(stderr,"mode %u unavailable\n",mode);std::exit(2);}
		e.control(Engine::automation,automation);
		st=const_cast<state*>(static_cast<const state*>(e.native_state()));
		f=std::make_unique<state_functions>(*st);
		if(!session)st->lcg_rand_state=seed*7919u+17u;
		for(int i=0;i<8;++i)step();
		cost=worst=ticks=0;
	}
	xy at(int tx,int ty)const{return {x0+tx*32,y0+ty*32};}
	std::vector<unit_t*> units(int owner,xy from={0,0},xy to={40,22}){
		std::vector<unit_t*> r;
		xy a=at(from.x,from.y),b=at(to.x,to.y);
		for(auto* u:ptr(st->player_units[owner])){
			auto p=u->sprite->position;
			if(!f->unit_dead(u) && !f->us_hidden(u) && !f->ut_turret(u) && !f->ut_building(u) && p.x>=a.x && p.y>=a.y && p.x<b.x && p.y<b.y)r.push_back(u);
		}
		return r;
	}
	void select(const std::vector<unit_t*>& list){
		e.clear_selection();
		for(auto* u:list)e.desktop_edit(Engine::append_id,f->get_unit_id_32(u).raw_value);
	}
	bool order(const std::vector<unit_t*>& list,Orders o,xy p,bool queue=false){
		select(list);
		return e.perform(order_code(o)|(queue?Engine::queued_option:0),p.x,p.y);
	}
	void step(){
		auto t=now_us();
		if(!e.tick()){fprintf(stderr,"tick failed: %s\n",e.error());std::abort();}
		t=now_us()-t;
		static const char* follow=getenv("MOVEMENT_TRACE");
		if(follow && ticks%20==0)for(auto* u:units(0))if(int(u->index)%16==atoi(follow)){
			auto p=u->sprite->position;auto n=u->next_movement_waypoint,g=u->move_target.pos;
			printf("t%u u%d o%d s%d at %.1f,%.1f next %.1f,%.1f goal %.1f,%.1f path%zu/%zu\n",ticks,int(u->index),int(u->order_type->id),int(u->movement_state),
				(p.x-x0)/32.,(p.y-y0)/32.,(n.x-x0)/32.,(n.y-y0)/32.,(g.x-x0)/32.,(g.y-y0)/32.,u->path?u->path->current_short_path_index:0,u->path?u->path->short_path.size():0);
		}
		cost+=t;worst=std::max(worst,t);++ticks;
		for(auto* u:ptr(st->player_units[0])){
			if(f->unit_dead(u) || f->us_hidden(u) || f->ut_building(u) || f->ut_turret(u))continue;
			auto o=u->order_type->id;
			auto& k=tracks[u->index];
			bool wants=o==Orders::Move || o==Orders::AttackMove || o==Orders::MoveUnload || o==Orders::PlaceBuilding ||
				(o==Orders::AttackUnit && u->order_target.unit && !f->unit_target_in_range(u,u->order_target.unit,f->unit_ground_weapon(u)?f->weapon_max_range(u,f->unit_ground_weapon(u))+8:256));
			if(!wants || f->xy_length(u->sprite->position-k.pos)>=6){k.pos=u->sprite->position;k.still=0;}
			else if(++k.still>=36){++blocked_frames;blocked.insert(u->index);}
		}
	}
	// MOVEMENT_DUMP=1 lists where every unit ended up.
	void dump(){
		for(auto* u:units(0)){
			auto p=u->sprite->position;auto t=u->move_target.pos;
			printf("  type%d order%d state%d at %.1f,%.1f to %.1f,%.1f queue%zu still%u flags%x\n",int(u->unit_type->id),int(u->order_type->id),int(u->movement_state),
				(p.x-x0)/32.,(p.y-y0)/32.,(t.x-x0)/32.,(t.y-y0)/32.,size_t(std::distance(u->order_queue.begin(),u->order_queue.end())),tracks[u->index].still,unsigned(u->status_flags));
		}
	}
};
static std::string text(const char* fmt,...){char b[256];va_list a;va_start(a,fmt);vsnprintf(b,sizeof b,fmt,a);va_end(a);return b;}

// Frames until half / nearly all of the units satisfy a condition.
struct Arrival { unsigned half=0,most=0,count=0; };
template<class F> static Arrival arrive(Yard& y,unsigned total,unsigned limit,F&& there){
	Arrival r;
	for(unsigned i=1;i<=limit;++i){
		y.step();
		r.count=there();
		if(!r.half && r.count*2>=total)r.half=i;
		if(r.count*10>=total*9){r.most=i;break;}
	}
	return r;
}
static unsigned beyond(Yard& y,const std::vector<unit_t*>& list,std::function<bool(xy)> ok){
	unsigned n=0;
	for(auto* u:list)if(!y.f->unit_dead(u) && ok(u->sprite->position))++n;
	return n;
}
// Units still pushing after the group has reached its goal.
static unsigned restless(Yard& y,const std::vector<unit_t*>& list,unsigned frames){
	unsigned n=0;
	for(unsigned i=0;i<frames;++i)y.step();
	std::vector<xy> before;
	for(auto* u:list)before.push_back(u->sprite->position);
	for(unsigned i=0;i<24;++i)y.step();
	for(size_t i=0;i<list.size();++i)if(!y.f->unit_dead(list[i]) && list[i]->sprite->position!=before[i])++n;
	return n;
}
static unsigned overlap(Yard& y,const std::vector<unit_t*>& list){
	unsigned n=0;
	for(size_t i=0;i<list.size();++i)for(size_t j=i+1;j<list.size();++j){
		auto d=list[i]->sprite->position-list[j]->sprite->position;
		auto a=list[i]->unit_type->dimensions,b=list[j]->unit_type->dimensions;
		if(std::abs(d.x)*3<(a.from.x+b.to.x)*2 && std::abs(d.y)*3<(a.from.y+b.to.y)*2)++n;
	}
	return n;
}

int main(int argc,char** argv){
	assert(argc>=3);
	const char *root=argv[1],*map=argv[2];
	std::string only=argc>3?argv[3]:"all";
	const char* modes=argc>4?argv[4]:"023";
	// MOVEMENT_SEEDS, MOVEMENT_DUMP=1 and MOVEMENT_TRACE=n help to study one run.
	auto run=[&](const char* name,int c,int r,std::function<std::string(Yard&)> body,unsigned automation=0){
		if(only!="all" && only!=name)return;
		for(const char* m=modes;*m;++m){
			// Average the same order over several random states.
			std::vector<std::pair<std::string,double>> total;
			const char* n=getenv("MOVEMENT_SEEDS");
			const unsigned seeds=n?std::max(1,atoi(n)):12;
			for(unsigned seed=0;seed<seeds;++seed){
				Yard y(root,map,unsigned(*m-'0'),c,r,seed,automation);
				auto s=body(y)+text(" blocked=%zu blocked_frames=%u us=%.1f max_us=%llu",y.blocked.size(),y.blocked_frames,
					double(y.cost)/std::max(1u,y.ticks),(unsigned long long)y.worst);
				size_t at=0,k=0;
				while(at<s.size()){
					const auto eq=s.find('=',at),end=std::min(s.find(' ',eq),s.size());
					const double v=atof(s.c_str()+eq+1);
					if(!seed)total.push_back({s.substr(at,eq-at),v});
					else total[k].second+=v;
					++k;at=end+1;
				}
				if(getenv("MOVEMENT_DUMP"))y.dump();
			}
			printf("%-9s %-9s",name,mode_name(unsigned(*m-'0')));
			for(auto& t:total)printf(" %s=%.1f",t.first.c_str(),t.second/seeds);
			printf("\n");fflush(stdout);
		}
	};
	// A loaded game must go on exactly like the one that was never interrupted.
	if(only=="all" || only=="save")for(const char* m=modes;*m;++m)for(unsigned at:{40u,170u,420u}){
		const std::string path="build/movement-save-"+std::to_string(getpid()),session=path+"-session",chk=path+".chk";
		const std::string recording=path+"-recording";
		Yard y(root,map,unsigned(*m-'0'),2,0,0,896,recording.c_str());
		auto go=[&](int c,int r,int tx,int ty){
			Yard* v=&y;
			v->x0=(1+c*42)*32;v->y0=(1+r*24)*32;
			v->order(v->units(0),Orders::AttackMove,v->at(tx,ty));
		};
		go(2,0,33,11);go(1,0,35,10);go(0,1,30,11);
		for(unsigned i=0;i<at;++i)y.step();
		SaveView view{};
		if(!y.e.save_game(path.c_str(),view)){fprintf(stderr,"save: %s\n",y.e.error());return 1;}
		Engine other;
		if(!other.load_save(root,path.c_str(),session.c_str(),chk.c_str(),view)){fprintf(stderr,"load: %s\n",other.error());return 1;}
		bool same=other.state_digest()==y.e.state_digest();
		for(int i=0;i<300 && same;++i){y.step();other.tick();same=other.state_digest()==y.e.state_digest();}
		remove(path.c_str());remove(session.c_str());remove(chk.c_str());remove(recording.c_str());
		printf("save      %-9s frame=%u %s\n",mode_name(unsigned(*m-'0')),at,same?"PASS":"FAIL");
		if(!same)return 1;
	}
	// Every unit on the map in one order, only to measure the cost.
	if(only=="all" || only=="army")for(const char* m=modes;*m;++m){
		Yard y(root,map,unsigned(*m-'0'),0,0,0);
		auto all=y.units(0,{-1,-1},{127,95});
		y.order(all,Orders::AttackMove,{64*32,11*32});
		y.order(all,Orders::Move,{20*32,60*32},true);
		for(int i=0;i<600;++i)y.step();
		printf("army      %-9s units=%zu us=%.1f max_us=%llu\n",mode_name(unsigned(*m-'0')),all.size(),double(y.cost)/y.ticks,(unsigned long long)y.worst);
		fflush(stdout);
	}
	run("cross",0,0,[](Yard& y){
		auto a=y.units(0,{0,0},{14,22}),b=y.units(0,{30,0},{40,22});
		assert(a.size()==24 && b.size()==24);
		y.order(a,Orders::Move,y.at(35,10));y.order(b,Orders::Move,y.at(5,10));
		auto r=arrive(y,48,1400,[&]{return beyond(y,a,[&](xy p){return p.x>y.at(30,0).x;})+beyond(y,b,[&](xy p){return p.x<y.at(10,0).x;});});
		unsigned pushing=restless(y,a,300);
		return text("half=%u most=%u final=%u/48 restless=%u",r.half,r.most?r.most:1400,
			beyond(y,a,[&](xy p){return p.x>y.at(30,0).x;})+beyond(y,b,[&](xy p){return p.x<y.at(10,0).x;}),pushing);
	});
	run("march",1,0,[](Yard& y){
		auto a=y.units(0);
		unsigned n=unsigned(a.size());
		y.order(a,Orders::Move,y.at(6,18));
		y.order(a,Orders::AttackMove,y.at(18,4),true);
		y.order(a,Orders::AttackMove,y.at(37,11),true);
		auto r=arrive(y,n,2600,[&]{return beyond(y,a,[&](xy p){return p.x>y.at(33,0).x;});});
		unsigned pushing=restless(y,a,300);
		return text("half=%u most=%u final=%u/%u restless=%u",r.half,r.most?r.most:2600,beyond(y,a,[&](xy p){return p.x>y.at(33,0).x;}),n,pushing);
	});
	run("ramp",2,0,[](Yard& y){
		auto front=y.units(0,{5,0},{20,22}),rear=y.units(0,{0,0},{5,22});
		y.order(front,Orders::AttackMove,y.at(33,11));y.order(rear,Orders::AttackMove,y.at(33,11));
		unsigned firing=0,cleared=0,n=unsigned(front.size()+rear.size());
		auto all=y.units(0);
		auto r=arrive(y,n,1500,[&]{
			unsigned shots=0;
			for(auto* u:all)if(!y.f->unit_dead(u) && u->ground_weapon_cooldown)++shots;
			firing=std::max(firing,shots);
			if(!cleared && y.units(1).empty())cleared=y.ticks;
			return beyond(y,all,[&](xy p){return p.x>y.at(23,0).x;});
		});
		return text("half=%u most=%u up=%u/%u cleared=%u firing=%u alive=%zu",r.half,r.most?r.most:1500,r.count,n,cleared,firing,y.units(0).size());
	});
	auto surround=[](Yard& y){
		auto a=y.units(0);auto foe=y.units(1);
		assert(foe.size()==1);
		auto* v=foe[0];
		y.select(a);
		y.e.command(Command::context_engage,v->sprite->position.x,v->sprite->position.y);
		unsigned peak=0,first=0,full=0,strikes=0;
		long contact=0;
		std::map<unsigned,int> cooldown;
		for(unsigned i=1;i<=480;++i){
			// Both sides last, so that only the ring is compared.
			v->hp=v->unit_type->hitpoints;
			for(auto* u:a)u->hp=u->unit_type->hitpoints;
			y.step();
			unsigned n=0;
			for(auto* u:a){
				if(y.f->units_distance(u,v)<=y.f->unit_ground_weapon(u)->max_range+4)++n;
				auto& c=cooldown[u->index];
				if(u->ground_weapon_cooldown>c)++strikes;
				c=u->ground_weapon_cooldown;
			}
			if(n && !first)first=i;
			if(n>=8 && !full)full=i;
			peak=std::max(peak,n);contact+=n;
		}
		return text("contact=%u eight=%u peak=%u average=%.1f strikes=%u",first,full,peak,double(contact)/(481-first),strikes);
	};
	run("surround",0,1,surround);
	run("wall",1,1,surround);
	auto fire=[](Yard& y){
		auto a=y.units(0);auto foes=y.units(1);
		for(auto* v:foes)y.f->u_set_status_flag(v,unit_t::status_flag_completed);
		y.order(a,Orders::AttackMove,y.at(36,11));
		unsigned peak=0,switches=0,start=0,i=0;long firing=0;
		std::map<unsigned,unit_t*> last;
		for(;i<1800;++i){
			y.step();
			auto left=y.units(1);
			unsigned n=0;
			for(auto* u:a)if(!y.f->unit_dead(u)){
				if(u->ground_weapon_cooldown)++n;
				auto* t=u->order_type->id==Orders::AttackUnit?u->order_target.unit:nullptr;
				auto& old=last[u->index];
				if(t && old && t!=old && !y.f->unit_dead(old))++switches;
				if(t)old=t;
			}
			if(n && !start)start=i;
			peak=std::max(peak,n);firing+=n;
			if(left.empty())break;
		}
		auto r=arrive(y,unsigned(y.units(0).size()),900,[&]{return beyond(y,a,[&](xy p){return p.x>y.at(32,0).x;});});
		return text("killed=%u peak=%u average=%.1f switches=%u alive=%zu resumed=%u",i-start,peak,double(firing)/std::max(1u,i-start),switches,y.units(0).size(),r.most?r.most:900);
	};
	run("fire",2,1,fire);
	run("fire+auto",2,1,fire,128|256);
	run("fleet",0,2,[](Yard& y){
		auto a=y.units(0);
		unsigned n=unsigned(a.size());
		y.order(a,Orders::Move,y.at(34,5));
		for(int i=0;i<150;++i)y.step();
		y.order(a,Orders::Move,y.at(30,17));
		for(int i=0;i<150;++i)y.step();
		y.order(a,Orders::Move,y.at(12,16));
		auto r=arrive(y,n,1400,[&]{unsigned k=0;for(auto* u:a)if(u->order_type->id!=Orders::Move)++k;return k;});
		unsigned after=restless(y,a,150);
		return text("half=%u most=%u overlaps=%u restless=%u",r.half,r.most,overlap(y,a),after);
	});
	run("drop",1,2,[](Yard& y){
		auto all=y.units(0);
		std::vector<unit_t*> ships,men;
		for(auto* u:all)(y.f->u_flying(u)?ships:men).push_back(u);
		assert(ships.size()==4 && men.size()==32);
		for(size_t i=0;i<men.size();++i)y.f->unit_load_target(ships[i/8],men[i]);
		y.order(ships,Orders::MoveUnload,y.at(28,11));
		unsigned first=0;
		auto r=arrive(y,32,1600,[&]{unsigned k=0;for(auto* u:men)if(!y.f->us_hidden(u))++k;if(k && !first)first=y.ticks;return k;});
		for(int i=0;i<240;++i)y.step();
		unsigned out=0;for(auto* u:men)if(!y.f->us_hidden(u))++out;
		return text("first=%u half=%u most=%u unloaded=%u/32",first,r.half,r.most,out);
	});
	run("builder",2,2,[](Yard& y){
		auto all=y.units(0);
		std::vector<unit_t*> scv,army;
		for(auto* u:all)(y.f->ut_worker(u)?scv:army).push_back(u);
		std::vector<xy> home;
		for(auto* u:army)home.push_back(u->sprite->position);
		y.st->current_minerals[0]=1000;
		const unsigned before=y.e.count_units(0,109,false);
		y.select(scv);
		auto goal=y.at(33,11);
		bool ok=y.e.perform(option_code(OptionKind::build,109),goal.x,goal.y);
		if(!ok)printf("build: %s\n",y.e.command_status());
		auto r=arrive(y,1,1800,[&]{return beyond(y,scv,[&](xy p){return p.x>y.at(31,0).x;});});
		for(int i=0;i<200;++i)y.step();
		int moved=0;
		for(size_t i=0;i<army.size();++i)if(y.f->xy_length(army[i]->sprite->position-home[i])>12)++moved;
		return text("arrived=%u displaced=%d started=%d",r.most,moved,y.e.count_units(0,109,false)>before);
	});
	int column=0;
	for(auto name:{"scv","probe","drone"}){
		run(name,column++,3,[](Yard& y){
			auto a=y.units(0);
			unit_t* near=nullptr;
			for(auto* u:ptr(y.st->player_units[11]))if(y.f->unit_is_mineral_field(u)){
				auto d=u->sprite->position-y.at(13,9);
				if(!near || y.f->xy_length(d)<y.f->xy_length(near->sprite->position-y.at(13,9)))near=u;
			}
			y.order(a,Orders::Harvest1,near->sprite->position);
			for(int i=0;i<720;++i)y.step();
			int early=y.st->total_minerals_gathered[0];
			for(int i=0;i<2880;++i)y.step();
			std::map<unit_t*,int> crowd;unsigned worst=0,idle=0;
			for(auto* u:a){
				if(u->worker.target_resource_unit)worst=std::max(worst,unsigned(++crowd[u->worker.target_resource_unit]));
				if(u->order_type->id==Orders::PlayerGuard || u->order_type->id==Orders::Guard)++idle;
			}
			return text("mined30s=%d mined150s=%d patches=%zu crowd=%u idle=%u",early,y.st->total_minerals_gathered[0],crowd.size(),worst,idle);
		});
	}
}
