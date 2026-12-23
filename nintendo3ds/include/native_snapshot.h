#pragma once

#include "state_archive.h"
#include <cstdint>
#include <cstring>

namespace port3ds { namespace detail {

class NativeSnapshot {
    using State = bwgame::state;
    StateArchive& archive_;
    bwgame::state_functions& functions_;
    State& state_;

    std::vector<bwgame::path_t*> paths_;
    std::vector<bwgame::thingy_t*> thingies_;

    static constexpr size_t seen_cap_ = 16384;
    std::vector<const void*> seen_keys_;
    std::vector<uint32_t> seen_stamps_;
    uint32_t seen_epoch_ = 0;

    bool seen_insert(const void* ptr) {
        if (seen_stamps_.empty()) {
            seen_keys_.assign(seen_cap_, nullptr);
            seen_stamps_.assign(seen_cap_, 0);
        }
        const std::uintptr_t v = reinterpret_cast<std::uintptr_t>(ptr);
        size_t slot = size_t((v ^ (v >> 16)) * 0x9e3779b1u) & (seen_cap_ - 1);
        while (seen_stamps_[slot] == seen_epoch_) {
            if (seen_keys_[slot] == ptr) return false;
            slot = (slot + 1) & (seen_cap_ - 1);
        }
        seen_stamps_[slot] = seen_epoch_;
        seen_keys_[slot] = ptr;
        return true;
    }

    template<class T, class Container>
    void indexed(T*& pointer, Container& values) {
        unsigned index = 0;
        if (!archive_.reading() && pointer) {
            require_snapshot(!values.empty());
            const auto* base = values.data();
            const std::uintptr_t p = reinterpret_cast<std::uintptr_t>(pointer);
            const std::uintptr_t b = reinterpret_cast<std::uintptr_t>(base);
            const std::uintptr_t e = reinterpret_cast<std::uintptr_t>(base + values.size());
            require_snapshot(p >= b && p < e);
            const size_t diff = size_t(pointer - base);
            require_snapshot(diff < values.size() && &base[diff] == pointer);
            index = unsigned(diff) + 1;
        }
        archive_.value(index);
        require_snapshot(index <= values.size());
        if (archive_.reading()) pointer = index ? &values[index - 1] : nullptr;
    }

    template<class T>
    void dynamic_ref(T*& pointer, const std::vector<T*>& values) {
        unsigned index = 0;
        if (!archive_.reading() && pointer) {
            const auto found = std::find(values.begin(), values.end(), pointer);
            require_snapshot(found != values.end());
            index = unsigned(found - values.begin()) + 1;
        }
        archive_.value(index);
        require_snapshot(index <= values.size());
        if (archive_.reading()) pointer = index ? values[index - 1] : nullptr;
    }

    template<class T, class Pool>
    void pooled(T*& pointer, Pool& pool, unsigned limit) {
        unsigned index = !archive_.reading() && pointer ? unsigned(pointer->index) + 1 : 0;
        archive_.value(index);
        require_snapshot(index <= limit);
        if (archive_.reading()) {
            pointer = index ? pool.try_get(index - 1) : nullptr;
            require_snapshot(!index || pointer);
        }
    }

    void ref(bwgame::unit_t*& pointer) { pooled(pointer, state_.units_container, 1700); }
    void ref(const bwgame::unit_t*& pointer) { pooled(pointer, state_.units_container, 1700); }
    void ref(bwgame::sprite_t*& pointer) { pooled(pointer, state_.sprites_container, 2500); }
    void ref(bwgame::image_t*& pointer) { pooled(pointer, state_.images_container, 5000); }
    void ref(bwgame::bullet_t*& pointer) { pooled(pointer, state_.bullets_container, 100); }
    void ref(bwgame::order_t*& pointer) { pooled(pointer, state_.orders_container, 2000); }
    void ref(bwgame::path_t*& pointer) { dynamic_ref(pointer, paths_); }
    void ref(bwgame::thingy_t*& pointer) { dynamic_ref(pointer, thingies_); }
    void ref(const bwgame::trigger*& pointer) { indexed(pointer, state_.game->triggers); }
    void ref(const bwgame::regions_t::region*& pointer) { indexed(pointer, state_.game->regions.regions); }

