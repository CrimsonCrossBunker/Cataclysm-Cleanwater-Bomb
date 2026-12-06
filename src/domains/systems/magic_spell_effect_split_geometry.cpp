#include <algorithm>
#include "sim/prompts/inventory_prompt_port.h"
#include <array>
#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <queue>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/color.h"
#include "domains/dialogue/condition.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/creatures/fungal_effects.h"
#include "domains/items/game_inventory.h"
#include "domains/iexamine/iexamine.h"
#include "domains/game/init.h"
#include "domains/items/item_group.h"
#include "domains/items/itype.h"
#include "domains/combat/kill_tracker.h"
#include "domains/map/line.h"
#include "domains/systems/magic.h"
#include "sim/session/viewport_presentation_port.h"
#include "domains/systems/spell_impact.h"
#include "domains/systems/magic_spell_effect_helpers.h"
#include "domains/systems/magic_teleporter_list.h"
#include "domains/systems/magic_ter_furn_transform.h"
#include "domains/map/map_iterator.h"
#include "domains/map/mapdata.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/monstergenerator.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "sim/world/world_runtime.h"
#include "domains/items/pickup.h"
#include "domains/character/pimpl.h"
#include "domains/map/point.h"
#include "domains/combat/projectile.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/combat/teleport.h"
#include "domains/systems/timed_event.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/character/player_control.h"
#include "domains/systems/magic_spell_effect_split_internal.h"

namespace spell_detail
{
namespace
{
struct line_iterable {
    const std::vector<point_rel_ms> &delta_line;
    point_rel_ms cur_origin;
    point_rel_ms delta;
    size_t index;

    line_iterable( const point_rel_ms &origin, const point_rel_ms &delta,
                   const std::vector<point_rel_ms> &dline )
        : delta_line( dline ), cur_origin( origin ), delta( delta ), index( 0 ) {}

    point_rel_ms get() const {
        return cur_origin + delta_line[index];
    }
    // Move forward along point set, wrap around and move origin forward if necessary
    void next() {
        index = ( index + 1 ) % delta_line.size();
        cur_origin = cur_origin + delta * ( index == 0 );
    }
    // Move back along point set, wrap around and move origin backward if necessary
    void prev() {
        cur_origin = cur_origin - delta * ( index == 0 );
        index = ( index + delta_line.size() - 1 ) % delta_line.size();
    }
    void reset( const point_rel_ms &origin ) {
        cur_origin = origin;
        index = 0;
    }
};
} // namespace
// Orientation of point C relative to line AB
static int side_of( const point_rel_ms &a, const point_rel_ms &b, const point_rel_ms &c )
{
    int cross = ( b.x() - a.x() ) * ( c.y() - a.y() ) - ( b.y() - a.y() ) * ( c.x() - a.x() );
    return ( cross > 0 ) - ( cross < 0 );
}
// Tests if point c is between or on lines (a0, a0 + d) and (a1, a1 + d)
static bool between_or_on( const point_rel_ms &a0, const point_rel_ms &a1, const point_rel_ms &d,
                           const point_rel_ms &c )
{
    return side_of( a0, a0 + d, c ) != 1 && side_of( a1, a1 + d, c ) != -1;
}
// Builds line until obstructed or outside of region bound by near and far lines. Stores result in set
static void build_line( spell_detail::line_iterable line, const tripoint_bub_ms &source,
                        const point_rel_ms &delta, const point_rel_ms &delta_perp,
                        const std::function<bool( const tripoint_bub_ms & )> &test,
                        std::set<tripoint_bub_ms> &result )
{
    while( between_or_on( point_rel_ms::zero, delta, delta_perp, line.get() ) ) {
        if( !test( source + line.get() ) ) {
            break;
        }
        result.emplace( source + line.get() );
        line.next();
    }
}
} // namespace spell_detail

static bool in_spell_aoe( const map &here, const tripoint_bub_ms &start,
                          const tripoint_bub_ms &end,
                          const int &radius, const bool ignore_walls )
{
    if( rl_dist( start, end ) > radius ) {
        return false;
    }
    if( ignore_walls ) {
        return true;
    }
    const std::vector<tripoint_bub_ms> trajectory = line_to( start, end );
    for( const tripoint_bub_ms &pt : trajectory ) {
        if( here.impassable( pt ) ) {
            return false;
        }
    }
    return true;
}

static std::set<tripoint_bub_ms> spell_effect_blast_on_map( const map &here,
        const spell_effect::override_parameters &params,
        const tripoint_bub_ms &, const tripoint_bub_ms &target )
{
    std::set<tripoint_bub_ms> targets;
    // TODO: Make this breadth-first
    for( const tripoint_bub_ms &potential_target : here.points_in_radius( target,
            params.aoe_radius ) ) {
        if( in_spell_aoe( here, target, potential_target, params.aoe_radius, params.ignore_walls ) ) {
            targets.emplace( potential_target );
        }
    }
    return targets;
}

