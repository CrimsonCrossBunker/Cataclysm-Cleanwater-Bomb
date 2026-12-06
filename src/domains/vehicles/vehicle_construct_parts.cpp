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
#include "domains/character/player_session_state.h"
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
#include "sim/world/world_runtime.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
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
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_types.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"

using namespace ccb::internal::vehicle_split;

static const activity_id ACT_VEHICLE( "ACT_VEHICLE" );
static const itype_id itype_generic_folded_vehicle( "generic_folded_vehicle" );

DefaultRemovePartHandler::DefaultRemovePartHandler( map &here )
    : world_( here.world() ), here_( &here )
{
}

void DefaultRemovePartHandler::unboard( map *here, const tripoint_bub_ms &loc )
{
    ccb::domains::maps::unboard_vehicle( *here, loc );
}

void DefaultRemovePartHandler::add_item_or_charges( map *here, const tripoint_bub_ms &loc,
        item it, bool /*permit_oob*/ )
{
    here->add_item_or_charges( loc, std::move( it ) );
}

void DefaultRemovePartHandler::set_transparency_cache_dirty( const int z )
{
    map &here = get_map_ref();
    here.set_transparency_cache_dirty( z );
    here.set_seen_cache_dirty( tripoint_bub_ms::zero );
}

void DefaultRemovePartHandler::set_floor_cache_dirty( const int z )
{
    get_map_ref().set_floor_cache_dirty( z );
}

void DefaultRemovePartHandler::spawn_animal_from_part( item &base, map *here,
        const tripoint_bub_ms &loc )
{
    ccb::sim::WorldRuntime *const wr = ( here != nullptr && here->world() != nullptr ) ?
                                       here->world() : world_;
    ccb::domains::items::release_monster( base, loc, 1, wr );
}

map &DefaultRemovePartHandler::get_map_ref()
{
    if( here_ != nullptr ) {
        return *here_;
    }
    if( world_ != nullptr && world_->active_map_context() != nullptr ) {
        return world_->current_map();
    }
    cata_fatal(
        "DefaultRemovePartHandler::get_map_ref() called without map or active WorldRuntime" );
}

void MapgenRemovePartHandler::unboard( map * /*here*/, const tripoint_bub_ms &/*loc*/ )
{
    debugmsg( "Tried to unboard during mapgen!" );
    // Ignored. Will almost certainly not be called anyway, because
    // there are no creatures that could have been mounted during mapgen.
}

void MapgenRemovePartHandler::set_transparency_cache_dirty( const int /*z*/ )
{
    // Ignored for now. We don't initialize the transparency cache in mapgen anyway.
}

void MapgenRemovePartHandler::set_floor_cache_dirty( const int /*z*/ )
{
    // Ignored for now. We don't initialize the floor cache in mapgen anyway.
}

void MapgenRemovePartHandler::removed( map *here, vehicle &veh, const int /*part*/ )
{
    // TODO: check if this is necessary, it probably isn't during mapgen
    here->dirty_vehicle_list.insert( &veh );
}

void MapgenRemovePartHandler::spawn_animal_from_part( item &/*base*/, map * /*here*/,
        const tripoint_bub_ms &/*loc*/ )
{
    debugmsg( "Tried to spawn animal from vehicle part during mapgen!" );
    // Ignored. The base item will not be changed and will spawn as is:
    // still containing the animal.
    // This should not happend during mapgen anyway.
    // TODO: *if* this actually happens: create a spawn point for the animal instead.
}

map &MapgenRemovePartHandler::get_map_ref()
{
    return m;
}

