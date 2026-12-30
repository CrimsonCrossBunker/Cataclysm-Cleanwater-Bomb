#include "domains/combat/teleport.h"
#include "sim/session/viewport_presentation_port.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/character/character.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/game/do_turn.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/map/clzones.h"
#include "domains/map/map.h"
#include "domains/map/map_lazy_z.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/power_network.h"
#include "domains/systems/messages.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/map/submap.h"
#include "domains/map/tileray.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_sleep.h"
#include "domains/game/viewer.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/map/clzones.h"
#include "domains/game/world_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_topology_ops.h"

static const efftype_id effect_teleglow( "teleglow" );

static const flag_id json_flag_DIMENSIONAL_ANCHOR( "DIMENSIONAL_ANCHOR" );
static const flag_id json_flag_GRAB( "GRAB" );
static const flag_id json_flag_TELEPORT_LOCK( "TELEPORT_LOCK" );

static const itype_id itype_power_cord( "power_cord" );

static const std::string flag_WIRING( "WIRING" );

static bool TestForVehicleTeleportCollision( vehicle &veh, map &here, map *dest,
        const tripoint_abs_ms &dp )
{
    for( const vpart_reference &part : veh.get_all_parts_with_fakes( true ) ) {
        tripoint_rel_ms rel_pos = part.pos_bub( here ) - veh.pos_bub( here );
        if( !dest->inbounds( dp + rel_pos ) ) {
            dest->load( project_to<coords::sm>( dp + rel_pos ), false );
        }

        if( part.info().has_flag( flag_WIRING ) ||
            part.info().base_item == itype_power_cord
          ) {
            continue;
        }
        veh_collision coll = veh.part_collision( *dest, part.part_index(), dp + rel_pos, true, false );
        if( coll.type != veh_coll_nothing ) {
            tripoint_abs_ms point = dp + rel_pos;
            add_msg_debug( debugmode::DF_VEHICLE_MOVE, "Issue teleporting to abs_ms %s, hit %s",
                           point.to_string_writable(), coll.target_name );
            return false;
        }
    }
    return true;
}

static void HandlePassengers( vehicle &veh, map &here, const tripoint_abs_ms &dp, bool &need_update,
                              int &z_change )
{
    // record every passenger and pet inside
    std::vector<rider_data> riders = veh.get_riders();

    // Move passengers and pets
    bool complete = false;
    const ccb::sim::WorldRuntime *const wr = veh.world() != nullptr ? veh.world() : here.world();
    cata_assert( wr != nullptr && wr->creatures() != nullptr );
    creature_tracker &creatures = *wr->creatures();
    // loop until everyone has moved or for each passenger
    for( size_t i = 0; !complete && i < riders.size(); i++ ) {
        complete = true;
        for( rider_data &r : riders ) {
            if( r.moved ) {
                continue;
            }
            const int prt = r.prt;
            Creature *psg = r.psg;
            const tripoint_bub_ms part_pos = veh.bub_part_pos( here, prt );
            if( psg == nullptr ) {
                const Character *const player_character = wr->primary_character();
                if( player_character != nullptr ) {
                    debugmsg( "Empty passenger for part #%d at %d,%d,%d player at %d,%d,%d?",
                              prt, part_pos.x(), part_pos.y(), part_pos.z(),
                              player_character->posx( here ), player_character->posy( here ),
                              player_character->posz() );
                } else {
                    debugmsg( "Empty passenger for part #%d at %d,%d,%d?",
                              prt, part_pos.x(), part_pos.y(), part_pos.z() );
                }
                veh.part( prt ).remove_flag( vp_flag::passenger_flag );
                r.moved = true;
                continue;
            }

            if( psg->pos_bub() != part_pos ) {
                add_msg_debug( debugmode::DF_MAP, "Part/passenger position mismatch: part #%d at %d,%d,%d "
                               "passenger at %d,%d,%d", prt, part_pos.x(), part_pos.y(), part_pos.z(),
                               psg->posx( here ), psg->posy( here ), psg->posz() );
            }
            const vehicle_part &veh_part = veh.part( prt );

            tripoint_rel_ms next_pos; // defaults to 0,0,0
            next_pos = veh_part.precalc[1];

            // Place passenger on the new part location
            tripoint_bub_ms psgp( here.get_bub( dp ) + next_pos );
            // someone is in the way so try again
            if( creatures.creature_at( psgp ) ) {
                complete = false;
                continue;
            }
            const ccb::sim::WorldRuntime *const psg_wr = psg->world() != nullptr ? psg->world() : wr;
            if( psg_wr != nullptr && psg_wr->primary_avatar() != nullptr && psg == &psg_wr->u() ) {
                // If passenger is you, we need to update the map
                need_update = true;
                z_change = psgp.z() - part_pos.z();
            }

            psg->setpos( here, psgp );
            r.moved = true;
        }
    }
}

