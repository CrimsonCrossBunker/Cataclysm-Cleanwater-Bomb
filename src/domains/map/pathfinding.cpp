#include "domains/map/pathfinding.h"

#include "domains/map/pathfinding_internal.h"
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <memory>
#include <numeric>
#include <optional>
#include <utility>
#include <vector>

#include "domains/systems/cata_assert.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/monster_path_batch.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/game/world_ops.h"
#include "domains/map/level_cache.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/map/maptile_fwd.h"
#include "domains/map/submap.h"
#include "domains/map/trap.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_subtile.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/map/map.h"

class field;

pathfinding_workspace::lease::lease( std::shared_ptr<state> data ) : data_( std::move( data ) )
{
}

pathfinding_workspace::lease::~lease()
{
    if( data_ ) {
        data_->active = false;
    }
}

pathfinding_workspace::state &pathfinding_workspace::lease::get() const
{
    return *data_;
}

pathfinding_workspace::lease pathfinding_workspace::acquire() const
{
    auto data = retained_;
    if( !data || data->active ) {
        data = std::make_shared<state>();
        if( !retained_ ) {
            retained_ = data;
        }
    }
    // Allocation above can fail without latching the owner as busy. The lease
    // releases on every exit, and keeps state alive even if its owner retires.
    data->active = true;
    return lease( std::move( data ) );
}

// Modifies `t` to point to a tile with `flag` in a 1-submap radius of `t`'s original value,
// searching nearest points first (starting with `t` itself).
// return false if it could not find a suitable point
bool pathfinding_vertical_move_destination( const map &m, ter_furn_flag flag, tripoint_bub_ms &t )
{
    const pathfinding_cache &pf_cache = m.get_pathfinding_cache_ref( t.z() );
    for( const point_bub_ms &p : closest_points_first( t.xy(), SEEX ) ) {
        if( pf_cache.special[p.x()][p.y()] & ( PathfindingFlag::GoesDown | PathfindingFlag::GoesUp ) ) {
            const tripoint_bub_ms t2( p, t.z() );
            if( m.has_flag( flag, t2 ) ) {
                t = t2;
                return true;
            }
        }
    }
    return false;
}

template<class Set1, class Set2>
static bool is_disjoint( const Set1 &set1, const Set2 &set2 )
{
    if( set1.empty() || set2.empty() ) {
        return true;
    }

    typename Set1::const_iterator it1 = set1.begin();
    typename Set1::const_iterator it1_end = set1.end();

    typename Set2::const_iterator it2 = set2.begin();
    typename Set2::const_iterator it2_end = set2.end();

    if( *set2.rbegin() < *it1 || *set1.rbegin() < *it2 ) {
        return true;
    }

    while( it1 != it1_end && it2 != it2_end ) {
        if( *it1 == *it2 ) {
            return false;
        }
        if( *it1 < *it2 ) {
            it1++;
        } else {
            it2++;
        }
    }

    return true;
}

std::vector<tripoint_bub_ms> ccb::domains::maps::straight_route( const map &map_self,
        const tripoint_bub_ms &f,
        const tripoint_bub_ms &t )
{
    std::vector<tripoint_bub_ms> ret;
    if( f == t || !map_self.inbounds( f ) ) {
        return ret;
    }
    if( !map_self.inbounds( t ) ) {
        tripoint_bub_ms clipped = t;
        ccb::domains::maps::clip_to_bounds( map_self,  clipped );
        return ccb::domains::maps::straight_route( map_self,  f, clipped );
    }
    if( f.z() == t.z() ) {
        ret = line_to( f, t );
        const pathfinding_cache &pf_cache = map_self.get_pathfinding_cache_ref( f.z() );
        // Check all points for any special case (including just hard terrain)
        if( std::any_of( ret.begin(), ret.end(), [&pf_cache]( const tripoint_bub_ms & p ) {
        constexpr PathfindingFlags non_normal = PathfindingFlag::Slow |
                                                PathfindingFlag::Obstacle | PathfindingFlag::Vehicle | PathfindingFlag::DangerousTrap |
                                                PathfindingFlag::Sharp;
        return pf_cache.special[p.x()][p.y()] & non_normal;
        } ) ) {
            ret.clear();
        }
    }
    return ret;
}

