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
#include "sim/world/world_runtime.h"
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
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_vision_ops.h"

using namespace ccb::internal::vehicle_split;

static const itype_id fuel_type_plutonium_cell( "plut_cell" );
static const itype_id itype_plut_slurry_dense( "plut_slurry_dense" );
static const itype_id itype_water_faucet( "water_faucet" );

// Vehicle stack methods.
vehicle_stack::vehicle_stack( vehicle &veh, vehicle_part &vp ) :
    item_stack( &vp.items ), veh( veh ), vp( vp ) {}

vehicle_stack::iterator vehicle_stack::erase( vehicle_stack::const_iterator it )
{
    return veh.remove_item( vp, it );
}

void vehicle_stack::insert( map &here, const item &newitem )
{
    veh.add_item( here, vp, newitem );
}

int vehicle_stack::count_limit() const
{
    return max_item_in_square;
}

units::volume vehicle_stack::max_volume() const
{
    const vpart_info &vpi = vp.info();
    if( !vpi.has_flag( VPFLAG_CARGO ) || vp.is_broken() ) {
        return 0_ml;
    }
    // Set max volume for vehicle cargo to prevent integer overflow
    return std::min( vpi.size, units::volume::max() );
}

units::volume vehicle_stack::stored_volume() const
{
    if( vp.get_base().has_var( "tied_down_furniture" ) ) { // There's a furniture in the way!!
        return max_volume();
    }
    units::volume ret = 0_ml;
    for( const item &it : *items ) {
        ret += it.volume();
    }
    return ret;
}

void ccb::domains::vehicles::fuel::slow_leak( vehicle &veh_self,  map &here )
{
    // for each badly damaged tanks (lower than 50% health), leak a small amount
    for( int part : veh_self.fuel_containers ) {
        vehicle_part &p = veh_self.parts[part];
        if( !p.is_leaking() || p.ammo_remaining( ) <= 0 ) {
            continue;
        }

        double health = p.health_percent();
        itype_id fuel = p.ammo_current();
        int qty = std::max( ( 0.5 - health ) * ( 0.5 - health ) * p.ammo_remaining( ) / 10, 1.0 );
        point_rel_ms q = ccb::domains::vehicles::topology::coord_translate( veh_self,  p.mount );
        const tripoint_bub_ms dest = veh_self.pos_bub( here ) + tripoint_rel_ms( q, 0 );

        // damaged batteries self-discharge without leaking, plutonium leaks slurry
        if( fuel != fuel_type_battery && fuel != fuel_type_plutonium_cell ) {
            item leak( fuel, calendar::now( veh_self.world() ), qty );
            here.add_item_or_charges( dest, leak );
            p.ammo_consume( qty, &here, veh_self.bub_part_pos( here, p ) );
        } else if( fuel == fuel_type_plutonium_cell ) {
            if( p.ammo_remaining( ) >= PLUTONIUM_CHARGES / 10 ) {
                item leak( itype_plut_slurry_dense, calendar::now( veh_self.world() ), qty );
                here.add_item_or_charges( dest, leak );
                p.ammo_consume( qty * PLUTONIUM_CHARGES / 10, &here, veh_self.bub_part_pos( here, p ) );
            } else {
                p.ammo_consume( p.ammo_remaining( ), &here, veh_self.bub_part_pos( here, p ) );
            }
        } else {
            p.ammo_consume( qty, &here, veh_self.bub_part_pos( here, p ) );
        }
    }
}

int vehicle::add_charges( map &here, vehicle_part &vp, const item &itm )
{
    if( !itm.count_by_charges() ) {
        debugmsg( "Add charges was called for an item not counted by charges!" );
        return 0;
    }
    const int ret = get_items( vp ).amount_can_fit( itm );
    if( ret == 0 ) {
        return 0;
    }

    item itm_copy = itm;
    ccb::domains::items::bind_item_world( itm_copy, here.world() != nullptr ? here.world() : world() );
    itm_copy.charges = ret;
    return add_item( here, vp, itm_copy ) ? ret : 0;
}