void DefaultRemovePartHandler::removed( map *here, vehicle &veh, const int part )
{
    const ccb::sim::WorldRuntime *const wr = veh.world() != nullptr ? veh.world() :
            ( here != nullptr && here->world() != nullptr ? here->world() : world_ );
    Character *const player_character = wr != nullptr ? wr->primary_avatar() : nullptr;
    const vehicle_part &vp = veh.part( part );
    const tripoint_bub_ms part_pos = veh.bub_part_pos( *here, vp );

    if( player_character != nullptr ) {
        // If the player is currently working on the removed part, stop them as it's futile now.
        const player_activity &act = player_character->mind().activity;
        if( act.id() == ACT_VEHICLE && act.moves_left > 0 && act.values.size() > 6 ) {
            if( veh_pointer_or_null( here->veh_at( tripoint_bub_ms( act.values[0], act.values[1],
                    player_character->posz() ) ) ) == &veh ) {
                if( act.values[6] >= part ) {
                    player_character->cancel_activity();
                    ccb::sim::messages::push( player_character->world(),  m_info,
                                              _( "The vehicle part you were working on has gone!" ) );
                }
            }
        }
        // TODO: maybe do this for all the nearby NPCs as well?
        if( player_character->get_grab_type() == object_type::VEHICLE &&
            player_character->pos_bub() + player_character->body_state().grab_point == part_pos ) {
            if( veh.parts_at_relative( vp.mount_pos3(), false ).empty() ) {
                ccb::sim::messages::push( player_character->world(),  m_info,
                                          _( "The vehicle part you were holding has been destroyed!" ) );
                player_character->grab( object_type::NONE );
            }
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
        if( player_character != nullptr ) {
            ccb::domains::character::memorize_clear_decoration(
                *player_character, here->get_abs( fake_pos ), "vp_" + vp.info().id.str() );
        }
    }
    ccb::domains::maps::add_vehicle_to_cache( *(here),  &veh );
    ccb::domains::maps::memory_cache_dec_set_dirty( *(here),  part_pos, true );
    if( player_character != nullptr ) {
        ccb::domains::character::memorize_clear_decoration(
            *player_character, here->get_abs( part_pos ), "vp_" + vp.info().id.str() );
    }
}

int ccb::domains::vehicles::topology::install_part( vehicle &veh_self,  map &here, const tripoint_rel_ms &dp, const vpart_id &type )
{
    return ccb::domains::vehicles::topology::install_part( veh_self,  here, dp, type, item( type.obj().base_item ) );
}

int ccb::domains::vehicles::topology::install_part( vehicle &veh_self,  map &here, const tripoint_rel_ms &dp, const vpart_id &type, item &&base )
{
    return ccb::domains::vehicles::topology::install_part( veh_self,  here, dp, vehicle_part( type, std::move( base ) ) );
}

int ccb::domains::vehicles::topology::install_part( vehicle &veh_self,  map &here, const tripoint_rel_ms &dp, const vpart_id &type, item &&base,
                           std::vector<item> &installed_with )
{
    return ccb::domains::vehicles::topology::install_part( veh_self,  here,  dp, vehicle_part( type, std::move( base ), installed_with ) );
}

int ccb::domains::vehicles::topology::install_part( vehicle &veh_self,  map &here, const tripoint_rel_ms &dp, vehicle_part &&vp )
{
    const vpart_info &vpi = vp.info();
    const ret_val<void> valid_mount = ccb::domains::vehicles::topology::can_mount( veh_self,  dp, vpi );
    if( !valid_mount.success() ) {
        debugmsg( "installing %s would make invalid vehicle: %s", vpi.id.str(), valid_mount.str() );
        return -1;
    }
    // Should be checked before installing the part
    bool enable = false;
    if( vp.is_engine() ) {
        enable = true;
        // if smart controller is enabled there is charge in battery, no need to test it
        if( veh_self.has_enabled_smart_controller && !veh_self.engine_on && vpi.fuel_type == fuel_type_battery &&
            !ccb::domains::vehicles::power_grid::has_available_electric_engine( veh_self ) ) {
            veh_self.engine_on = true;
            sfx::do_vehicle_engine_sfx( veh_self.world() != nullptr ? veh_self.world() : here.world() );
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
                enable = veh_self.has_part( flag, true );
                break;
            }
        }
    }
    const int projected_z = ( ccb::domains::vehicles::topology::mount_to_tripoint_abs( veh_self,  dp ) - veh_self.pos_abs() ).z();
    // refresh will add them back if needed
    ccb::domains::vehicles::topology::remove_fake_parts( veh_self,  here, true );
    vehicle_part &vp_installed = veh_self.parts.emplace_back( std::move( vp ) );
    ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() : here.world();
    ccb::domains::items::bind_item_world( vp_installed.base, wr );
    for( item &carg : vp_installed.items ) {
        ccb::domains::items::bind_item_world( carg, wr );
    }
    vp_installed.enabled = enable;
    vp_installed.mount = dp.xy();
    vp_installed.mount_level = dp.z();
    vp_installed.precalc[0].z() = projected_z;
    vp_installed.precalc[1].z() = projected_z;
    const int vp_installed_index = veh_self.parts.size() - 1;
    veh_self.refresh( );
    veh_self.coeff_air_changed = true;
    veh_self.recalculate_enchantment_cache();
    return vp_installed_index;
}

