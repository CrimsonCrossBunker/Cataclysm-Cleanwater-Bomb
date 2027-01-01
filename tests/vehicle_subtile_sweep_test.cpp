#include <algorithm>
#include <array>
#include <chrono>
#include <optional>
#include <queue>
#include <set>
#include <sstream>
#include <string>
#include <unordered_set>
#include <vector>

#include "cata_catch.h"
#include "domains/character/character.h"
#include "domains/game/action.h"
#include "domains/game/sim_world.h"
#include "domains/map/gates.h"
#include "domains/map/map.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_prototype.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_subtile.h"
#include "domains/vehicles/vpart_position.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "vehicle_subtile_test_helpers.h"

namespace
{

using namespace vehicle_subtile_test;

struct fast_state {
    int x = 0;
    int y = 0;
    int part_idx = -1;
    bool operator==( const fast_state &rhs ) const {
        return x == rhs.x && y == rhs.y && part_idx == rhs.part_idx;
    }
};

struct fast_state_hash {
    size_t operator()( const fast_state &s ) const {
        return ( static_cast<size_t>( s.x ) << 20 ) ^
               ( static_cast<size_t>( s.y ) << 10 ) ^
               static_cast<size_t>( s.part_idx + 1 );
    }
};

struct sweep_bounds {
    int min_x = 21;
    int max_x = 104;
    int min_y = 21;
    int max_y = 104;
    bool contains( const tripoint_bub_ms &p ) const {
        return p.x() >= min_x && p.x() <= max_x && p.y() >= min_y && p.y() <= max_y;
    }
};

bool is_wreck_prototype_id( const std::string &id )
{
    return id.find( "_wreck" ) != std::string::npos ||
           id.find( "_Wreck" ) != std::string::npos ||
           id.find( "wreck_" ) != std::string::npos ||
           id.find( "Wreck_" ) != std::string::npos ||
           id == "wreck";
}

bool is_exterior_trunk_only_part( const vpart_info &vpi )
{
    const std::string id_str = vpi.id.str();
    return id_str.find( "door_trunk" ) != std::string::npos ||
           id_str.find( "frunk" ) != std::string::npos;
}

void fast_set_actor_vehicle_state( map &here, Character &actor, vehicle &veh, int &active_part,
                                   const tripoint_bub_ms &pos, const int part_idx )
{
    if( active_part >= 0 && active_part < veh.part_count() ) {
        vehicle_part &prev_vp = veh.part( active_part );
        if( prev_vp.passenger_id == actor.getID() ) {
            prev_vp.remove_flag( vp_flag::passenger_flag );
            prev_vp.passenger_id = character_id();
        }
    }
    actor.setpos( here, pos );
    if( part_idx >= 0 ) {
        vehicle_part &next_vp = veh.part( part_idx );
        next_vp.set_flag( vp_flag::passenger_flag );
        next_vp.passenger_id = actor.getID();
        actor.body_state().in_vehicle = true;
    } else {
        actor.body_state().in_vehicle = false;
    }
    active_part = part_idx;
}

sweep_bounds compute_vehicle_sweep_bounds( const map &here, const vehicle &veh )
{
    const tripoint_bub_ms v_orig = veh.pos_bub( here );
    sweep_bounds b{ v_orig.x(), v_orig.x(), v_orig.y(), v_orig.y() };
    for( const auto &[rel, cell] : veh.world_tile_cells ) {
        ( void )cell;
        if( rel.z() != 0 ) {
            continue;
        }
        const tripoint_bub_ms tp = v_orig + rel;
        b.min_x = std::min( b.min_x, tp.x() );
        b.max_x = std::max( b.max_x, tp.x() );
        b.min_y = std::min( b.min_y, tp.y() );
        b.max_y = std::max( b.max_y, tp.y() );
    }
    b.min_x = std::max( 21, b.min_x - 2 );
    b.max_x = std::min( 104, b.max_x + 2 );
    b.min_y = std::max( 21, b.min_y - 2 );
    b.max_y = std::min( 104, b.max_y + 2 );
    return b;
}

std::optional<tripoint_bub_ms> find_margin_grass_start( const map &here, const sweep_bounds &b )
{
    for( int gx = b.min_x; gx <= b.max_x; ++gx ) {
        for( int gy = b.min_y; gy <= b.max_y; ++gy ) {
            if( gx != b.min_x && gx != b.max_x && gy != b.min_y && gy != b.max_y ) {
                continue;
            }
            const tripoint_bub_ms cand( gx, gy, 0 );
            if( here.inbounds( cand ) && !here.veh_at( cand ).has_value() &&
                here.passable_ter_furn( cand ) ) {
                return cand;
            }
        }
    }
    return std::nullopt;
}

ccb::domains::vehicles::subtile::subtile_step_plan evaluate_step_with_door_open(
    map &here, Character &you, vehicle &veh, const tripoint_bub_ms &cur_pos,
    const tripoint_bub_ms &dest, const int cur_part_idx, const bool check_inside_only,
    bool &opened_new_door )
{
    using namespace ccb::domains::vehicles::subtile;
    step_actor_ctx ctx;
    ctx.ch = &you;
    ctx.allow_interior_slide = true;
    ctx.allow_threshold_step = true;
    ctx.assume_inside_if_on_boardable = false;

    subtile_step_plan plan = evaluate_vehicle_step( here, cur_pos, dest, ctx );
    if( plan.verdict == step_verdict::clear ) {
        return plan;
    }
    if( plan.verdict == step_verdict::blocked_door && plan.target_vehicle == &veh &&
        plan.blocker_part_idx >= 0 && plan.blocker_part_idx < veh.part_count() ) {
        const vehicle_part &dvp = veh.part( plan.blocker_part_idx );
        const bool blocked_inside_only =
            check_inside_only && ( cur_part_idx < 0 ) && dvp.info().has_flag( "OPENCLOSE_INSIDE" );
        if( !dvp.removed && !dvp.is_fake && dvp.is_available() &&
            dvp.open == 0 && !blocked_inside_only ) {
            ccb::domains::vehicles::interaction::open_or_close(
                veh, here, plan.blocker_part_idx, true );
            opened_new_door = true;
            return evaluate_vehicle_step( here, cur_pos, dest, ctx );
        }
    } else if( can_interact_at( ACTION_OPEN, here, dest ) ) {
        you.set_moves( 500 );
        if( doors::open_immediately( here, you, dest ) ) {
            opened_new_door = true;
            return evaluate_vehicle_step( here, cur_pos, dest, ctx );
        }
    }
    return plan;
}

std::optional<fast_state> sweep_board_to_goal(
    map &here, Character &you, vehicle &veh, const sweep_bounds &bounds,
    const tripoint_bub_ms &grass_start, const bool require_controls, int &active_part )
{
    using namespace ccb::domains::vehicles::subtile;
    const tripoint_bub_ms v_orig = veh.pos_bub( here );
    const auto touches_vehicle = [&]( const tripoint_bub_ms & p ) {
        return here.veh_at( p ).has_value() || veh.find_world_tile_cell( p - v_orig ) != nullptr;
    };
    const auto is_goal = [&]( const int part_idx ) {
        if( part_idx < 0 || part_idx >= veh.part_count() ) {
            return false;
        }
        if( require_controls ) {
            return part_has_controls_at_mount( veh, part_idx );
        }
        const vehicle_part &vp = veh.part( part_idx );
        return vp.info().has_flag( VPFLAG_BOARDABLE ) && !is_exterior_trunk_only_part( vp.info() );
    };

    for( int pass = 0; pass < 8; ++pass ) {
        bool opened_new_door = false;
        std::unordered_set<fast_state, fast_state_hash> visited;
        std::queue<fast_state> q;
        const fast_state start_st{ grass_start.x(), grass_start.y(), -1 };
        visited.insert( start_st );
        q.push( start_st );

        while( !q.empty() ) {
            const fast_state cur = q.front();
            q.pop();
            const tripoint_bub_ms cur_pos( cur.x, cur.y, 0 );
            const bool cur_touches = cur.part_idx >= 0 || touches_vehicle( cur_pos );
            bool actor_synced = false;

            for( const tripoint_rel_ms &d : kAllDirs ) {
                const tripoint_bub_ms dest = cur_pos + d;
                if( !bounds.contains( dest ) ) {
                    continue;
                }
                if( !cur_touches && !touches_vehicle( dest ) ) {
                    const fast_state nxt{ dest.x(), dest.y(), -1 };
                    if( visited.insert( nxt ).second ) {
                        q.push( nxt );
                    }
                    continue;
                }
                if( !actor_synced ) {
                    fast_set_actor_vehicle_state(
                        here, you, veh, active_part, cur_pos, cur.part_idx );
                    actor_synced = true;
                }
                const subtile_step_plan plan = evaluate_step_with_door_open(
                                                   here, you, veh, cur_pos, dest, cur.part_idx,
                                                   true, opened_new_door );
                if( plan.verdict != step_verdict::clear ||
                    ( plan.target_vehicle != nullptr && plan.target_vehicle != &veh ) ||
                    !bounds.contains( plan.landing_tile ) ) {
                    continue;
                }
                const int next_part = plan.target_vehicle == &veh ? plan.target_part_idx : -1;
                const fast_state nxt{ plan.landing_tile.x(), plan.landing_tile.y(), next_part };
                if( is_goal( next_part ) ) {
                    return nxt;
                }
                if( visited.insert( nxt ).second ) {
                    q.push( nxt );
                }
            }
        }
        if( !opened_new_door ) {
            break;
        }
    }
    return std::nullopt;
}

bool sweep_disembark_to_ground( map &here, Character &you, vehicle &veh,
                                const sweep_bounds &bounds, const fast_state &start_goal,
                                int &active_part )
{
    using namespace ccb::domains::vehicles::subtile;
    for( int pass = 0; pass < 4; ++pass ) {
        bool opened_new_door = false;
        std::unordered_set<fast_state, fast_state_hash> visited;
        std::queue<fast_state> q;
        visited.insert( start_goal );
        q.push( start_goal );

        while( !q.empty() ) {
            const fast_state cur = q.front();
            q.pop();
            const tripoint_bub_ms cur_pos( cur.x, cur.y, 0 );
            fast_set_actor_vehicle_state( here, you, veh, active_part, cur_pos, cur.part_idx );
            for( const tripoint_rel_ms &d : kAllDirs ) {
                const tripoint_bub_ms dest = cur_pos + d;
                if( !bounds.contains( dest ) ) {
                    continue;
                }
                const subtile_step_plan plan = evaluate_step_with_door_open(
                                                   here, you, veh, cur_pos, dest, cur.part_idx,
                                                   false, opened_new_door );
                if( plan.verdict != step_verdict::clear ||
                    ( plan.target_vehicle != nullptr && plan.target_vehicle != &veh ) ) {
                    continue;
                }
                const int next_part = plan.target_vehicle == &veh ? plan.target_part_idx : -1;
                if( next_part < 0 && !here.veh_at( plan.landing_tile ).has_value() ) {
                    return true;
                }
                if( !bounds.contains( plan.landing_tile ) ) {
                    continue;
                }
                const fast_state nxt{ plan.landing_tile.x(), plan.landing_tile.y(), next_part };
                if( visited.insert( nxt ).second ) {
                    q.push( nxt );
                }
            }
        }
        if( !opened_new_door ) {
            break;
        }
    }
    return false;
}

void run_single_proto_angle_sweep( map &here, Character &you, const vehicle_prototype &proto,
                                   const units::angle facing, std::vector<std::string> &failures )
{
    const std::string proto_id_str = proto.id.str();
    you.body_state().in_vehicle = false;
    you.setpos( here, tripoint_bub_ms( 22, 22, 0 ) );

    vehicle *veh = here.add_vehicle( proto.id, tripoint_bub_ms( 60, 60, 0 ), facing, 0,
                                     veh_spawn_status::UNDAMAGED );
    if( veh == nullptr || !veh->is_subtile() ) {
        clear_vehicles();
        return;
    }
    bool has_boardable = false;
    bool has_controls = false;
    for( int i = 0; i < veh->part_count(); ++i ) {
        const vehicle_part &vp = veh->part( i );
        if( !vp.removed && !vp.is_fake && vp.is_available() && vp.mount_level == 0 &&
            vp.info().has_flag( VPFLAG_BOARDABLE ) && !is_exterior_trunk_only_part( vp.info() ) ) {
            has_boardable = true;
            has_controls |= part_has_controls_at_mount( *veh, i );
        }
    }
    if( !has_boardable ) {
        clear_vehicles();
        return;
    }

    lock_and_close_reset_doors( *veh, here, 0 );
    const sweep_bounds bounds = compute_vehicle_sweep_bounds( here, *veh );
    const std::optional<tripoint_bub_ms> grass_start = find_margin_grass_start( here, bounds );
    if( !grass_start ) {
        failures.push_back( proto_id_str + " @" + std::to_string( units::to_degrees( facing ) ) +
                            "deg: no grass start tile" );
        clear_vehicles();
        return;
    }

    int active_part = -1;
    const std::optional<fast_state> reached = sweep_board_to_goal(
                here, you, *veh, bounds, *grass_start, has_controls, active_part );
    if( !reached ) {
        failures.push_back( proto_id_str + " @" + std::to_string( units::to_degrees( facing ) ) +
                            "deg: CANNOT reach " + ( has_controls ? "CONTROLS" : "BOARDABLE" ) );
    } else if( !sweep_disembark_to_ground( here, you, *veh, bounds, *reached, active_part ) ) {
        failures.push_back( proto_id_str + " @" + std::to_string( units::to_degrees( facing ) ) +
                            "deg: CANNOT disembark to pure ground" );
    }
    fast_set_actor_vehicle_state( here, you, *veh, active_part, tripoint_bub_ms( 22, 22, 0 ), -1 );
    clear_vehicles();
}

} // namespace