    template<class T, class Types>
    void type_ref(const T*& pointer, const Types& types) {
        unsigned index = !archive_.reading() && pointer ? unsigned(pointer->id) + 1 : 0;
        archive_.value(index);
        require_snapshot(index <= types.vec.size());
        if (archive_.reading()) pointer = index ? &types.vec[index - 1] : nullptr;
    }

    void ref(const bwgame::unit_type_t*& pointer) { type_ref(pointer, state_.game->unit_types); }
    void ref(const bwgame::weapon_type_t*& pointer) { type_ref(pointer, state_.game->weapon_types); }
    void ref(const bwgame::upgrade_type_t*& pointer) { type_ref(pointer, state_.game->upgrade_types); }
    void ref(const bwgame::tech_type_t*& pointer) { type_ref(pointer, state_.game->tech_types); }
    void ref(const bwgame::flingy_type_t*& pointer) { type_ref(pointer, state_.global->flingy_types); }
    void ref(const bwgame::sprite_type_t*& pointer) { type_ref(pointer, state_.global->sprite_types); }
    void ref(const bwgame::image_type_t*& pointer) { type_ref(pointer, state_.global->image_types); }
    void ref(const bwgame::order_type_t*& pointer) { type_ref(pointer, state_.global->order_types); }

    void script(bwgame::iscript_state_t& state) {
        const auto& scripts = state_.global->iscript.scripts;
        int key = -1;
        if (!archive_.reading() && state.current_script) {
            key = state.current_script->id;
        }
        archive_.value(key);
        if (archive_.reading()) {
            const auto found = scripts.find(key);
            require_snapshot(key == -1 || found != scripts.end());
            state.current_script = key == -1 ? nullptr : &found->second;
        }
        archive_.fields(state.program_counter, state.return_address, state.animation, state.wait);
    }

    template<class List, class Reference>
    void links(List& list, unsigned limit, Reference reference) {
        if (!archive_.reading()) {
            unsigned size = 0;
            for (const auto& item : list) { (void)item; require_snapshot(++size <= limit); }
            archive_.count(size, limit);
            for (auto& item : list) {
                auto* pointer = &item;
                reference(pointer);
            }
            return;
        }
        list.clear();
        if (++seen_epoch_ == 0) {
            std::fill(seen_stamps_.begin(), seen_stamps_.end(), 0);
            seen_epoch_ = 1;
        }
        const auto size = archive_.count(0, limit);
        for (unsigned i = 0; i < size; ++i) {
            typename List::pointer pointer = nullptr;
            reference(pointer);
            require_snapshot(pointer && seen_insert(pointer));
            list.push_back(*pointer);
        }
    }

    template<class List>
    void links(List& list, unsigned limit) {
        links(list, limit, [&](auto*& pointer) { ref(pointer); });
    }

    template<class Pool>
    void pool_size(Pool& pool, unsigned limit) {
        const unsigned size = archive_.count(pool.size, limit);
        if (archive_.reading()) {
            pool.free_list.clear();
            // Reuse existing chunks to keep peak heap usage near normal gameplay.
            while (pool.size < size) pool.grow(false);
            while (pool.size > size) {
                // A pool's last chunk may be partial; each recorded size must
                // match a real allocation boundary.
                const unsigned chunk = pool.list.back().size();
                const unsigned removed = pool.size % chunk ? pool.size % chunk : chunk;
                require_snapshot(pool.size - removed >= size);
                pool.list.pop_back();
                pool.size -= removed;
            }
            require_snapshot(pool.size == size);
        }
    }

    template<class Pool, class Object>
    void pool_objects(Pool& pool, unsigned limit, Object object) {
        links(pool.free_list, limit);
        std::vector<bool> free(limit, false);
        for (const auto& item : pool.free_list) free[item.index] = true;
        for (unsigned position = 0; position < pool.size; ++position) {
            const unsigned index = position ? limit - position : 0;
            object(*pool.at(index), free[index]);
        }
    }

    template<class List, class T>
    void dynamic_objects(List& list, std::vector<T*>& index, unsigned limit) {
        if (archive_.reading()) {
            auto size = archive_.count(0, limit);
            list.resize(size);
        } else archive_.count(list.size(), limit);
        index.reserve(list.size());
        for (auto& item : list) index.push_back(&item);
    }