std::set<tripoint_bub_ms> spell_effect::spell_effect_blast( const class map &here,
        const override_parameters &params,
        const tripoint_bub_ms &source, const tripoint_bub_ms &target )
{
    return spell_effect_blast_on_map( here, params, source, target );
}

std::set<tripoint_bub_ms> spell_effect::spell_effect_blast( const class map *here,
        const override_parameters &params,
        const tripoint_bub_ms &source, const tripoint_bub_ms &target )
{
    if( here != nullptr ) {
        return spell_effect_blast_on_map( *here, params, source, target );
    }
    if( !params.ignore_walls ) {
        return {};
    }
    std::set<tripoint_bub_ms> targets;
    for( const tripoint_bub_ms &potential_target : points_in_radius( target, params.aoe_radius ) ) {
        if( rl_dist( target, potential_target ) <= params.aoe_radius ) {
            targets.emplace( potential_target );
        }
    }
    return targets;
}


namespace ccb::internal::magic_spell_effect_split
{

std::set<tripoint_bub_ms> spell_effect_cone_range_override(
    const map *here, const spell_effect::override_parameters &params,
    const tripoint_bub_ms &source, const tripoint_bub_ms &target )
{
    std::set<tripoint_bub_ms> targets;
    const units::angle initial_angle = coord_to_angle( source.raw(), target.raw() );
    const units::angle half_width = units::from_degrees( params.aoe_radius / 2.0 );
    const units::angle start_angle = initial_angle - half_width;
    const units::angle end_angle = initial_angle + half_width;
    std::set<tripoint_bub_ms> end_points;
    for( units::angle angle = start_angle; angle <= end_angle; angle += 1_degrees ) {
        for( int range = 1; range <= params.range; range++ ) {
            tripoint potential;
            calc_ray_end( angle, range, source.raw(), potential );
            if( params.ignore_walls ) {
                targets.emplace( potential );
            } else {
                end_points.emplace( potential );
            }
        }
    }
    if( !params.ignore_walls && here != nullptr ) {
        for( const tripoint_bub_ms &ep : end_points ) {
            std::vector<tripoint_bub_ms> trajectory = line_to( source, ep );
            for( const tripoint_bub_ms &tp : trajectory ) {
                if( here->passable( tp ) ) {
                    targets.emplace( tp );
                } else {
                    break;
                }
            }
        }
    }
    // we don't want to hit ourselves in the blast!
    targets.erase( source );
    return targets;
}

} // namespace ccb::internal::magic_spell_effect_split


std::set<tripoint_bub_ms> spell_effect::spell_effect_cone( const class map *here,
        const override_parameters &params,
        const tripoint_bub_ms &source, const tripoint_bub_ms &target )
{
    return ccb::internal::magic_spell_effect_split::spell_effect_cone_range_override(
               params.ignore_walls ? nullptr : here,
               params, source, target );
}

