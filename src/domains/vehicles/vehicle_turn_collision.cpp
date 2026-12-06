#include "domains/vehicles/vehicle_control.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"

#include "domains/items/active_item_cache.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_id.h"
#include "domains/character/effect.h"
#include "domains/systems/global_vars.h"
#include "domains/items/item_location.h"
#include "domains/items/item_stack.h"
#include "domains/map/line.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/point.h"
#include "domains/systems/safe_reference.h"
#include "domains/dialogue/talker.h"
#include "domains/map/tileray.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle_uid.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdlib>
#include <list>
#include <memory>
#include <numeric>
#include <optional>
#include <queue>
#include <set>
#include <sstream>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_bitset.h"
#include "domains/systems/cata_utility.h"
#include "domains/map/clzones.h"
#include "domains/systems/colony.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enum_traits.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/npc/faction.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/hsv_color.h"
#include "domains/items/item_components.h"
#include "domains/items/item_group.h"
#include "domains/items/item_uid.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapdata.h"
#include "domains/items/material.h"
#include "domains/systems/math_defines.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/messages.h"
#include "domains/systems/mod_manager.h"
#include "domains/creatures/monster.h"
#include "domains/movement/move_mode.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/map/submap.h"
#include "domains/dialogue/talker_vehicle.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_palette.h"
#include "domains/vehicles/vehicle_part_location.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/worldgen/weather_type.h"


#include "domains/vehicles/vehicle_internal.h"
#include "domains/map/map_pathfinding_ops.h"

using namespace ccb::internal::vehicle_split;

static const zone_type_id zone_type_VEHICLE_PATROL( "VEHICLE_PATROL" );

void ccb::domains::vehicles::autopilot::activate_magical_follow( vehicle &veh_self,  Character &who )
{
    for( vehicle_part &vp : veh_self.parts ) {
        if( vp.info().fuel_type == fuel_type_mana ) {
            vp.enabled = true;
            veh_self.is_following = true;
            veh_self.following_character = who.getID();
            veh_self.engine_on = true;
        } else {
            vp.enabled = true;
        }
    }
}

void ccb::domains::vehicles::autopilot::activate_animal_follow( vehicle &veh_self,  map &here, Character &who )
{
    for( size_t e = 0; e < veh_self.parts.size(); e++ ) {
        vehicle_part &vp = veh_self.parts[ e ];
        if( vp.info().fuel_type == fuel_type_animal ) {
            monster *mon = veh_self.get_monster( here,  e );
            if( mon && mon->has_effect( effect_harnessed ) ) {
                vp.enabled = true;
                veh_self.is_following = true;
                veh_self.following_character = who.getID();
                veh_self.engine_on = true;
            }
        } else {
            vp.enabled = true;
        }
    }
}

Character *ccb::domains::vehicles::autopilot::get_follow_target( const vehicle &veh_self )
{
    if( !veh_self.is_following ) {
        return nullptr;
    }
    Character *who = ( veh_self.world() != nullptr && veh_self.world()->creatures() != nullptr &&
                       veh_self.following_character ) ?
                     veh_self.world()->creatures()->critter_by_id<Character>( *veh_self.following_character ) :
                     ( veh_self.world() != nullptr ? veh_self.world()->primary_avatar() : nullptr );
    return who && !who->is_dead_state() ? who : nullptr;
}

void ccb::domains::vehicles::autopilot::autopilot_follow( vehicle &veh_self,  map &here )
{
    if( !veh_self.is_following ) {
        return;
    }
    Character *who = ccb::domains::vehicles::autopilot::get_follow_target( veh_self );
    if( !who || !here.inbounds( who->pos_abs() ) ) {
        ccb::domains::vehicles::autopilot::stop_autodriving( veh_self );
        return;
    }
    // Bind legacy local-player follow once; an explicit missing owner never
    // redirects an already assigned vehicle to another player's body.
    veh_self.following_character = who->getID();
    ccb::domains::vehicles::autopilot::drive_to_local_target( veh_self,  &here, who->pos_abs(), true );
}

