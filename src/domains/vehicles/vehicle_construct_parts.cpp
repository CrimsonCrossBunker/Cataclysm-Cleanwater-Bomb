#include "vehicle_control.h"
#include "character_action_guard.h"
#include "cata_scope_helpers.h"
#include "mp_client_conn.h"
#include "vpart_position.h"
#include "vpart_range.h"

#include <active_item_cache.h>
#include <calendar.h>
#include <character_id.h>
#include <effect.h>
#include <global_vars.h>
#include <item_location.h>
#include <item_stack.h>
#include <line.h>
#include <magic_enchantment.h>
#include <point.h>
#include <safe_reference.h>
#include <talker.h>
#include <tileray.h>
#include <type_id.h>
#include <units.h>
#include <vehicle_uid.h>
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

#include "avatar.h"
#include "bionics.h"
#include "bodypart.h"
#include "cached_options.h"
#include "cata_assert.h"
#include "cata_bitset.h"
#include "cata_utility.h"
#include "clzones.h"
#include "colony.h"
#include "coordinates.h"
#include "craft_reservation.h"
#include "creature.h"
#include "creature_tracker.h"
#include "damage.h"
#include "debug.h"
#include "effect_source.h"
#include "enum_traits.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "explosion.h"
#include "faction.h"
#include "field_type.h"
#include "flag.h"
#include "flexbuffer_json.h"
#include "game_constants.h"
#include "hsv_color.h"
#include "item_components.h"
#include "item_group.h"
#include "item_uid.h"
#include "itype.h"
#include "json.h"
#include "json_loader.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "mapbuffer.h"
#include "mapdata.h"
#include "material.h"
#include "math_defines.h"
#include "math_parser_diag_value.h"
#include "messages.h"
#include "mod_manager.h"
#include "monster.h"
#include "move_mode.h"
#include "options.h"
#include "output.h"
#include "overmap_ui.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "player_activity.h"
#include "pocket_type.h"
#include "proficiency.h"
#include "recipe.h"
#include "ret_val.h"
#include "rng.h"
#include "sounds.h"
#include "string_formatter.h"
#include "submap.h"
#include "talker_vehicle.h"
#include "translation.h"
#include "translations.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "veh_type.h"
#include "vehicle_palette.h"
#include "vehicle_part_location.h"
#include "vehicle_selector.h"
#include "weather.h"
#include "weather_gen.h"
#include "weather_type.h"


#include "domains/vehicles/vehicle_internal.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"

using namespace ccb::internal::vehicle_split;

static const activity_id ACT_VEHICLE( "ACT_VEHICLE" );
static const itype_id itype_generic_folded_vehicle( "generic_folded_vehicle" );

void DefaultRemovePartHandler::removed( map *here, vehicle &veh, const int part )
{
    avatar &player_character = get_avatar();
    const vehicle_part &vp = veh.part( part );
    const tripoint_bub_ms part_pos = veh.bub_part_pos( *here, vp );

    // If the player is currently working on the removed part, stop them as it's futile now.
    const player_activity &act = player_character.mind().activity;
    if( act.id() == ACT_VEHICLE && act.moves_left > 0 && act.values.size() > 6 ) {
        if( veh_pointer_or_null( here->veh_at( tripoint_bub_ms( act.values[0], act.values[1],
                player_character.posz() ) ) ) == &veh ) {
            if( act.values[6] >= part ) {
                player_character.cancel_activity();
                add_msg( m_info, _( "The vehicle part you were working on has gone!" ) );
            }
        }
    }
    // TODO: maybe do this for all the nearby NPCs as well?
    if( player_character.get_grab_type() == object_type::VEHICLE &&
        player_character.pos_bub() + player_character.body_state().grab_point == part_pos ) {
        if( veh.parts_at_relative( vp.mount_pos3(), false ).empty() ) {
            add_msg( m_info, _( "The vehicle part you were holding has been destroyed!" ) );
            player_character.grab( object_type::NONE );
        }
    }

    here->dirty_vehicle_list.insert( &veh );
    ccb::domains::maps::clear_vehicle_point_from_cache( *(here),  &veh, part_pos );
    if( vp.has_fake && vp.fake_part_at >= 0 && vp.fake_part_at < veh.part_count() ) {
        const tripoint_bub_ms fake_pos = veh.bub_part_pos( *here, vp.fake_part_at );
        ccb::domains::maps::clear_vehicle_point_from_cache( *(here),  &veh, fake_pos );
        if( here->inbounds( fake_pos ) ) {
            ccb::domains::maps::memory_cache_dec_set_dirty( *(here),  fake_pos, true );
        }
        player_character.memorize_clear_decoration(
            here->get_abs( fake_pos ), "vp_" + vp.info().id.str() );
    }
    ccb::domains::maps::add_vehicle_to_cache( *(here),  &veh );
    ccb::domains::maps::memory_cache_dec_set_dirty( *(here),  part_pos, true );
    player_character.memorize_clear_decoration(
        here->get_abs( part_pos ), "vp_" + vp.info().id.str() );
}

