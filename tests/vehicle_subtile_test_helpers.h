#pragma once
#ifndef CATA_TESTS_VEHICLE_SUBTILE_TEST_HELPERS_H
#define CATA_TESTS_VEHICLE_SUBTILE_TEST_HELPERS_H

#include <algorithm>
#include <array>
#include <map>
#include <optional>
#include <queue>
#include <string>
#include <vector>

#include "cata_catch.h"
#include "domains/character/character.h"
#include "domains/game/sim_world.h"
#include "domains/map/line.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/point.h"
#include "domains/movement/movement_system.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_subtile.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/vehicles/vpart_position.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "map_helpers_tests.h"
#include "player_helpers.h"

namespace vehicle_subtile_test
{

inline const std::array<tripoint_rel_ms, 4> kOrthoDirs = {{
        tripoint_rel_ms( 1, 0, 0 ), tripoint_rel_ms( -1, 0, 0 ),
        tripoint_rel_ms( 0, 1, 0 ), tripoint_rel_ms( 0, -1, 0 )
    }
};

inline const std::array<tripoint_rel_ms, 8> kAllDirs = {{
        tripoint_rel_ms( 1, 0, 0 ), tripoint_rel_ms( -1, 0, 0 ),
        tripoint_rel_ms( 0, 1, 0 ), tripoint_rel_ms( 0, -1, 0 ),
        tripoint_rel_ms( 1, 1, 0 ), tripoint_rel_ms( 1, -1, 0 ),
        tripoint_rel_ms( -1, 1, 0 ), tripoint_rel_ms( -1, -1, 0 )
    }
};

struct subtile_bfs_state {
    tripoint_abs_ms pos;
    int part_idx = -1; // -1 means outside on ground