static std::set<tripoint_bub_ms> spell_effect_line_on_map( const map *here,
        const spell_effect::override_parameters &params,
        const tripoint_bub_ms &source, const tripoint_bub_ms &target )
{
    const point_rel_ms delta = ( target - source ).xy();
    const int dist = square_dist( point_rel_ms::zero, delta );
    // Early out to prevent unnecessary calculations
    if( dist == 0 ) {
        return std::set<tripoint_bub_ms>();
    }
    // Clockwise Perpendicular of Delta vector
    const point_rel_ms delta_perp( -delta.y(), delta.x() );

    const point_rel_ms abs_delta = delta.abs();
    // Primary axis of delta vector
    const point_rel_ms axis_delta = abs_delta.x() > abs_delta.y() ? point_rel_ms( delta.x(),
        0 ) : point_rel_ms( 0, delta.y() );
    // Clockwise Perpendicular of axis vector
    const point_rel_ms cw_perp_axis( -axis_delta.y(), axis_delta.x() );
    const point_rel_ms unit_cw_perp_axis( sgn( cw_perp_axis.x() ), sgn( cw_perp_axis.y() ) );
    // bias leg length toward cw side if uneven
    int ccw_len = params.aoe_radius / 2;
    int cw_len = params.aoe_radius - ccw_len;

    if( !trigdist ) {
        ccw_len = ( ccw_len * ( abs_delta.x() + abs_delta.y() ) ) / dist;
        cw_len = ( cw_len * ( abs_delta.x() + abs_delta.y() ) ) / dist;
    }

    // is delta aligned with, cw, or ccw of primary axis
    int delta_side = spell_detail::side_of( point_rel_ms::zero, axis_delta, delta );

    const auto test = [&]( const tripoint_bub_ms & p ) {
        return params.ignore_walls || ( here != nullptr && here->passable( p ) );
    };

    // Canonical path from source to target, offset to local space
    std::vector<point_rel_ms> path_to_target = line_to( point_rel_ms::zero, delta );
    // Remove endpoint,
    path_to_target.pop_back();
    // and insert startpoint. Path is now prepared for wrapped iteration
    path_to_target.insert( path_to_target.begin(), point_rel_ms::zero );

    spell_detail::line_iterable base_line( point_rel_ms::zero, delta, path_to_target );

    std::set<tripoint_bub_ms> result;

    // Add midline points (source -> target )
    spell_detail::build_line( base_line, source, delta, delta_perp, test, result );

    // Add cw and ccw legs
    if( delta_side == 0 ) { // delta is already axis aligned, only need straight lines
        // cw leg
        for( const point_rel_ms &p : line_to( point_rel_ms::zero, unit_cw_perp_axis * cw_len ) ) {
            base_line.reset( p );
            if( !test( source + p ) ) {
                break;
            }

            spell_detail::build_line( base_line, source, delta, delta_perp, test, result );
        }
        // ccw leg
        for( const point_rel_ms &p : line_to( point_rel_ms::zero, unit_cw_perp_axis * -ccw_len ) ) {
            base_line.reset( p );
            if( !test( source + p ) ) {
                break;
            }

            spell_detail::build_line( base_line, source, delta, delta_perp, test, result );
        }
    } else if( delta_side == 1 ) { // delta is cw of primary axis
        // ccw leg is behind perp axis
        for( const point_rel_ms &p : line_to( point_rel_ms::zero, unit_cw_perp_axis * -ccw_len ) ) {
            base_line.reset( p );

            // forward until in
            while( spell_detail::side_of( point_rel_ms::zero, delta_perp, base_line.get() ) == 1 ) {
                base_line.next();
            }
            if( !test( source + p ) ) {
                break;
            }
            spell_detail::build_line( base_line, source, delta, delta_perp, test, result );
        }
        // cw leg is before perp axis
        for( const point_rel_ms &p : line_to( point_rel_ms::zero, unit_cw_perp_axis * cw_len ) ) {
            base_line.reset( p );

            // move back
            while( spell_detail::side_of( point_rel_ms::zero, delta_perp, base_line.get() ) != 1 ) {
                base_line.prev();
            }
            base_line.next();
            if( !test( source + p ) ) {
                break;
            }
            spell_detail::build_line( base_line, source, delta, delta_perp, test, result );
        }
    } else if( delta_side == -1 ) { // delta is ccw of primary axis
        // ccw leg is before perp axis
        for( const point_rel_ms &p : line_to( point_rel_ms::zero, unit_cw_perp_axis * -ccw_len ) ) {
            base_line.reset( p );

            // move back
            while( spell_detail::side_of( point_rel_ms::zero, delta_perp, base_line.get() ) != 1 ) {
                base_line.prev();
            }
            base_line.next();
            if( !test( source + p ) ) {
                break;
            }
            spell_detail::build_line( base_line, source, delta, delta_perp, test, result );
        }
        // cw leg is behind perp axis
        for( const point_rel_ms &p : line_to( point_rel_ms::zero, unit_cw_perp_axis * cw_len ) ) {
            base_line.reset( p );

            // forward until in
            while( spell_detail::side_of( point_rel_ms::zero, delta_perp, base_line.get() ) == 1 ) {
                base_line.next();
            }
            if( !test( source + p ) ) {
                break;
            }
            spell_detail::build_line( base_line, source, delta, delta_perp, test, result );
        }
    }

    result.erase( source );
    return result;
}

std::set<tripoint_bub_ms> spell_effect::spell_effect_line( const class map *here,
        const override_parameters &params,
        const tripoint_bub_ms &source, const tripoint_bub_ms &target )
{
    return spell_effect_line_on_map( params.ignore_walls ? nullptr : here,
                                     params, source, target );
}