int vehicle::install_part( map &here, const tripoint_rel_ms &dp, const vpart_id &type )
{
    return install_part( here, dp, type, item( type.obj().base_item ) );
}

int vehicle::install_part( map &here, const tripoint_rel_ms &dp, const vpart_id &type, item &&base )
{
    return install_part( here, dp, vehicle_part( type, std::move( base ) ) );
}

int vehicle::install_part( map &here, const tripoint_rel_ms &dp, const vpart_id &type, item &&base,
                           std::vector<item> &installed_with )
{
    return install_part( here,  dp, vehicle_part( type, std::move( base ), installed_with ) );
}

int vehicle::install_part( map &here, const tripoint_rel_ms &dp, vehicle_part &&vp )
{
    const vpart_info &vpi = vp.info();
    const ret_val<void> valid_mount = can_mount( dp, vpi );
    if( !valid_mount.success() ) {
        debugmsg( "installing %s would make invalid vehicle: %s", vpi.id.str(), valid_mount.str() );
        return -1;
    }
    // Should be checked before installing the part
    bool enable = false;
    if( vp.is_engine() ) {
        enable = true;
        // if smart controller is enabled there is charge in battery, no need to test it
        if( has_enabled_smart_controller && !engine_on && vpi.fuel_type == fuel_type_battery &&
            !has_available_electric_engine() ) {
            engine_on = true;
            sfx::do_vehicle_engine_sfx();
        }
    } else {
        // TODO: read toggle groups from JSON
        static const std::vector<std::string> enable_like = {{
                "CONE_LIGHT",
                "CIRCLE_LIGHT",
                "AISLE_LIGHT",
                "AUTOPILOT",
                "DOME_LIGHT",
                "ATOMIC_LIGHT",
                "STEREO",
                "CHIMES",
                "FRIDGE",
                "FREEZER",
                "RECHARGE",
                "PLOW",
                "REAPER",
                "PLANTER",
                "SCOOP",
                "SPACE_HEATER",
                "COOLER",
                "WATER_PURIFIER",
                "ROCKWHEEL",
                "ROADHEAD"
            }
        };

        for( const std::string &flag : enable_like ) {
            if( vpi.has_flag( flag ) ) {
                enable = has_part( flag, true );
                break;
            }
        }
    }
    const int projected_z = ( mount_to_tripoint_abs( dp ) - pos_abs() ).z();
    // refresh will add them back if needed
    remove_fake_parts( here, true );
    vehicle_part &vp_installed = parts.emplace_back( std::move( vp ) );
    vp_installed.enabled = enable;
    vp_installed.mount = dp.xy();
    vp_installed.mount_level = dp.z();
    vp_installed.precalc[0].z() = projected_z;
    vp_installed.precalc[1].z() = projected_z;
    const int vp_installed_index = parts.size() - 1;
    refresh( );
    coeff_air_changed = true;
    recalculate_enchantment_cache();
    return vp_installed_index;
}

/**
 * Mark a part as removed from the vehicle.
 * @return bool true if the vehicle's 0,0 point shifted.
 */
bool vehicle::remove_part( vehicle_part &vp )
{
    DefaultRemovePartHandler handler;
    return remove_part( vp, handler );
}

