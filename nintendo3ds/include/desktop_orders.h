#pragma once
// Enabled by an explicit journal entry. Old games and console sessions keep
// their original rules, including when a replay is watched on another client.
namespace port3ds { namespace detail {
struct DesktopOrders {
    bool enabled=false;
#ifdef OPENBW_MAC_LOBBY
    // Mode 1 preserves old journals. The desktop client records 0 (classic),
    // 2 (improved) or 3 (modern, see desktop_movement.h).
    unsigned squad_movement=1, automation_flags=0;
    std::array<Engine::UnitPolicy,1700> policies{};
    bool rally(bwgame::state_functions& f,bwgame::unit_t* u,const bwgame::unit_t* producer){
        using namespace bwgame;
        if(u->owner || producer->owner || producer->index>=policies.size())return false;
        const auto& policy=policies[producer->index];
        if(policy.id!=f.get_unit_id_32(producer).raw_value)return false;
        bool split=f.unit_is_hatchery(producer) && f.ut_worker(u) && (automation_flags&1);
        auto& path=split?policy.workers:policy.army;
        if(!path.count)return split;
        for(unsigned i=0;i<path.count;++i){
            auto& p=path.points[i];
            auto* t=p.target?f.get_unit(unit_id_32(p.target)):nullptr;
            if(t && (f.unit_dead(t)||f.us_hidden(t)))t=nullptr;
            auto* o=f.get_order_type(Orders::Move);
            if(t && f.ut_worker(u) && (f.unit_is_mineral_field(t)||f.unit_can_gather_gas(u,t)))o=f.get_default_gather_order(u,t);
            else if(t && !t->owner && f.unit_provides_space(t) && f.unit_can_load_target(t,u))o=f.get_order_type(Orders::EnterTransport);
            else if(t && !t->owner)o=f.get_order_type(Orders::Follow);
            else t=nullptr;
            if(i)f.queue_order_back(u,o,{xy(p.x,p.y),t});
            else if(t)f.set_unit_order(u,o,t);
            else f.set_unit_order(u,o,xy(p.x,p.y));
        }
        return true;
    }
    #include "desktop_assists.h"
    struct Formation {
        bwgame::xy direction{};
        int distance=0;
        unsigned columns=0;
        std::array<unsigned,1700> lanes{};
        bool rear_tanks=false;
        template<class Selection> void prepare(bwgame::state_functions& f,const Selection& selection,bwgame::xy goal){
            if(selection.size()<3)return;
            bwgame::xy center{};
            int count=0;
            for(auto id:selection)if(auto* u=f.get_unit(id)){
                if(u->owner || f.unit_dead(u) || f.us_hidden(u) || f.ut_worker(u) || f.ut_building(u) || f.u_flying(u))continue;
                center+=u->position;++count;
            }
            if(count<3)return;
            direction=goal-center/count;
            distance=f.xy_length(direction);
            if(distance<192)return;
            columns=3;
            while(columns<10 && int(columns*columns)<count)++columns;
            // Keep each rank in its lateral order instead of crossing paths on approach.
            std::vector<bwgame::unit_t*> units;
            for(auto id:selection)if(auto* u=f.get_unit(id)){
                if(!u->owner && !f.unit_dead(u) && !f.us_hidden(u) && !f.ut_worker(u) && !f.ut_building(u)
                    && !f.u_flying(u) && f.ut_can_move(u))units.push_back(u);
            }
            auto forward=[&](auto* a){return a->position.x*direction.x+a->position.y*direction.y;};
            auto side=[&](auto* a){return a->position.y*direction.x-a->position.x*direction.y;};
            std::stable_sort(units.begin(),units.end(),[&](auto* a,auto* b){return forward(a)>forward(b);});
            for(size_t i=0;i<units.size();i+=columns){
                size_t end=std::min(units.size(),i+columns);
                std::stable_sort(units.begin()+i,units.begin()+end,[&](auto* a,auto* b){return side(a)<side(b);});
                for(size_t j=i;j<end;++j)lanes[units[j]->index]=unsigned(j+(columns-(end-i))/2);
            }
        }
        bwgame::xy destination(bwgame::state_functions& f,bwgame::unit_t* u,bwgame::xy goal,unsigned index)const{
            using namespace bwgame;
            if(!columns || f.u_flying(u) || f.ut_worker(u) || f.ut_building(u) || !f.ut_can_move(u))return goal;
            // Keep melee in front and healers a short distance behind.
            const auto* weapon=f.unit_ground_weapon(u);
            int depth=f.unit_is(u,UnitTypes::Terran_Medic)?72:weapon && weapon->max_range>64?32:0;
            if(rear_tanks && f.unit_is_tank(u))depth=std::min(112,distance/2);
            index=lanes[u->index];
            int side=(int(index%columns)*2+1-int(columns))*15;
            // Stagger subsequent ranks, limiting their distance from the order.
            unsigned rank=index/columns;
            side+=int(rank%2)*14;
            depth+=std::min(int(rank)*24,std::min(144,distance/3));
            xy shift(-direction.x*depth-direction.y*side,-direction.y*depth+direction.x*side);
            if(!f.is_in_map_bounds(goal))return goal;
            // Compress ranks at chokes. Sample a full unit footprint at walk-tile intervals.
            for(int scale:{1,2,4}){
                xy dest=goal+shift/(distance*scale);
                if(!f.unit_type_can_fit_at(u->unit_type,dest) || f.get_ground_height_at(dest)!=f.get_ground_height_at(goal))continue;
                int steps=f.xy_length(dest-goal)/8+1;
                bool clear=true;
                for(int i=1;i<steps;++i)if(!f.unit_type_can_fit_at(u->unit_type,goal+(dest-goal)*i/steps)){clear=false;break;}
                if(clear)return dest;
            }
            return goal;
        }
    };
#endif
    std::array<unsigned,1700> workers{},squad_ids{},peak{},retreat_until{};
    struct Site { unsigned worker=0,type=0; bwgame::xy pos{}; };
    std::array<Site,128> sites{};
    template<class Archive> void transfer(Archive& ar){
        ar.fields(enabled);
        if(!enabled)return;
#ifdef OPENBW_MAC_LOBBY
        if(ar.version()>=4){
            ar.fields(squad_movement,automation_flags,losses);
            for(auto& p:policies){
                ar.fields(p.id);
                if(!p.id)continue;
                ar.fields(p.repeat,p.spell,p.unload_until);
                for(auto* path:{&p.army,&p.workers}){
                    ar.fields(path->count);
                    if(path->count>8)throw std::runtime_error("Invalid route");
                    for(unsigned i=0;i<path->count;++i){
                        auto& pt=path->points[i];ar.fields(pt.x,pt.y,pt.target);
                    }
                }
            }
        }
#endif
#ifdef OPENBW_MAC_LOBBY
        if(ar.version()>=5 && squad_movement==modern_movement)for(auto& m:movers){
            ar.fields(m.id);
            if(m.id)ar.fields(m.still,m.side_until,m.home_until,m.aim_until,m.chase,m.side,m.lane,m.crowd,m.pos,m.detour,m.home,m.yield,m.aim,m.goal,m.retry,m.retries,m.engage);
        }
#endif
        ar.fields(workers,squad_ids,peak,retreat_until);
        for(auto& site:sites)ar.fields(site.worker,site.type,site.pos);
    }
#ifdef OPENBW_MAC_LOBBY
    #include "desktop_movement.h"
#endif
    void cancel(unsigned id){
        for(auto& site:sites)if(site.worker==id)site={};
    }
    bool enqueue(unsigned id,unsigned type,bwgame::xy pos){
        for(auto& site:sites)if(site.worker==id && site.pos==pos)return false;
        for(auto& site:sites)if(!site.worker){site={id,type,pos};return true;}
        return false;
    }
    static bool building(bwgame::Orders order){
        using namespace bwgame;
        #ifdef OPENBW_MAC_LOBBY
        if(order==Orders::PlaceProtossBuilding)return true;
#endif
        return order==Orders::ConstructingBuilding || order==Orders::PlaceBuilding;
    }
    // Let a column clear the crest before acquiring a target. Never change a
    // direct attack, hold, queued waypoint or retreat into an automatic attack.
    void traffic(bwgame::state_functions& f,bwgame::unit_t* u){
        using namespace bwgame;
        if(f.unit_dead(u) || f.u_flying(u) || f.ut_building(u) || f.ut_turret(u) ||
           f.us_hidden(u) || f.unit_is_disabled(u) || f.u_burrowed(u))return;
        auto order=u->order_type->id;
        if(order!=Orders::Move && order!=Orders::AttackMove)return;
        xy pos=u->position,delta=u->next_movement_waypoint-pos;
        int length=f.xy_length(delta);
        if(length<8){delta=u->order_target.pos-pos;length=f.xy_length(delta);}
        if(length<8)return;
        auto along=[&](int step){return xy(delta.x*step/length,delta.y*step/length);};
        if(order==Orders::AttackMove && u->current_speed!=0_fp8 && !f.ut_worker(u) && f.xy_length(u->order_target.pos-pos)>48){
            // Sample the walkable approach, so a nearby cliff isn't a ramp.
            bool climbing=false;
            int ground=f.get_ground_height_at(pos);
            for(int sign:{1,-1})for(int d=8;d<=56;d+=8){
                xy sample=pos+along(d*sign);
                if(!f.is_in_map_bounds(sample) || !f.is_walkable(sample))break;
                if((f.get_ground_height_at(sample)-ground)*sign>0){climbing=true;break;}
            }
            if(climbing)for(auto* peer:f.find_units({pos-xy(96,96),pos+xy(96,96)})){
                if(peer==u || peer->owner!=u->owner || f.u_flying(peer) || f.unit_dead(peer))continue;
                if(peer->order_type->id!=Orders::Move && peer->order_type->id!=Orders::AttackMove)continue;
                auto offset=peer->position-pos;
                if(offset.x*delta.x+offset.y*delta.y>=0)continue;
                u->auto_target_unit=nullptr;
                u->main_order_timer=std::max<int>(u->main_order_timer,6);
                break;
            }
        }
        // Only displace a friendly actually blocking this path.
        if(!u->path || f.xy_length(u->move_target.pos-pos)<48)return;
        auto* v=f.get_unit(u->path->last_collision_unit);
        if(!v || v==u || v->owner!=u->owner || f.unit_dead(v) || f.ut_building(v) || f.ut_turret(v) ||
           f.u_flying(v) || f.us_hidden(v) || !f.u_completed(v) || !f.unit_can_move(v) || !f.ut_can_move(v) ||
           f.unit_is_disabled(v) || f.u_burrowed(v))return;
        bool idle=v->order_queue.empty() &&
            (v->order_type->id==Orders::Guard || v->order_type->id==Orders::PlayerGuard);
#ifdef OPENBW_MAC_LOBBY
        if(modern())idle=false; // open_lane() moves them and brings them back
#endif
        const bool advancing=v->order_type->id==Orders::AttackUnit && f.u_ready_to_attack(v) &&
            !v->order_queue.empty() && v->order_queue.front().order_type->id==Orders::AttackMove;
        bool blocked_line=false;
#ifdef OPENBW_MAC_LOBBY
        if(squad_movement>=2 && order==Orders::AttackMove && v->order_type->id==Orders::AttackUnit &&
           !v->order_queue.empty() && v->order_queue.front().order_type->id==Orders::AttackMove){
            auto* close=f.unit_ground_weapon(u);
            auto* ranged=f.unit_ground_weapon(v);
            blocked_line=close && ranged && close->max_range<=64 && ranged->max_range>64;
        }
#endif
        if(!idle && !advancing && !blocked_line)return;
        xy offset=v->position-pos;
        if(f.xy_length(offset)>64 || offset.x*delta.x+offset.y*delta.y<=0)return;
        int side=offset.y*delta.x-offset.x*delta.y<0?-1:1;
        for(int distance:{32,48,64})for(int sign:{side,-side}){
            xy step=along(distance*sign);
            xy dest=v->position+xy(-step.y,step.x);
            #ifdef OPENBW_MAC_LOBBY
            if(squad_movement>=2){
                bool clear=true;
                for(int i=1;i<=distance/8;++i){
                    auto p=v->position+(dest-v->position)*i/(distance/8);
                    if(!f.unit_type_can_fit_at(v->unit_type,p) || f.get_ground_height_at(p)!=f.get_ground_height_at(v->position)){clear=false;break;}
                }
                if(!clear)continue;
            }
#endif
            if(!f.unit_type_can_fit_at(v->unit_type,dest) || !f.unit_type_can_fit_at(v->unit_type,v->position+xy(-step.y/2,step.x/2)))continue;
            bool free=true;
            for(auto* other:f.find_units(f.unit_type_inner_bounding_box(v->unit_type,dest)))
                if(other!=v && !f.u_flying(other) && !f.unit_dead(other)){free=false;break;}
            if(!free)continue;
            // Resume the interrupted attack-move and any Shift waypoints after yielding.
            f.queue_order_front(v,f.get_order_type(Orders::Move),{dest,nullptr});
            f.order_done(v);
            return;
        }
    }
    void step(bwgame::state_functions& f,bool mission){
        using namespace bwgame;
        const unsigned frame=f.st.current_frame;
        if(!enabled)return;
#ifdef OPENBW_MAC_LOBBY
        production(f);
        if(modern())modern_step(f);
#endif
        for(auto* u:ptr(f.st.player_units[0])){
#ifdef OPENBW_MAC_LOBBY
            auto& cargo=policies[u->index];
            if(cargo.unload_until && cargo.id==f.get_unit_id_32(u).raw_value){
                if(frame>=cargo.unload_until || !f.u_loaded(u) || !u->connected_unit || u->connected_unit->owner || f.unit_unload(u))
                    cargo.unload_until=0;
            }
            if((automation_flags&6) && (frame+u->index)%12==0 && !f.unit_dead(u) && !f.us_hidden(u) && f.u_completed(u) && !f.unit_is_disabled(u)){
                auto& p=policies[u->index];
                if(p.id==f.get_unit_id_32(u).raw_value)assist(f,u,p);
            }
#endif
            if(frame%4==0){
#ifdef OPENBW_MAC_LOBBY
                if(squad_movement && !modern())
#endif
                traffic(f,u);
            }
            if(!f.ut_worker(u) || !f.u_completed(u) || f.unit_dead(u) || f.us_hidden(u))continue;
            unsigned id=f.get_unit_id_32(u).raw_value;
            if(workers[u->index]==id)continue;
            workers[u->index]=id;
            auto order=u->order_type->id;
            if(order!=Orders::PlayerGuard && order!=Orders::Guard && order!=Orders::Stop && order!=Orders::Nothing)continue;
            auto pos=u->sprite->position;
            bool depot=false;
            unit_t* mineral=nullptr;
            int best=100000;
            for(auto* t:f.find_units({pos-xy(384,384),pos+xy(384,384)})){
                if(f.unit_dead(t))continue;
                if(!t->owner && f.ut_resource_depot(t) && f.u_completed(t) && !f.u_flying(t))depot=true;
                if(!f.unit_is_mineral_field(t) || !t->building.resource.resource_count || !(t->sprite->visibility_flags&1))continue;
                int distance=f.xy_length(t->sprite->position-pos);
                if(distance>384)continue;
                for(auto* peer:ptr(f.st.player_units[0]))if(f.ut_worker(peer) && !f.unit_dead(peer) &&
                    (peer->order_target.unit==t || peer->worker.target_resource_unit==t))distance+=96;
                if(distance<best){mineral=t;best=distance;}
            }
            if(mineral && depot)f.set_unit_order(u,f.get_order_type(Orders::Harvest1),mineral);
        }
        for(auto& site:sites){
            if(!site.worker)continue;
            auto* u=f.get_unit(unit_id_32(site.worker));
            if(!u || u->owner || (!f.unit_is(u,UnitTypes::Terran_SCV)
#ifdef OPENBW_MAC_LOBBY
                && !f.unit_is(u,UnitTypes::Protoss_Probe)
#endif
                ) || site.type>=228){site={};continue;}
            if(building(u->order_type->id) || u->order_type->id==Orders::ResetCollision)continue;
            if(u->order_type->id!=Orders::PlayerGuard && u->order_type->id!=Orders::Guard && u->order_type->id!=Orders::Stop){
                cancel(site.worker);continue;
            }
            auto* type=f.get_unit_type(UnitTypes(site.type));
            if(f.ut_building(type) && f.unit_can_build(u,type) && f.has_available_resources_for(0,type) &&
               f.can_place_building(u,0,type,site.pos,false,false))
                f.place_building(u,f.get_order_type(f.unit_is(u,UnitTypes::Protoss_Probe)?Orders::PlaceProtossBuilding:Orders::PlaceBuilding),type,site.pos);
            site={};
        }
        // Compact after draining so newly issued sites cannot jump the queue.
        {
            auto tail=std::remove_if(sites.begin(),sites.end(),[](const Site& s){return !s.worker;});
            std::fill(tail,sites.end(),Site{});
        }
        if(!mission || frame%12)return;
        for(unsigned p=1;p<8;++p){
            auto c=f.st.players[p].controller;
            if(f.st.alliances[p][0] || (c!=player_t::controller_occupied && c!=player_t::controller_computer && c!=player_t::controller_computer_game))continue;
            for(auto* u:ptr(f.st.player_units[p])){
                if(f.unit_dead(u) || f.ut_worker(u) || f.ut_building(u) || f.ut_turret(u) || f.us_hidden(u) ||
                   !f.u_completed(u) || f.unit_is_disabled(u) || f.u_invincible(u))continue;
                if(f.u_burrowed(u)){
#ifdef OPENBW_MAC_LOBBY
                    // Leave scripted orders and underground attackers alone.
                    if(u->order_type->id!=Orders::Burrowed || !u->order_queue.empty() ||
                       f.unit_is(u,UnitTypes::Zerg_Lurker))continue;
                    const int reach=f.unit_is(u,UnitTypes::Zerg_Hydralisk)?128:96;
                    const xy r(reach+32,reach+32);
                    for(auto* v:f.find_units({u->position-r,u->position+r})){
                        if(v->owner || f.unit_dead(v) || f.ut_turret(v) || f.ut_building(v) ||
                           !f.unit_target_is_enemy(u,v) || !f.unit_target_is_visible(u,v) ||
                           !f.unit_can_attack_target(u,v) || f.units_distance(u,v)>reach)continue;
                        f.unburrow_unit(u);
                        f.set_queued_order(u,false,f.get_order_type(Orders::AttackMove),v->position);
                        break;
                    }
#endif
                    continue;
                }
                auto order=u->order_type->id;
                if(order!=Orders::Guard && order!=Orders::PlayerGuard && order!=Orders::AttackUnit && order!=Orders::AttackMove && order!=u->unit_type->return_to_idle->id)continue;
                auto pos=u->sprite->position;
                int range=f.unit_sight_range(u),radius=std::max(range,224);
                unsigned friends=0,enemies=0;
                unit_t* target=nullptr;
                for(auto* v:f.find_units({pos-xy(radius,radius),pos+xy(radius,radius)})){
                    if(f.unit_dead(v) || f.ut_turret(v) || f.us_hidden(v))continue;
                    int d=f.xy_length(v->sprite->position-pos);
                    if(v->owner==p && !f.ut_worker(v) && !f.ut_building(v) && d<=224)++friends;
                    if(v->owner || !f.unit_can_see_target(u,v) || !f.unit_can_attack_target(u,v) || d>f.unit_sight_range(u))continue;
                    if(!f.ut_building(v))++enemies;
                    if(d<=range){range=d;target=v;}
                }
                unsigned i=u->index,id=f.get_unit_id_32(u).raw_value;
                if(squad_ids[i]!=id){squad_ids[i]=id;peak[i]=retreat_until[i]=0;}
                peak[i]=std::max(peak[i],friends);
                if(!target || retreat_until[i]>frame)continue;
                if(peak[i]>=5 && friends<=2 && enemies>=3){
                    unit_t* base=nullptr;int best=100000;
                    for(auto* b:ptr(f.st.player_units[p]))if(f.ut_resource_depot(b) && !f.unit_dead(b)){
                        int d=f.xy_length(b->sprite->position-pos);
                        if(d<best){best=d;base=b;}
                    }
                    if(base && best>256){
                        f.set_unit_order(u,f.get_order_type(Orders::Move),base->sprite->position);
                        retreat_until[i]=frame+120;peak[i]=0;continue;
                    }
                }
                if(order==Orders::Guard || order==Orders::PlayerGuard || order==u->unit_type->return_to_idle->id)
                    f.set_unit_order(u,f.get_order_type(Orders::AttackUnit),target);
            }
        }
    }
};
}}
