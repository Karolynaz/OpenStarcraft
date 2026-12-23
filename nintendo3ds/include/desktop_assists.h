// DesktopOrders members. Run only on simulation ticks so replays and saves agree.
static bool idle(const bwgame::unit_t* u){
    using namespace bwgame;
    auto o=u->order_type->id;
    return u->order_queue.empty() && (o==Orders::Guard || o==Orders::PlayerGuard || o==Orders::Nothing || o==Orders::MedicIdle);
}
void assist(bwgame::state_functions& f,bwgame::unit_t* u,const Engine::UnitPolicy& policy){
    using namespace bwgame;
    if(!policy.spell || !idle(u) || policy.spell>=unsigned(Orders::None) || f.u_burrowed(u))return;
    Orders spell=Orders(policy.spell);
    bool repair=spell==Orders::Repair;
    bool shield=spell==Orders::CastDefensiveMatrix;
    bool restore=spell==Orders::CastRestoration;
    bool friendly=repair || shield || restore;
    if(!(automation_flags & (repair?2:4)))return;
    auto* o=f.get_order_type(spell);
    int radius=192;
    const tech_type_t* tech=nullptr;
    if(repair){
        if(!f.unit_is(u,UnitTypes::Terran_SCV))return;
    }else{
        if(o->tech_type==TechTypes::None || u->spell_cooldown)return;
        tech=f.get_tech_type(o->tech_type);
        if(!f.unit_can_use_tech(u,tech) || u->energy<fp8::integer(tech->energy_cost))return;
        radius=o->weapon==WeaponTypes::None?f.unit_sight_range(u,true):f.weapon_max_range(u,f.get_weapon_type(o->weapon));
    }
    unit_t* best=nullptr;
    int score=0;
    for(auto* t:f.find_units(f.square_at(u->position,radius))){
        if(t==u || f.unit_dead(t) || f.us_hidden(t) || f.ut_turret(t) || f.u_invincible(t) || f.xy_length(t->position-u->position)>radius)continue;
        if(friendly ? t->owner!=0 : t->owner>=8 || !f.unit_target_is_enemy(u,t) || !(t->sprite->visibility_flags&1) || f.unit_is_undetected(t,0))continue;
        int missing=(t->unit_type->hitpoints-t->hp).integer_part();
        int weight=t->hp.integer_part()+1;
        switch(spell){
        case Orders::Repair:
            if(!f.ut_mechanical(t)||f.unit_race(t)!=race_t::terran||!f.u_completed(t)||missing<=0)continue;
            weight=missing;break;
        case Orders::CastDefensiveMatrix:
            if(f.ut_building(t)||t->defensive_matrix_timer || !missing || !f.unit_tech_target_valid(u,tech,t))continue;
            weight=missing;break;
        case Orders::CastRestoration:
            if(!(t->lockdown_timer||t->irradiate_timer||t->plague_timer||t->ensnare_timer||t->blinded_by) || !f.unit_tech_target_valid(u,tech,t))continue;
            break;
        case Orders::CastFeedback:
            if(!f.ut_has_energy(t)||t->energy.integer_part()<50 || !f.unit_tech_target_valid(u,tech,t))continue;
            weight=t->energy.integer_part();break;
        case Orders::CastLockdown:
            if(t->lockdown_timer || !f.ut_mechanical(t) || f.ut_building(t))continue;
            break;
        case Orders::CastParasite:if(t->parasite_flags&1 || f.ut_building(t))continue;break;
        case Orders::CastOpticalFlare:if(t->blinded_by || f.ut_building(t))continue;break;
        default:return;
        }
        if(!friendly && o->weapon!=WeaponTypes::None && !f.weapon_can_target_unit(f.get_weapon_type(o->weapon),t,u))continue;
        if(weight>score){best=t;score=weight;}
    }
    if(!best)return;
    action_state state;action_functions actions(f.st,state);
    actions.action_select(0,u);
    actions.action_order(0,o,best->position,best,nullptr,false);
}

// Only credit actual combat losses. Consumed Drones and scripted removals are excluded.
std::array<unsigned,3> losses{};
static int worker_slot(bwgame::UnitTypes t){
    using namespace bwgame;
    return t==UnitTypes::Terran_SCV?0:t==UnitTypes::Protoss_Probe?1:t==UnitTypes::Zerg_Drone?2:-1;
}
void combat_loss(const bwgame::unit_t* u){
    if(!(automation_flags&8) || u->owner)return;
    int slot=worker_slot(u->unit_type->id);
    if(slot>=0 && losses[slot]<200)++losses[slot];
}
void production(bwgame::state_functions& f){
    using namespace bwgame;
    if(!(automation_flags&24) || f.st.current_frame%12)return;
    action_state state;
    action_functions actions(f.st,state);
    bool used_larva=false;
    for(auto* u:ptr(f.st.player_units[0])){
        if(f.unit_dead(u)||f.us_hidden(u)||!f.u_completed(u)||f.unit_is_disabled(u)||!u->build_queue.empty())continue;
        bool larva=f.unit_is(u,UnitTypes::Zerg_Larva);
        auto* parent=larva?u->connected_unit:u;
        if(!parent || parent->owner || (larva && (used_larva || u->order_type->id==Orders::ZergUnitMorph)))continue;
        if(!larva && !f.unit_is_factory(u) && !f.unit_is_reaver(u) && !f.unit_is_carrier(u))continue;
        if(f.unit_is_hatchery(u))continue;
        UnitTypes type=UnitTypes::None;
        if((automation_flags&8) && losses[0] && f.unit_is(u,UnitTypes::Terran_Command_Center))type=UnitTypes::Terran_SCV;
        else if((automation_flags&8) && losses[1] && f.unit_is(u,UnitTypes::Protoss_Nexus))type=UnitTypes::Protoss_Probe;
        else if((automation_flags&8) && losses[2] && larva)type=UnitTypes::Zerg_Drone;
        else{
            const auto& policy=policies[parent->index];
            if(!(automation_flags&16) || policy.id!=f.get_unit_id_32(parent).raw_value || !policy.repeat || policy.repeat>106)continue;
            type=UnitTypes(policy.repeat-1);
        }
        auto* t=f.get_unit_type(type);
        if(!f.unit_can_build(u,t) || !f.has_available_resources_for(0,t) || !f.has_available_supply_for(0,t))continue;
        if(!actions.action_select(0,u))continue;
        if(larva){
            if(!actions.action_morph(0,t))continue;
            used_larva=true;
        }else if(f.unit_is_reaver(u) || f.unit_is_carrier(u)){
            if(!actions.action_train_fighter(0))continue;
        }else if(!actions.action_train(0,t))continue;
        int slot=worker_slot(type);
        if(slot>=0 && losses[slot])--losses[slot];
    }
}