bool vehicle::remove_part( vehicle_part &vp, RemovePartHandler &handler )
{
    // NOTE: Don't access g or g->m or anything from it directly here.
    // Forward all access to the handler.
    // There are currently two implementations of it:
    // - one for normal game play (vehicle is on the main map g->m),
    // - one for mapgen (vehicle is on a temporary map used only during mapgen).
    const vpart_info &vpi = vp.info();
    if( vp.removed ) {
        /* This happens only when we had to remove part, because it was depending on
         * other part (using recursive remove_part() call) - currently curtain
         * depending on presence of window and seatbelt depending on presence of seat.
         */
        return false;
    }

    const tripoint_bub_ms part_loc = bub_part_pos( handler.get_map_ref(), vp );

    if( !handler.get_map_ref().inbounds( part_loc ) ) {
        debugmsg( "vehicle::remove_part part '%s' at mount %s bub pos %s is out of map "
                  "bounds on vehicle '%s'(%s), vehicle::pos is %s, vehicle::sm_pos is %s",
                  vpi.id.str(), vp.mount.to_string(), part_loc.to_string(),
                  name, type.str(), pos.to_string(), sm_pos.to_string() );
    }

    // Unboard any entities standing on removed boardable parts
    if( vpi.has_flag( "BOARDABLE" ) && vp.has_flag( vp_flag::passenger_flag ) ) {
        handler.unboard( &handler.get_map_ref(), part_loc );
    }

    // unrack any vehicles that were connected to the part
    if( vpi.has_flag( "BIKE_RACK_VEH" ) && vp.has_flag( vp_flag::carrying_flag ) ) {
        for( const unrackable_vehicle &unrackable : find_vehicles_to_unrack( index_of_part( &vp ),
                /*only_healthy=*/false ) ) {

            if( !remove_carried_vehicle( handler.get_map_ref(), unrackable.parts, unrackable.racks ) ) {
                debugmsg( "%s broke, but could not un-rack %s from %s.", vpi.id.str(),
                          unrackable.name, name );
            }
        }
    }

    for( const item &it : vp.tools ) {
        handler.add_item_or_charges( &handler.get_map_ref(), part_loc, it, false );
    }

    // If `p` has flag `parent_flag`, remove child with flag `child_flag`
    // Returns true if removal occurs
    const auto remove_dependent_part = [&](
    const std::string & parent_flag, const std::string & child_flag ) {
        const int dep = part_with_feature( vp.mount_pos3(), child_flag, false );
        if( magic || ( dep < 0 ) || !vpi.has_flag( parent_flag ) ) {
            return false;
        }
        vehicle_part &vp_dep = parts[dep];
        handler.add_item_or_charges( &handler.get_map_ref(), part_loc, part_to_item( handler.get_map_ref(),
                vp_dep ), false );
        remove_part( vp_dep, handler );
        return true;
    };

    // if a windshield is removed (usually destroyed) also remove curtains
    // attached to it.
    if( remove_dependent_part( "WINDOW", "CURTAIN" ) || vpi.has_flag( VPFLAG_OPAQUE ) ) {
        handler.set_transparency_cache_dirty( part_loc.z() );
    }

    if( vpi.has_flag( VPFLAG_ROOF ) || vpi.has_flag( VPFLAG_OPAQUE ) ) {
        handler.set_floor_cache_dirty( part_loc.z() + 1 );
    }

    if( vpi.has_flag( VPFLAG_BOARDABLE ) ) {
        handler.set_floor_cache_dirty( part_loc.z() );
    }
    handler.get_map_ref().set_pathfinding_cache_dirty( part_loc );

    remove_dependent_part( "SEAT", "SEATBELT" );
    remove_dependent_part( "BATTERY_MOUNT", "NEEDS_BATTERY_MOUNT" );
    remove_dependent_part( "HANDHELD_BATTERY_MOUNT", "NEEDS_HANDHELD_BATTERY_MOUNT" );

    // Release any animal held by the part
    if( vp.has_flag( vp_flag::animal_flag ) ) {
        item base = vp.get_base();
        handler.spawn_animal_from_part( base, &handler.get_map_ref(), part_loc );
        vp.set_base( std::move( base ) );
        vp.remove_flag( vp_flag::animal_flag );
    }

    // Update current engine configuration if needed
    if( vpi.has_flag( VPFLAG_ENGINE ) && engines.size() > 1 ) {
        bool any_engine_on = false;

        for( const int e : engines ) {
            const vehicle_part &vp_engine = parts[e];
            if( &vp != &vp_engine && vp_engine.enabled ) {
                any_engine_on = true;
                break;
            }
        }

        if( !any_engine_on ) {
            engine_on = false;
            for( const int e : engines ) {
                vehicle_part &vp_engine = parts[e];
                vp_engine.enabled = true;
            }
        }
    }

    //Remove loot zone if Cargo was removed.
    const auto lz_iter = loot_zones.find( vp.mount_pos3() );
    const bool no_zone = lz_iter != loot_zones.end();

    if( no_zone && vpi.has_flag( VPFLAG_CARGO ) ) {
        // Using the key here (instead of the iterator) will remove all zones on
        // this mount points regardless of how many there are
        loot_zones.erase( vp.mount_pos3() );
        zones_dirty = true;
    }
    vp.removed = true;
    if( vp.has_fake && vp.fake_part_at < static_cast<int>( parts.size() ) ) {
        parts[vp.fake_part_at].removed = true;
    }

    const int vp_idx = index_of_part( &vp, /* include_removed = */ true );
    handler.removed( &handler.get_map_ref(), *this, vp_idx );

    const tripoint_rel_ms vp_mount = vp.mount_pos3();
    const auto iter = labels.find( label( vp_mount ) );
    if( iter != labels.end() && parts_at_relative( vp_mount, false ).empty() ) {
        labels.erase( iter );
    }

    for( item &i : get_items( vp ) ) {
        // Note: this can spawn items on the other side of the wall!
        // TODO: fix this ^^
        if( !magic ) {
            tripoint_bub_ms dest( part_loc + point( rng( -3, 3 ), rng( -3, 3 ) ) );
            // This new point might be out of the map bounds.  It's not
            // reasonable to try to spawn it outside the currently valid map,
            // so we pass true here to cause such points to be clamped to the
            // valid bounds without printing an error (as would normally
            // occur).
            handler.add_item_or_charges( &handler.get_map_ref(), dest, i, true );
        }
    }
    refresh( false );
    coeff_air_changed = true;
    return shift_if_needed( handler.get_map_ref() );
}