// spells do not reduce in damage the further away from the epicenter the targets are
// rather they do their full damage in the entire area of effect
std::set<tripoint_bub_ms> calculate_spell_effect_area( const spell &sp,
        const tripoint_bub_ms &target, const Creature &caster )
{
    // the actual target that the spell will hit.
    tripoint_bub_ms epicenter( target );

    // stop short if we hit a wall, if the spell has a projectile
    if( sp.shape() == spell_shape::blast && !sp.has_flag( spell_flag::NO_PROJECTILE ) ) {
        const map &here = ccb::internal::magic_spell_effect_split::target_map( &caster );
        std::vector<tripoint_bub_ms> trajectory = line_to( caster.pos_bub(), target );
        for( std::vector<tripoint_bub_ms>::iterator iter = trajectory.begin(); iter != trajectory.end();
             iter++ ) {
            if( here.impassable( *iter ) ) {
                if( iter != trajectory.begin() ) {
                    epicenter = *( iter - 1 );
                } else {
                    epicenter = *iter;
                }
                break;
            }
        }
    }

    std::set<tripoint_bub_ms> targets = { epicenter }; // initialize with epicenter
    if( sp.aoe( caster ) < 1 && sp.shape() != spell_shape::line ) {
        return targets;
    }

    targets = sp.effect_area( caster.pos_bub(), target, caster );

    for( std::set<tripoint_bub_ms>::iterator it = targets.begin(); it != targets.end(); ) {
        if( !sp.is_valid_target( caster, *it ) ) {
            it = targets.erase( it );
        } else {
            ++it;
        }
    }

    return targets;
}


namespace ccb::internal::magic_spell_effect_split
{

std::set<tripoint_bub_ms> spell_effect_area( const spell &sp, const tripoint_bub_ms &target,
        const Creature &caster )
{
    // calculate spell's effect area
    std::set<tripoint_bub_ms> targets = calculate_spell_effect_area( sp, target, caster );
    if( !sp.has_flag( spell_flag::NO_EXPLOSION_SFX ) ) {
        // Draw the explosion
        std::map<tripoint_bub_ms, nc_color> explosion_colors;
        for( const tripoint_bub_ms &pt : targets ) {
            explosion_colors[pt] = sp.damage_type_color();
        }

        // A spell that names a modern explosion_light recipe renders the new
        // light / shockwave overlay over its area; one that doesn't keeps the
        // legacy expanding-sprite animation (named "explosion_<spellid>"), so
        // every existing spell is visually unchanged. The two are mutually
        // exclusive because the overlay path is skipped whenever a tile_id is
        // passed (see draw_custom_explosion).
        const explosion_light_str_id light = sp.explosion_light_id();
        if( light.is_empty() ) {
            const std::string exp_name = "explosion_" + sp.id().str();
            explosion_handler::draw_custom_explosion( explosion_colors, exp_name );
        } else {
            // Shape the light's propagation. A blast blooms radially from the
            // target epicentre (circular shockwave ring). A line or cone is
            // directional: the wave sweeps out from the caster, so pass the
            // caster tile as the origin and the spell target as the sweep
            // direction. The shockwave front follows the shape — a flat beam for
            // a line, an arc (sp.aoe() degrees) for a cone — instead of a centred
            // ring. The light cover and screen shake play in every case.
            const bool directional = sp.shape() == spell_shape::line ||
                                     sp.shape() == spell_shape::cone;
            const tripoint_bub_ms origin = directional ? caster.pos_bub() : target;
            const std::optional<tripoint_bub_ms> shock_target =
                directional ? std::optional<tripoint_bub_ms>( target ) : std::nullopt;
            const double arc = sp.shape() == spell_shape::cone
                               ? static_cast<double>( sp.aoe( caster ) ) : 0.0;
            explosion_handler::draw_custom_explosion( explosion_colors, std::nullopt, light,
                    origin, !directional, shock_target, arc );
        }
    }
    return targets;
}

} // namespace ccb::internal::magic_spell_effect_split


area_expander::area_expander() : frontier( area_node_comparator( area ) )
{
}

// Check whether we have already visited this node.
int area_expander::contains( const tripoint_bub_ms &pt ) const
{
    return area_search.count( pt ) > 0;
}

// Adds node to a search tree. Returns true if new node is allocated.
bool area_expander::enqueue( const tripoint_bub_ms &from, const tripoint_bub_ms &to, float cost )
{
    if( contains( to ) ) {
        // We will modify existing node if its cost is lower.
        int index = area_search[to];
        node &node = area[index];
        if( cost < node.cost ) {
            node.from = from;
            node.cost = cost;
        }
        return false;
    }
    int index = area.size();
    area.push_back( {to, from, cost} );
    frontier.push( index );
    area_search[to] = index;
    return true;
}

// Sort nodes by its cost.
void area_expander::sort_ascending()
{
    // Since internal caches like 'area_search' and 'frontier' use indexes inside 'area',
    // these caches will be invalidated.
    std::sort( area.begin(), area.end(),
    []( const node & a, const node & b )  -> bool {
        return a.cost < b.cost;
    } );
}

void area_expander::sort_descending()
{
    // Since internal caches like 'area_search' and 'frontier' use indexes inside 'area',
    // these caches will be invalidated.
    std::sort( area.begin(), area.end(),
    []( const node & a, const node & b ) -> bool {
        return a.cost > b.cost;
    } );
}