std::optional < vehicle_stack::iterator > vehicle::add_item( map &here, vehicle_part &vp,
        const item &itm )
{
    // const int max_weight = ?! // TODO: weight limit, calculation per vpart & vehicle stats, not a hard user limit.
    // add creaking sounds and damage to overloaded vpart, outright break it past a certain point, or when hitting bumps etc
    if( vp.is_broken() ) {
        return std::nullopt;
    }

    if( vp.base.is_gun() ) {
        if( !itm.is_ammo() || !vp.base.ammo_types().count( itm.ammo_type() ) ) {
            return std::nullopt;
        }
    }
    bool charge = itm.count_by_charges();
    vehicle_stack istack = get_items( vp );
    const int to_move = istack.amount_can_fit( itm );
    if( to_move == 0 || ( charge && to_move < itm.charges ) ) {
        return std::nullopt; // @add_charges should be used in the latter case
    }
    if( charge ) {
        item *item_ptr = istack.stacks_with( itm );
        if( item_ptr ) {
            ccb::domains::vehicles::kinematics::invalidate_mass( *this );
            if( !ccb::domains::items::merge_charges( *(item_ptr),  itm ) ) {
                return std::nullopt;
            } else {
                if( itm.is_emissive() ) {
                    ccb::domains::maps::set_lightmap_cache_dirty( here,  bub_part_pos( here, vp ).z() );
                }
                return std::optional < vehicle_stack::iterator > ( istack.get_iterator_from_pointer( item_ptr ) );
            }
        }
    }

    item itm_copy = itm;
    ccb::domains::items::bind_item_world( itm_copy, here.world() != nullptr ? here.world() : world() );

    if( ccb::domains::items::is_bucket_nonempty( itm_copy ) ) {
        // this is a vehicle, so there is only one pocket.
        // so if it will spill, spill all of it
        ccb::domains::items::spill_contents( itm_copy,  &here, bub_part_pos( here, vp ) );
    }

    ccb::domains::items::preserve_location( itm_copy,  pos_abs() );

    const vehicle_stack::iterator new_pos = vp.items.insert( itm_copy );
    active_items.add( *new_pos, vp.mount_pos3() );
    if( itm_copy.is_emissive() ) {
        ccb::domains::maps::set_lightmap_cache_dirty( here,  bub_part_pos( here, vp ).z() );
    }

    ccb::domains::vehicles::kinematics::invalidate_mass( *this );
    return std::optional < vehicle_stack::iterator > ( new_pos );
}

void vehicle::restore_cargo( map &here, vehicle_part &part, std::vector<item> contents )
{
    const int z = bub_part_pos( here, part ).z();
    bool light_changed = std::any_of( part.items.begin(), part.items.end(), []( const item & it ) {
        return it.is_emissive();
    } );
    part.items.clear();
    for( item &it : contents ) {
        light_changed = light_changed || it.is_emissive();
        ccb::domains::items::bind_item_world( it, here.world() != nullptr ? here.world() : world() );
        ccb::domains::items::preserve_location( it,  pos_abs() );
        const auto restored = part.items.insert( std::move( it ) );
        active_items.add( *restored, part.mount );
    }
    if( light_changed ) {
        ccb::domains::maps::set_lightmap_cache_dirty( here,  z );
    }
    ccb::domains::vehicles::kinematics::invalidate_mass( *this );
}

bool vehicle::remove_item( vehicle_part &vp, item *it )
{
    const cata::colony < item > &veh_items = vp.items;
    const cata::colony < item >::const_iterator iter = veh_items.get_iterator( it );
    if( iter == veh_items.end() ) {
        return false;
    }
    remove_item( vp, iter );
    return true;
}