void ccb::domains::vehicles::autopilot::autopilot_patrol( vehicle &veh_self,  map *here )
{
    /** choose one single zone ( multiple zones too complex for now )
     * choose a point at the far edge of the zone
     * the edge chosen is the edge that is smaller, therefore the longer side
     * of the rectangle is the one the vehicle drives mostly parallel too.
     * if its perfect square then choose a point that is on any edge that the
     * vehicle is not currently at
     * drive to that point.
     * then once arrived, choose a random opposite point of the zone.
     * this should ( in a simple fashion ) cause a patrolling behavior
     * in a criss-cross fashion.
     * in an auto-tractor, this would eventually cover the entire rectangle.
     */
    // if we are close to a waypoint, then return to come back to this function next turn.
    if( veh_self.autodrive_local_target != tripoint_abs_ms::zero ) {
        if( rl_dist( veh_self.pos_abs(), veh_self.autodrive_local_target ) <= 3 ) {
            veh_self.autodrive_local_target = tripoint_abs_ms::zero;
            return;
        }
        if( !here->inbounds( here->get_bub( veh_self.autodrive_local_target ) ) ) {
            ccb::domains::vehicles::autopilot::stop_autodriving( veh_self );
            return;
        }
        ccb::domains::vehicles::autopilot::drive_to_local_target( veh_self,  here,
                veh_self.autodrive_local_target, false );
        return;
    }
    if( veh_self.world() == nullptr || veh_self.world()->zones() == nullptr ) {
        return;
    }
    zone_manager &mgr = *veh_self.world()->zones();
    const auto &zone_src_set =
        mgr.get_near( zone_type_VEHICLE_PATROL, veh_self.pos_abs(), MAX_VIEW_DISTANCE, nullptr, veh_self.patrol_faction );
    if( zone_src_set.empty() ) {
        ccb::domains::vehicles::autopilot::stop_autodriving( veh_self );
        return;
    }
    // get corners.
    tripoint_abs_ms min;
    tripoint_abs_ms max;
    for( const tripoint_abs_ms &box : zone_src_set ) {
        if( min == tripoint_abs_ms::zero ) {
            min = box;
            max = box;
            continue;
        }
        min.x() = std::min( box.x(), min.x() );
        min.y() = std::min( box.y(), min.y() );
        min.z() = std::min( box.z(), min.z() );
        max.x() = std::max( box.x(), max.x() );
        max.y() = std::max( box.y(), max.y() );
        max.z() = std::max( box.z(), max.z() );
    }
    const bool x_side = ( max.x() - min.x() ) < ( max.y() - min.y() );
    const int point_along = x_side ? ccb::sim::random::range( ( here != nullptr ? here->world() :
                            nullptr ),  min.x(), max.x() ) : ccb::sim::random::range( ( here != nullptr ? here->world() :
                                    nullptr ),  min.y(), max.y() );
    const tripoint_abs_ms max_tri = x_side ? tripoint_abs_ms( point_along, max.y(), min.z() ) :
                                    tripoint_abs_ms( max.x(), point_along, min.z() );
    const tripoint_abs_ms min_tri = x_side ? tripoint_abs_ms( point_along, min.y(), min.z() ) :
                                    tripoint_abs_ms( min.x(), point_along, min.z() );
    tripoint_abs_ms chosen_tri = min_tri;
    if( rl_dist( max_tri, veh_self.pos_abs() ) >=
        rl_dist( min_tri, veh_self.pos_abs() ) ) {
        chosen_tri = max_tri;
    }
    veh_self.autodrive_local_target = chosen_tri;
    ccb::domains::vehicles::autopilot::drive_to_local_target( veh_self,  here, veh_self.autodrive_local_target, false );
}

std::set<point_abs_ms> ccb::domains::vehicles::autopilot::immediate_path( vehicle &veh_self,  map *here, const units::angle &rotate )
{
    std::set<point_abs_ms> points_to_check;
    const int distance_to_check = 10 + ( veh_self.velocity / 800 );
    units::angle adjusted_angle = normalize( veh_self.face.dir() + rotate );
    // clamp to multiples of 15.
    adjusted_angle = round_to_multiple_of( adjusted_angle, ::vehicles::steer_increment );
    tileray collision_vector;
    collision_vector.init( adjusted_angle );
    point_bub_ms top_left_actual = veh_self.pos_bub( *here ).xy() + ccb::domains::vehicles::topology::coord_translate( veh_self,  veh_self.front_left );
    point_bub_ms top_right_actual = veh_self.pos_bub( *here ).xy() + ccb::domains::vehicles::topology::coord_translate( veh_self,  veh_self.front_right );
    std::vector<point_abs_ms> front_row = line_to( here->get_abs( tripoint_bub_ms{top_left_actual.x(), top_left_actual.y(), here->get_abs_sub().z()} ).xy(),
        here->get_abs( tripoint_bub_ms{ top_right_actual.x(), top_right_actual.y(), here->get_abs_sub().z()} ).xy() );
    for( const point_abs_ms &elem : front_row ) {
        for( int i = 0; i < distance_to_check; ++i ) {
            collision_vector.advance( i );
            point_abs_ms point_to_add = elem + point( collision_vector.dx(), collision_vector.dy() );
            points_to_check.emplace( point_to_add );
        }
    }
    veh_self.collision_check_points = points_to_check;
    return points_to_check;
}