TEST_CASE( "subtile_all_vehicle_prototypes_board_and_controls_sweep",
           "[vehicle][subtile][collision_redesign]" )
{
    const restore_on_out_of_scope restore_safe( g->sim_world().safe_mode );
    g->sim_world().safe_mode = SAFE_MODE_OFF;
    on_out_of_scope cleanup( []() {
        clear_creatures();
        clear_npcs();
        clear_vehicles();
        clear_avatar();
    } );

    const auto sweep_start = std::chrono::steady_clock::now();
    prepare_clean_collision_map();
    map &here = get_map();
    Character &you = get_player_character();

    static const std::array<units::angle, 5> sweep_angles = {{
            0_degrees, 15_degrees, units::from_degrees( 22.5 ), 45_degrees, 90_degrees
        }
    };
    const std::set<std::string> spotlight_protos = {
        "helicopter_apache_1a", "helicopter_apache_1b", "Medevac1", "Medevac2",
        "SmallFlier1", "SmallFlier2", "airboat", "airship", "apc", "apc-gl",
        "aapc-gl", "aapc-mg", "prisoner_van_1", "rara_x", "road_roller",
        "train_diesel_locomotive", "train_car_passenger", "train_electrical_loco1300",
        "cart_animal_compartment", "forklift_diesel", "cabin_cruiser_wood",
        "excavator", "trencher", "scompact_tandem_hboard", "car_hatch",
        "car_micro", "rv", "lux_rv", "van_camper", "bus_tour",
        "helicopter_osprey_2a", "helicopter_blackhawk_3a"
    };

    std::set<std::string> spotlight_seen;
    int total_protos = 0;
    int tested_protos = 0;
    int tested_runs = 0;
    std::vector<std::string> failures;

    for( const vehicle_prototype &proto : vehicles::get_all_prototypes() ) {
        ++total_protos;
        const std::string proto_id_str = proto.id.str();
        if( proto_id_str == "none" || proto_id_str.rfind( "test_", 0 ) == 0 ||
            proto.grid_scale <= 1 || is_wreck_prototype_id( proto_id_str ) ) {
            continue;
        }
        bool has_any_boardable = false;
        for( const vehicle_prototype::part_def &pd : proto.parts ) {
            if( pd.mount_level == 0 && pd.part.is_valid() &&
                pd.part->has_flag( VPFLAG_BOARDABLE ) &&
                !is_exterior_trunk_only_part( *pd.part ) ) {
                has_any_boardable = true;
                break;
            }
        }
        if( !has_any_boardable ) {
            continue;
        }
        ++tested_protos;
        if( spotlight_protos.count( proto_id_str ) > 0 ) {
            spotlight_seen.insert( proto_id_str );
        }
        for( const units::angle facing : sweep_angles ) {
            ++tested_runs;
            run_single_proto_angle_sweep( here, you, proto, facing, failures );
        }
    }

    const double elapsed_s = std::chrono::duration<double>(
                                 std::chrono::steady_clock::now() - sweep_start ).count();
    std::ostringstream report;
    report << "Sweep tested " << tested_protos << "/" << total_protos
           << " prototypes (" << tested_runs << " runs) in " << elapsed_s
           << "s; failures=" << failures.size();
    for( size_t i = 0; i < std::min<size_t>( failures.size(), 80 ); ++i ) {
        report << "\n  [" << ( i + 1 ) << "] " << failures[i];
    }
    INFO( report.str() );

    CHECK( tested_protos >= 200 );
    for( const std::string &spot : spotlight_protos ) {
        CAPTURE( spot );
        CHECK( spotlight_seen.count( spot ) == 1 );
    }
    CHECK( failures.empty() );
}