bool vehicle::do_remove_part_actual( map *here )
{
    bool changed = false;
    for( std::vector<vehicle_part>::iterator it = parts.end(); it != parts.begin(); /*noop*/ ) {
        --it;
        vehicle_part &vp = *it;
        if( vp.removed || vp.is_fake ) {
            // We are first stripping out removed parts and marking
            // their corresponding real parts as "not fake" so they are regenerated,
            // and then removing any parts that have been marked as removed.
            // This is assured by iterating from the end to the beginning as
            // fake parts are always at the end of the parts vector.
            if( vp.is_fake ) {
                parts[vp.fake_part_to].has_fake = false;
            } else {
                get_items( vp ).clear();
            }
            if( vp.is_real_or_active_fake() ) {
                const tripoint_bub_ms pt = bub_part_pos( *here, vp );
                ccb::domains::maps::clear_vehicle_point_from_cache( *(here),  this, pt );
            }
            it = parts.erase( it );
            changed = true;
        }
    }
    return changed;
}

void vehicle::part_removal_cleanup( map &here )
{
    remove_fake_parts( here, false );
    const bool changed =  do_remove_part_actual( &here );
    if( changed || parts.empty() ) {
        refresh( );
        if( parts.empty() ) {
            here.destroy_vehicle( this );
            return;
        } else {
            ccb::domains::maps::add_vehicle_to_cache( here,  this );
        }
    }
    shift_if_needed( here );
    // If we've split away all of a power grid's parts, rename it from "power grid" to its part name.
    if( is_powergrid() && name == power_grid_name.translated() && part_count() == 1 ) {
        name = parts[0].info().name();
    }
    refresh( false ); // Rebuild cached indices
    coeff_air_dirty = coeff_air_changed;
    coeff_air_changed = false;
}

