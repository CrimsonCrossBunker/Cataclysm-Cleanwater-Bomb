#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_subtile.h"
#include "domains/vehicles/vehicle_subtile_ray_internal.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>
#include <vector>

#include "domains/character/character.h"
#include "domains/map/level_cache.h"
#include "domains/map/map.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vpart_position.h"

namespace
{

using ccb::domains::vehicles::subtile::is_openable_door_part;
using ccb::domains::vehicles::subtile::step_actor_ctx;
using ccb::domains::vehicles::subtile::step_verdict;
using ccb::domains::vehicles::subtile::subtile_step_plan;
using ccb::domains::vehicles::subtile::subtile_world_tile_cell;
using ccb::domains::vehicles::subtile::tile_occupancy_tier;
using namespace ccb::internal::vehicle_subtile;

struct interior_step_state {
    const vehicle *veh = nullptr;
    int from_part = -1;
    int from_level = 0;
    tripoint_bub_ms veh_origin;
    tripoint_rel_ms from_rel;
    tripoint_rel_ms to_rel;
    double fx = 0.0;
    double fy = 0.0;
    double ulx = 0.0;
    double uly = 0.0;
    double dir_len = 0.0;
};

bool is_segment_clear_for_move( const vehicle &veh, const int level,
                                const double fx, const double fy, const double tx, const double ty,
                                const int skip_from, const int skip_to )
{
    return trace_segment_obstacles( veh, level, fx, fy, tx, ty, skip_from, skip_to,
                                    segment_query_mode::movement ).verdict == step_verdict::clear;
}

bool is_step_blocked_by_other_vehicles( const map &here, const vehicle *skip_veh,
                                        const tripoint_bub_ms &from, const tripoint_bub_ms &to,
                                        subtile_step_plan *out_plan )
{
    for( const vehicle *const other : collect_nearby_subtile_vehicles( here, from, to ) ) {
        if( other == skip_veh ) {
            continue;
        }
        const int other_level = from.z() - other->pos_bub( here ).z();
        const auto [ofx, ofy] = world_tile_to_local_m( *other, here, from, true );
        const auto [otx, oty] = world_tile_to_local_m( *other, here, to, true );
        const segment_hit_result ohit = trace_segment_obstacles(
                                            *other, other_level, ofx, ofy, otx, oty, -1, -1,
                                            segment_query_mode::movement );
        if( ohit.verdict != step_verdict::clear ) {
            if( out_plan != nullptr ) {
                out_plan->verdict = ohit.verdict;
                out_plan->target_vehicle = other;
                out_plan->blocker_part_idx = ohit.blocker_idx;
            }
            return true;
        }
    }
    return false;
}

std::pair<const vehicle *, int> resolve_inside_vehicle_and_part(
    const map &here, const tripoint_bub_ms &from, const tripoint_bub_ms &to,
    const vehicle *veh_from, const step_actor_ctx &ctx )
{
    if( veh_from != nullptr && veh_from->is_subtile() ) {
        if( ctx.ch != nullptr ) {
            const int p = veh_from->find_passenger_part( *ctx.ch );
            if( p >= 0 ) {
                return { veh_from, p };
            }
        } else if( ctx.assume_inside_if_on_boardable ) {
            const tripoint_rel_ms from_rel = from - veh_from->pos_bub( here );
            const int p = find_best_standing_part_at_tile( *veh_from, from_rel, from_rel.z() );
            if( p >= 0 ) {
                return { veh_from, p };
            }
        }
        return { nullptr, -1 };
    }
    if( ctx.ch != nullptr && ctx.ch->body_state().in_vehicle ) {
        for( const vehicle *const v : collect_nearby_subtile_vehicles( here, from, to ) ) {
            const int p = v->find_passenger_part( *ctx.ch );
            if( p >= 0 ) {
                return { v, p };
            }
        }
    }
    return { nullptr, -1 };
}

int find_best_threshold_seat_across_door(
    const vehicle &veh, const int level, const int from_part, const int door_idx,
    const double fx, const double fy, const double ulx, const double uly,
    const tripoint_rel_ms &beyond_rel, const double occ_penalty )
{
    const auto [door_lx, door_ly] = part_local_m( veh, door_idx );
    const bool leg1_clear = is_segment_clear_for_move( veh, level, fx, fy, door_lx, door_ly,
                            from_part, door_idx );
    int best_seat = -1;
    double best_score = -1e9;
    for( int idx = 0; idx < veh.part_count(); ++idx ) {
        if( idx == from_part ) {
            continue;
        }
        const vehicle_part &cand = veh.parts[idx];
        if( cand.removed || cand.is_fake || !cand.is_available() ||
            cand.mount_level != level || !veh.can_stand_on_part( idx ) ) {
            continue;
        }
        const vpart_info &cvpi = cand.info();
        if( cvpi.has_flag( VPFLAG_OBSTACLE ) && !is_openable_door_part( cvpi ) ) {
            continue;
        }
        const auto [bx, by] = part_local_m( veh, idx );
        const double door_dist = std::hypot( bx - door_lx, by - door_ly );
        const double from_dist = std::hypot( bx - fx, by - fy );
        if( door_dist > 1.25 || from_dist < 0.08 ) {
            continue;
        }
        const double dot = ( ( bx - fx ) * ulx + ( by - fy ) * uly ) / from_dist;
        if( dot < 0.15 ) {
            continue;
        }
        const bool direct_clear =
            is_segment_clear_for_move( veh, level, fx, fy, bx, by, from_part, idx );
        const bool two_leg_clear =
            !direct_clear && leg1_clear &&
            is_segment_clear_for_move( veh, level, door_lx, door_ly, bx, by, door_idx, idx );
        if( !direct_clear && !two_leg_clear ) {
            continue;
        }
        const double sc = dot * 0.8 - door_dist * 0.7 - from_dist * 0.3 -
                          ( cand.has_flag( vp_flag::passenger_flag ) ? occ_penalty : 0.0 ) +
                          ( cand.precalc[0] == beyond_rel ? 0.25 : 0.0 );
        if( sc > best_score ) {
            best_score = sc;
            best_seat = idx;
        }
    }
    return best_seat;
}

std::optional<subtile_step_plan> try_entry_threshold_step(
    const map &here, const vehicle &target_veh, const tripoint_bub_ms &dest_tile,
    const point_rel_ms &step_dir, const int target_level, const tripoint_rel_ms &target_rel,
    const double from_lx, const double from_ly )
{
    if( step_dir == point_rel_ms::zero ) {
        return std::nullopt;
    }
    std::vector<int> open_doors;
    for( const int idx : target_veh.parts_at_world_tile( target_rel ) ) {
        if( idx < 0 || idx >= target_veh.part_count() ) {
            continue;
        }
        const vehicle_part &vp = target_veh.parts[idx];
        if( !vp.removed && !vp.is_fake && !vp.is_broken() && vp.mount_level == target_level &&
            is_openable_door_part( vp.info() ) && vp.open != 0 ) {
            open_doors.push_back( idx );
        }
    }
    if( open_doors.empty() ) {
        return std::nullopt;
    }
    const auto [slx_raw, sly_raw] = world_dir_to_local( target_veh.pivot_rotation[0], step_dir );
    const double sdir_len = std::hypot( slx_raw, sly_raw );
    const double sulx = sdir_len > 1e-4 ? ( slx_raw / sdir_len ) : 0.0;
    const double suly = sdir_len > 1e-4 ? ( sly_raw / sdir_len ) : 0.0;
    const tripoint_bub_ms veh_origin = target_veh.pos_bub( here );
    const tripoint_bub_ms beyond = dest_tile + step_dir;
    const tripoint_rel_ms beyond_rel = beyond - veh_origin;

    int best_seat = -1;
    double best_score = -1e9;
    for( const int door_idx : open_doors ) {
        const int cand_seat = find_best_threshold_seat_across_door(
                                  target_veh, target_level, -1, door_idx,
                                  from_lx, from_ly, sulx, suly, beyond_rel, 0.8 );
        if( cand_seat < 0 ) {
            continue;
        }
        const auto [door_lx, door_ly] = part_local_m( target_veh, door_idx );
        const auto [bx, by] = part_local_m( target_veh, cand_seat );
        const double door_dist = std::hypot( bx - door_lx, by - door_ly );
        const double from_dist = std::hypot( bx - from_lx, by - from_ly );
        const double dot = ( ( bx - from_lx ) * sulx + ( by - from_ly ) * suly ) / from_dist;
        const vehicle_part &cand = target_veh.parts[cand_seat];
        const double sc = dot * 0.8 - door_dist * 0.7 - from_dist * 0.3 -
                          ( cand.has_flag( vp_flag::passenger_flag ) ? 0.8 : 0.0 ) +
                          ( cand.precalc[0] == beyond_rel ? 0.25 : 0.0 );
        if( sc > best_score ) {
            best_score = sc;
            best_seat = cand_seat;
        }
    }
    if( best_seat >= 0 ) {
        subtile_step_plan res;
        res.verdict = step_verdict::clear;
        res.target_vehicle = &target_veh;
        res.target_part_idx = best_seat;
        res.landing_tile = target_veh.bub_part_pos( here, best_seat );
        res.is_vehicle_entry = true;
        res.is_threshold_step = true;
        return res;
    }
    if( here.inbounds( beyond ) && !target_veh.is_world_tile_core( beyond_rel ) &&
        here.passable_ter_furn( beyond ) ) {
        const auto [blx, bly] = world_tile_to_local_m( target_veh, here, beyond, true );
        if( is_segment_clear_for_move(
                target_veh, target_level, from_lx, from_ly, blx, bly, -1, -1 ) ) {
            subtile_step_plan res;
            res.verdict = step_verdict::clear;
            res.landing_tile = beyond;
            res.is_threshold_step = true;
            return res;
        }
    }
    return std::nullopt;
}

int find_reachable_closed_door_at_dest(
    const vehicle &target_veh, const tripoint_rel_ms &target_rel,
    const int target_level, const double from_lx, const double from_ly )
{
    int best_door = -1;
    double best_door_dist = 1e9;
    for( const int idx : target_veh.parts_at_world_tile( target_rel ) ) {
        if( idx < 0 || idx >= target_veh.part_count() ) {
            continue;
        }
        const vehicle_part &vp = target_veh.parts[idx];
        if( vp.removed || vp.is_fake || vp.is_broken() || vp.mount_level != target_level ||
            !is_openable_door_part( vp.info() ) || vp.open != 0 ||
            !is_exterior_door_reachable( target_veh, target_level, from_lx, from_ly, idx ) ) {
            continue;
        }
        const auto [dx_m, dy_m] = part_local_m( target_veh, idx );
        const double d = std::hypot( dx_m - from_lx, dy_m - from_ly );
        if( d < best_door_dist ) {
            best_door_dist = d;
            best_door = idx;
        }
    }
    return best_door;
}

subtile_step_plan evaluate_subtile_entry(
    const map &here, const vehicle &target_veh, const tripoint_bub_ms &origin_tile,
    const tripoint_bub_ms &dest_tile, const point_rel_ms &step_dir, const step_actor_ctx &ctx )
{
    subtile_step_plan res;
    res.landing_tile = dest_tile;
    const tripoint_bub_ms veh_origin = target_veh.pos_bub( here );
    const int target_level = dest_tile.z() - veh_origin.z();
    const tripoint_rel_ms target_rel = dest_tile - veh_origin;
    const auto [from_lx, from_ly] = world_tile_to_local_m( target_veh, here, origin_tile, true );

    int best_seat = -1;
    double best_score = -1e9;
    segment_hit_result best_blocker;
    double best_blocker_score = -1e9;

    for( const int idx : target_veh.parts_at_world_tile( target_rel ) ) {
        const vehicle_part &cand = target_veh.parts[idx];
        if( cand.removed || cand.is_fake || !cand.is_available() ||
            cand.mount_level != target_level || !target_veh.can_stand_on_part( idx ) ) {
            continue;
        }
        const vpart_info &vpi = cand.info();
        const bool is_door = is_openable_door_part( vpi );
        if( vpi.has_flag( VPFLAG_OBSTACLE ) && !is_door ) {
            continue;
        }
        const auto [sx, sy] = part_local_m( target_veh, idx );
        const double dist = std::hypot( sx - from_lx, sy - from_ly );
        const bool cand_closed_door = is_door && cand.open == 0;
        segment_hit_result hit = trace_segment_obstacles(
                                     target_veh, target_level, from_lx, from_ly, sx, sy, -1, idx,
                                     segment_query_mode::movement );
        if( is_door && hit.verdict != step_verdict::clear &&
            hit.verdict != step_verdict::blocked_door &&
            is_exterior_door_reachable( target_veh, target_level, from_lx, from_ly, idx ) ) {
            if( cand_closed_door ) {
                hit = segment_hit_result{ step_verdict::blocked_door, idx, 1.0 };
            } else if( hit.blocker_idx >= 0 && hit.blocker_idx < target_veh.part_count() ) {
                const auto [bx, by] = part_local_m( target_veh, hit.blocker_idx );
                if( std::hypot( bx - from_lx, by - from_ly ) > dist + 0.05 ) {
                    hit = segment_hit_result{ step_verdict::clear, -1, 1e9 };
                }
            }
        }
        if( hit.verdict == step_verdict::clear && cand_closed_door ) {
            hit = segment_hit_result{ step_verdict::blocked_door, idx, 1.0 };
        }
        const double cand_score = -dist - ( cand.has_flag( vp_flag::passenger_flag ) ? 0.8 : 0.0 ) +
                                  ( vpi.has_flag( VPFLAG_BOARDABLE ) ? 0.1 : 0.0 );
        if( hit.verdict == step_verdict::clear ) {
            if( cand_score > best_score ) {
                best_score = cand_score;
                best_seat = idx;
            }
        } else {
            const double door_bonus = hit.verdict == step_verdict::blocked_door ? 2.0 : 0.0;
            const double bscore = cand_score + door_bonus;
            if( bscore > best_blocker_score ) {
                best_blocker_score = bscore;
                best_blocker = hit;
            }
        }
    }

    if( best_seat >= 0 ) {
        res.verdict = step_verdict::clear;
        res.target_vehicle = &target_veh;
        res.target_part_idx = best_seat;
        res.is_vehicle_entry = true;
        return res;
    }
    if( ctx.allow_threshold_step ) {
        if( auto thresh = try_entry_threshold_step( here, target_veh, dest_tile, step_dir,
                          target_level, target_rel, from_lx, from_ly ) ) {
            return *thresh;
        }
    }
    res.target_vehicle = &target_veh;
    if( best_blocker.verdict == step_verdict::blocked_door ) {
        res.verdict = best_blocker.verdict;
        res.blocker_part_idx = best_blocker.blocker_idx;
        return res;
    }
    if( const int reachable_door = find_reachable_closed_door_at_dest(
                                       target_veh, target_rel, target_level, from_lx, from_ly );
        reachable_door >= 0 ) {
        res.verdict = step_verdict::blocked_door;
        res.blocker_part_idx = reachable_door;
        return res;
    }
    if( best_blocker.verdict != step_verdict::clear ) {
        res.verdict = best_blocker.verdict;
        res.blocker_part_idx = best_blocker.blocker_idx;
        return res;
    }
    const auto [dest_lx, dest_ly] = world_tile_to_local_m( target_veh, here, dest_tile, false );
    const segment_hit_result direct_hit = trace_segment_obstacles(
            target_veh, target_level, from_lx, from_ly, dest_lx, dest_ly, -1, -1,
            segment_query_mode::movement );
    if( direct_hit.verdict != step_verdict::clear ) {
        res.verdict = direct_hit.verdict;
        res.blocker_part_idx = direct_hit.blocker_idx;
        return res;
    }
    const int closed_door = find_closed_door_at_tile( target_veh, target_rel, target_level );
    res.verdict = closed_door >= 0 ? step_verdict::blocked_door : step_verdict::blocked_solid;
    res.blocker_part_idx = closed_door;
    return res;
}

int find_best_interior_step_target( const interior_step_state &st, const step_actor_ctx &ctx,
                                    segment_hit_result &best_block_out )
{
    int best_target = -1;
    double best_score = -1e9;
    double best_block_score = -1e9;
    for( int idx = 0; idx < static_cast<int>( st.veh->parts.size() ); ++idx ) {
        if( idx == st.from_part ) {
            continue;
        }
        const vehicle_part &cand = st.veh->parts[idx];
        if( cand.removed || cand.is_fake || !cand.is_available() ||
            cand.mount_level != st.from_level || !st.veh->can_stand_on_part( idx ) ) {
            continue;
        }
        const bool is_same_tile = ( cand.precalc[0] == st.from_rel );
        const bool is_dest_tile = ( cand.precalc[0] == st.to_rel );
        if( ( !is_same_tile && !is_dest_tile ) || ( is_same_tile && !ctx.allow_interior_slide ) ) {
            continue;
        }
        const vpart_info &vpi = cand.info();
        const bool is_door = is_openable_door_part( vpi );
        if( vpi.has_flag( VPFLAG_OBSTACLE ) && !is_door ) {
            continue;
        }
        const auto [sx, sy] = part_local_m( *st.veh, idx );
        const double dist = std::hypot( sx - st.fx, sy - st.fy );
        if( dist < 0.08 || dist > 1.85 ) {
            continue;
        }
        const double dot = ( ( sx - st.fx ) * st.ulx + ( sy - st.fy ) * st.uly ) / dist;
        if( ( is_same_tile && dot < 0.42 ) || ( is_dest_tile && dot < 0.25 ) ) {
            continue;
        }
        segment_hit_result hit = trace_segment_obstacles(
                                     *st.veh, st.from_level, st.fx, st.fy, sx, sy,
                                     st.from_part, idx, segment_query_mode::movement );
        if( hit.verdict == step_verdict::clear && is_door && cand.open == 0 ) {
            hit = segment_hit_result{ step_verdict::blocked_door, idx, 1.0 };
        }
        const double passenger_pen = cand.has_flag( vp_flag::passenger_flag ) ? 0.12 : 0.0;
        const double score = dot - 0.35 * dist - passenger_pen;
        if( hit.verdict == step_verdict::clear ) {
            if( score > best_score ) {
                best_score = score;
                best_target = idx;
            }
        } else {
            const double bscore = score + ( hit.verdict == step_verdict::blocked_door ? 2.0 : 0.0 );
            if( bscore > best_block_score ) {
                best_block_score = bscore;
                best_block_out = hit;
            }
        }
    }
    return best_target;
}

std::optional<subtile_step_plan> try_interior_open_door_threshold_step(
    const map &here, const interior_step_state &st, const tripoint_bub_ms &from,
    const tripoint_bub_ms &to, const point_rel_ms &step_dir, const int open_door_idx )
{
    const tripoint_bub_ms beyond = to + step_dir;
    const tripoint_rel_ms beyond_rel = beyond - st.veh_origin;
    const int beyond_seat = find_best_threshold_seat_across_door(
                                *st.veh, st.from_level, st.from_part, open_door_idx,
                                st.fx, st.fy, st.ulx, st.uly, beyond_rel, 0.12 );
    if( beyond_seat >= 0 ) {
        subtile_step_plan plan;
        plan.verdict = step_verdict::clear;
        plan.target_vehicle = st.veh;
        plan.target_part_idx = beyond_seat;
        plan.landing_tile = st.veh->bub_part_pos( here, beyond_seat );
        plan.is_threshold_step = true;
        return plan;
    }

    const auto [door_lx, door_ly] = part_local_m( *st.veh, open_door_idx );
    const bool leg1_clear = is_segment_clear_for_move(
                                *st.veh, st.from_level, st.fx, st.fy, door_lx, door_ly,
                                st.from_part, open_door_idx );
    const auto side_dirs = side_45_dirs( step_dir );
    std::vector<tripoint_bub_ms> ground_cands { beyond };
    if( side_dirs[0] != point_rel_ms::zero ) {
        ground_cands.push_back( to + side_dirs[0] );
    }
    if( side_dirs[1] != point_rel_ms::zero ) {
        ground_cands.push_back( to + side_dirs[1] );
    }

    tripoint_bub_ms best_exit_ground;
    bool found_exit = false;
    double best_score = -1e9;
    for( size_t ci = 0; ci < ground_cands.size(); ++ci ) {
        const tripoint_bub_ms &cand_tile = ground_cands[ci];
        if( !here.inbounds( cand_tile ) || cand_tile == from ||
            st.veh->is_world_tile_core( cand_tile - st.veh_origin ) ||
            !here.passable_ter_furn( cand_tile ) || here.veh_at( cand_tile ).has_value() ) {
            continue;
        }
        const auto [blx, bly] = world_tile_to_local_m( *st.veh, here, cand_tile, true );
        const bool direct_clear = is_segment_clear_for_move(
                                      *st.veh, st.from_level, st.fx, st.fy, blx, bly,
                                      st.from_part, -1 );
        const bool two_leg_clear = !direct_clear && leg1_clear &&
                                   is_segment_clear_for_move(
                                       *st.veh, st.from_level, door_lx, door_ly,
                                       blx, bly, open_door_idx, -1 );
        if( ( !direct_clear && !two_leg_clear ) ||
            is_step_blocked_by_other_vehicles( here, st.veh, from, cand_tile, nullptr ) ) {
            continue;
        }
        const double sc = ( ci == 0 ? 1.0 : 0.0 ) - std::hypot( blx - door_lx, bly - door_ly );
        if( !found_exit || sc > best_score ) {
            found_exit = true;
            best_score = sc;
            best_exit_ground = cand_tile;
        }
    }
    if( !found_exit ) {
        return std::nullopt;
    }
    subtile_step_plan plan;
    plan.verdict = step_verdict::clear;
    plan.landing_tile = best_exit_ground;
    plan.is_vehicle_exit = true;
    plan.is_threshold_step = true;
    return plan;
}

std::optional<subtile_step_plan> try_interior_thin_spine_step(
    const map &here, const interior_step_state &st, const tripoint_bub_ms &to,
    const point_rel_ms &step_dir )
{
    const tripoint_bub_ms beyond = to + step_dir;
    if( !here.inbounds( beyond ) ) {
        return std::nullopt;
    }
    const tripoint_rel_ms beyond_rel = beyond - st.veh_origin;
    int beyond_seat = -1;
    double beyond_score = -1e9;
    for( const int idx : st.veh->parts_at_world_tile( beyond_rel ) ) {
        const vehicle_part &cand = st.veh->parts[idx];
        if( cand.removed || cand.is_fake || !cand.is_available() ||
            cand.mount_level != st.from_level || !st.veh->can_stand_on_part( idx ) ) {
            continue;
        }
        const auto [bx, by] = part_local_m( *st.veh, idx );
        const double dist = std::hypot( bx - st.fx, by - st.fy );
        if( dist > 1.65 ||
            !is_segment_clear_for_move(
                *st.veh, st.from_level, st.fx, st.fy, bx, by, st.from_part, idx ) ) {
            continue;
        }
        const double sc = -dist - ( cand.has_flag( vp_flag::passenger_flag ) ? 0.12 : 0.0 );
        if( sc > beyond_score ) {
            beyond_score = sc;
            beyond_seat = idx;
        }
    }
    if( beyond_seat < 0 ) {
        return std::nullopt;
    }
    subtile_step_plan plan;
    plan.verdict = step_verdict::clear;
    plan.target_vehicle = st.veh;
    plan.target_part_idx = beyond_seat;
    plan.landing_tile = beyond;
    plan.is_threshold_step = true;
    return plan;
}

std::optional<subtile_step_plan> try_smart_interior_guide(
    const map &here, const interior_step_state &st, const tripoint_bub_ms &from,
    const step_actor_ctx &ctx, const step_verdict blocker_verdict )
{
    if( !ctx.allow_interior_slide || st.dir_len <= 1e-4 ||
        ( blocker_verdict != step_verdict::blocked_solid &&
          blocker_verdict != step_verdict::blocked_window ) ) {
        return std::nullopt;
    }
    const vehicle_part &from_vp = st.veh->parts[st.from_part];
    const bool from_is_door =
        is_openable_door_part( from_vp.info() ) ||
        mount_has_open_door_local( *st.veh, from_vp.mount, from_vp.mount_level );
    int best_guide = -1;
    double best_score = -1e9;
    for( int idx = 0; idx < st.veh->part_count(); ++idx ) {
        if( idx == st.from_part ) {
            continue;
        }
        const vehicle_part &cand = st.veh->parts[idx];
        if( cand.removed || cand.is_fake || !cand.is_available() ||
            cand.mount_level != st.from_level || !st.veh->can_stand_on_part( idx ) ) {
            continue;
        }
        const vpart_info &cvpi = cand.info();
        const bool cand_is_door = is_openable_door_part( cvpi );
        if( from_is_door ? ( cand_is_door || cvpi.has_flag( VPFLAG_OBSTACLE ) )
            : ( !cand_is_door || cand.open == 0 ) ) {
            continue;
        }
        const auto [sx, sy] = part_local_m( *st.veh, idx );
        const double dist = std::hypot( sx - st.fx, sy - st.fy );
        if( dist < 0.08 || dist > 1.35 ) {
            continue;
        }
        const double dot = ( ( sx - st.fx ) * st.ulx + ( sy - st.fy ) * st.uly ) / dist;
        if( dot < ( from_is_door ? 0.25 : 0.35 ) ||
            !is_segment_clear_for_move(
                *st.veh, st.from_level, st.fx, st.fy, sx, sy, st.from_part, idx ) ) {
            continue;
        }
        const double sc = dot - 0.35 * dist +
                          ( from_is_door && cvpi.has_flag( VPFLAG_CONTROLS ) ? 0.15 : 0.0 ) -
                          ( cand.has_flag( vp_flag::passenger_flag ) ? 0.80 : 0.0 );
        if( sc > best_score ) {
            best_score = sc;
            best_guide = idx;
        }
    }
    if( best_guide < 0 ) {
        return std::nullopt;
    }
    subtile_step_plan guided;
    guided.verdict = step_verdict::clear;
    guided.target_vehicle = st.veh;
    guided.target_part_idx = best_guide;
    guided.landing_tile = st.veh->bub_part_pos( here, best_guide );
    guided.is_same_tile_slide = ( guided.landing_tile == from );
    return guided;
}

subtile_step_plan evaluate_subtile_exit(
    const map &here, const interior_step_state &st, const tripoint_bub_ms &from,
    const tripoint_bub_ms &to, const point_rel_ms &step_dir, const vehicle *veh_to,
    const step_actor_ctx &ctx )
{
    subtile_step_plan plan;
    plan.landing_tile = to;
    const auto [tx, ty] = world_tile_to_local_m( *st.veh, here, to, true );
    const segment_hit_result exit_hit = trace_segment_obstacles(
                                            *st.veh, st.from_level, st.fx, st.fy, tx, ty,
                                            st.from_part, -1, segment_query_mode::movement );
    if( exit_hit.verdict != step_verdict::clear ) {
        if( auto guided = try_smart_interior_guide( here, st, from, ctx, exit_hit.verdict ) ) {
            return *guided;
        }
        plan.verdict = exit_hit.verdict;
        plan.target_vehicle = st.veh;
        plan.blocker_part_idx = exit_hit.blocker_idx;
        return plan;
    }
    if( veh_to != nullptr && veh_to->is_subtile() ) {
        subtile_step_plan entry_plan =
            evaluate_subtile_entry( here, *veh_to, from, to, step_dir, ctx );
        entry_plan.is_vehicle_exit = true;
        return entry_plan;
    }
    if( is_step_blocked_by_other_vehicles( here, st.veh, from, to, &plan ) ) {
        return plan;
    }
    plan.verdict = step_verdict::clear;
    plan.is_vehicle_exit = true;
    return plan;
}

subtile_step_plan evaluate_subtile_interior_move(
    const map &here, const vehicle *inside_veh, const int from_part,
    const tripoint_bub_ms &from, const tripoint_bub_ms &to, const point_rel_ms &step_dir,
    const vehicle *veh_to, const step_actor_ctx &ctx )
{
    subtile_step_plan plan;
    plan.landing_tile = to;
    if( step_dir == point_rel_ms::zero ) {
        plan.target_vehicle = inside_veh;
        plan.target_part_idx = from_part;
        plan.landing_tile = from;
        return plan;
    }

    interior_step_state st;
    st.veh = inside_veh;
    st.from_part = from_part;
    st.from_level = inside_veh->parts[from_part].mount_level;
    st.veh_origin = inside_veh->pos_bub( here );
    st.from_rel = from - st.veh_origin;
    st.to_rel = to - st.veh_origin;
    std::tie( st.fx, st.fy ) = part_local_m( *inside_veh, from_part );
    const auto [lx_raw, ly_raw] = world_dir_to_local( inside_veh->pivot_rotation[0], step_dir );
    st.dir_len = std::hypot( lx_raw, ly_raw );
    st.ulx = st.dir_len > 1e-4 ? ( lx_raw / st.dir_len ) : 0.0;
    st.uly = st.dir_len > 1e-4 ? ( ly_raw / st.dir_len ) : 0.0;

    // A1: reachable interior standing targets (same-tile slide + destination tile).
    segment_hit_result best_interior_block;
    const int best_target = find_best_interior_step_target( st, ctx, best_interior_block );
    if( best_target >= 0 ) {
        plan.verdict = step_verdict::clear;
        plan.target_vehicle = inside_veh;
        plan.target_part_idx = best_target;
        plan.landing_tile = inside_veh->bub_part_pos( here, best_target );
        plan.is_same_tile_slide = ( plan.landing_tile == from );
        return plan;
    }

    // A2: threshold step across standalone open door or thin non-standable spine.
    const bool to_in_inside_veh =
        veh_to == inside_veh || inside_veh->find_world_tile_cell( st.to_rel ) != nullptr;
    const int open_door_idx =
        to_in_inside_veh ? find_open_door_at_tile( *inside_veh, st.to_rel, st.from_level ) : -1;
    const bool thin_spine =
        to_in_inside_veh && open_door_idx < 0 &&
        find_best_standing_part_at_tile( *inside_veh, st.to_rel, st.from_level ) < 0 &&
        find_closed_door_at_tile( *inside_veh, st.to_rel, st.from_level ) < 0;
    if( ctx.allow_threshold_step && open_door_idx >= 0 ) {
        if( auto thresh = try_interior_open_door_threshold_step( here, st, from, to, step_dir,
                          open_door_idx ) ) {
            return *thresh;
        }
    } else if( ctx.allow_threshold_step && thin_spine ) {
        if( auto spine = try_interior_thin_spine_step( here, st, to, step_dir ) ) {
            return *spine;
        }
    }

    // A3: exiting the vehicle to an external tile.
    if( veh_to != inside_veh ) {
        return evaluate_subtile_exit( here, st, from, to, step_dir, veh_to, ctx );
    }

    // A4: destination tile belongs to inside_veh, no standing target reachable.
    if( best_interior_block.verdict == step_verdict::blocked_door ) {
        plan.verdict = best_interior_block.verdict;
        plan.target_vehicle = inside_veh;
        plan.blocker_part_idx = best_interior_block.blocker_idx;
        return plan;
    }
    const auto [tx, ty] = world_tile_to_local_m( *inside_veh, here, to, false );
    const segment_hit_result direct_hit = trace_segment_obstacles(
            *inside_veh, st.from_level, st.fx, st.fy, tx, ty, from_part, -1,
            segment_query_mode::movement );
    if( direct_hit.verdict == step_verdict::blocked_door ) {
        plan.verdict = direct_hit.verdict;
        plan.target_vehicle = inside_veh;
        plan.blocker_part_idx = direct_hit.blocker_idx;
        return plan;
    }
    if( const int closed_door = find_closed_door_at_tile( *inside_veh, st.to_rel, st.from_level );
        closed_door >= 0 ) {
        plan.verdict = step_verdict::blocked_door;
        plan.target_vehicle = inside_veh;
        plan.blocker_part_idx = closed_door;
        return plan;
    }
    const segment_hit_result &resolved =
        best_interior_block.verdict != step_verdict::clear ? best_interior_block : direct_hit;
    const step_verdict verdict =
        resolved.verdict != step_verdict::clear ? resolved.verdict : step_verdict::blocked_solid;
    if( auto guided = try_smart_interior_guide( here, st, from, ctx, verdict ) ) {
        return *guided;
    }
    plan.verdict = verdict;
    plan.target_vehicle = inside_veh;
    plan.blocker_part_idx = resolved.blocker_idx;
    return plan;
}

} // namespace