namespace
{
// 7 3 5
// 1 . 2
// 6 4 8

std::optional<int> vehicle_obstacle_pass_cost( const map &map_self, const tripoint_bub_ms &cur,
        const tripoint_bub_ms &p, const pathfinding_settings &settings,
        const ter_t &terrain, const furn_t &furniture, const field &field,
        const vehicle &veh, int &part )
{
    const std::map<damage_type_id, int> &bash = settings.bash_strength;
    const bool allow_open_doors = settings.allow_open_doors;
    const bool allow_unlock_doors = settings.allow_unlock_doors;
    const vpart_position vehicle_tile( const_cast<vehicle &>( veh ), part );
    if( settings.allow_climb_vehicle_windows && terrain.movecost > 0 &&
        ( !furniture.id || furniture.movecost >= 0 ) && field.total_move_cost() >= 0 &&
        vehicle_tile.can_climb_through_window() ) {
        return vpart_position::window_climb_movecost;
    }
    const auto vpobst = vehicle_tile.obstacle_at_part();
    part = vpobst ? vpobst->part_index() : -1;
    int dummy = -1;
    const bool is_outside_veh = ccb::domains::maps::veh_at_internal( map_self, cur, dummy ) != &veh;
    ( void )p;

    if( part < 0 ) {
        return std::nullopt;
    }
    if( allow_open_doors &&
        ccb::domains::vehicles::interaction::next_part_to_open( veh, part, is_outside_veh, false ) != -1 ) {
        // Handle car doors, but don't try to path through curtains
        return 10; // One turn to open, 4 to move there
    }
    if( allow_unlock_doors &&
        ccb::domains::vehicles::interaction::next_part_to_unlock( veh, part, is_outside_veh ) != -1 ) {
        return 12; // 2 turns to open, 4 to move there
    }
    if( !bash.empty() ) {
        int damage = std::accumulate( bash.begin(), bash.end(), 0, []( int so_far,
        const std::pair<damage_type_id, int> &pr ) {
            return so_far + static_cast<int>( pr.second * pr.first->bash_conversion_factor );
        } );
        // Car obstacle that isn't a door
        // TODO: Account for armor
        int hp = veh.part( part ).hp();
        if( hp / 20 > damage ) {
            // Threshold damage thing means we just can't bash this down
            return PF_IMPASSABLE;
        } else if( hp / 10 > damage ) {
            // Threshold damage thing means we will fail to deal damage pretty often
            hp *= 2;
        }

        if( damage == 0 ) {
            return PF_IMPASSABLE;
        }
        return 2 * hp / damage + 8 + 4;
    }
    const vehicle_part &vp = veh.part( part );
    if( allow_open_doors && vp.info().has_flag( VPFLAG_OPENABLE ) &&
        !vp.info().has_flag( "ENGINE_HOOD" ) ) {
        // If we can open doors in general but weren't
        // able to open this one, we might be able to
        // open it if we try from another direction.
        return PF_IMPASSABLE_FROM_HERE;
    }
    // Won't be openable, don't try from other sides
    return PF_IMPASSABLE;
}

int terrain_door_or_bash_pass_cost( const map &map_self, const tripoint_bub_ms &cur,
                                    const pathfinding_settings &settings,
                                    const ter_t &terrain, const furn_t &furniture,
                                    const vehicle *veh, int part )
{
    const std::map<damage_type_id, int> &bash = settings.bash_strength;
    const bool allow_open_doors = settings.allow_open_doors;

    // If terrain/furniture is openable but we can't fit through the open version, ignore the tile
    if( settings.size && allow_open_doors &&
        ( ( terrain.open && terrain.open->has_flag( ter_furn_flag::TFLAG_SMALL_PASSAGE ) ) ||
          ( furniture.open && furniture.open->has_flag( ter_furn_flag::TFLAG_SMALL_PASSAGE ) ) ||
          // Windows with curtains need to be opened twice
          ( terrain.open->open && terrain.open->open->has_flag( ter_furn_flag::TFLAG_SMALL_PASSAGE ) ) ) &&
        settings.size > creature_size::medium
      ) {
        return PF_IMPASSABLE;
    }

    // If it's a door and we can open it from the tile we're on, cool.
    // But only if opening actually makes the tile passable. Shutters over
    // reinforced glass open to reveal impassable glass -- no point opening.
    if( allow_open_doors && ( terrain.open || furniture.open ) &&
        ( ( !terrain.has_flag( ter_furn_flag::TFLAG_OPENCLOSE_INSIDE ) &&
            !furniture.has_flag( ter_furn_flag::TFLAG_OPENCLOSE_INSIDE ) ) ||
          !map_self.is_outside( cur ) ) ) {
        // Check that opening leads to a passable tile (or a tile that can
        // itself be opened, like curtains over a window).
        const ter_t &opened_ter = terrain.open ? *terrain.open : terrain;
        const furn_t &opened_furn = furniture.open ? *furniture.open : furniture;
        if( opened_ter.movecost > 0 || opened_furn.open || opened_ter.open ) {
            // Only try to open INSIDE doors from the inside
            // To open and then move onto the tile
            return 4;
        }
    }

    // Otherwise, if we can bash, we'll consider that.
    if( !bash.empty() ) {
        const int rating = ccb::domains::maps::bash_rating_internal( map_self, bash, furniture, terrain,
                           false, veh, part );

        if( rating > 1 ) {
            // Expected number of turns to bash it down, 1 turn to move there
            // and 5 turns of penalty not to trash everything just because we can
            return ( 20 / rating ) + 2 + 10;
        }

        if( rating == 1 ) {
            // Desperate measures, avoid whenever possible
            return 500;
        }
    }

    // If we can open doors generally but couldn't open this one, maybe we can
    // try from another direction. But only if opening would actually help.
    if( allow_open_doors && ( terrain.open || furniture.open ) ) {
        const ter_t &opened_ter = terrain.open ? *terrain.open : terrain;
        const furn_t &opened_furn = furniture.open ? *furniture.open : furniture;
        if( opened_ter.movecost > 0 || opened_furn.open || opened_ter.open ) {
            return PF_IMPASSABLE_FROM_HERE;
        }
    }

    return PF_IMPASSABLE;
}

std::optional<int> compute_subtile_part_bash_cost( const pathfinding_settings &settings,
        const vehicle &veh, const int part_idx )
{
    const std::map<damage_type_id, int> &bash = settings.bash_strength;
    if( bash.empty() || part_idx < 0 || part_idx >= veh.part_count() ) {
        return std::nullopt;
    }
    const int damage = std::accumulate( bash.begin(), bash.end(), 0, []( const int so_far,
    const std::pair<damage_type_id, int> &pr ) {
        return so_far + static_cast<int>( pr.second * pr.first->bash_conversion_factor );
    } );
    if( damage <= 0 ) {
        return std::nullopt;
    }
    int hp = veh.part( part_idx ).hp();
    if( hp / 20 > damage ) {
        return std::nullopt;
    }
    if( hp / 10 > damage ) {
        hp *= 2;
    }
    return 2 * hp / damage + 8 + 4;
}

bool can_climb_through_subtile_mount( const vehicle &veh, const int bpart )
{
    if( veh.is_moving() || veh.vertical_velocity != 0 ) {
        return false;
    }
    return ccb::domains::vehicles::subtile::can_climb_through_subtile_window_part( veh, bpart );
}

bool is_subtile_tile_enterable_other_side( const map &map_self, const vehicle *const veh_dst,
        const tripoint_bub_ms &p )
{
    if( veh_dst == nullptr ) {
        return true;
    }
    if( !veh_dst->is_subtile() ) {
        return false;
    }
    const auto *const cell = veh_dst->find_world_tile_cell( p - veh_dst->pos_bub( map_self ) );
    return cell != nullptr &&
           ( cell->has_standing_part || cell->has_open_door || cell->has_closed_door );
}

int evaluate_subtile_door_pass_cost( const pathfinding_settings &settings, const ter_t &terrain,
                                     const furn_t &furniture, const field &fld,
                                     const vehicle *const veh_cur, const vehicle *const bveh,
                                     const int bpart, const bool other_side_ok )
{
    if( bveh != nullptr && bpart >= 0 && bpart < bveh->part_count() ) {
        const vehicle_part &dvp = bveh->part( bpart );
        const bool is_outside = ( veh_cur != bveh );
        const bool inside_only = dvp.info().has_flag( "OPENCLOSE_INSIDE" );
        const bool effectively_locked =
            dvp.locked && ccb::domains::vehicles::interaction::part_has_lock( *bveh, bpart );
        if( !effectively_locked && settings.allow_open_doors && ( !is_outside || !inside_only ) ) {
            return 10;
        }
        if( effectively_locked && settings.allow_unlock_doors &&
            !bveh->part_has_electronic_lock( bpart ) &&
            ( !is_outside || ( bveh->has_broken_window_for_part( bpart ) &&
                               !ccb::domains::vehicles::subtile::has_unbroken_window_guard_for_part(
                                   *bveh, bpart ) ) ) &&
            ( !is_outside || !inside_only ) ) {
            return 12;
        }
        if( settings.allow_climb_vehicle_windows && terrain.movecost > 0 &&
            ( !furniture.id || furniture.movecost >= 0 ) && fld.total_move_cost() >= 0 &&
            can_climb_through_subtile_mount( *bveh, bpart ) ) {
            return vpart_position::window_climb_movecost;
        }
        if( const std::optional<int> bash_cost =
                compute_subtile_part_bash_cost( settings, *bveh, bpart ) ) {
            return *bash_cost;
        }
    }
    return ( settings.allow_open_doors || settings.allow_unlock_doors || other_side_ok )
           ? PF_IMPASSABLE_FROM_HERE
           : PF_IMPASSABLE;
}

std::optional<int> evaluate_subtile_pass_cost( const map &map_self, const tripoint_bub_ms &cur,
        const tripoint_bub_ms &p, const pathfinding_settings &settings,
        const ter_t &terrain, const furn_t &furniture, const field &fld,
        const vehicle *const veh_cur, const vehicle *const veh_dst, const int raw_cost )
{
    using ccb::domains::vehicles::subtile::evaluate_vehicle_step;
    using ccb::domains::vehicles::subtile::step_actor_ctx;
    using ccb::domains::vehicles::subtile::step_verdict;
    using ccb::domains::vehicles::subtile::subtile_step_plan;

    step_actor_ctx ctx;
    ctx.ch = nullptr;
    ctx.allow_interior_slide = false;
    ctx.allow_threshold_step = true;
    ctx.assume_inside_if_on_boardable = true;

    const subtile_step_plan plan = evaluate_vehicle_step( map_self, cur, p, ctx );
    if( plan.verdict == step_verdict::clear ) {
        if( plan.target_part_idx >= 0 || plan.is_threshold_step ) {
            const int field_cost = fld.total_move_cost();
            if( field_cost < 0 ) {
                return PF_IMPASSABLE;
            }
            if( raw_cost > 0 ) {
                return raw_cost;
            }
            int part_pen = 0;
            if( plan.target_vehicle != nullptr && plan.target_part_idx >= 0 &&
                plan.target_part_idx < plan.target_vehicle->part_count() ) {
                part_pen = plan.target_vehicle->part( plan.target_part_idx ).move_penalty();
            }
            return std::max( 2, part_pen + 4 ) + field_cost;
        }
        return raw_cost > 0 ? std::make_optional( raw_cost ) : std::nullopt;
    }

    const bool other_side_ok = is_subtile_tile_enterable_other_side( map_self, veh_dst, p );
    const vehicle *const bveh = plan.target_vehicle;
    const int bpart = plan.blocker_part_idx;
    if( plan.verdict == step_verdict::blocked_door ) {
        return evaluate_subtile_door_pass_cost( settings, terrain, furniture, fld, veh_cur, bveh,
                                                bpart, other_side_ok );
    }
    if( plan.verdict == step_verdict::blocked_window && settings.allow_climb_vehicle_windows &&
        terrain.movecost > 0 && ( !furniture.id || furniture.movecost >= 0 ) &&
        fld.total_move_cost() >= 0 && bveh != nullptr && bpart >= 0 && bpart < bveh->part_count() &&
        can_climb_through_subtile_mount( *bveh, bpart ) ) {
        return vpart_position::window_climb_movecost;
    }
    if( bveh != nullptr && bpart >= 0 && bpart < bveh->part_count() ) {
        if( const std::optional<int> bash_cost =
                compute_subtile_part_bash_cost( settings, *bveh, bpart ) ) {
            return *bash_cost;
        }
    }
    return other_side_ok ? PF_IMPASSABLE_FROM_HERE : PF_IMPASSABLE;
}
} // namespace