static void CleanUpAfterVehicleTeleport( vehicle &veh, map &here, const tripoint_abs_ms &dp,
        std::set<int> &smzs, const tripoint_bub_ms &src )
{

    veh.zones_dirty = true; // invalidate zone positions
    if( here.world() != nullptr ) {
        if( here.world()->zones() != nullptr ) {
            here.world()->zones()->mark_vzones_dirty();
        }
        if( here.world()->power_networks() != nullptr ) {
            here.world()->power_networks()->mark_topology_dirty();
        }
    }
    ccb::domains::vehicles::sleep::wake_vehicle( here, veh, true );

    for( int vsmz : smzs ) {
        ccb::domains::maps::on_vehicle_moved( here,  dp.z() + vsmz );
    }

    if( veh.is_towing() ) {
        ccb::sim::messages::push( here.world(),  m_info, _( "A towing cable snaps off of %s." ),
                                  veh.tow_data.get_towed()->disp_name() );
        ccb::domains::vehicles::kinematics::invalidate_towing( *( veh.tow_data.get_towed() ),  here, true );
    }
    ccb::sim::session::invalidate_main_ui();
    ccb::sim::session::redraw_viewport();
    handle_key_blocking_activity();

    here.invalidate_map_cache( src.z() );
}

bool teleport::teleport_creature( Creature &critter, int min_distance, int max_distance, bool safe,
                                  bool add_teleglow )
{
    if( min_distance > max_distance ) {
        debugmsg( "ERROR: Function teleport::teleport called with invalid arguments." );
        return false;
    }
    int tries = 0;
    tripoint_bub_ms origin = critter.pos_bub();
    tripoint_bub_ms new_pos = origin;
    ccb::sim::WorldRuntime *const wr = critter.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    do {
        int rangle = ccb::sim::random::range( here.world(),  0, 360 );
        int rdistance = ccb::sim::random::range( here.world(),  min_distance, max_distance );
        new_pos = { origin.x() + int( rdistance * std::cos( rangle ) ), origin.y() + int( rdistance * std::sin( rangle ) ), new_pos.z() };
        tries++;
    } while( here.impassable( new_pos ) && tries < 20 );
    return teleport_to_point( critter, new_pos, safe, add_teleglow );
}

bool Character::has_dimensional_anchor() const
{
    return worn_with_flag( json_flag_DIMENSIONAL_ANCHOR ) ||
           has_effect_with_flag( json_flag_DIMENSIONAL_ANCHOR );
}