namespace ccb::domains::vehicles::subtile
{

subtile_step_plan evaluate_vehicle_step(
    const map &here, const tripoint_bub_ms &from, const tripoint_bub_ms &to,
    const step_actor_ctx &ctx )
{
    subtile_step_plan plan;
    plan.verdict = step_verdict::clear;
    plan.landing_tile = to;
    if( from.z() != to.z() ) {
        return plan;
    }

    const point_rel_ms step_dir = to.xy() - from.xy();
    const optional_vpart_position vp_from = here.veh_at( from );
    const optional_vpart_position vp_to = here.veh_at( to );
    const vehicle *veh_from = vp_from ? &vp_from->vehicle() : nullptr;
    const vehicle *veh_to = vp_to ? &vp_to->vehicle() : nullptr;

    const auto [inside_veh, from_part] =
        resolve_inside_vehicle_and_part( here, from, to, veh_from, ctx );
    if( inside_veh != nullptr && from_part >= 0 ) {
        return evaluate_subtile_interior_move( here, inside_veh, from_part, from, to, step_dir,
                                               veh_to, ctx );
    }
    if( veh_to != nullptr && veh_to->is_subtile() ) {
        return evaluate_subtile_entry( here, *veh_to, from, to, step_dir, ctx );
    }
    is_step_blocked_by_other_vehicles( here, nullptr, from, to, &plan );
    return plan;
}

} // namespace ccb::domains::vehicles::subtile