int ccb::domains::maps::cost_to_pass( const map &map_self,  const tripoint_bub_ms &cur,
                                      const tripoint_bub_ms &p,
                                      const pathfinding_settings &settings,
                                      PathfindingFlags p_special )
{
    constexpr PathfindingFlags non_normal = PathfindingFlag::Slow |
                                            PathfindingFlag::Obstacle | PathfindingFlag::Vehicle | PathfindingFlag::DangerousTrap |
                                            PathfindingFlag::Sharp;
    const bool has_non_normal = static_cast<bool>( p_special & non_normal );
    int cur_part = -1;
    const vehicle *veh_cur = nullptr;
    const level_cache *zcache = nullptr;
    if( cur.z() == p.z() ) {
        zcache = map_self.get_cache_lazy( cur.z() );
        if( zcache != nullptr && !zcache->vehicle_list.empty() ) {
            veh_cur = ccb::domains::maps::veh_at_internal( map_self, cur, cur_part );
        }
    }
    const bool cur_is_subtile = veh_cur != nullptr && veh_cur->is_subtile();
    const bool near_subtile_boundary =
        !cur_is_subtile && cur.z() == p.z() &&
        ccb::domains::vehicles::subtile::has_nearby_subtile_boundary( map_self, cur, p );

    if( !has_non_normal && !cur_is_subtile && !near_subtile_boundary ) {
        // Boring flat dirt - the most common case above the ground
        return 2;
    }

    if( has_non_normal && settings.avoid_rough_terrain ) {
        return PF_IMPASSABLE;
    }

    if( settings.avoid_sharp && ( p_special & PathfindingFlag::Sharp ) ) {
        return PF_IMPASSABLE;
    }

    // RestrictTiny isn't checked since it's unclear how it would actually work as there's no category smaller than tiny
    if( settings.size && (
            ( p_special & PathfindingFlag::RestrictSmall && settings.size > creature_size::tiny ) ||
            ( p_special & PathfindingFlag::RestrictMedium && settings.size > creature_size::small ) ||
            ( p_special & PathfindingFlag::RestrictLarge && settings.size > creature_size::medium ) ||
            ( p_special & PathfindingFlag::RestrictHuge && settings.size > creature_size::large ) ) ) {
        return PF_IMPASSABLE;
    }

    int part = -1;
    const const_maptile &tile = ccb::domains::maps::maptile_at_internal( map_self,  p );
    const ter_t &terrain = tile.get_ter_t();
    const furn_t &furniture = tile.get_furn_t();
    const field &field = tile.get_field();
    const vehicle *veh = ccb::domains::maps::veh_at_internal( map_self,  p, part );

    const int cost = ccb::domains::maps::move_cost_internal( map_self,  furniture, terrain, field, veh,
                     part );

    const bool dst_is_subtile = veh != nullptr && veh->is_subtile();
    if( cur.z() == p.z() && ( cur_is_subtile || dst_is_subtile || near_subtile_boundary ) ) {
        if( const std::optional<int> subtile_cost = evaluate_subtile_pass_cost(
                    map_self, cur, p, settings, terrain, furniture, field, veh_cur, veh, cost ) ) {
            return *subtile_cost;
        }
    }

    // If we can just walk into the tile, great. That's the cost.
    if( cost != 0 ) {
        return cost;
    }

    // Otherwise we'll consider climbing, opening doors, and bashing, in that order.
    // Should match logic in monster::move_to and npc::move_to.

    // If there's a vehicle here, we need to assess that instead of the terrain.
    if( veh != nullptr ) {
        if( const std::optional<int> veh_cost =
                vehicle_obstacle_pass_cost( map_self, cur, p, settings, terrain, furniture, field, *veh, part ) ) {
            return *veh_cost;
        }
    }

    // If we can climb it, great!
    if( settings.climb_cost > 0 && p_special & PathfindingFlag::Climbable ) {
        return settings.climb_cost;
    }

    return terrain_door_or_bash_pass_cost( map_self, cur, settings, terrain, furniture, veh, part );
}