void vehicle::remove_fake_parts( map &here, const bool cleanup )
{
    if( fake_parts.empty() ) {
        edges.clear();
        return;
    }
    for( const int fake_index : fake_parts ) {
        if( fake_index >= part_count() ) {
            debugmsg( "tried to remove fake part at %d but only %zu parts!", fake_index,
                      parts.size() );
            continue;
        }
        vehicle_part &part_fake = parts.at( fake_index );
        int real_index = part_fake.fake_part_to;
        if( real_index >= part_count() ) {
            debugmsg( "tried to remove fake part at %d with real at %d but only %zu parts!",
                      fake_index, real_index, parts.size() );
        } else {
            vehicle_part &part_real = parts.at( real_index );
            part_real.has_fake = false;
            part_real.fake_part_at = -1;
        }
        part_fake.removed = true;
    }
    edges.clear();
    fake_parts.clear();
    if( cleanup ) {
        do_remove_part_actual( &here );
    }
}

bool vehicle::is_foldable() const
{
    if( is_appliance() ) {
        return false;
    }
    for( const vehicle_part &vp : real_parts() ) {
        if( vp.get_base().has_var( "tied_down_furniture" ) ) {
            return false;
        }
        if( !vp.info().folded_volume ) {
            return false;
        }
    }
    return true;
}

time_duration vehicle::folding_time() const
{
    const vehicle_part_range vpr = get_all_parts();
    return std::accumulate( vpr.begin(), vpr.end(), time_duration(),
    []( time_duration acc, const vpart_reference & part ) {
        return acc + ( part.part().removed ? time_duration() :
                       part.info().get_folding_time() );
    } );
}

time_duration vehicle::unfolding_time() const
{
    const vehicle_part_range vpr = get_all_parts();
    return std::accumulate( vpr.begin(), vpr.end(), time_duration(),
    []( time_duration acc, const vpart_reference & part ) {
        return acc + ( part.part().removed ? time_duration() :
                       part.info().get_unfolding_time() );
    } );
}

item vehicle::get_folded_item( map &here ) const
{
    item folded( itype_generic_folded_vehicle, calendar::turn );
    const std::vector < std::reference_wrapper < const vehicle_part>> &parts = real_parts();
    try {
        std::ostringstream veh_data;
        JsonOut json( veh_data );
        json.write( parts );
        folded.set_var( "folded_parts", veh_data.str() );
    } catch( const JsonError &e ) {
        debugmsg( "Error storing vehicle: %s", e.c_str() );
        return folded;
    }

    units::volume folded_volume = 0_ml;
    int sum_of_damage = 0;
    int num_of_parts = 0;
    for( const vehicle_part &vp : real_parts() ) {
        folded_volume += vp.info().folded_volume.value_or( 0_ml );
        sum_of_damage += vp.damage();
        num_of_parts++;
    }

    if( num_of_parts == 0 ) {
        debugmsg( "Error storing vehicle: 0 real parts" );
        return folded;
    }

    // snapshot average damage of parts into both item's hp and item variable
    const int avg_part_damage = static_cast < int >( sum_of_damage / num_of_parts );

    folded.set_var( "tracking", tracking_on ? 1 : 0 );
    folded.set_var( "weight", static_cast < double >( to_milligram( total_mass( here ) ) ) );
    folded.set_var( "volume", folded_volume / 250_ml );
    folded.set_var( "name", string_format( _( "folded %s" ), name ) );
    folded.set_var( "vehicle_name", name );
    folded.set_var( "unfolding_time", to_moves < int > ( unfolding_time() ) );
    folded.set_var( "avg_part_damage", avg_part_damage );
    folded.set_damage( avg_part_damage );
    std::string desc = string_format( _( "A folded %s." ), name )
                       .append( "\n\n" )
                       .append( string_format( _( "It will take %s to unfold." ), to_string( unfolding_time() ) ) );
    folded.set_var( "description", desc );

    return folded;
}