void ccb::domains::vehicles::autopilot::drive_to_local_target( vehicle &veh_self,  map *here, const tripoint_abs_ms &target,
                                     bool follow_protocol )
{
    Character *followed = follow_protocol ? ccb::domains::vehicles::autopilot::get_follow_target( veh_self ) : nullptr;
    if( follow_protocol && ( !followed || followed->body_state().in_vehicle ||
                             !here->inbounds( followed->pos_abs() ) ) ) {
        if( here->is_reality_bubble() ) { // TODO: Make sound handling map aware
            sounds::sound( here->world() != nullptr ? here->world() : veh_self.world(),
                           veh_self.pos_bub( *here ), 30, sounds::sound_t::alert,
                           string_format( _( "the %s emitting a beep and saying \"Autonomous driving protocols suspended!\"" ),
                                          veh_self.name ) );
        }
        ccb::domains::vehicles::autopilot::stop_autodriving( veh_self );
        return;
    }
    veh_self.refresh( );
    tripoint_abs_ms vehpos = veh_self.pos_abs();
    units::angle angle = ccb::domains::vehicles::autopilot::get_angle_from_targ( veh_self,  target );

    bool stop = ccb::domains::vehicles::autopilot::precollision_check( veh_self,  angle, *here, follow_protocol );
    if( stop ) {
        if( veh_self.autopilot_on ) {
            if( here->is_reality_bubble() ) { // TODO: Make sound handling map aware
                sounds::sound( here->world() != nullptr ? here->world() : veh_self.world(),
                               veh_self.pos_bub( *here ), 30, sounds::sound_t::alert,
                               string_format( _( "the %s emitting a beep and saying \"Obstacle detected!\"" ),
                                              veh_self.name ) );
            }
        }
        ccb::domains::vehicles::autopilot::stop_autodriving( veh_self );
        return;
    }
    int turn_x = get_turn_from_angle( angle, vehpos, target );
    int accel_y = 0;
    // best to cruise around at a safe velocity or 40mph, whichever is lowest
    // accelerate when it doesn't need to turn.
    // when following player, take distance to player into account.
    // we really want to avoid running the player over.
    // If its a helicopter, we dont need to worry about airborne obstacles so much
    // And fuel efficiency is terrible at low speeds.
    if( follow_protocol ) {
        const int safe_player_follow_speed = 400 *
                                             followed->current_movement_mode()->move_speed_mult();
        if( ( ( turn_x > 0 || turn_x < 0 ) && veh_self.velocity > safe_player_follow_speed ) ||
            rl_dist( vehpos, followed->pos_abs() ) < 7 + ( (
                        veh_self.mount_max.y() * 3 ) + 4 ) ) {
            accel_y = 1;
        }
        if( ( veh_self.velocity < std::min( veh_self.safe_velocity( *here ), safe_player_follow_speed ) && turn_x == 0 &&
              rl_dist( vehpos, followed->pos_abs() ) > 8 + ( (
                          veh_self.mount_max.y() * 3 ) + 4 ) ) ||
            veh_self.velocity < 100 ) {
            accel_y = -1;
        }
    } else {
        if( ( turn_x > 0 || turn_x < 0 ) && veh_self.velocity > 1000 ) {
            accel_y = 1;
        }
        if( ( veh_self.velocity < std::min( veh_self.safe_velocity( *here ), ccb::domains::vehicles::kinematics::is_aircraft( veh_self,  *here ) &&
                                   veh_self.is_flying_in_air() ? 12000 : 32 * 100 ) && turn_x == 0 ) || veh_self.velocity < 500 ) {
            accel_y = -1;
        }
        if( veh_self.is_patrolling && veh_self.velocity > 400 ) {
            accel_y = 1;
        }
    }
    ccb::domains::vehicles::kinematics::selfdrive( veh_self,  *here, turn_x, accel_y );
}

bool ccb::domains::vehicles::autopilot::precollision_check( vehicle &veh_self,  units::angle &angle, map &here, bool follow_protocol )
{
    if( !veh_self.precollision_on ) {
        return false;
    }
    const Character *followed = follow_protocol ? ccb::domains::vehicles::autopilot::get_follow_target( veh_self ) : nullptr;
    // now we got the angle to the target, we can work out when we are heading towards disaster.
    // Check the tileray in the direction we need to head towards.
    std::set<point_abs_ms> points_to_check = ccb::domains::vehicles::autopilot::immediate_path( veh_self,  &here, angle );
    bool stop = false;
    creature_tracker *const creatures = veh_self.world() != nullptr ? veh_self.world()->creatures() : nullptr;
    for( const point_abs_ms &pt_elem : points_to_check ) {
        point_bub_ms elem = here.get_bub( pt_elem );
        if( stop ) {
            break;
        }
        const optional_vpart_position ovp = here.veh_at( { elem, veh_self.sm_pos.z() } );
        if( ccb::domains::maps::impassable_ter_furn( here,  { elem, veh_self.sm_pos.z() } ) || ( ovp &&
                &ovp->vehicle() != (&veh_self) ) ) {
            stop = true;
            break;
        }
        bool its_a_pet = false;
        if( Creature *creature = creatures != nullptr ? creatures->creature_at( {elem, veh_self.sm_pos.z()} ) : nullptr ) {
            if( creature->is_swap_character_priority() ) {
                if( creature == followed || ( creature->is_boarded_in_vehicle() && ovp && &ovp->vehicle() == &veh_self ) ) {
                    continue;
                }
                stop = true;
                break;
            }
            for( const vehicle_part &p : veh_self.parts ) {
                monster *mon = veh_self.get_monster( here,  veh_self.index_of_part( &p ) );
                if( mon && mon->pos_bub().xy() == elem ) {
                    its_a_pet = true;
                    break;
                }
            }
            if( !its_a_pet ) {
                stop = true;
                break;
            }
        }
    }
    return stop;
}