namespace
{

void apply_teleport_collision_damage( Creature &target, map &here )
{
    std::vector<bodypart_id> target_bdpts = target.get_all_body_parts(
            get_body_part_flags::only_main );
    for( const bodypart_id &bp_id : target_bdpts ) {
        const float damage_to_deal =
            static_cast<float>( target.get_part_hp_max( bp_id ) ) / static_cast<float>( ccb::sim::random::range(
                        target.world(),  6, 12 ) );
        target.apply_damage( nullptr, bp_id, damage_to_deal );
    }
    target.check_dead_state( &here );
}

bool resolve_solid_teleport_target( Creature &critter, Character *p, map &here, map *dest,
                                    tripoint_bub_ms &dest_target, bool c_is_u, bool safe,
                                    bool display_message, bool force, bool force_safe )
{
    if( !dest->impassable( dest_target ) ) {
        return true;
    }
    if( force || force_safe ) {
        std::vector<tripoint_bub_ms> nearest_points = closest_points_first( dest_target, 5 );
        nearest_points.erase( nearest_points.begin() );
        for( const tripoint_bub_ms &pt : nearest_points ) {
            if( dest->passable_through( pt ) ) {
                dest_target = pt;
                break;
            }
        }
        return true;
    }
    if( safe ) {
        if( c_is_u && display_message ) {
            ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_bad,
                                      _( "You cannot teleport safely." ) );
        }
        return false;
    }
    critter.apply_damage( nullptr, bodypart_id( "torso" ), 9999 );
    if( c_is_u ) {
        const ccb::sim::WorldRuntime *const wr = critter.world() != nullptr ? critter.world() :
                ( p != nullptr ? p->world() : here.world() );
        if( wr != nullptr && wr->events() != nullptr ) {
            wr->events()->send<event_type::teleports_into_wall>( p->getID(),
                    ccb::domains::maps::obstacle_name( *( dest ), dest_target ) );
        }
        if( display_message ) {
            ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_bad,
                                      _( "You die after teleporting into a solid." ) );
        }
    }
    critter.check_dead_state( &here );
    return true;
}

bool resolve_force_safe_collision( Character *p, map &here, const map *dest,
                                   tripoint_abs_ms &abs_ms, tripoint_bub_ms &target,
                                   bool c_is_u, bool display_message )
{
    const ccb::sim::WorldRuntime *const wr =
        ( p != nullptr && p->world() != nullptr ) ? p->world() : here.world();
    cata_assert( wr != nullptr && wr->creatures() != nullptr );
    if( wr->creatures()->creature_at<Creature>( abs_ms ) == nullptr ) {
        return true;
    }
    std::vector<tripoint_abs_ms> nearest_points = closest_points_first( abs_ms, 5 );
    nearest_points.erase( nearest_points.begin() );
    for( const tripoint_abs_ms &pt : nearest_points ) {
        if( ( !dest->inbounds( here.get_bub( pt ) ) || dest->passable_through( here.get_bub( pt ) ) ) &&
            wr->creatures()->creature_at<Creature>( pt ) == nullptr ) {
            abs_ms = pt;
            target = here.get_bub( pt );
            return true;
        }
    }
    if( c_is_u && display_message ) {
        ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_bad,
                                  _( "You cannot teleport safely." ) );
    } else if( !c_is_u && p != nullptr ) {
        ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_bad,
                                  _( "%s flickers but remains exactly where they are." ), p->get_name() );
    }
    return false;
}