    void object(bwgame::target_t& target) {
        archive_.value(target.pos);
        ref(target.unit);
    }

    void object(bwgame::thingy_t& thingy) {
        archive_.value(thingy.hp);
        ref(thingy.sprite);
    }

    void object(bwgame::flingy_t& flingy) {
        object(static_cast<bwgame::thingy_t&>(flingy));
        object(flingy.move_target);
        ref(flingy.flingy_type);
        archive_.fields(flingy.next_movement_waypoint, flingy.next_target_waypoint,
                        flingy.movement_flags, flingy.heading, flingy.flingy_turn_rate,
                        flingy.next_velocity_direction, flingy.flingy_movement_type,
                        flingy.position, flingy.exact_position, flingy.flingy_top_speed,
                        flingy.current_speed, flingy.next_speed, flingy.velocity,
                        flingy.flingy_acceleration, flingy.current_velocity_direction,
                        flingy.desired_velocity_direction, flingy.order_signal);
    }

    void object(bwgame::bullet_t& bullet) {
        object(static_cast<bwgame::flingy_t&>(bullet));
        ref(bullet.bullet_target);
        ref(bullet.weapon_type);
        ref(bullet.bullet_owner_unit);
        ref(bullet.prev_bounce_unit);
        archive_.fields(bullet.bullet_state, bullet.bullet_target_pos, bullet.remaining_time,
                        bullet.hit_flags, bullet.remaining_bounces, bullet.owner,
                        bullet.hit_near_target_position_index);
    }

    void object(bwgame::image_t& image) {
        ref(image.image_type);
        ref(image.sprite);
        script(image.iscript_state);
        archive_.fields(image.modifier, image.frame_index_offset, image.flags, image.offset,
                        image.frame_index_base, image.frame_index, image.modifier_data1,
                        image.modifier_data2, image.frozen_y_value);
        if (archive_.reading()) {
            image.grp = image.image_type ? state_.global->image_grp.at(size_t(image.image_type->id)) : nullptr;
        }
    }

    void object(bwgame::sprite_t& sprite) {
        ref(sprite.sprite_type);
        ref(sprite.main_image);
        links(sprite.images, 5000);
        archive_.fields(sprite.owner, sprite.selection_index, sprite.visibility_flags,
                        sprite.elevation_level, sprite.flags, sprite.selection_timer,
                        sprite.width, sprite.height, sprite.position);
    }

    void object(bwgame::order_t& order) {
        ref(order.order_type);
        ref(order.target.unit);
        ref(order.target.unit_type);
        archive_.value(order.target.position);
    }

    void object(bwgame::path_t& path) {
        auto points = [&](auto& sequence, unsigned limit, auto transfer) {
            const auto count = archive_.count(sequence.size(), limit);
            if (archive_.reading()) {
                sequence.clear();
                for (unsigned i = 0; i < count; ++i) {
                    typename std::remove_reference<decltype(sequence)>::type::value_type value{};
                    transfer(value);
                    sequence.push_back(value);
                }
            } else for (auto& value : sequence) transfer(value);
        };
        points(path.long_path, 5000, [&](auto& region) { ref(region); });
        points(path.short_path, 4096, [&](auto& point) { archive_.value(point); });
        archive_.fields(path.delay, path.creation_frame, path.state_flags, path.full_long_path_size,
                        path.current_long_path_index, path.current_short_path_index, path.source,
                        path.destination, path.next, path.last_collision_unit,
                        path.last_collision_speed, path.slide_free_direction);
    }

    void object(bwgame::unit_t& unit);
    void world_fields();

public:
    NativeSnapshot(StateArchive& archive, bwgame::state_functions& functions)
        : archive_(archive), functions_(functions), state_(functions.st) {}