    bool operator<( const subtile_bfs_state &rhs ) const {
        if( pos != rhs.pos ) {
            return pos < rhs.pos;
        }
        return part_idx < rhs.part_idx;
    }
    bool operator==( const subtile_bfs_state &rhs ) const {
        return pos == rhs.pos && part_idx == rhs.part_idx;
    }
};

struct subtile_bfs_edge {
    subtile_bfs_state prev;
    tripoint_rel_ms step_dir;
};

inline void prepare_clean_collision_map()
{
    g->sim_world().safe_mode = SAFE_MODE_OFF;
    clear_map_without_vision();
    clear_creatures();
    clear_npcs();
    clear_vehicles();
    clear_avatar();
    map &here = get_map();
    const ter_id t_grass( "t_grass" );
    for( int x = 20; x <= 105; ++x ) {
        for( int y = 20; y <= 105; ++y ) {
            here.ter_set( tripoint_bub_ms( x, y, 0 ), t_grass );
        }
    }
    get_player_character().setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
}

inline vehicle &spawn_blank_subtile_vehicle( map &here, const tripoint_bub_ms &pos,
        int grid_scale = 8 )
{
    vehicle *veh = here.add_vehicle( vproto_id( "none" ), pos, 0_degrees, 0,
                                     veh_spawn_status::UNDAMAGED );
    REQUIRE( veh != nullptr );
    veh->grid_scale = grid_scale;
    return *veh;
}

inline void install_and_sync( vehicle &veh, map &here, const point_rel_ms &mount,
                              const std::string &id )
{
    REQUIRE( ccb::domains::vehicles::topology::install_part(
                 veh, here, tripoint_rel_ms( mount, 0 ), vpart_id( id ) ) >= 0 );
    ccb::domains::vehicles::topology::precalc_mounts( veh, 0, veh.face.dir(), point_rel_ms::zero );
    veh.rebuild_world_tile_parts();
}

inline void open_all_vehicle_doors( vehicle &veh, map &here, const int level = 0 )
{
    for( int i = 0; i < veh.part_count(); ++i ) {
        const vehicle_part &vp = veh.part( i );
        if( vp.removed || vp.is_fake || vp.is_broken() || vp.mount_level != level ) {
            continue;
        }
        if( ccb::domains::vehicles::subtile::is_openable_door_part( vp.info() ) ) {
            veh.part( i ).locked = false;
            if( vp.open == 0 ) {
                ccb::domains::vehicles::interaction::open_or_close( veh, here, i, true );
            }
        }
    }
    veh.refresh();
    here.invalidate_map_cache( level );
    ccb::domains::maps::build_map_cache( here, level, true );
}

inline void close_all_vehicle_doors( vehicle &veh, map &here, const int level = 0 )
{
    for( int i = 0; i < veh.part_count(); ++i ) {
        const vehicle_part &vp = veh.part( i );
        if( vp.removed || vp.is_fake || vp.is_broken() || vp.mount_level != level ) {
            continue;
        }
        if( ccb::domains::vehicles::subtile::is_openable_door_part( vp.info() ) && vp.open != 0 ) {
            ccb::domains::vehicles::interaction::open_or_close( veh, here, i, false );
        }
    }
    veh.refresh();
    here.invalidate_map_cache( level );
    ccb::domains::maps::build_map_cache( here, level, true );
}

inline void lock_and_close_reset_doors( vehicle &veh, map &here, const int level = 0 )
{
    for( int i = 0; i < veh.part_count(); ++i ) {
        vehicle_part &vp = veh.part( i );
        if( vp.removed || vp.is_fake || vp.is_broken() || vp.mount_level != level ) {
            continue;
        }
        if( ccb::domains::vehicles::subtile::is_openable_door_part( vp.info() ) ) {
            vp.locked = false;
            if( vp.open != 0 ) {
                ccb::domains::vehicles::interaction::open_or_close( veh, here, i, false );
            }
        }
    }
    veh.refresh_subtile_tile_cells();
}

inline std::vector<int> collect_standable_parts( const vehicle &veh, const int level = 0 )
{
    std::vector<int> res;
    for( int i = 0; i < veh.part_count(); ++i ) {
        const vehicle_part &vp = veh.part( i );
        if( !vp.removed && !vp.is_fake && !vp.is_broken() && vp.mount_level == level &&
            vp.info().has_flag( VPFLAG_BOARDABLE ) ) {
            res.push_back( i );
        }
    }
    return res;
}

inline bool part_has_controls_at_mount( const vehicle &veh, const int part_idx )
{
    if( part_idx < 0 || part_idx >= veh.part_count() ) {
        return false;
    }
    const vehicle_part &vp = veh.part( part_idx );
    return vp.info().has_flag( VPFLAG_CONTROLS ) ||
           veh.part_with_feature( vp.mount, "CONTROLS", true ) >= 0;
}

inline void reset_actor_to_state( map &here, Character &actor, vehicle &veh,
                                  const subtile_bfs_state &st )
{
    if( actor.is_boarded_in_vehicle() ) {
        const tripoint_bub_ms cur_bub = actor.pos_bub( here );
        if( const optional_vpart_position vp = here.veh_at( cur_bub ) ) {
            const int p = vp->vehicle().find_passenger_part( actor );
            if( p >= 0 ) {
                ccb::domains::maps::unboard_vehicle(
                    here, vpart_reference( vp->vehicle(), p ), &actor );
            } else {
                ccb::domains::maps::unboard_vehicle( here, cur_bub );
            }
        } else {
            const int p = veh.find_passenger_part( actor );
            if( p >= 0 ) {
                ccb::domains::maps::unboard_vehicle( here, vpart_reference( veh, p ), &actor );
            } else {
                actor.body_state().in_vehicle = false;
            }
        }
    }
    actor.setpos( here, here.get_bub( st.pos ) );
    if( st.part_idx >= 0 ) {
        ccb::domains::maps::board_vehicle_part( here, veh, st.part_idx, &actor );
    }
}

inline std::map<subtile_bfs_state, subtile_bfs_edge> run_character_vehicle_bfs(
    map &here, Character &actor, vehicle &veh, const subtile_bfs_state &start,
    const bool allow_exit_to_ground, const int max_outside_radius = 6,
    const bool ortho_only = false )
{
    using namespace ccb::domains::vehicles::subtile;

    const tripoint_abs_ms veh_origin_abs = veh.pos_abs();
    std::map<subtile_bfs_state, subtile_bfs_edge> parent;
    std::queue<subtile_bfs_state> q;
    parent[start] = { start, tripoint_rel_ms::zero };
    q.push( start );

    const size_t dir_count = ortho_only ? 4U : 8U;
    while( !q.empty() ) {
        const subtile_bfs_state cur = q.front();
        q.pop();
        reset_actor_to_state( here, actor, veh, cur );
        const tripoint_bub_ms cur_bub = here.get_bub( cur.pos );
        for( size_t di = 0; di < dir_count; ++di ) {
            const tripoint_rel_ms &d = kAllDirs[di];
            const tripoint_bub_ms dest_bub = cur_bub + d;
            if( !here.inbounds( dest_bub ) ||
                rl_dist( here.get_abs( dest_bub ), veh_origin_abs ) > 22 ) {
                continue;
            }
            step_actor_ctx ctx;
            ctx.ch = &actor;
            ctx.allow_interior_slide = true;
            ctx.allow_threshold_step = true;
            ctx.assume_inside_if_on_boardable = false;

            const subtile_step_plan plan = evaluate_vehicle_step( here, cur_bub, dest_bub, ctx );
            if( plan.verdict != step_verdict::clear ||
                ( plan.target_vehicle == nullptr && !allow_exit_to_ground ) ||
                ( plan.target_vehicle != nullptr && plan.target_vehicle != &veh ) ) {
                continue;
            }
            const tripoint_abs_ms land_abs = here.get_abs( plan.landing_tile );
            if( plan.target_vehicle == nullptr &&
                rl_dist( land_abs, start.pos ) > max_outside_radius + 12 ) {
                continue;
            }
            const subtile_bfs_state next{ land_abs,
                                          plan.target_vehicle == &veh ? plan.target_part_idx : -1 };
            if( parent.find( next ) == parent.end() ) {
                parent[next] = { cur, d };
                q.push( next );
            }
        }
    }
    reset_actor_to_state( here, actor, veh, start );
    return parent;
}

inline std::vector<tripoint_rel_ms> reconstruct_bfs_steps(
    const std::map<subtile_bfs_state, subtile_bfs_edge> &parent,
    const subtile_bfs_state &start, const subtile_bfs_state &goal )
{
    std::vector<tripoint_rel_ms> steps;
    subtile_bfs_state cur = goal;
    while( !( cur == start ) ) {
        const auto it = parent.find( cur );
        if( it == parent.end() ) {
            return {};
        }
        steps.push_back( it->second.step_dir );
        cur = it->second.prev;
    }
    std::reverse( steps.begin(), steps.end() );
    return steps;
}

inline void execute_avatar_steps( map &here, Character &you,
                                  const std::vector<tripoint_rel_ms> &steps )
{
    const auto &ms = ccb::domains::movement::default_movement_system();
    for( const tripoint_rel_ms &d : steps ) {
        you.set_moves( 500 );
        REQUIRE( ms.execute_avatar_step( you, here, d, nullptr ) );
    }
}

} // namespace vehicle_subtile_test

#endif // CATA_TESTS_VEHICLE_SUBTILE_TEST_HELPERS_H