bool resolve_telefrag_collisions( Creature &critter, Character *p, map &here,
                                  const tripoint_abs_ms &abs_ms, const tripoint_bub_ms &target,
                                  bool c_is_u, bool safe, bool display_message, bool force,
                                  bool &collision, int &collision_angle )
{
    int tfrag_attempts = 5;
    ccb::sim::WorldRuntime *const wr = critter.world() != nullptr ? critter.world() :
                                       ( p != nullptr && p->world() != nullptr ? p->world() : here.world() );
    cata_assert( wr != nullptr && wr->creatures() != nullptr );
    while( Creature *const poor_soul = wr->creatures()->creature_at<Creature>( abs_ms ) ) {
        // Fail if we run out of telefrag attempts
        const ccb::sim::WorldRuntime *const vwr = critter.world() != nullptr ? critter.world() : wr;
        if( tfrag_attempts-- < 1 ) {
            if( p && display_message ) {
                p->add_msg_player_or_npc( m_warning, _( "You flicker." ), _( "<npcname> flickers." ) );
            } else if( display_message && vwr->player_view() != nullptr &&
                       vwr->player_view()->sees( here, critter ) ) {
                ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  _( "%1$s flickers." ),
                                          critter.disp_name() );
            }
            return false;
        }
        // If the thing that was going to be teleported into has a dimensional anchor, abort.
        if( poor_soul->has_dimensional_anchor() ) {
            poor_soul->add_msg_if_player( m_warning, _( "You feel disjointed." ) );
            return false;
        }
        if( force ) {
            poor_soul->apply_damage( nullptr, bodypart_id( "torso" ), 9999 );
            poor_soul->check_dead_state( &here );
        } else if( safe ) {
            if( c_is_u && display_message ) {
                ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_bad,
                                          _( "You cannot teleport safely." ) );
            }
            return false;
        } else if( !collision ) {
            if( display_message ) {
                poor_soul->add_msg_if_player( m_bad, _( "You're blasted with strange energy!" ) );
            }
            if( p ) {
                if( display_message ) {
                    p->add_msg_player_or_npc( m_warning,
                                              _( "You collide with %s mid teleport, and you are both knocked away by a violent explosion of energy." ),
                                              _( "<npcname> collides with %s mid teleport, and they are both knocked away by a violent explosion of energy." ),
                                              poor_soul->disp_name() );
                }
            } else {
                const ccb::sim::WorldRuntime *const pwr =
                    poor_soul->world() != nullptr ? poor_soul->world() : wr;
                if( display_message && pwr->player_view() != nullptr &&
                    pwr->player_view()->sees( here, *poor_soul ) ) {
                    ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_warning,
                                              _( "%1$s collides with %2$s mid teleport, and they are both knocked away by a violent explosion of energy!" ),
                                              critter.disp_name(), poor_soul->disp_name() );
                }
                collision = true;
                collision_angle = ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),  0, 360 );
                ccb::domains::game::fling_creature( *wr, poor_soul, units::from_degrees( collision_angle - 180 ),
                                                    40,
                                                    false, true );
                explosion_handler::explosion( &critter, &here, target, 10 );
                for( const effect &grab : poor_soul->get_effects_with_flag( json_flag_GRAB ) ) {
                    poor_soul->remove_effect( grab.get_id() );
                }
                apply_teleport_collision_damage( *poor_soul, here );
            }
        }
    }
    return true;
}

} // namespace