vehicle_stack::iterator vehicle::remove_item( vehicle_part &vp,
        const vehicle_stack::const_iterator &it )
{
    if( it->is_emissive() && world() != nullptr && world()->active_map_context() != nullptr ) {
        map &here = world()->current_map();
        ccb::domains::maps::set_lightmap_cache_dirty( here,  bub_part_pos( here, vp ).z() );
    }
    ccb::domains::vehicles::kinematics::invalidate_mass( *this );
    return vp.items.erase( it );
}

vehicle_stack vehicle::get_items( vehicle_part &vp )
{
    return vehicle_stack( *this, vp );
}

vehicle_stack vehicle::get_items( const vehicle_part &vp ) const
{
    return const_cast < vehicle & >( *this ).get_items( const_cast < vehicle_part & >( vp ) );
}

std::vector < item > &vehicle::get_tools( vehicle_part &vp )
{
    return vp.tools;
}

const std::vector < item > &vehicle::get_tools( const vehicle_part &vp ) const
{
    return vp.tools;
}

std::map < item, int > ccb::domains::vehicles::interaction::prepare_tools( const vehicle &veh_self,  map &here, const vehicle_part &vp )
{
    std::map < item, int > res;
    for( const std::pair < itype_id, int > &pair : vp.info().get_pseudo_tools() ) {
        if( pair.first.is_valid() && pair.first->has_flag( flag_NEEDS_SUNLIGHT ) ) {
            const tripoint_bub_ms vp_pos = veh_self.bub_part_pos( here, vp );
            const ccb::sim::WorldRuntime *const wr = here.world() != nullptr ? here.world() : veh_self.world();
            if( !is_sm_tile_outside( wr, here.get_abs( vp_pos ) ) ) {
                continue;
            }
            if( wr != nullptr && wr->weather() != nullptr ) {
                const weather_type_id wtype = current_weather( *wr->weather(), veh_self.pos_abs() );
                if( incident_sun_irradiance( wr, wtype,
                                             calendar::now( veh_self.world() ) ) <= irradiance::high ) {
                    continue;
                }
            }
        }
        item it( pair.first, calendar::now( veh_self.world() ) );
        ccb::domains::vehicles::interaction::prepare_tool( veh_self,  here, it );
        res.emplace( it, pair.second > 0 ? pair.second : -1 );
    }
    for( const item &it_src : vp.tools ) {
        item it( it_src ); // make a copy
        ccb::domains::vehicles::interaction::prepare_tool( veh_self,  here, it );
        res.emplace( it, it.invlet > 0 ? it.invlet : 0 );
    }
    return res;
}