    void transfer();
};

inline void NativeSnapshot::object(bwgame::unit_t& unit) {
    using namespace bwgame;
    object(static_cast<flingy_t&>(unit));
    ref(unit.unit_type);
    require_snapshot(unit.unit_type);
    ref(unit.order_type);
    require_snapshot(unit.order_type);
    ref(unit.order_unit_type);
    ref(unit.previous_unit_type);
    ref(unit.secondary_order_type);
    ref(unit.subunit);
    ref(unit.auto_target_unit);
    ref(unit.connected_unit);
    ref(unit.current_build_unit);
    ref(unit.path);
    ref(unit.irradiated_by);
    object(unit.order_target);
    links(unit.order_queue, 2000);
    archive_.sequence(unit.build_queue, 5, [&](auto& type) { ref(type); });
    archive_.sequence(unit.build_queue_limbo, 5, [&](auto& type) { ref(type); });

    archive_.fields(unit.owner, unit.order_state, unit.main_order_timer,
        unit.ground_weapon_cooldown, unit.air_weapon_cooldown, unit.spell_cooldown,
        unit.shield_points, unit.order_queue_count, unit.order_process_timer,
        unit.unknown_0x086, unit.attack_notify_timer, unit.last_event_timer,
        unit.last_event_color, unit.rank_increase, unit.kill_count,
        unit.last_attacking_player, unit.secondary_order_timer, unit.user_action_flags,
        unit.cloak_counter, unit.movement_state, unit.energy, unit.damage_overlay_state,
        unit.hp_construction_rate, unit.shield_construction_rate, unit.remaining_build_time,
        unit.previous_hp, unit.loaded_units, unit.status_flags, unit.carrying_flags,
        unit.wireframe_randomizer, unit.secondary_order_state, unit.move_target_timer,
        unit.detected_flags, unit.pathing_collision_counter, unit.pathing_flags,
        unit.unused_0x106, unit.is_being_healed, unit.terrain_no_collision_bounds,
        unit.remove_timer, unit.defensive_matrix_hp, unit.defensive_matrix_timer,
        unit.stim_timer, unit.ensnare_timer, unit.lockdown_timer, unit.irradiate_timer,
        unit.stasis_timer, unit.plague_timer, unit.storm_timer, unit.irradiate_owner,
        unit.parasite_flags, unit.cycle_counter, unit.blinded_by, unit.maelstrom_timer,
        unit.acid_spore_count, unit.acid_spore_time, unit.next_hit_near_target_position_index,
        unit.air_strength, unit.ground_strength, unit.repulse_flags, unit.repulse_direction,
        unit.repulse_index, unit.unit_finder_bounding_box, unit.unit_finder_visited,
        unit.unit_finder_index_from, unit.unit_finder_index_to);
    require_snapshot(unit.owner >= 0 && unit.owner < 12);

    if (functions_.unit_is_fighter(&unit)) {
        ref(unit.fighter.parent);
        archive_.value(unit.fighter.is_outside);
    } else if (functions_.unit_is_carrier(&unit) || functions_.unit_is_reaver(&unit)) {
        auto& hangar = functions_.unit_is_carrier(&unit) ? unit.carrier : unit.reaver;
        if (archive_.reading()) new (&hangar) typename std::remove_reference<decltype(hangar)>::type{};
        links(hangar.inside_units, 1700);
        links(hangar.outside_units, 1700);
        archive_.fields(hangar.inside_count, hangar.outside_count);
    } else if (functions_.unit_is_ghost(&unit)) {
        ref(unit.ghost.nuke_dot);
    } else if (functions_.unit_is_vulture(&unit)) {
        archive_.value(unit.vulture.spider_mine_count);
    }

    if (functions_.ut_worker(&unit)) {
        ref(unit.worker.powerup);
        ref(unit.worker.target_resource_unit);
        ref(unit.worker.gather_target);
        archive_.fields(unit.worker.target_resource_position, unit.worker.repair_timer,
                        unit.worker.is_gathering, unit.worker.resources_carried);
    }
    auto& building = unit.building;
    ref(building.addon);
    ref(building.addon_build_type);
    ref(building.researching_type);
    ref(building.upgrading_type);
    object(building.rally);
    archive_.fields(building.upgrade_research_time, building.larva_timer, building.is_landing,
                    building.creep_timer, building.upgrading_level);
    if (functions_.ut_resource(&unit)) {
        auto& resource = building.resource;
        if (archive_.reading()) new (&resource.gather_queue) decltype(resource.gather_queue){};
        links(resource.gather_queue, 1700);
        archive_.fields(resource.resource_count, resource.resource_iscript, resource.is_being_gathered);
    } else if (functions_.unit_is_nydus(&unit)) {
        ref(building.nydus.exit);
    } else if (functions_.unit_is(&unit, UnitTypes::Protoss_Pylon)) {
        ref(building.pylon.psi_field_sprite);
    } else if (functions_.unit_is(&unit, UnitTypes::Terran_Nuclear_Silo)) {
        ref(building.silo.nuke);
        archive_.value(building.silo.ready);
    } else if (functions_.unit_is_hatchery(&unit)) {
        archive_.value(building.hatchery.larva_spawn_side_values);
    } else if (functions_.ut_powerup(&unit)) {
        archive_.value(building.powerup.origin);
    }
}

inline void NativeSnapshot::world_fields() {
    auto& st = state_;
    archive_.fields(st.update_tiles_countdown, st.creep_revision, st.order_timer_counter,
        st.secondary_order_timer_counter, st.current_frame, st.players, st.alliances,
        st.upgrade_levels, st.upgrade_upgrading, st.tech_researched, st.tech_researching,
        st.unit_counts, st.completed_unit_counts, st.factory_counts, st.building_counts,
        st.non_building_counts, st.completed_factory_counts, st.completed_building_counts,
        st.completed_non_building_counts, st.total_buildings_ever_completed,
        st.total_non_buildings_ever_completed, st.unit_score, st.building_score,
        st.supply_used, st.supply_available, st.shared_vision, st.random_counts,
        st.total_random_counts, st.lcg_rand_state, st.last_error, st.trigger_timer,
        st.trigger_wait_timers, st.trigger_waiting, st.active_orders_size, st.active_bullets_size,
        st.active_thingies_size, st.prev_bullet_heading_offset_clockwise, st.current_minerals,
        st.current_gas, st.total_minerals_gathered, st.total_gas_gathered, st.recent_lurker_hits,
        st.recent_lurker_hit_current_index, st.update_psionic_matrix, st.disruption_webbed_units,
        st.cheats_enabled, st.cheat_operation_cwal);
    for (auto& tile : st.tiles) archive_.value(tile);
    for (auto& index : st.tiles_mega_tile_index) archive_.value(index);
    for (auto& location : st.locations) archive_.value(location);
    archive_.bytes(st.repulse_field.data(), st.repulse_field.size());

    for (auto& triggers : st.running_triggers) {
        archive_.sequence(triggers, st.game->triggers.size(), [&](auto& trigger) {
            ref(trigger.t);
            archive_.fields(trigger.flags, trigger.current_action_index);
            require_snapshot(trigger.t && trigger.current_action_index <= trigger.actions.size());
            for (auto& action : trigger.actions) archive_.value(action.flags);
        });
    }

    auto& creep = st.creep_life;
    archive_.fields(creep.recede_timer, creep.check_dead_unit_timer, creep.lists_size, creep.free_list_size);
    for (auto& entry : creep.entry_container) {
        if (archive_.reading()) {
            entry.hash_link = {};
            entry.list_link = {};
        }
        archive_.fields(entry.tile_pos, entry.n_neighboring_creep_tiles);
    }
    auto creep_ref = [&](auto*& entry) { indexed(entry, creep.entry_container); };
    links(creep.free_list, 1024, creep_ref);
    for (auto& list : creep.lists) links(list, 1024, creep_ref);
    for (auto& bucket : creep.table.buckets) links(bucket, 1024, creep_ref);
}

inline void NativeSnapshot::transfer() {
    auto& st = state_;
    pool_size(st.units_container, 1700);
    pool_size(st.sprites_container, 2500);
    pool_size(st.images_container, 5000);
    pool_size(st.bullets_container, 100);
    pool_size(st.orders_container, 2000);
    dynamic_objects(st.paths, paths_, 1024);
    dynamic_objects(st.thingies, thingies_, 500);

    if (archive_.reading()) {
        auto slot_index = [](unsigned position, unsigned limit) {
            return position ? limit - position : 0;
        };
        for (unsigned p = 0; p < st.units_container.size; ++p) {
            auto& u = *st.units_container.at(slot_index(p, 1700));
            static_assert(sizeof(u.carrier) >= sizeof(u.fighter) &&
                          sizeof(u.carrier) >= sizeof(u.vulture) &&
                          sizeof(u.carrier) >= sizeof(u.beacon) &&
                          sizeof(u.carrier) >= sizeof(u.ghost),
                          "carrier must cover the full unit union");
            static_assert(sizeof(u.building.resource) >= sizeof(u.building.pylon) &&
                          sizeof(u.building.resource) >= sizeof(u.building.hatchery) &&
                          sizeof(u.building.resource) >= sizeof(u.building.silo) &&
                          sizeof(u.building.resource) >= sizeof(u.building.powerup) &&
                          sizeof(u.building.resource) >= sizeof(u.building.nydus),
                          "resource must cover the full building union");
            u.link = {};
            u.player_units_link = {};
            u.cloaked_unit_link = {};
            u.order_queue.clear();
            std::memset(static_cast<void*>(&u.carrier), 0, sizeof(u.carrier));
            u.worker = {};
            u.building.addon = nullptr;
            u.building.addon_build_type = nullptr;
            u.building.upgrade_research_time = 0;
            u.building.researching_type = nullptr;
            u.building.upgrading_type = nullptr;
            u.building.larva_timer = 0;
            u.building.is_landing = false;
            u.building.creep_timer = 0;
            u.building.upgrading_level = 0;
            u.building.rally = {};
            std::memset(static_cast<void*>(&u.building.resource), 0, sizeof(u.building.resource));
        }
        for (unsigned p = 0; p < st.sprites_container.size; ++p) {
            auto& s = *st.sprites_container.at(slot_index(p, 2500));
            s.link = {};
            s.images.clear();
        }
        for (unsigned p = 0; p < st.images_container.size; ++p)
            st.images_container.at(slot_index(p, 5000))->link = {};
        for (unsigned p = 0; p < st.bullets_container.size; ++p)
            st.bullets_container.at(slot_index(p, 100))->link = {};
        for (unsigned p = 0; p < st.orders_container.size; ++p)
            st.orders_container.at(slot_index(p, 2000))->link = {};
        for (auto& path : st.paths) path.link = {};
        for (auto& thingy : st.thingies) thingy.link = {};
    }

    pool_objects(st.units_container, 1700, [&](auto& unit, bool free) {
        archive_.value(unit.unit_id_generation);
        if (!free) object(unit);
        else if (archive_.reading()) {
            // The bootstrap map may have used this slot. Idle pool entries
            // must never resolve as live units through a stale generation ID.
            unit.unit_type = nullptr;
            unit.order_type = nullptr;
            unit.sprite = nullptr;
        }
    });
    pool_objects(st.sprites_container, 2500, [&](auto& sprite, bool free) {
        if (!free) object(sprite);
        else if (archive_.reading()) {
            sprite.sprite_type = nullptr;
            sprite.main_image = nullptr;
        }
    });
    pool_objects(st.images_container, 5000, [&](auto& image, bool free) {
        if (!free) object(image);
        else if (archive_.reading()) {
            image.image_type = nullptr;
            image.sprite = nullptr;
            image.grp = nullptr;
        }
    });
    pool_objects(st.bullets_container, 100, [&](auto& bullet, bool free) {
        if (!free) object(bullet);
        else if (archive_.reading()) {
            bullet.weapon_type = nullptr;
            bullet.sprite = nullptr;
        }
    });
    pool_objects(st.orders_container, 2000, [&](auto& order, bool free) {
        if (!free) object(order);
        else if (archive_.reading()) {
            order.order_type = nullptr;
        }
    });
    for (auto& path : st.paths) object(path);
    for (auto& thingy : st.thingies) object(thingy);

    links(st.visible_units, 1700);
    links(st.hidden_units, 1700);
    links(st.map_revealer_units, 1700);
    links(st.dead_units, 1700);
    links(st.cloaked_units, 1700);
    links(st.psionic_matrix_units, 1700);
    for (auto& list : st.player_units) links(list, 1700);
    links(st.active_bullets, 100);
    for (auto& line : st.sprites_on_tile_line) links(line, 2500);
    links(st.free_paths, 1024);
    links(st.active_thingies, 500);
    links(st.free_thingies, 500);
    auto finder_entry = [&](auto& item) {
        ref(item.u);
        require_snapshot(item.u);
        archive_.value(item.value);
    };
    archive_.sequence(st.unit_finder_x, 3400, finder_entry);
    archive_.sequence(st.unit_finder_y, 3400, finder_entry);
    ref(st.consider_collision_with_unit_bug);
    ref(st.prev_bullet_source_unit);
    world_fields();
    archive_.value(functions_.update_tiles);
}

}}