int ccb::domains::maps::cost_to_avoid( const map &map_self,  const tripoint_bub_ms & /*cur*/,
                                       const tripoint_bub_ms &p,
                                       const pathfinding_settings &settings, PathfindingFlags p_special )
{
    if( settings.avoid_traps && ( p_special & PathfindingFlag::DangerousTrap ) ) {
        const const_maptile &tile = ccb::domains::maps::maptile_at_internal( map_self,  p );
        const ter_t &terrain = tile.get_ter_t();
        const trap &ter_trp = terrain.trap.obj();
        const trap &trp = ter_trp.is_benign() ? tile.get_trap_t() : ter_trp;

        // NO_FLOOR is a special case handled in map::route
        if( !trp.is_benign() && !terrain.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) ) {
            return 500;
        }
    }

    if( settings.avoid_dangerous_fields && ( p_special & PathfindingFlag::DangerousField ) ) {
        // We'll walk through even known-dangerous fields if we absolutely have to.
        return 500;
    }

    return 0;
}

int ccb::domains::maps::extra_cost( const map &map_self,  const tripoint_bub_ms &cur,
                                    const tripoint_bub_ms &p,
                                    const pathfinding_settings &settings,
                                    PathfindingFlags p_special )
{
    int pass_cost = ccb::domains::maps::cost_to_pass( map_self,  tripoint_bub_ms( cur ),
                    tripoint_bub_ms( p ), settings, p_special );
    if( pass_cost < 0 ) {
        return pass_cost;
    }

    int avoid_cost = ccb::domains::maps::cost_to_avoid( map_self,  cur, p, settings, p_special );
    if( avoid_cost < 0 ) {
        return avoid_cost;
    }
    return pass_cost + avoid_cost;
}

std::vector<tripoint_bub_ms> ccb::domains::maps::route( const map &map_self,  const Creature &who,
        const pathfinding_target &target )
{
    if( auto prepared = monster_path_batch::take( map_self, who, target ) ) {
        return std::move( *prepared );
    }
    const bool sample_route = who.monster_type_id().has_value() && target.r == 0 &&
                              monster_path_batch::should_observe_serial( map_self, who.pos_bub(), target.center );
    const auto start = sample_route ? std::chrono::steady_clock::now() :
                       std::chrono::steady_clock::time_point{};
    auto result = ccb::domains::maps::route( map_self, who.pos_bub(), target,
                  who.get_pathfinding_settings(), who.get_path_avoid() );
    if( sample_route ) {
        monster_path_batch::observe_serial( map_self, who.pos_bub(), target.center,
                                            std::chrono::duration<double, std::micro>(
                                                std::chrono::steady_clock::now() - start ).count() );
    }
    return result;
}

bool pathfinding_target::contains( const tripoint_bub_ms &p ) const
{
    if( r == 0 ) {
        return center == p;
    }
    return square_dist( center, p ) <= r;
}