void vehicle::place_spawn_items( map &here )
{
    if( !type.is_valid() ) {
        return;
    }

    for( const vehicle_prototype::part_def &pt : type->parts ) {
        if( pt.with_ammo ) {
            int turret = part_with_feature( tripoint_rel_ms( pt.pos, pt.mount_level ), "TURRET", true );
            if( turret >= 0 && ccb::sim::random::ratio( here.world(),  pt.with_ammo, 100 ) ) {
                parts[ turret ].ammo_set( random_entry( here.world(),  pt.ammo_types ),
                                          ccb::sim::random::range( here.world(),  pt.ammo_qty.first,
                                                  pt.ammo_qty.second ) );
            }
        }
    }

    const float spawn_rate = options_manager::get_option<float>(
                                 world() != nullptr ? world()->options() :
                                 ( here.world() != nullptr ? here.world()->options() : nullptr ),
                                 "ITEM_SPAWNRATE" );
    for( const vehicle_item_spawn &spawn : type->item_spawns ) {
        int part = part_with_feature( tripoint_rel_ms( spawn.pos, spawn.mount_level ), "CARGO", false );
        if( part < 0 ) {
            debugmsg( "No CARGO parts at (%d, %d) of %s!", spawn.pos.x(), spawn.pos.y(), name );
        } else {
            vehicle_part &vp = parts[part];
            const bool broken = vp.is_broken();

            std::vector < item > created;
            const int spawn_count = roll_remainder( here.world(),  spawn.chance * std::max( spawn_rate,
                                                    1.0f ) / 100.0f );
            for( int i = 0; i < spawn_count; ++i ) {
                // if vehicle part is broken only 50% of items spawn and they will be variably damaged
                if( broken && ccb::sim::random::chance( here.world(),  2 ) ) {
                    continue;
                }

                for( const std::pair < itype_id, std::string > &e : spawn.item_ids ) {
                    if( rng_float( here.world(),  0, 1 ) < spawn_rate ) {
                        item spawn( e.first );
                        if( !e.second.empty() ) {
                            ccb::domains::items::set_itype_variant( spawn,  e.second, here.world() );
                        }
                        item added = ccb::domains::items::in_its_container( spawn );
                        created.push_back( added );
                    }
                }
                for( const item_group_id &e : spawn.item_groups ) {
                    item_group::ItemList group_items = item_group::items_from( e,
                                                       calendar::start_of_cataclysm_for( here.world() ),
                                                       spawn_flags::use_spawn_rate, here.world() );
                    created.insert( created.end(), group_items.begin(), group_items.end() );
                }
            }
            for( item &e : created ) {
                if( e.is_null() ) {
                    continue;
                }
                if( broken &&
                    ccb::domains::items::mod_damage( e,  ccb::sim::random::range( here.world(),  1,
                                                     e.max_damage() ) ) ) {
                    continue; // we destroyed the item
                }
                if( e.is_tool() || e.is_gun() || e.is_magazine() ) {
                    const std::vector < itype_id > well_defaults = ccb::domains::items::magazines_default( e );
                    const bool is_multi_well = well_defaults.size() > 1;
                    bool spawn_ammo = ccb::sim::random::range( here.world(),  0, 99 ) < spawn.with_ammo;
                    bool spawn_mag  = ccb::sim::random::range( here.world(),  0, 99 ) < spawn.with_magazine &&
                                      !ccb::domains::items::magazine_integral( e );
                    if( !is_multi_well ) {
                        spawn_ammo = spawn_ammo && e.ammo_remaining( ) == 0;
                        spawn_mag = spawn_mag && !ccb::domains::items::magazine_current( e );
                    }

                    if( is_multi_well ) {
                        // TODO(multimag): per-well chance keys for vehicle gun-mount initial load.
                        ccb::domains::items::dress_magazine_wells( e,  spawn_mag, spawn_ammo );
                    } else if( spawn_mag ) {
                        item mag( ccb::domains::items::magazine_default( e ), ccb::domains::items::birthday( e ) );
                        if( spawn_ammo ) {
                            mag.ammo_set( mag.ammo_default() );
                        }
                        e.put_in( mag, pocket_type::MAGAZINE_WELL );
                    } else if( spawn_ammo && e.is_magazine() ) {
                        e.ammo_set( e.ammo_default() );
                    }
                }

                // Copy vehicle owner for items within
                if( has_owner() ) {
                    e.set_owner( get_owner() );
                }

                add_item( here, vp, e );
            }
        }
    }
}

void vehicle::place_zones( map &pmap ) const
{
    if( !type.is_valid() || !has_owner() ) {
        return;
    }
    for( vehicle_prototype::zone_def const &d : type->zone_defs ) {
        const tripoint_abs_ms pt = ccb::domains::vehicles::topology::mount_to_tripoint_abs( *this,  tripoint_rel_ms( d.pt, d.mount_level ) );
        mapgen_place_zone( pt, pt, d.zone_type, get_owner(), d.name, d.filter, &pmap );
    }
}

std::map < itype_id, int > vehicle::fuels_left( ) const
{
    std::map < itype_id, int > result;
    for( const vehicle_part &p : parts ) {
        if( p.is_fuel_store() && !p.ammo_current().is_null() && !p.has_flag( vp_flag::carried_flag ) ) {
            result[ p.ammo_current() ] += p.ammo_remaining( );
        }
    }
    return result;
}