units::angle ccb::domains::vehicles::autopilot::get_angle_from_targ( const vehicle &veh_self,  const tripoint_abs_ms &targ )
{
    tripoint_abs_ms vehpos = veh_self.pos_abs();
    rl_vec2d facevec = ccb::domains::vehicles::kinematics::face_vec( veh_self );
    point_rel_ms rel_pos_target = targ.xy() - vehpos.xy();
    rl_vec2d targetvec = rl_vec2d( rel_pos_target.x(), rel_pos_target.y() );
    // cross product
    double crossy = ( facevec.x * targetvec.y ) - ( targetvec.x * facevec.y );
    // dot product.
    double dotx = ( facevec.x * targetvec.x ) + ( facevec.y * targetvec.y );

    return units::atan2( crossy, dotx );
}

void ccb::domains::vehicles::kinematics::gain_moves( vehicle &veh_self,  map &here )
{
    const safe_reference < vehicle > lifetime = veh_self.get_safe_reference();
    veh_self.fuel_used_last_turn.clear();
    ccb::domains::vehicles::kinematics::check_falling_or_floating( veh_self );
    const bool pl_control = vehicle_operator( veh_self, here ) || veh_self.tags.count( "IN_CONTROL_OVERRIDE" );
    if( veh_self.is_moving() || veh_self.is_falling ) {
        if( !veh_self.loose_parts.empty() ) {
            ccb::domains::vehicles::topology::shed_loose_parts( veh_self );
        }
        veh_self.of_turn = 1 + veh_self.of_turn_carry;
        const int vslowdown = ccb::domains::vehicles::kinematics::slowdown( veh_self,  here, veh_self.velocity );
        if( vslowdown > std::abs( veh_self.velocity ) ) {
            if( veh_self.cruise_velocity && pl_control ) {
                veh_self.velocity = veh_self.velocity > 0 ? 1 : -1;
            } else {
                veh_self.stop( here );
            }
        } else if( veh_self.velocity < 0 ) {
            veh_self.velocity += vslowdown;
        } else {
            veh_self.velocity -= vslowdown;
        }
        veh_self.is_on_ramp = false;
    } else {
        veh_self.of_turn = .001;
    }
    veh_self.of_turn_carry = 0;
    // Cruise control follows the actual seated or remote operator.
    if( ( pl_control || veh_self.is_following || veh_self.is_patrolling ) && veh_self.cruise_velocity != veh_self.velocity ) {
        ccb::domains::vehicles::kinematics::thrust( veh_self,  here, veh_self.cruise_velocity > veh_self.velocity ? 1 : -1 );
    } else if( veh_self.is_rotorcraft( here ) && veh_self.velocity == 0 ) {
        // rotorcraft uses fuel for hover
        // whether it's flying or not is checked inside thrust function
        ccb::domains::vehicles::kinematics::thrust( veh_self,  here, 0 );
    }

    if( !lifetime ) {
        return;
    }

    // Force off-map connected vehicles to load by visiting them every time we gain moves.
    // This is expensive so we allow a slightly stale result
    if( calendar::once_every( veh_self.world(), 5_turns ) ) {
        std::unordered_set < vehicle * > vehs;
        ccb::domains::vehicles::power_grid::get_connected_vehicles( veh_self,  here, vehs );
    }

    if( veh_self.check_environmental_effects ) {
        veh_self.check_environmental_effects = ccb::domains::vehicles::fuel::do_environmental_effects( veh_self,  here );
    }

    // turrets which are enabled will try to reload and then automatically fire
    // Turrets which are disabled but have targets set are a special case
    for( vehicle_part *e : ccb::domains::vehicles::interaction::turrets( veh_self ) ) {
        if( e->enabled || e->target.second != e->target.first ) {
            ccb::domains::vehicles::interaction::automatic_fire_turret( veh_self,  *e );
        }
    }

    if( veh_self.velocity < 0 ) {
        ccb::domains::vehicles::interaction::beeper_sound( veh_self,  here );
    }
}