bool teleport::teleport_to_point( Creature &critter, tripoint_bub_ms target, bool safe,
                                  bool add_teleglow, bool display_message, bool force, bool force_safe )
{
    if( critter.pos_bub() == target ) {
        return false;
    }
    Character *const p = critter.as_character();
    ccb::sim::WorldRuntime *const wr = critter.world();
    const bool c_is_u = p != nullptr && wr != nullptr && wr->primary_avatar() != nullptr &&
                        p == &wr->u();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    tripoint_abs_ms abs_ms( here.get_abs( target ) );
    const bool outside_bounds = north_america::elevation_active( wr ) ?
                                !north_america::within_altitude_limits(
                                    north_america::altitude_at( wr, abs_ms ) ) :
                                ( abs_ms.z() > OVERMAP_HEIGHT || abs_ms.z() < -OVERMAP_DEPTH );
    if( outside_bounds ) {
        debugmsg( "%s cannot teleport to point %s: too high or too deep.", critter.get_name(),
                  abs_ms.to_string() );
        return false;
    }
    // The teleportee is dimensionally anchored so nothing happens
    if( !force && !force_safe && p && ( p->worn_with_flag( json_flag_DIMENSIONAL_ANCHOR ) ||
                                        p->has_effect_with_flag( json_flag_DIMENSIONAL_ANCHOR ) ||
                                        p->has_effect_with_flag( json_flag_TELEPORT_LOCK ) ) ) {
        if( display_message ) {
            p->add_msg_if_player( m_warning, _( "You feel a strange, inward force." ) );
        }
        return false;
    }
    if( p && p->body_state().in_vehicle ) {
        ccb::domains::maps::unboard_vehicle( here, p->pos_bub() );
    }
    map tm;
    tm.bind_world( here.world() );
    map *dest = &here;
    tripoint_bub_ms dest_target = target;
    bool map_reloaded_for_avatar = false;
    tripoint_abs_omt original_omt;
    if( !here.inbounds( target ) ) {
        if( c_is_u ) {
            original_omt = project_to<coords::omt>( critter.pos_abs() );
            ccb::domains::game::place_player_overmap( *wr, project_to<coords::omt>( abs_ms ), false );
            map_reloaded_for_avatar = true;
        } else {
            dest = &tm;
            dest->load( project_to<coords::sm>( abs_ms ), false );
            dest->spawn_monsters( true, true );
        }
        dest_target = dest->get_bub( abs_ms );
    }

    const auto restore_map_on_failure = [&]() {
        if( map_reloaded_for_avatar ) {
            ccb::domains::game::place_player_overmap( *wr, original_omt, false );
        }
    };

    ccb::domains::maps::materialize_deferred_at_bub( *dest, dest_target );
    if( !resolve_solid_teleport_target( critter, p, here, dest, dest_target, c_is_u, safe,
                                        display_message, force, force_safe ) ) {
        restore_map_on_failure();
        return false;
    }

    abs_ms = dest->get_abs( dest_target );
    target = here.get_bub( abs_ms );
    bool collision = false;
    int collision_angle = 0;

    const bool creatures_ok = force_safe ?
                              resolve_force_safe_collision( p, here, dest, abs_ms, target, c_is_u, display_message ) :
                              resolve_telefrag_collisions( critter, p, here, abs_ms, target, c_is_u, safe,
                                      display_message, force, collision, collision_angle );
    if( !creatures_ok ) {
        restore_map_on_failure();
        return false;
    }

    critter.move_to( abs_ms );
    if( collision ) {
        ccb::domains::game::fling_creature( *wr, &critter, units::from_degrees( collision_angle - 180 ), 40,
                                            false, true );
        apply_teleport_collision_damage( critter, here );
    }
    if( p && add_teleglow ) {
        p->add_effect( effect_teleglow, 30_minutes );
    }
    if( c_is_u ) {
        ccb::domains::game::place_player( *wr, p->pos_bub() );
        ccb::domains::game::update_map( *wr, *p );
    }
    for( const effect &grab : critter.get_effects_with_flag( json_flag_GRAB ) ) {
        critter.remove_effect( grab.get_id() );
    }

    return true;
}

