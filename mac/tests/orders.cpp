// Exercise desktop orders in isolated campaign states, without saves or input.
#include "engine.h"
#include "bwgame.h"
#include "actions.h"
#include "desktop_orders.h"
#include <cassert>
#include <cstdio>
#include <memory>
using namespace bwgame;
using namespace port3ds;

static void traffic(state& st){
    auto orders=std::make_unique<detail::DesktopOrders>();
    state_functions f(st);
    unit_t *front=nullptr,*rear=nullptr;
    for(auto* u:ptr(st.player_units[0]))if(f.unit_is(u,UnitTypes::Terran_Marine)){
        if(!rear)rear=u;
        else {front=u;break;}
    }
    assert(front && rear);
    // Find a walkable uphill stretch on the actual terrain.
    xy crest{};
    for(int y=96;y<int(st.game->map_height)-96 && !crest.x;y+=8)
        for(int x=96;x<int(st.game->map_width)-128;x+=8){
            if(f.get_ground_height_at({x,y})>=f.get_ground_height_at({x+32,y}))continue;
            bool clear=true;
            for(int d=-32;d<=48;d+=8)if(!f.unit_type_can_fit_at(front->unit_type,{x+d,y}))clear=false;
            if(clear){crest={x,y};break;}
        }
    assert(crest.x);
    f.move_unit(front,crest);
    f.move_unit(rear,crest-xy(32,0));
    xy goal=crest+xy(96,0);
    for(auto* u:{front,rear}){
        f.set_unit_order(u,f.get_order_type(Orders::AttackMove),goal);
        u->next_movement_waypoint=goal;
        u->move_target.pos=goal;
    }
    front->current_speed=fp8::integer(2);
    front->main_order_timer=0;
    orders->traffic(f,front);
    assert(front->main_order_timer>0);
    front->current_speed=fp8::integer(0);
    front->main_order_timer=0;
    orders->traffic(f,front);
    assert(!front->main_order_timer);

    // Reproduce the pathfinder's contact record on the flat starting area.
    f.move_unit(front,{175,135});
    f.move_unit(rear,{151,135});
    rear->move_target.pos=rear->next_movement_waypoint={300,135};
    path_t contact{};
    auto* previous=rear->path;
    rear->path=&contact;
    contact.last_collision_unit=f.get_unit_id(front);
    f.set_unit_order(front,f.get_order_type(Orders::HoldPosition));
    orders->traffic(f,rear);
    assert(front->order_type->id==Orders::HoldPosition);
    f.set_unit_order(front,f.get_order_type(Orders::PlayerGuard));
    front->owner=1;
    orders->traffic(f,rear);
    assert(front->order_type->id==Orders::PlayerGuard);
    front->owner=0;
    orders->traffic(f,rear);
    assert(front->order_type->id==Orders::Move && front->order_target.pos.y!=135);
    rear->path=previous;
    puts("Ramp, blocked approach, hold, enemy and friendly yield PASS");
}
int main(int argc,char** argv){
    assert(argc==2);
    const std::string root=argv[1];
    for(unsigned i=0;i<6;++i){
        auto& m=campaign::missions[i];
        Engine e;
        assert(e.load(argv[1],(root+"/campaign/"+m.key+".chk").c_str(),Scenario(m.scenario)));
        e.enable_desktop_orders();
        for(int j=0;j<20;++j)assert(e.tick());
        auto& st=*const_cast<state*>(static_cast<const state*>(e.native_state()));
        auto& allowed=st.game->unit_type_allowed[0];
        if(!m.brood)for(auto type:{UnitTypes::Terran_Medic,UnitTypes::Terran_Valkyrie,
            UnitTypes::Protoss_Corsair,UnitTypes::Protoss_Dark_Templar,UnitTypes::Protoss_Dark_Archon,
            UnitTypes::Zerg_Devourer,UnitTypes::Zerg_Lurker})assert(!allowed[type]);
        if(i==0)traffic(st);
        if(i==3)assert(allowed[UnitTypes::Protoss_Corsair]);
        if(i==4)assert(!allowed[UnitTypes::Terran_Medic]); // mission-specific lock
        printf("%s PASS\n",m.key);
    }
    MatchSetup setup;
    setup.enabled=true;
    Engine custom;
    assert(custom.load(argv[1],(root+"/maps/Original/StarCraft/(4)Lost Temple.scm").c_str(),Scenario::versus_ai,&setup));
    const auto& allowed=static_cast<const state*>(custom.native_state())->game->unit_type_allowed[0];
    for(auto type:{UnitTypes::Terran_Medic,UnitTypes::Terran_Valkyrie,UnitTypes::Protoss_Corsair,
                   UnitTypes::Protoss_Dark_Templar,UnitTypes::Protoss_Dark_Archon,UnitTypes::Zerg_Devourer,
                   UnitTypes::Zerg_Lurker})assert(allowed[type]);
    puts("Expansion units on classic custom map PASS");
}