bool vehicle::restore_folded_parts( const item &it, bool apply_damage )
{
    const JsonValue jv_parts = json_loader::from_string( it.get_var( "folded_parts" ) );
    deserialize_parts( static_cast < JsonArray >( jv_parts ) );

    // item should have snapshot of average part damage in item var. take difference of current
    // item's damage and snapshotted damage, then randomly apply to parts in chunks to roughly match.
    constexpr int chunk_damage = 400;
    const int avg_part_damage = static_cast < int >( it.get_var( "avg_part_damage", 0.0 ) );
    const int damage_diff = it.damage() - avg_part_damage;
    int damage_to_apply = damage_diff * parts.size();
    if( apply_damage && damage_to_apply > 0 ) {
        add_msg_debug( debugmode::DF_VEHICLE,
                       "unfolding vehicle item with %d damage, damage before folding was %d, "
                       "applying %d damage * %d parts = %d total damage to random parts",
                       it.damage(), avg_part_damage, damage_diff, parts.size(), damage_to_apply );
        std::vector < int > part_sequence;
        int no_damage_applied = 0; // safety from infinite loop (e.g. all parts with flag_UNBREAKABLE)
        while( damage_to_apply > 0 && ( ++no_damage_applied < 100 ) ) {
            if( part_sequence.empty() ) {
                part_sequence = rng_sequence( 16, 0, parts.size() - 1, damage_to_apply );
            }
            const int part_idx = part_sequence.back();
            part_sequence.pop_back();
            if( part_idx >= part_count() ) {
                continue;
            }
            vehicle_part &pt = parts[part_idx];
            if( pt.removed || pt.is_fake ) {
                continue;
            }
            const int start_damage = pt.base.damage();
            ccb::domains::items::mod_damage( pt.base,  std::min( chunk_damage, damage_to_apply ) );
            const int applied_damage = pt.base.damage() - start_damage;
            if( applied_damage > 0 ) {
                no_damage_applied = 0;
                damage_to_apply -= applied_damage;
                add_msg_debug( debugmode::DF_VEHICLE, "unfolding applied %d damage to %s %d left to apply",
                               applied_damage, pt.name(), damage_to_apply );
            }
        }
    }

    refresh( );
    face.init( 0_degrees );
    turn_dir = 0_degrees;
    turn( 0_degrees );
    precalc_mounts( 0, pivot_rotation[0], pivot_anchor[0] );
    precalc_mounts( 1, pivot_rotation[1], pivot_anchor[1] );
    last_update = calendar::turn;
    return true;
}

item vehicle::part_to_item( map &here, const vehicle_part &vp ) const
{
    item tmp = vp.base;
    tmp.unset_flag( flag_VEHICLE );

    // Cables get special handling: their target coordinates need to remain
    // stored, and if a cable actually drops, it should be half-connected.
    // Tow cables are handled inside of invalidate_towing instead.
    if( tmp.has_flag( flag_CABLE_SPOOL ) && !tmp.has_flag( flag_TOW_CABLE ) ) {
        ccb::domains::items::reset_link( tmp,  false );
        const std::optional < vpart_reference > remote = get_remote_part( here, vp );
        if( remote &&
            ccb::domains::items::link_to( tmp,  remote->vehicle(), remote->mount_pos3(), link_state::automatic ).success() ) {
            ccb::domains::items::link( tmp ).t_abs_pos = vp.target.second;
        } else {
            // The linked vehicle can't be found, so this part shouldn't exist.
            tmp.set_flag( flag_NO_DROP );
        }
    }

    // quantize damage and degradation to the middle of each damage_level so that items will stack nicely
    tmp.set_damage( ( tmp.damage_level() - 0.5 ) * itype::damage_scale );
    if( get_option < bool > ( "VEHICLE_DEGRADATION_WHEN_DAMAGE" ) ) {
        tmp.set_degradation( ( static_cast < double >( tmp.degradation() ) / itype::damage_scale - 0.5 ) *
                             itype::damage_scale );
    }
    return tmp;
}

item vehicle::removed_part( map &here, const vehicle_part &vp ) const
{
    item ret = part_to_item( here, vp );
    if( vp.info().removed_item ) {
        ret.convert( *vp.info().removed_item );
    }
    return ret;
}

void MapgenRemovePartHandler::add_item_or_charges(
    map *here, const tripoint_bub_ms &loc, item it, bool permit_oob )
{
    if( !here->inbounds( loc ) ) {
        if( !permit_oob ) {
            debugmsg( "Tried to put item %s on invalid tile %s during mapgen!",
                      it.tname(), loc.to_string() );
        }
        tripoint_bub_ms copy = loc;
        ccb::domains::maps::clip_to_bounds( *(here),  copy );
        cata_assert( here->inbounds( copy ) ); // prevent infinite recursion
        add_item_or_charges( here, copy, std::move( it ), false );
        return;
    }
    here->add_item_or_charges( loc, std::move( it ) );
}