std::list < item * > ccb::domains::vehicles::fuel::fuel_items_left( vehicle &veh_self )
{
    std::list < item * > result;
    for( vehicle_part &p : veh_self.parts ) {
        if( p.is_fuel_store() && !p.ammo_current().is_null() && !ccb::domains::items::is_container_empty( p.base ) &&
            !p.has_flag( vp_flag::carried_flag ) ) {
            result.push_back( &p.base.only_item() );
        }
    }
    return result;
}

std::list < item > vehicle::use_charges( map &here, const vpart_position &vp, const itype_id &type,
        int &quantity, const std::function < bool( const item & ) > &filter, bool in_tools )
{
    std::list < item > ret;
    // HACK: water_faucet pseudo tool gives access to liquids in tanks
    const itype_id veh_tool_type = type.obj().phase > phase_id::SOLID
                                   ? itype_water_faucet
                                   : type;

    // A reserved part is skipped rather than ending the search, so a colocated
    // unreserved one still supplies the tool.
    std::optional < vpart_reference > tool_vp;
    const craft_reservation_index *const idx = try_get_craft_reservations( here.world() );
    for( const vpart_tool_source &src_tool : vp.get_tools_with_sources( here ) ) {
        if( src_tool.tool.typeId() == veh_tool_type &&
            ( idx == nullptr || !idx->vehicle_part_reserved( src_tool.part_base_uid ) ) ) {
            tool_vp.emplace( vp.vehicle(), src_tool.part_index );
            break;
        }
    }
    if( tool_vp ) {
        const itype_id &tool_fuel_type = type->tool_slot_first_ammo();
        // use the tool's ammo charges
        const itype_id &fuel_type = tool_fuel_type.is_null() ? type : tool_fuel_type;
        item tmp( type, calendar::turn_zero ); // TODO: add a sane birthday arg
        // TODO: Handle water poison when crafting starts respecting it
        tmp.charges = ccb::domains::vehicles::fuel::drain( tool_vp->vehicle(),  here, fuel_type, quantity );
        quantity -= tmp.charges;
        ret.push_back( tmp );
        add_msg_debug( debugmode::DF_VEHICLE, "drained %d %s from %s",
                       tmp.charges, fuel_type.str(), tool_vp->vehicle().name );

        if( quantity == 0 ) {
            return ret;
        }
    }

    if( const std::optional < vpart_reference > cargo_vp = vp.cargo() ) {
        std::list < item > tmp = cargo_vp->items().use_charges( here, type, quantity, vp.pos_bub( here ), filter,
            in_tools );
        ret.splice( ret.end(), tmp );
        if( quantity <= 0 ) {
            return ret;
        }
    }

    return ret;
}

bool vehicle::refresh_zones()
{
    if( zones_dirty ) {
        decltype( loot_zones ) new_zones;
        for( auto const &z : loot_zones ) {
            zone_data zone = z.second;
            zone.set_vehicle_owner( *this );
            //Get the global position of the first cargo part at the relative coordinate

            const int part_idx = part_with_feature( z.first, "CARGO", false );
            if( part_idx == -1 ) {
                debugmsg( "Could not find cargo part at %d,%d,%d on vehicle %s for loot zone.  Removing loot zone.",
                          z.first.x(), z.first.y(), z.first.z(), this->name );

                // If this loot zone refers to a part that no longer exists at this location, then its unattached somehow.
                // By continuing here and not adding to new_zones, we effectively remove it
                continue;
            }
            tripoint_abs_ms zone_pos = abs_part_pos( part_idx );
            //Set the position of the zone to that part
            if( zone_manager *const zm = world() != nullptr ? world()->zones() : nullptr ) {
                zone.set_position( *zm, std::pair < tripoint_abs_ms, tripoint_abs_ms > ( zone_pos, zone_pos ),
                                   false, false, true );
            }
            new_zones.emplace( z.first, zone );
        }
        loot_zones = new_zones;
        zones_dirty = false;
        return true;
    }
    return false;
}
