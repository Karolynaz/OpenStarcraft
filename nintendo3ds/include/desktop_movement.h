// Included in DesktopOrders. "Modern" movement (mode 3), desktop client only.
// It steers the native pathfinder: unit speed, size, damage, range and sight
// are untouched. All decisions come from saved simulation state.
static constexpr unsigned modern_movement=3;
struct Mover {
    unsigned id=0,still=0,side_until=0,home_until=0,aim_until=0,chase=0;
    int side=0,lane=0,crowd=0;
    bwgame::xy pos{},detour{},home{},yield{},aim{},goal{};
    unsigned retry=0,retries=0;
    bool engage=false;
};
std::array<Mover,1700> movers{};
// Damage already on its way to each unit. Rebuilt every frame when needed.
std::array<int,1700> incoming{};

bool modern()const{return enabled && squad_movement==modern_movement;}
Mover& mover(bwgame::state_functions& f,const bwgame::unit_t* u){
    auto& m=movers[u->index];
    const auto id=f.get_unit_id_32(u).raw_value;
    if(m.id!=id){m=Mover{};m.id=id;m.pos=u->sprite->position;}
    return m;
}
static bool on_ground(bwgame::state_functions& f,const bwgame::unit_t* u){
    return !f.unit_dead(u) && !f.us_hidden(u) && !f.ut_turret(u) && !f.u_flying(u);
}
static bool can_steer(bwgame::state_functions& f,const bwgame::unit_t* u){
    return on_ground(f,u) && !f.ut_building(u) && f.u_completed(u) && f.unit_can_move(u) && f.ut_can_move(u) &&
        !f.unit_is_disabled(u) && !f.u_burrowed(u) && !f.u_gathering(u);
}
static bool standing(const bwgame::unit_t* u){
    using namespace bwgame;
    return u->order_queue.empty() && (u->order_type->id==Orders::Guard || u->order_type->id==Orders::PlayerGuard);
}
static bool clear_line(bwgame::state_functions& f,const bwgame::unit_t* u,bwgame::xy a,bwgame::xy b){
    const int steps=f.xy_length(b-a)/8+1;
    for(int i=1;i<=steps;++i)if(!f.unit_type_can_fit_at(u->unit_type,a+(b-a)*i/steps))return false;
    return true;
}
// Standing units in the way at a spot. Moving ones will have left.
static bool vacant(bwgame::state_functions& f,const bwgame::unit_t* u,bwgame::xy p,bool ignore_moving=true){
    for(auto* v:f.find_units(f.unit_type_inner_bounding_box(u->unit_type,p)))
        if(v!=u && on_ground(f,v) && f.unit_can_collide_with(u,v) && !(ignore_moving && v->current_speed!=bwgame::fp8::integer(0)))return false;
    return true;
}
// Bridges, ramps and gaps: less than about four tiles across.
static bool narrow(bwgame::state_functions& f,bwgame::xy p){
    using namespace bwgame;
    for(auto d:{xy(1,0),xy(0,1)}){
        int room=0;
        for(int s:{1,-1})for(int i=8;i<=136;i+=8){
            if(!f.is_in_map_bounds(p+d*(i*s)) || !f.is_walkable(p+d*(i*s)))break;
            room+=8;
        }
        if(room<=128)return true;
    }
    return false;
}
static int radius(const bwgame::unit_t* u){
    auto& d=u->unit_type->dimensions;
    return std::max(std::max(d.from.x,d.to.x),std::max(d.from.y,d.to.y));
}
void set_waypoint(bwgame::state_functions& f,bwgame::unit_t* u,bwgame::xy p){
    if(u->path->next==p && u->next_movement_waypoint==p)return;
    u->path->next=p;
    f.set_next_target_waypoint(u,p);
    u->next_movement_waypoint=p;
    f.u_set_movement_flag(u,1);
    if(p==u->move_target.pos)f.u_unset_movement_flag(u,0x10);
    else f.u_set_movement_flag(u,0x10);
}
static bwgame::xy native_waypoint(const bwgame::unit_t* u){
    auto* p=u->path;
    return p->current_short_path_index<p->short_path.size()?p->short_path[p->current_short_path_index]:p->destination;
}
static bool open_ground(bwgame::state_functions& f,const bwgame::unit_t* u,bwgame::xy p){
    if(!f.unit_type_can_fit_at(u->unit_type,p))return false;
    for(auto* v:f.find_units(f.unit_type_inner_bounding_box(u->unit_type,p)))if(f.ut_building(v) && !f.u_flying(v))return false;
    return true;
}
// Two groups meeting head on share the passage, each on its own right side.
bool keep_right(bwgame::state_functions& f,bwgame::unit_t* u,Mover& m){
    using namespace bwgame;
    const xy pos=u->sprite->position,goal=native_waypoint(u),delta=goal-pos;
    const int length=f.xy_length(delta);
    if(length<96)return false;
    unsigned oncoming=0;
    const xy ahead=pos+delta*128/length,box(144,144);
    for(auto* v:f.find_units({ahead-box,ahead+box})){
        if(v==u || v->owner!=u->owner || !can_steer(f,v) || standing(v) || !v->path)continue;
        const xy rel=v->sprite->position-pos,w=v->next_movement_waypoint-v->sprite->position;
        if(rel.x*delta.x+rel.y*delta.y<=0)continue;
        const int n=f.xy_length(w);
        if(n>16 && (w.x*delta.x+w.y*delta.y)*10<-n*length*5 && ++oncoming>=3)break;
    }
    if(oncoming<3)return false;
    const xy q=pos+delta*48/length,side(-delta.y,delta.x);
    int reach[2]={0,0};
    for(int s=0;s<2;++s)for(int step=16;step<=128;step+=16){
        if(!open_ground(f,u,q+side*(s?step:-step)/length))break;
        reach[s]=step;
    }
    const int half=(reach[0]+reach[1])/2;
    if(half<24)return false;
    int offset=(reach[1]-reach[0])/2+half*(24+(m.lane+64)*80/128)/128;
    offset=std::max(-48,std::min(48,offset));
    const xy p=q+side*offset/length;
    if(std::abs(offset)<8 || !clear_line(f,u,pos,p) || !vacant(f,u,p) || !clear_line(f,u,p,goal))return false;
    m.side=1;m.side_until=f.st.current_frame+10;
    m.detour=p;
    set_waypoint(f,u,p);
    return true;
}
void steer(bwgame::state_functions& f,bwgame::unit_t* u,Mover& m){
    using namespace bwgame;
    // surround() places melee units.
    if(u->order_type->id==Orders::AttackUnit && f.unit_ground_weapon(u) && f.unit_ground_weapon(u)->max_range<=64)return;
    if(u->movement_state!=movement_states::UM_FollowPath || !u->path || (u->path->state_flags&1) || u->flingy_movement_type==1){m.detour={};return;}
    const xy pos=u->sprite->position;
    if(m.detour!=xy{} && u->path->next!=m.detour)m.detour={};
    if(m.detour!=xy{} && f.xy_length(m.detour-pos)<=14){
        m.detour={};
        set_waypoint(f,u,native_waypoint(u));
    }
    if((f.st.current_frame+u->index)%4)return;
    const bool side_step=m.detour!=xy{};
    if(side_step && m.side_until>unsigned(f.st.current_frame))return;
    if(m.detour==xy{} && keep_right(f,u,m))return;
    // Look ahead: where will others be when this unit gets there?
    const xy goal=native_waypoint(u);
    const xy delta=goal-pos;
    const int length=f.xy_length(delta);
    const int speed=std::max(1,u->flingy_top_speed.raw_value);
    if(length<24)return;
    const int look=std::min(length,96);
    unit_t* hit=nullptr;
    int when=1<<20;
    xy hit_pos{};
    const xy box(look+40,look+40);
    const auto& ud=u->unit_type->dimensions;
    for(auto* v:f.find_units({pos-box,pos+box})){
        if(v==u || !on_ground(f,v) || f.ut_building(v) || !f.unit_can_collide_with(u,v))continue;
        const xy rel=v->sprite->position-pos;
        if(rel.x*delta.x+rel.y*delta.y<=0)continue;
        const bool moving=v->current_speed!=fp8::integer(0);
        if(moving){
            // Neighbours on the same course take care of themselves.
            const xy w=v->next_movement_waypoint-v->sprite->position;
            const int n=f.xy_length(w);
            if(n && (w.x*delta.x+w.y*delta.y)*10>n*length*5)continue;
        }
        const auto& vd=v->unit_type->dimensions;
        const int sx=std::max(ud.from.x+vd.to.x,ud.to.x+vd.from.x)+2,sy=std::max(ud.from.y+vd.to.y,ud.to.y+vd.from.y)+2;
        for(int d=8;d<=look;d+=8){
            const int t=d*256/speed;
            if(t>=when)break;
            const xy mine=pos+delta*d/length;
            const xy theirs=v->sprite->position+(moving?xy(v->velocity.x.raw_value*t/256,v->velocity.y.raw_value*t/256):xy{});
            if(std::abs(mine.x-theirs.x)>sx || std::abs(mine.y-theirs.y)>sy)continue;
            when=t;hit=v;hit_pos=theirs;break;
        }
    }
    if(!hit){
        if(side_step){m.detour={};set_waypoint(f,u,native_waypoint(u));}
        return;
    }
    const bool moving=hit->current_speed!=fp8::integer(0);
    if(!moving && m.still>=8)return; // unblock() asks the blocker to step aside
    const xy off=hit_pos-pos;
    int first=off.x*delta.y-off.y*delta.x>=0?1:-1;
    if(moving)first=1; // both pass on their own right
    if(m.side_until+24>unsigned(f.st.current_frame) && m.side)first=m.side;
    const int gap=radius(u)+radius(hit)+4;
    for(int s:{first,-first}){
        if(moving && s!=first)break;
        const int across=moving?gap*2/3:gap;
        const xy p=(moving?pos+delta*std::min(length,40)/length:hit_pos)+xy(-delta.y,delta.x)*(s*across)/length;
        if(!f.is_in_map_bounds(p) || !clear_line(f,u,pos,p) || !vacant(f,u,p) || !clear_line(f,u,p,goal))continue;
        m.side=s;
        m.side_until=f.st.current_frame+12;
        m.detour=p;
        set_waypoint(f,u,p);
        return;
    }
    if(standing(hit) && u->order_type->id!=Orders::AttackUnit && f.xy_length(u->move_target.pos-pos)>64)open_lane(f,u,delta,72);
}
// Open a lane through standing friends. Each rank moves just far enough, and
// pushes the next one outward. They walk back afterwards.
bool open_lane(bwgame::state_functions& f,bwgame::unit_t* u,bwgame::xy delta,int depth){
    using namespace bwgame;
    const xy pos=u->sprite->position,box(depth+96,depth+96);
    const int length=f.xy_length(delta),r=radius(u);
    if(!length)return false;
    struct Row { unit_t* v; int along,across,shift; };
    std::vector<Row> rows;
    for(auto* v:f.find_units({pos-box,pos+box})){
        if(v==u || v->owner!=u->owner || !can_steer(f,v) || (!standing(v) && !yielding(f,v)))continue;
        const xy rel=v->sprite->position-pos;
        const int along=(rel.x*delta.x+rel.y*delta.y)/length;
        if(along<=-r || along>depth)continue;
        rows.push_back({v,along,(rel.y*delta.x-rel.x*delta.y)/length,0});
    }
    std::stable_sort(rows.begin(),rows.end(),[](const Row& a,const Row& b){return std::abs(a.across)<std::abs(b.across);});
    bool any=false;
    for(int s:{1,-1})for(size_t i=0;i<rows.size();++i){
        auto& a=rows[i];
        if((a.across<0?-1:1)!=s)continue;
        const int ra=radius(a.v);
        int want=std::max(std::abs(a.across),r+ra+2);
        for(size_t j=0;j<i;++j){
            auto& b=rows[j];
            if(b.shift && (b.across<0?-1:1)==s && std::abs(a.along-b.along)<ra+radius(b.v))
                want=std::max(want,std::abs(b.across)+b.shift+ra+radius(b.v)+1);
        }
        a.shift=want-std::abs(a.across);
        if(a.shift<2){a.shift=0;continue;}
        const xy here=a.v->sprite->position;
        xy dest=here+xy(-delta.y,delta.x)*(s*a.shift)/length;
        if(!f.is_in_map_bounds(dest) || !clear_line(f,a.v,here,dest)){
            // No room beside a bridge or ramp: walk on ahead instead.
            a.shift=0;
            dest=here+delta*std::min(length,96)/length;
            if(a.along>depth/2+r || !clear_line(f,a.v,here,dest) || !vacant(f,a.v,dest))continue;
        }
        auto& m=mover(f,a.v);
        any=true;
        m.home_until=f.st.current_frame+(depth>128?200:96);
        if(f.xy_length(m.yield-dest)<4 && !standing(a.v))continue;
        if(m.home==xy{})m.home=here;
        m.yield=dest;
        f.set_unit_order(a.v,f.get_order_type(Orders::Move),dest);
    }
    return any;
}
bool yielding(bwgame::state_functions& f,const bwgame::unit_t* v){
    auto& m=mover(f,v);
    return m.home!=bwgame::xy{} && v->order_type->id==bwgame::Orders::Move && v->order_queue.empty() && (v->order_target.pos==m.yield || v->order_target.pos==m.home);
}
// The native pathfinder gives up behind a crowd. Finish the trip once there is
// room, but never revive an order the player has replaced.
void finish_trip(bwgame::state_functions& f,bwgame::unit_t* u,Mover& m){
    using namespace bwgame;
    if(m.goal==xy{})return;
    const auto o=u->order_type->id;
    if(!standing(u) && o!=Orders::MedicIdle){
        const bool travels=o==Orders::Move || o==Orders::AttackMove || o==Orders::HealMove;
        if((u->order_queue.empty() && !(travels && u->order_target.pos==m.goal) && !yielding(f,u)) || o==Orders::Stop || o==Orders::HoldPosition)m.goal={};
        m.retry=f.st.current_frame+24;
        return;
    }
    if(m.retry>unsigned(f.st.current_frame))return;
    m.retry=f.st.current_frame+36;
    const xy pos=u->sprite->position;
    const int left=f.xy_length(m.goal-pos);
    if(left<=16 || (left<=std::max(64,m.crowd) && !narrow(f,pos)) || ++m.retries>12){m.goal={};return;}
    m.home={};
    f.set_unit_order(u,f.get_order_type(m.engage || o==Orders::MedicIdle?Orders::AttackMove:Orders::Move),m.goal);
}
void return_home(bwgame::state_functions& f,bwgame::unit_t* u,Mover& m){
    using namespace bwgame;
    if(m.home==xy{})return;
    if(!standing(u)){if(!yielding(f,u))m.home={};return;}
    if(f.xy_length(m.home-u->sprite->position)<8){m.home={};return;}
    if(m.home_until>unsigned(f.st.current_frame))return;
    if(!vacant(f,u,m.home,false)){m.home_until=f.st.current_frame+24;if(++m.chase>10){m.chase=0;m.home={};}return;}
    m.home_until=f.st.current_frame+240;
    f.set_unit_order(u,f.get_order_type(Orders::Move),m.home);
}
// The native path of a builder ends at a standing crowd: ask it for room.
bool make_way(bwgame::state_functions& f,bwgame::unit_t* u){
    using namespace bwgame;
    auto& m=mover(f,u);
    const xy pos=u->sprite->position,goal=u->order_target.pos;
    if(m.chase>=60 || f.xy_length(goal-pos)<=48 || !f.is_reachable(pos,goal))return false;
    if((f.st.current_frame+u->index)%8)return true;
    ++m.chase;
    open_lane(f,u,goal-pos,352);
    f.set_unit_move_target(u,goal);
    f.set_next_target_waypoint(u,goal);
    f.u_unset_status_flag(u,unit_t::status_flag_immovable);
    return true;
}
// Blocked units: open the lane, settle beside a full goal, or plan again.
void unblock(bwgame::state_functions& f,bwgame::unit_t* u,Mover& m){
    using namespace bwgame;
    const auto o=u->order_type->id;
    const bool travels=o==Orders::Move || o==Orders::AttackMove || o==Orders::Patrol,builds=building(o) || o==Orders::DroneStartBuild || o==Orders::DroneBuild;
    if(!builds && o!=Orders::AttackUnit && standing(u)==false && m.home==xy{})m.chase=0;
    if((!travels && !builds && o!=Orders::AttackUnit) || f.unit_is_at_move_target(u)){m.still=0;m.pos=u->sprite->position;return;}
    if(f.xy_length(u->sprite->position-m.pos)>=5){m.pos=u->sprite->position;m.still=0;return;}
    if(++m.still<6 || m.still%6)return;
    if(o==Orders::AttackUnit)return; // surround() and find_firing_place() read m.still
    const xy pos=u->sprite->position;
    xy delta=(u->path?native_waypoint(u):u->move_target.pos)-pos;
    if(f.xy_length(delta)<8)delta=u->move_target.pos-pos;
    const int length=f.xy_length(delta);
    if(length<4)return;
    const int left=f.xy_length(u->move_target.pos-pos);
    const int r=radius(u);
    unsigned settled=0;
    unit_t* wall=nullptr;
    const xy box(r+(builds?72:40),r+(builds?72:40));
    for(auto* v:f.find_units({pos-box,pos+box})){
        if(v==u || !on_ground(f,v) || !f.unit_can_collide_with(u,v) || f.ut_building(v))continue;
        const xy rel=v->sprite->position-pos;
        const int along=(rel.x*delta.x+rel.y*delta.y)/length,across=std::abs(rel.y*delta.x-rel.x*delta.y)/length;
        if(along<=0 || across>=r+radius(v)+2)continue;
        if(v->owner==u->owner && standing(v))++settled;
        if(!wall || f.xy_length(v->sprite->position-pos)<f.xy_length(wall->sprite->position-pos))wall=v;
    }
    if(travels && settled && !u->order_target.unit && m.still>=12 && !narrow(f,pos) &&
       (left<=32 || (left<=std::max(48,m.crowd) && !vacant(f,u,u->move_target.pos)))){
        f.stop_unit(u);f.set_next_target_waypoint(u,pos);f.order_done(u);
        m.still=0;return;
    }
    if(settled)open_lane(f,u,delta,builds?96:56);
    if(m.still%36==30 && !settled && u->path){
        // Plan round the crowd, including units that are moving.
        f.free_path(u);
        m.detour={};
        if(f.unit_path_to(u,u->move_target.pos,wall,true))u->movement_state=movement_states::UM_FollowPath;
        else u->movement_state=movement_states::UM_FailedPath;
    }
}
// Hand out the free places around a melee target, nearest attacker first.
void surround(bwgame::state_functions& f){
    using namespace bwgame;
    if(f.st.current_frame%6)return;
    static_vector<unit_t*,64> targets;
    auto melee=[&](unit_t* u){
        const auto* w=f.unit_ground_weapon(u);
        return w && w->max_range<=64 && u->order_type->id==Orders::AttackUnit && can_steer(f,u);
    };
    for(auto* u:ptr(f.st.player_units[0]))if(melee(u)){
        auto* t=u->order_target.unit;
        if(t && !f.unit_dead(t) && !f.u_flying(t) && !f.us_hidden(t) && targets.size()<64 && std::find(targets.begin(),targets.end(),t)==targets.end())targets.push_back(t);
    }
    for(auto* t:targets){
        std::vector<unit_t*> group;
        int waiting=0;
        for(auto* u:ptr(f.st.player_units[0]))if(u->order_target.unit==t && melee(u) && f.units_distance(u,t)<224){
            group.push_back(u);
            if(f.unit_target_out_of_max_range(u,t))++waiting;
        }
        if(group.size()<3 || !waiting)continue;
        std::stable_sort(group.begin(),group.end(),[&](unit_t* a,unit_t* b){return f.units_distance(a,t)<f.units_distance(b,t);});
        const auto bb=f.unit_sprite_inner_bounding_box(t);
        std::vector<rect> taken;
        auto claim=[&](const unit_t* u,xy p){taken.push_back({p-u->unit_type->dimensions.from,p+u->unit_type->dimensions.to});};
        for(auto* u:group)if(!f.unit_target_out_of_max_range(u,t))claim(u,u->sprite->position);
        for(auto* u:group){
            if(!f.unit_target_out_of_max_range(u,t))continue;
            // Only once the front is taken; until then the native approach is best.
            if(mover(f,u).still<8 && u->move_target.pos!=mover(f,u).aim)continue;
            const auto& d=u->unit_type->dimensions;
            const rect ring{bb.from-d.to-xy(1,1),bb.to+d.from+xy(1,1)};
            const xy pos=u->sprite->position;
            xy best{};
            int score=1<<20;
            auto consider=[&](xy p){
                const rect mine{p-d.from,p+d.to};
                for(auto& r:taken)if(mine.from.x<=r.to.x && mine.to.x>=r.from.x && mine.from.y<=r.to.y && mine.to.y>=r.from.y)return;
                if(!f.is_in_map_bounds(p) || !f.unit_type_can_fit_at(u->unit_type,p))return;
                int n=f.xy_length(p-pos);
                // The far side means walking round the target.
                const xy c=t->sprite->position-pos,q=p-pos;
                const int l=f.xy_length(c);
                if(l && c.x*q.x+c.y*q.y>l*l)n+=(c.x*q.x+c.y*q.y)/l-l;
                if(p==u->move_target.pos)n-=16;
                if(n>=score)return;
                for(auto* v:f.find_units(mine))if(v!=u && v!=t && on_ground(f,v) && v->current_speed==fp8::integer(0) &&
                    !(v->order_target.unit==t && f.unit_target_out_of_max_range(v,t)))return;
                score=n;best=p;
            };
            const int sx=d.from.x+d.to.x+2,sy=d.from.y+d.to.y+2;
            for(int x=ring.from.x;x<=ring.to.x;x+=std::max(4,sx/2)){consider({x,ring.from.y});consider({x,ring.to.y});}
            for(int y=ring.from.y;y<=ring.to.y;y+=std::max(4,sy/2)){consider({ring.from.x,y});consider({ring.to.x,y});}
            if(score==1<<20)continue;
            claim(u,best);
            if(u->move_target.pos==best)continue;
            mover(f,u).aim=best;
            if(u->path)u->path->state_flags|=1;
            f.set_flingy_move_target(u,best,t);
            f.u_unset_status_flag(u,unit_t::status_flag_immovable);
            u->move_target_timer=15;
        }
    }
}
// A ranged unit stuck behind its own line looks for room on the firing arc.
void find_firing_place(bwgame::state_functions& f,bwgame::unit_t* u,Mover& m){
    using namespace bwgame;
    auto* t=u->order_target.unit;
    const unsigned frame=f.st.current_frame;
    if(u->order_type->id!=Orders::AttackUnit || !t || f.unit_dead(t) || f.us_hidden(t)){m.aim_until=0;return;}
    const auto* w=f.u_flying(t)?f.unit_air_weapon(u):f.unit_ground_weapon(u);
    if(!w || w->max_range<=64 || !f.unit_target_out_of_max_range(u,t)){m.aim_until=0;m.chase=0;return;}
    // Resume the attack move when a target outruns the group.
    if(f.u_ready_to_attack(u) && !u->order_queue.empty() && u->order_queue.front().order_type->id==Orders::AttackMove && (frame+u->index)%8==0){
        const bool away=t->current_speed!=fp8::integer(0) && f.units_distance(u,t)>f.weapon_max_range(u,w)+64;
        m.chase=away?m.chase+1:0;
        if(m.chase>=6){m.chase=0;m.aim_until=0;f.stop_unit(u);f.order_done(u);return;}
    }
    auto go=[&](xy p){
        if(u->move_target.pos==p)return;
        if(u->path)u->path->state_flags|=1;
        f.set_flingy_move_target(u,p,t);
        f.u_unset_status_flag(u,unit_t::status_flag_immovable);
        u->move_target_timer=15;
    };
    if(m.aim_until>frame){go(m.aim);return;}
    if(m.still<10 || m.still%6)return;
    const xy c=t->sprite->position,pos=u->sprite->position,arm=pos-c;
    const int l=f.xy_length(arm),range=f.weapon_max_range(u,w)+radius(t)+radius(u)-10;
    if(!l)return;
    static const int turn[][2]={{248,64},{222,128},{181,181},{128,222},{64,248},{0,256}};
    xy best{};
    int score=1<<20;
    for(auto& k:turn)for(int s:{1,-1})for(int back:{0,28}){
        const xy p=c+xy((arm.x*k[0]-arm.y*k[1]*s)/256,(arm.y*k[0]+arm.x*k[1]*s)/256)*(range-back)/l;
        const int n=f.xy_length(p-pos);
        if(n<12 || n>=score || n>192 || !f.is_in_map_bounds(p) || !f.unit_type_can_fit_at(u->unit_type,p) || !vacant(f,u,p))continue;
        bool claimed=false;
        for(auto* v:ptr(f.st.player_units[0])){
            auto& other=movers[v->index];
            if(v!=u && other.id==f.get_unit_id_32(v).raw_value && other.aim_until>frame && f.xy_length(other.aim-p)<radius(u)*2)claimed=true;
        }
        if(claimed || !f.is_reachable(pos,p))continue;
        score=n;best=p;
    }
    if(score==1<<20)return;
    m.aim=best;m.aim_until=frame+72;m.still=0;go(best);
}
// Places for a group: melee in front, artillery and healers behind, each rank
// ordered so that paths do not cross, sized for the units that stand in it.
struct ModernFormation {
    bool active=false;
    std::array<bwgame::xy,1700> places{};
    std::array<unsigned,1700> owners{};
    template<class Selection> void prepare(DesktopOrders& orders,bwgame::state_functions& f,const Selection& selection,bwgame::xy goal,bool queue,bool attack){
        using namespace bwgame;
        std::vector<unit_t*> ground,air;
        for(auto id:selection)if(auto* u=f.get_unit(id)){
            if(u->owner || f.unit_dead(u) || f.us_hidden(u) || f.ut_building(u) || !f.ut_can_move(u) || !f.unit_can_move(u) || f.u_burrowed(u))continue;
            if(f.u_flying(u))air.push_back(u);
            else if(!f.ut_worker(u))ground.push_back(u);
        }
        for(auto* list:{&ground,&air})if(list->size()>=3 && f.is_in_map_bounds(goal))arrange(orders,f,*list,goal,queue,attack,list==&air);
    }
    void arrange(DesktopOrders& orders,bwgame::state_functions& f,std::vector<bwgame::unit_t*>& units,bwgame::xy goal,bool queue,bool attack,bool air){
        using namespace bwgame;
        xy from{};
        for(auto* u:units){
            xy p=u->sprite->position;
            if(queue){
                if(!u->order_queue.empty())p=u->order_queue.back().target.position;
                else if(!standing(u))p=u->order_target.pos;
            }
            from+=p;
        }
        from=from/int(units.size());
        const xy d=goal-from;
        const int length=f.xy_length(d);
        if(length<64)return;
        auto side=[&](const unit_t* u){auto r=u->sprite->position-from;return (r.y*d.x-r.x*d.y)/length;};
        auto role=[&](const unit_t* u){
            if(f.unit_is(u,UnitTypes::Terran_Medic) || f.unit_is(u,UnitTypes::Zerg_Defiler) || f.unit_is(u,UnitTypes::Protoss_High_Templar))return 3;
            if(f.unit_is_tank(u) || f.unit_is(u,UnitTypes::Protoss_Reaver) || f.unit_is_carrier(u))return 2;
            const auto* w=f.unit_ground_weapon(u);
            return w && w->max_range<=64?0:1;
        };
        std::stable_sort(units.begin(),units.end(),[&](unit_t* a,unit_t* b){
            if(role(a)!=role(b))return role(a)<role(b);
            auto forward=[&](unit_t* u){return u->sprite->position.x*d.x+u->sprite->position.y*d.y;};
            return forward(a)>forward(b);
        });
        long area=0;
        for(auto* u:units){const int s=radius(u)*2+(air?14:6);area+=s*s;}
        int width=48;
        while(width*width<area*(air?2:3)/(air?1:2))width+=8;
        struct Place { unit_t* u; int side,depth; };
        std::vector<Place> places;
        int depth=0;
        for(size_t i=0;i<units.size();){
            size_t end=i;
            int used=0,row=0;
            while(end<units.size()){
                const int s=radius(units[end])*2+(air?14:6);
                if(end>i && used+s>width)break;
                used+=s;row=std::max(row,s);++end;
            }
            std::stable_sort(units.begin()+i,units.begin()+end,[&](unit_t* a,unit_t* b){return side(a)<side(b);});
            int x=-used/2;
            for(;i<end;++i){
                const int s=radius(units[i])*2+(air?14:6);
                places.push_back({units[i],x+s/2,depth+row/2});
                x+=s;
            }
            depth+=row;
        }
        const int front=attack?std::min(depth/2,48):depth/2;
        std::vector<std::pair<xy,int>> taken;
        // Leave passages free, unless the order itself is to hold one.
        const bool plug=air || narrow(f,goal);
        auto beyond_gap=[&](xy q){
            if(plug)return false;
            // Also keep clear of its mouth, where the others still arrive.
            const int n=f.xy_length(q-goal),far=n+88;
            if(!n)return false;
            for(int i=24;i<far+24;i+=24){
                const xy p=goal+(q-goal)*std::min(i,far)/n;
                if(f.is_in_map_bounds(p) && f.is_walkable(p)){if(narrow(f,p))return true;}
                else if(i>=n)break;
            }
            return false;
        };
        for(auto& p:places){
            auto* u=p.u;
            const int back=p.depth-front,r=radius(u);
            xy best=goal;
            auto usable=[&](xy q){
                if(!f.is_in_map_bounds(q))return false;
                for(auto& t:taken)if(f.xy_length(t.first-q)<(t.second+r)*9/10)return false;
                if(air)return f.is_in_map_bounds(u->unit_type,q);
                return f.unit_type_can_fit_at(u->unit_type,q) && f.get_ground_height_at(q)==f.get_ground_height_at(goal) && f.is_reachable(goal,q);
            };
            const xy slot=goal+(xy(-d.y,d.x)*p.side-d*back)/length;
            bool found=usable(slot) && !beyond_gap(slot);
            if(found)best=slot;
            // Walls: spiral out to the closest free place that is still reachable.
            for(int ring=1;ring<=14 && !found;++ring){
                int score=1<<20;
                for(int k=0;k<8*ring;++k){
                    const int e=k/(2*ring),o=k%(2*ring)-ring;
                    const xy q=goal+(e==0?xy(o,-ring):e==1?xy(ring,o):e==2?xy(-o,ring):xy(-ring,-o))*14;
                    const int n=f.xy_length(q-slot);
                    if(n<score && usable(q) && !beyond_gap(q)){score=n;best=q;found=true;}
                }
            }
            taken.push_back({best,r});
            places_of(f,u)=best;
            auto& m=orders.mover(f,u);
            m.lane=std::max(-64,std::min(64,p.side*128/std::max(1,width)));
            m.crowd=width+depth/2;
            m.home={};m.still=0;
            m.goal=best;m.engage=attack && role(u)!=3;m.retries=0;
        }
        active=true;
    }
    bwgame::xy& places_of(bwgame::state_functions& f,const bwgame::unit_t* u){
        owners[u->index]=f.get_unit_id_32(u).raw_value;
        return places[u->index];
    }
    bool has(bwgame::state_functions& f,const bwgame::unit_t* u)const{return active && owners[u->index]==f.get_unit_id_32(u).raw_value;}
};
// Separate landing places, each with room for the largest passenger.
struct Landing {
    std::vector<bwgame::xy> used;
    bwgame::xy place(bwgame::state_functions& f,const bwgame::unit_t* ship,bwgame::xy goal){
        using namespace bwgame;
        const unit_t* cargo=nullptr;
        unsigned count=0;
        for(const unit_t* u:f.loaded_units(ship)){++count;if(!cargo || radius(u)>radius(cargo))cargo=u;}
        if(!cargo)return goal;
        const int step=radius(cargo)*2+2;
        xy best=goal;
        int score=1<<20;
        for(int ring=0;ring<=9;++ring){
            for(int k=0;k<std::max(1,8*ring);++k){
                xy p=goal;
                if(ring){
                    const int e=k/(2*ring),o=k%(2*ring)-ring;
                    p+=(e==0?xy(o,-ring):e==1?xy(ring,o):e==2?xy(-o,ring):xy(-ring,-o))*32;
                }
                if(!f.is_in_map_bounds(ship->unit_type,p) || !f.unit_type_can_fit_at(cargo->unit_type,p))continue;
                if(f.is_walkable(goal) && !f.is_reachable(goal,p))continue;
                bool apart=true;
                for(auto& q:used)if(f.xy_length(q-p)<84){apart=false;break;}
                if(!apart)continue;
                unsigned room=0;
                for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x){
                    const xy q=p+xy(x,y)*step;
                    if(f.is_in_map_bounds(q) && f.unit_type_can_fit_at(cargo->unit_type,q) && vacant(f,cargo,q,false))++room;
                }
                if(!room)continue;
                const int n=f.xy_length(p-goal)+(room<count?int(count-room)*40:0);
                if(n<score){score=n;best=p;}
            }
            if(score<=ring*32)break;
        }
        used.push_back(best);
        return best;
    }
};
// Workers on the way to a patch or already digging there.
int patch_load(const bwgame::state_functions& f,const bwgame::unit_t* self,const bwgame::unit_t* patch)const{
    int n=0;
    for(auto* u:ptr(f.st.player_units[self->owner]))
        if(u!=self && f.ut_worker(u) && !f.unit_dead(u) && u->worker.target_resource_unit==patch && f.u_gathering(u))++n;
    return n;
}
void balance_workers(bwgame::state_functions& f){
    using namespace bwgame;
    if(!(automation_flags&512) || f.st.current_frame%48)return;
    for(auto* u:ptr(f.st.player_units[0])){
        if(!f.ut_worker(u) || f.unit_dead(u) || u->order_type->id!=Orders::MoveToMinerals || (u->carrying_flags&3))continue;
        auto* t=u->order_target.unit;
        if(!t || !f.unit_is_mineral_field(t))continue;
        const int here=patch_load(f,u,t);
        if(here<2)continue;
        unit_t* best=nullptr;int load=here-1,near=1<<20;
        for(auto* v:f.find_units(f.square_at(t->sprite->position,256))){
            if(!f.unit_is_mineral_field(v) || !v->building.resource.resource_count || !(v->sprite->visibility_flags&1) ||
               f.get_ground_height_at(v->sprite->position)!=f.get_ground_height_at(t->sprite->position) || !f.is_reachable(u->sprite->position,v->sprite->position))continue;
            const int n=patch_load(f,u,v),d=f.xy_length(v->sprite->position-t->sprite->position);
            if(n<load || (n==load && best && d<near)){best=v;load=n;near=d;}
        }
        if(best && best!=t){f.set_unit_order(u,f.get_order_type(Orders::Harvest1),best);return;}
    }
}
int target_bias(const bwgame::state_functions& f,const bwgame::unit_t* u,const bwgame::unit_t* t)const{
    if(u->owner || !modern() || !(automation_flags&384))return 0;
    int bias=0;
    if(automation_flags&128){
        // Strong attackers that already reach this unit come first.
        const auto* w=f.u_flying(u)?f.unit_air_weapon(t):f.unit_ground_weapon(t);
        if(w){
            const int rate=w->damage_amount*std::max(1,int(w->bullet_count))*24/std::max(1,int(w->cooldown));
            bias-=std::min(96,rate*2)*(f.units_distance(u,t)<=f.weapon_max_range(t,w)+32?2:1)/2;
        }
    }
    if(automation_flags&256){
        const int life=(t->hp+(t->unit_type->has_shield?t->shield_points:bwgame::fp8::integer(0))).integer_part();
        if(incoming[t->index]>=life)bias+=400;
    }
    return bias;
}
void count_incoming(bwgame::state_functions& f){
    using namespace bwgame;
    incoming.fill(0);
    for(auto* u:ptr(f.st.player_units[0])){
        auto* t=u->order_target.unit;
        if(!t || !t->sprite || f.unit_dead(u) || u->order_type->id!=Orders::AttackUnit || f.unit_target_out_of_max_range(u,t))continue;
        const auto* w=f.u_flying(t)?f.unit_air_weapon(u):f.unit_ground_weapon(u);
        if(w)incoming[t->index]+=std::max(1,int(w->damage_amount)*std::max(1,int(w->bullet_count))-t->unit_type->armor);
    }
}
void modern_step(bwgame::state_functions& f){
    using namespace bwgame;
    if(automation_flags&256)count_incoming(f);
    surround(f);
    for(auto* u:ptr(f.st.player_units[0])){
        if(!can_steer(f,u))continue;
        auto& m=mover(f,u);
        finish_trip(f,u,m);
        return_home(f,u,m);
        unblock(f,u,m);
        find_firing_place(f,u,m);
        if(u->order_type->id==Orders::AttackMove && u->main_order_timer>6)u->main_order_timer=6;
        if((f.st.current_frame+u->index)%4==0)traffic(f,u);
        steer(f,u,m);
    }
    balance_workers(f);
}