bool teleport::teleport_vehicle( vehicle &veh, const tripoint_abs_ms &dp, bool force )
{
    ccb::sim::WorldRuntime *const wr = veh.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr &&
                 wr->primary_character() != nullptr );
    map &here = wr->current_map();
    map *dest = &here;
    bool need_update = false;
    int z_change = 0;
    tileray facing;
    facing.init( veh.turn_dir );

    ccb::domains::vehicles::topology::precalc_mounts( veh,  1,
            veh.skidding ? veh.turn_dir : facing.dir(), veh.pivot_anchor[0] );

    Character &player_character = wr->player();
    tripoint_bub_ms src = veh.pos_bub( here );
    auto pos_abs_offset = dp - veh.pos_abs();

    map tm;
    tm.bind_world( here.world() );
    point_sm_ms src_offset;
    point_sm_ms dst_offset;
    submap *src_submap = here.get_submap_at( src, src_offset );
    submap *dst_submap;
    if( !dest->inbounds( dp ) ) {
        dest = &tm;
        dest->load( project_to<coords::sm>( dp ), false );
    }
    dst_submap = dest->get_submap_at( dest->get_bub( dp ), dst_offset );
    if( dst_submap == nullptr ) {
        debugmsg( "Tried to displace vehicle at (%d,%d) but the dest submap is not loaded", dst_offset.x(),
                  dst_offset.y() );
        return false;
    }
    if( src_submap == nullptr ) {
        debugmsg( "Tried to displace vehicle at (%d,%d) but the src submap is not loaded", src_offset.x(),
                  src_offset.y() );
        return false;
    }
    std::set<int> smzs;
    bool found = false;
    for( submap *&smap : here.grid_view().raw_grid() ) {
        for( size_t i = 0; i < smap->vehicles.size(); i++ ) {
            if( smap->vehicles[i].get() == &veh ) {
                src_submap = smap;
                found = true;
                break;
            }
        }
        if( found ) {
            break;
        }
    }
    // Once forced teleportation is specified, collision test is skipped.
    if( !force && !TestForVehicleTeleportCollision( veh, here, dest, dp ) ) {
        return false;
    }
    ccb::domains::maps::memory_clear_vehicle_points( here,  veh );

    // Need old coordinates to check for remote control
    const bool remote = veh.remote_controlled( player_character );

    HandlePassengers( veh, here, dp, need_update, z_change );

    const std::set<int> &parts_to_move = {};
    smzs = ccb::domains::vehicles::topology::advance_precalc_mounts( veh,  dst_offset, &here, src,
            tripoint_rel_ms( 0, 0, 0 ), 0,
            true, parts_to_move );
    ccb::domains::vehicles::topology::update_active_fakes( veh );

    if( src_submap != dst_submap ) {
        dst_submap->ensure_nonuniform();
        veh.set_submap_moved( &here, project_to<coords::sm>( here.get_bub( dp ) ) );
        auto src_submap_veh_it =
            std::find_if( src_submap->vehicles.begin(), src_submap->vehicles.end(),
        [&veh]( std::unique_ptr<vehicle> const & v ) {
            return v.get() == &veh;
        } );
        dst_submap->vehicles.push_back( std::move( *src_submap_veh_it ) );
        src_submap->vehicles.erase( src_submap_veh_it );
        ccb::domains::maps::invalidate_max_populated_zlev( here,  dp.z() );
    }
    if( need_update ) {
        ccb::domains::game::update_map( *wr, player_character );
        // update_map invalidates bubble coordinates if it shifts the map.
        // We don't need to refetch dp because the z coordinate isn't affected by a shift.
        src = veh.pos_bub( here );
    }
    ccb::domains::maps::add_vehicle_to_cache( *( dest ),  &veh );

    if( z_change || src.z() != dp.z() ) {
        if( z_change ) {
            ccb::domains::game::vertical_move( *wr, player_character, z_change, true );
            // vertical moves can flush the caches, so make sure we're still in the cache
            ccb::domains::maps::add_vehicle_to_cache( *( dest ),  &veh );
        }
        ccb::domains::maps::update_vehicle_list( *( dest ),  dst_submap, dp.z() );
        ccb::domains::vehicles::kinematics::check_is_heli_landed( veh,  *dest );
    }

    if( remote ) {
        // Has to be after update_map or coordinates won't be valid
        ccb::domains::game::setremoteveh( *wr, &veh );
    }
    // Cables on vehicle need to translate to new postion to keep connection working
    ccb::domains::vehicles::topology::translate_cables( veh,  pos_abs_offset );
    CleanUpAfterVehicleTeleport( veh, here, dp, smzs, src );
    return true;
}

bool teleport::teleport_zone( zone_data &zone, const tripoint_abs_ms &dp, zone_manager &zm )
{
    auto new_end_point = dp + ( zone.get_end_point() - zone.get_start_point() );
    zone.set_position( zm, std::make_pair( dp, new_end_point ) );
    return true;
}