/**
 * Mark a part as removed from the vehicle.
 * @return bool true if the vehicle's 0,0 point shifted.
 */
bool ccb::domains::vehicles::topology::remove_part( vehicle &veh_self,  vehicle_part &vp )
{
    DefaultRemovePartHandler handler( veh_self.world() );
    return ccb::domains::vehicles::topology::remove_part( veh_self,  vp, handler );
}

bool ccb::domains::vehicles::topology::remove_part( vehicle &veh_self,  vehicle_part &vp, RemovePartHandler &handler )
{
    // NOTE: Don't access global game state or the main map directly here.
    // Forward all access to the handler.
    // There are currently two implementations of it:
    // - one for normal game play (vehicle is on the main map),
    // - one for mapgen (vehicle is on a temporary map used only during mapgen).
    const vpart_info &vpi = vp.info();
    if( vp.removed ) {
        /* This happens only when we had to remove part, because it was depending on
         * other part (using recursive remove_part() call) - currently curtain
         * depending on presence of window and seatbelt depending on presence of seat.
         */
        return false;
    }

    const tripoint_bub_ms part_loc = veh_self.bub_part_pos( handler.get_map_ref(), vp );

    if( !handler.get_map_ref().inbounds( part_loc ) ) {
        debugmsg( "vehicle::remove_part part '%s' at mount %s bub pos %s is out of map "
                  "bounds on vehicle '%s'(%s), vehicle::pos is %s, vehicle::sm_pos is %s",
                  vpi.id.str(), vp.mount.to_string(), part_loc.to_string(),
                  veh_self.name, veh_self.type.str(), veh_self.pos.to_string(), veh_self.sm_pos.to_string() );
    }

    // Unboard any entities standing on removed boardable parts
    if( vpi.has_flag( "BOARDABLE" ) && vp.has_flag( vp_flag::passenger_flag ) ) {
        handler.unboard( &handler.get_map_ref(), part_loc );
    }

    // unrack any vehicles that were connected to the part
    if( vpi.has_flag( "BIKE_RACK_VEH" ) && vp.has_flag( vp_flag::carrying_flag ) ) {
        for( const vehicle::unrackable_vehicle &unrackable : ccb::domains::vehicles::topology::find_vehicles_to_unrack( veh_self,  veh_self.index_of_part( &vp ),
                /*only_healthy=*/false ) ) {

            if( !ccb::domains::vehicles::topology::remove_carried_vehicle( veh_self,  handler.get_map_ref(), unrackable.parts, unrackable.racks ) ) {
                debugmsg( "%s broke, but could not un-rack %s from %s.", vpi.id.str(),
                          unrackable.name, veh_self.name );
            }
        }
    }

    for( const item &it : vp.tools ) {
        handler.add_item_or_charges( &handler.get_map_ref(), part_loc, it, false );
    }

    // If `p` has flag `parent_flag`, remove child with flag `child_flag`
    // Returns true if removal occurs
    const auto remove_dependent_part = [&]( const std::string & parent_flag, const std::string & child_flag ) {
        const int dep = veh_self.part_with_feature( vp.mount_pos3(), child_flag, false );
        if( veh_self.magic || ( dep < 0 ) || !vpi.has_flag( parent_flag ) ) {
            return false;
        }
        vehicle_part &vp_dep = veh_self.parts[dep];
        handler.add_item_or_charges( &handler.get_map_ref(), part_loc, ccb::domains::vehicles::topology::part_to_item( veh_self,  handler.get_map_ref(),
                vp_dep ), false );
        ccb::domains::vehicles::topology::remove_part( veh_self,  vp_dep, handler );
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
    if( vpi.has_flag( VPFLAG_ENGINE ) && veh_self.engines.size() > 1 ) {
        bool any_engine_on = false;

        for( const int e : veh_self.engines ) {
            const vehicle_part &vp_engine = veh_self.parts[e];
            if( &vp != &vp_engine && vp_engine.enabled ) {
                any_engine_on = true;
                break;
            }
        }

        if( !any_engine_on ) {
            veh_self.engine_on = false;
            for( const int e : veh_self.engines ) {
                vehicle_part &vp_engine = veh_self.parts[e];
                vp_engine.enabled = true;
            }
        }
    }

    //Remove loot zone if Cargo was removed.
    const auto lz_iter = veh_self.loot_zones.find( vp.mount_pos3() );
    const bool no_zone = lz_iter != veh_self.loot_zones.end();

    if( no_zone && vpi.has_flag( VPFLAG_CARGO ) ) {
        // Using the key here (instead of the iterator) will remove all zones on
        // this mount points regardless of how many there are
        veh_self.loot_zones.erase( vp.mount_pos3() );
        veh_self.zones_dirty = true;
    }
    vp.removed = true;
    if( vp.has_fake && vp.fake_part_at < static_cast<int>( veh_self.parts.size() ) ) {
        veh_self.parts[vp.fake_part_at].removed = true;
    }

    const int vp_idx = veh_self.index_of_part( &vp, /* include_removed = */ true );
    handler.removed( &handler.get_map_ref(), veh_self, vp_idx );

    const tripoint_rel_ms vp_mount = vp.mount_pos3();
    const auto iter = veh_self.labels.find( label( vp_mount ) );
    if( iter != veh_self.labels.end() && veh_self.parts_at_relative( vp_mount, false ).empty() ) {
        veh_self.labels.erase( iter );
    }

    for( item &i : veh_self.get_items( vp ) ) {
        // Note: this can spawn items on the other side of the wall!
        // TODO: fix this ^^
        if( !veh_self.magic ) {
            tripoint_bub_ms dest( part_loc + point( ccb::sim::random::range( veh_self.world(),  -3, 3 ),
                                                    ccb::sim::random::range( veh_self.world(),  -3, 3 ) ) );
            // This new point might be out of the map bounds.  It's not
            // reasonable to try to spawn it outside the currently valid map,
            // so we pass true here to cause such points to be clamped to the
            // valid bounds without printing an error (as would normally
            // occur).
            handler.add_item_or_charges( &handler.get_map_ref(), dest, i, true );
        }
    }
    veh_self.refresh( false );
    veh_self.coeff_air_changed = true;
    return ccb::domains::vehicles::topology::shift_if_needed( veh_self,  handler.get_map_ref() );
}

bool ccb::domains::vehicles::topology::do_remove_part_actual( vehicle &veh_self,  map *here )
{
    bool changed = false;
    for( std::vector<vehicle_part>::iterator it = veh_self.parts.end(); it != veh_self.parts.begin(); /*noop*/ ) {
        --it;
        vehicle_part &vp = *it;
        if( vp.removed || vp.is_fake ) {
            // We are first stripping out removed parts and marking
            // their corresponding real parts as "not fake" so they are regenerated,
            // and then removing any parts that have been marked as removed.
            // This is assured by iterating from the end to the beginning as
            // fake parts are always at the end of the parts vector.
            if( vp.is_fake ) {
                veh_self.parts[vp.fake_part_to].has_fake = false;
            } else {
                veh_self.get_items( vp ).clear();
            }
            if( vp.is_real_or_active_fake() ) {
                const tripoint_bub_ms pt = veh_self.bub_part_pos( *here, vp );
                ccb::domains::maps::clear_vehicle_point_from_cache( *(here),  (&veh_self), pt );
            }
            it = veh_self.parts.erase( it );
            changed = true;
        }
    }
    return changed;
}

void ccb::domains::vehicles::topology::part_removal_cleanup( vehicle &veh_self,  map &here )
{
    ccb::domains::vehicles::topology::remove_fake_parts( veh_self,  here, false );
    const bool changed =  ccb::domains::vehicles::topology::do_remove_part_actual( veh_self,  &here );
    if( changed || veh_self.parts.empty() ) {
        veh_self.refresh( );
        if( veh_self.parts.empty() ) {
            here.destroy_vehicle( (&veh_self) );
            return;
        } else {
            ccb::domains::maps::add_vehicle_to_cache( here,  (&veh_self) );
        }
    }
    ccb::domains::vehicles::topology::shift_if_needed( veh_self,  here );
    // If we've split away all of a power grid's parts, rename it from "power grid" to its part name.
    if( veh_self.is_powergrid() && veh_self.name == power_grid_name.translated() && veh_self.part_count() == 1 ) {
        veh_self.name = veh_self.parts[0].info().name();
    }
    veh_self.refresh( false ); // Rebuild cached indices
    veh_self.coeff_air_dirty = veh_self.coeff_air_changed;
    veh_self.coeff_air_changed = false;
}

void ccb::domains::vehicles::topology::remove_fake_parts( vehicle &veh_self,  map &here, const bool cleanup )
{
    if( veh_self.fake_parts.empty() ) {
        veh_self.edges.clear();
        return;
    }
    for( const int fake_index : veh_self.fake_parts ) {
        if( fake_index >= veh_self.part_count() ) {
            debugmsg( "tried to remove fake part at %d but only %zu parts!", fake_index,
                      veh_self.parts.size() );
            continue;
        }
        vehicle_part &part_fake = veh_self.parts.at( fake_index );
        int real_index = part_fake.fake_part_to;
        if( real_index >= veh_self.part_count() ) {
            debugmsg( "tried to remove fake part at %d with real at %d but only %zu parts!",
                      fake_index, real_index, veh_self.parts.size() );
        } else {
            vehicle_part &part_real = veh_self.parts.at( real_index );
            part_real.has_fake = false;
            part_real.fake_part_at = -1;
        }
        part_fake.removed = true;
    }
    veh_self.edges.clear();
    veh_self.fake_parts.clear();
    if( cleanup ) {
        ccb::domains::vehicles::topology::do_remove_part_actual( veh_self,  &here );
    }
}

bool ccb::domains::vehicles::topology::is_foldable( const vehicle &veh_self )
{
    if( veh_self.is_appliance() ) {
        return false;
    }
    for( const vehicle_part &vp : veh_self.real_parts() ) {
        if( vp.get_base().has_var( "tied_down_furniture" ) ) {
            return false;
        }
        if( !vp.info().folded_volume ) {
            return false;
        }
    }
    return true;
}

time_duration ccb::domains::vehicles::topology::folding_time( const vehicle &veh_self )
{
    const vehicle_part_range vpr = veh_self.get_all_parts();
    return std::accumulate( vpr.begin(), vpr.end(), time_duration(),
    []( time_duration acc, const vpart_reference & part ) {
        return acc + ( part.part().removed ? time_duration() :
                       part.info().get_folding_time() );
    } );
}

time_duration ccb::domains::vehicles::topology::unfolding_time( const vehicle &veh_self )
{
    const vehicle_part_range vpr = veh_self.get_all_parts();
    return std::accumulate( vpr.begin(), vpr.end(), time_duration(),
    []( time_duration acc, const vpart_reference & part ) {
        return acc + ( part.part().removed ? time_duration() :
                       part.info().get_unfolding_time() );
    } );
}

item ccb::domains::vehicles::topology::get_folded_item( const vehicle &veh_self,  map &here )
{
    item folded( itype_generic_folded_vehicle, calendar::now( veh_self.world() ) );
    const std::vector < std::reference_wrapper < const vehicle_part>> &parts = veh_self.real_parts();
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
    for( const vehicle_part &vp : veh_self.real_parts() ) {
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

    folded.set_var( "tracking", veh_self.tracking_on ? 1 : 0 );
    folded.set_var( "weight", static_cast < double >( to_milligram( veh_self.total_mass( here ) ) ) );
    folded.set_var( "volume", folded_volume / 250_ml );
    folded.set_var( "name", string_format( _( "folded %s" ), veh_self.name ) );
    folded.set_var( "vehicle_name", veh_self.name );
    folded.set_var( "unfolding_time", to_moves < int > ( ccb::domains::vehicles::topology::unfolding_time( veh_self ) ) );
    folded.set_var( "avg_part_damage", avg_part_damage );
    folded.set_damage( avg_part_damage );
    std::string desc = string_format( _( "A folded %s." ), veh_self.name )
                       .append( "\n\n" )
                       .append( string_format( _( "It will take %s to unfold." ),
                                               to_string( here.world(), ccb::domains::vehicles::topology::unfolding_time( veh_self ) ) ) );
    folded.set_var( "description", desc );

    return folded;
}

bool ccb::domains::vehicles::topology::restore_folded_parts( vehicle &veh_self,  const item &it, bool apply_damage )
{
    const JsonValue jv_parts = json_loader::from_string( it.get_var( "folded_parts" ) );
    veh_self.deserialize_parts( static_cast < JsonArray >( jv_parts ) );

    // item should have snapshot of average part damage in item var. take difference of current
    // item's damage and snapshotted damage, then randomly apply to parts in chunks to roughly match.
    constexpr int chunk_damage = 400;
    const int avg_part_damage = static_cast < int >( it.get_var( "avg_part_damage", 0.0 ) );
    const int damage_diff = it.damage() - avg_part_damage;
    int damage_to_apply = damage_diff * veh_self.parts.size();
    if( apply_damage && damage_to_apply > 0 ) {
        add_msg_debug( debugmode::DF_VEHICLE,
                       "unfolding vehicle item with %d damage, damage before folding was %d, "
                       "applying %d damage * %d parts = %d total damage to random parts",
                       it.damage(), avg_part_damage, damage_diff, veh_self.parts.size(), damage_to_apply );
        std::vector < int > part_sequence;
        int no_damage_applied = 0; // safety from infinite loop (e.g. all parts with flag_UNBREAKABLE)
        while( damage_to_apply > 0 && ( ++no_damage_applied < 100 ) ) {
            if( part_sequence.empty() ) {
                part_sequence = rng_sequence( 16, 0, veh_self.parts.size() - 1, damage_to_apply );
            }
            const int part_idx = part_sequence.back();
            part_sequence.pop_back();
            if( part_idx >= veh_self.part_count() ) {
                continue;
            }
            vehicle_part &pt = veh_self.parts[part_idx];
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

    veh_self.refresh( );
    veh_self.face.init( 0_degrees );
    veh_self.turn_dir = 0_degrees;
    ccb::domains::vehicles::kinematics::turn( veh_self,  0_degrees );
    ccb::domains::vehicles::topology::precalc_mounts( veh_self,  0, veh_self.pivot_rotation[0],
            veh_self.pivot_anchor[0] );
    ccb::domains::vehicles::topology::precalc_mounts( veh_self,  1, veh_self.pivot_rotation[1],
            veh_self.pivot_anchor[1] );
    veh_self.last_update = calendar::now( veh_self.world() );
    return true;
}

item ccb::domains::vehicles::topology::part_to_item( const vehicle &veh_self,  map &here,
        const vehicle_part &vp )
{
    item tmp = vp.base;
    tmp.unset_flag( flag_VEHICLE );

    // Cables get special handling: their target coordinates need to remain
    // stored, and if a cable actually drops, it should be half-connected.
    // Tow cables are handled inside of invalidate_towing instead.
    if( tmp.has_flag( flag_CABLE_SPOOL ) && !tmp.has_flag( flag_TOW_CABLE ) ) {
        ccb::domains::items::reset_link( tmp,  false );
        const std::optional < vpart_reference > remote = ccb::domains::vehicles::topology::get_remote_part( veh_self,  here, vp );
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
    if( options_manager::get_option<bool>( veh_self.world() != nullptr ? veh_self.world()->options() :
                                           ( here.world() != nullptr ? here.world()->options() : nullptr ),
                                           "VEHICLE_DEGRADATION_WHEN_DAMAGE" ) ) {
        tmp.set_degradation( ( static_cast < double >( tmp.degradation() ) / itype::damage_scale - 0.5 ) *
                             itype::damage_scale );
    }
    return tmp;
}

item ccb::domains::vehicles::topology::removed_part( const vehicle &veh_self,  map &here, const vehicle_part &vp )
{
    item ret = ccb::domains::vehicles::topology::part_to_item( veh_self,  here, vp );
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
