#include "map_internal.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/messages.h"
#include "domains/systems/rng.h"
#include "domains/vehicles/vehicle.h"

static const ammotype ammo_battery( "battery" );
static const itype_id itype_HEW_printout_data_amigara( "HEW_printout_data_amigara" );
static const itype_id
itype_HEW_printout_data_barricaded_church( "HEW_printout_data_barricaded_church" );
static const itype_id itype_HEW_printout_data_cabin_reverb( "HEW_printout_data_cabin_reverb" );
static const itype_id
itype_HEW_printout_data_cabin_reverb_dimension( "HEW_printout_data_cabin_reverb_dimension" );
static const itype_id itype_HEW_printout_data_exodii( "HEW_printout_data_exodii" );
static const itype_id itype_HEW_printout_data_highlands( "HEW_printout_data_highlands" );
static const itype_id
itype_HEW_printout_data_inner_cabins_home_cabin( "HEW_printout_data_inner_cabins_home_cabin" );
static const itype_id
itype_HEW_printout_data_inner_cabins_open_field( "HEW_printout_data_inner_cabins_open_field" );
static const itype_id
itype_HEW_printout_data_inner_cabins_warped_cabin( "HEW_printout_data_inner_cabins_warped_cabin" );
static const itype_id itype_HEW_printout_data_labyrinth( "HEW_printout_data_labyrinth" );
static const itype_id itype_HEW_printout_data_lixa( "HEW_printout_data_lixa" );
static const itype_id itype_HEW_printout_data_monster_corpse( "HEW_printout_data_monster_corpse" );
static const itype_id itype_HEW_printout_data_morgantown( "HEW_printout_data_morgantown" );
static const itype_id itype_HEW_printout_data_physics_lab( "HEW_printout_data_physics_lab" );
static const itype_id itype_HEW_printout_data_portal( "HEW_printout_data_portal" );
static const itype_id itype_HEW_printout_data_portal_storm( "HEW_printout_data_portal_storm" );
static const itype_id
itype_HEW_printout_data_portal_storm_dungeon( "HEW_printout_data_portal_storm_dungeon" );
static const itype_id itype_HEW_printout_data_radiosphere( "HEW_printout_data_radiosphere" );
static const itype_id itype_HEW_printout_data_spiral_mine( "HEW_printout_data_spiral_mine" );
static const itype_id itype_HEW_printout_data_strange_temple( "HEW_printout_data_strange_temple" );
static const itype_id
itype_HEW_printout_data_string_dimension( "HEW_printout_data_string_dimension" );
static const itype_id itype_HEW_printout_data_vitrified( "HEW_printout_data_vitrified" );
static const itype_id
itype_HEW_printout_data_void_spider_lair( "HEW_printout_data_void_spider_lair" );
static const itype_id itype_battery( "battery" );
static const itype_id itype_mws_monster_corpse_weather_data( "mws_monster_corpse_weather_data" );
static const itype_id itype_mws_portal_storm_weather_data( "mws_portal_storm_weather_data" );
static const itype_id itype_mws_weather_data( "mws_weather_data" );
static const itype_id itype_mws_weather_data_incomplete( "mws_weather_data_incomplete" );
static const ter_str_id ter_t_rootcellar( "t_rootcellar" );
static const trap_str_id tr_portal( "tr_portal" );


void ccb::domains::maps::make_active( map &map_self,  item_location &loc )
{
    item *target = loc.get_item();

    point_sm_ms l;
    submap *const current_submap = map_self.get_submap_at( loc.pos_bub( map_self ), l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to make active at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return;
    }
    cata::colony<item> &item_stack = current_submap->get_items( l );
    cata::colony<item>::iterator iter = item_stack.get_iterator( target );

    if( current_submap->active_items.add( *iter, l ) ) {
        tripoint_abs_sm const smloc( map_self.abs_sub.x() + loc.pos_bub( map_self ).x() / SEEX,
                                     map_self.abs_sub.y() + loc.pos_bub( map_self ).y() / SEEY, loc.pos_abs().z() );
        map_self.indices().submaps_with_active_items_dirty.insert( smloc );

        ccb::sim::WorldRuntime *const rt = map_self.world();
        map *const primary = rt != nullptr ? rt->primary_map() : nullptr;

        if( primary != nullptr && ( &map_self ) != primary && primary->inbounds( smloc ) ) {
            ccb::domains::maps::make_active( *primary,  smloc );
        }
    }
}


void ccb::domains::maps::make_active( map &map_self,  tripoint_abs_sm const &loc )
{
    map_self.indices().submaps_with_active_items_dirty.insert( loc );
}


void ccb::domains::maps::update_lum( map &map_self,  item_location &loc, bool add )
{
    item *target = loc.get_item();

    // if the item is not emissive, do nothing
    if( !target->is_emissive() ) {
        return;
    }

    point_sm_ms l;
    submap *const current_submap = map_self.get_submap_at( loc.pos_bub( map_self ), l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to update lum at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return;
    }

    if( add ) {
        current_submap->update_lum_add( l, *target );
    } else {
        current_submap->update_lum_rem( l, *target );
    }
    ccb::domains::maps::set_lightmap_cache_dirty( map_self,  loc.pos_bub( map_self ).z() );
}


static bool process_map_items( map &here, item_stack &items, safe_reference<item> &item_ref,
                               item *parent, const tripoint_bub_ms &location, float insulation,
                               temperature_flag flag, float spoil_multiplier, bool watertight_container )
{
    if( ccb::domains::items::process( *( item_ref ),  here, nullptr, location, insulation, flag,
                                      spoil_multiplier,
                                      watertight_container, false ) ) {
        // Item is to be destroyed so erase it from the map stack
        // unless it was already destroyed by processing.
        if( item_ref ) {
            ccb::domains::items::spill_contents( *( item_ref ),  &here, location );
            if( parent != nullptr ) {
                parent->remove_item( *item_ref );
            } else {
                items.erase( items.get_iterator_from_pointer( item_ref.get() ) );
            }
        }
        if( parent != nullptr ) {
            parent->on_contents_changed();
        }
        return true;
    }
    // Item not destroyed
    return false;
}


static void process_auto_cooker( vehicle &cur_veh, int part, map &here )
{
    ccb::domains::vehicles::interaction::process_auto_cooker_part( cur_veh,  here, part );
}


static void process_vehicle_washer_and_autoclave( vehicle &cur_veh, vehicle_part &vp,
        const vpart_info &vpi )
{
    const bool washer_here = vp.enabled &&
                             ( vpi.has_flag( VPFLAG_WASHING_MACHINE ) ||
                               vpi.has_flag( VPFLAG_DISHWASHER ) );
    if( washer_here ) {
        bool washing_machine_finished = false;
        for( item &n : cur_veh.get_items( vp ) ) {
            const time_duration washing_time = 90_minutes;
            const time_duration time_left = washing_time - ccb::domains::items::age( n,
                                            calendar::now( cur_veh.world() ) );
            if( time_left <= 0_turns ) {
                n.unset_flag( flag_FILTHY );
                washing_machine_finished = true;
                vp.enabled = false;
            } else if( calendar::once_every( cur_veh.world(), 15_minutes ) ) {
                //~ %1$d: Number of minutes remaining, %2$s: Name of the vehicle
                ccb::sim::messages::push( cur_veh.world(),
                                          _( "It should take %1$d minutes to finish washing items in the %2$s." ),
                                          to_minutes<int>( time_left ) + 1, cur_veh.name );
                break;
            }
        }
        if( washing_machine_finished && !vpi.has_flag( VPFLAG_APPLIANCE ) ) {
            //~ %1$s: Cleaner, %2$s: Name of the vehicle
            ccb::sim::messages::push( cur_veh.world(),  _( "The %1$s in the %2$s has finished washing." ),
                                      vp.name( false ), cur_veh.name );
        } else if( washing_machine_finished ) {
            ccb::sim::messages::push( cur_veh.world(),  _( "The %1$s has finished washing." ),
                                      vp.name( false ) );
        }
    }

    const bool autoclave_here = vpi.has_flag( VPFLAG_AUTOCLAVE ) && vp.enabled;
    if( autoclave_here ) {
        bool autoclave_finished = false;
        for( item &n : cur_veh.get_items( vp ) ) {
            const time_duration cycle_time = 90_minutes;
            const time_duration time_left = cycle_time - ccb::domains::items::age( n,
                                            calendar::now( cur_veh.world() ) );
            if( time_left <= 0_turns ) {
                if( !n.has_flag( flag_NO_PACKED ) ) {
                    n.unset_flag( flag_NO_STERILE );
                }
                autoclave_finished = true;
                vp.enabled = false;
            } else if( calendar::once_every( cur_veh.world(), 15_minutes ) ) {
                const int minutes = to_minutes<int>( time_left ) + 1;
                //~ %1$d: Number of minutes remaining, %2$s: Name of the vehicle
                ccb::sim::messages::push( cur_veh.world(),
                                          n_gettext( "It should take %1$d minute to finish sterilizing items in the %2$s.",
                                                     "It should take %1$d minutes to finish sterilizing items in the %2$s.", minutes ),
                                          minutes, cur_veh.name );
                break;
            }
        }
        if( autoclave_finished && !vpi.has_flag( VPFLAG_APPLIANCE ) ) {
            ccb::sim::messages::push( cur_veh.world(),  _( "The autoclave in the %s has finished its cycle." ),
                                      cur_veh.name );
        } else if( autoclave_finished ) {
            ccb::sim::messages::push( cur_veh.world(),  _( "The autoclave has finished its cycle." ) );
        }
    }
}

static void emit_advanced_mws_printouts( vehicle &cur_veh, vehicle_part &vp, map &here )
{
    const tripoint_abs_omt veh_position = cur_veh.pos_abs_omt();
    const tripoint_bub_ms veh_position_bub = cur_veh.pos_bub( here );
    bool portal_nearby = false;
    for( const tripoint_bub_ms &p : points_in_radius( veh_position_bub, 50 ) ) {
        if( here.tr_at( p ).id == tr_portal ) {
            portal_nearby = true;
            break;
        }
    }
    if( portal_nearby ) {
        cur_veh.add_item( here, vp, item( itype_HEW_printout_data_portal, calendar::turn_zero ) );
    }

    if( here.world() == nullptr || here.world()->overmaps() == nullptr ) {
        return;
    }
    overmapbuffer &omb = *here.world()->overmaps();
    const std::pair<const char *, itype_id> location_printouts[] = {
        { "unvitrified_orchard", itype_HEW_printout_data_vitrified },
        { "LIXA_surface_1a", itype_HEW_printout_data_lixa },
        { "temple_stairs", itype_HEW_printout_data_strange_temple },
        { "highlands", itype_HEW_printout_data_highlands },
        { "exodii_base_x0y0z0", itype_HEW_printout_data_exodii },
        { "labyrinth_entrance", itype_HEW_printout_data_labyrinth },
        { "microlab_portal_security1", itype_HEW_printout_data_physics_lab },
        { "mine_amigara_finale_central", itype_HEW_printout_data_amigara },
        { "xedra_rural_church", itype_HEW_printout_data_barricaded_church },
        { "morgantown_2b", itype_HEW_printout_data_morgantown },
        { "cabin_3_reverberation", itype_HEW_printout_data_cabin_reverb_dimension },
        { "cabin_3_reverberation_hint", itype_HEW_printout_data_cabin_reverb },
        { "radiosphere_radio_tower_top", itype_HEW_printout_data_radiosphere },
        { "mine_spiral_finale_s", itype_HEW_printout_data_spiral_mine },
        { "string_dimension_crossroads", itype_HEW_printout_data_string_dimension },
        { "void_spider_lair", itype_HEW_printout_data_void_spider_lair },
        { "default_portal_storm_dungeon_overmap", itype_HEW_printout_data_portal_storm_dungeon },
    };
    for( const auto &[oter_name, printout_id] : location_printouts ) {
        const tripoint_abs_omt closest = omb.find_closest( veh_position, oter_name, 10, false );
        if( trig_dist( veh_position, closest ) <= 10 ) {
            cur_veh.add_item( here, vp, item( printout_id, calendar::turn_zero ) );
        }
    }

    const tripoint_abs_omt closest_inner_cabins_open_land =
        omb.find_closest( veh_position, "inner_cabins", 10, false );
    const tripoint_abs_omt closest_inner_cabins_warped_cabin =
        omb.find_closest( veh_position, "inner_cabins_warped_cabin_10", 10, false );
    const tripoint_abs_omt closest_inner_cabins_home_cabin =
        omb.find_closest( veh_position, "inner_cabins_cabin", 10, false );
    if( trig_dist( veh_position, closest_inner_cabins_open_land ) <= 10 ) {
        if( trig_dist( veh_position, closest_inner_cabins_home_cabin ) <= 10 ) {
            cur_veh.add_item( here, vp, item( itype_HEW_printout_data_inner_cabins_home_cabin,
                                              calendar::turn_zero ) );
        } else if( trig_dist( veh_position, closest_inner_cabins_warped_cabin ) <= 10 ) {
            cur_veh.add_item( here, vp, item( itype_HEW_printout_data_inner_cabins_warped_cabin,
                                              calendar::turn_zero ) );
        } else {
            cur_veh.add_item( here, vp, item( itype_HEW_printout_data_inner_cabins_open_field,
                                              calendar::turn_zero ) );
        }
    }

    const tripoint_abs_omt closest_monster_corpse =
        omb.find_closest( veh_position, "corpse_bowels_mid", 10, false );
    if( trig_dist( veh_position, closest_monster_corpse ) < 1 ) {
        cur_veh.add_item( here, vp, item( itype_mws_monster_corpse_weather_data, calendar::turn_zero ) );
    } else if( trig_dist( veh_position, closest_monster_corpse ) <= 10 ) {
        cur_veh.add_item( here, vp, item( itype_HEW_printout_data_monster_corpse, calendar::turn_zero ) );
    }
}

static void process_vehicle_mws( vehicle &cur_veh, vehicle_part &vp, const vpart_info &vpi,
                                 map &here )
{
    bool mws_finished = false;
    vehicle_stack icheck = cur_veh.get_items( vp );
    if( icheck.empty() ) {
        ccb::sim::messages::push( here.world(),
                                  _( "The mobile weather station malfunctions and aborts the scan!" ) );
        vp.enabled = false;
    }
    for( item &n : cur_veh.get_items( vp ) ) {
        const time_duration cycle_time = 60_minutes;
        const time_duration time_left = cycle_time - ccb::domains::items::age( n,
                                        calendar::now( cur_veh.world() ) );
        ccb::sim::WorldRuntime *const world = cur_veh.world() != nullptr ? cur_veh.world() : here.world();
        const weather_manager *const w = world != nullptr ? world->weather() : nullptr;
        if( w != nullptr && ( n.typeId() == itype_mws_weather_data_incomplete ) &&
            ( ( current_weather( *w, cur_veh.pos_abs() ).str() == "portal_storm" ) ||
              ( current_weather( *w, cur_veh.pos_abs() ).str() == "early_portal_storm" ) ||
              ( current_weather( *w, cur_veh.pos_abs() ).str() == "distant_portal_storm" ) ||
              ( current_weather( *w, cur_veh.pos_abs() ).str() == "close_portal_storm" ) ) ) {
            n.set_flag( flag_MWS_PORTAL_STORM_DATA );
        }
        if( time_left <= 0_turns ) {
            mws_finished = true;
            vp.enabled = false;
            if( n.typeId() == itype_mws_weather_data_incomplete ) {
                if( n.has_flag( flag_MWS_PORTAL_STORM_DATA ) ) {
                    const itype_id printout_id = vpi.has_flag( VPFLAG_ADVANCED_MWS ) ?
                                                 itype_HEW_printout_data_portal_storm :
                                                 itype_mws_portal_storm_weather_data;
                    cur_veh.add_item( here, vp, item( printout_id, calendar::turn_zero ) );
                }
                cur_veh.remove_item( vp, &n );
            }
        } else if( calendar::once_every( cur_veh.world(), 15_minutes ) ) {
            ccb::sim::messages::push( here.world(),
                                      _( "The instruments on the mobile weather station silently rotate." ) );
            break;
        }
    }
    if( mws_finished ) {
        ccb::sim::messages::push( here.world(),
                                  _( "The mobile weather station has finished its recording.  The printer whirs and the report sits ready to be torn away." ) );
        cur_veh.add_item( here, vp, item( itype_mws_weather_data, calendar::turn_zero ) );
        if( vpi.has_flag( VPFLAG_ADVANCED_MWS ) ) {
            emit_advanced_mws_printouts( cur_veh, vp, here );
        }
    }
}

static void process_vehicle_recharger( vehicle &cur_veh, int part, vehicle_part &vp, map &here )
{
    const int recharge_part_idx = cur_veh.part_with_feature( part, VPFLAG_RECHARGE, true );
    if( recharge_part_idx < 0 ) {
        return;
    }

    vehicle_part &recharge_part = cur_veh.part( recharge_part_idx );
    const int turns_elapsed = to_turns<int>( calendar::now( cur_veh.world() ) -
                              recharge_part.last_charged );
    recharge_part.last_charged = calendar::now( cur_veh.world() );

    if( recharge_part.removed || !recharge_part.enabled || turns_elapsed <= 0 ||
        !cur_veh.is_battery_available( here ) ) {
        return;
    }

    int dischargeable = turns_elapsed * recharge_part.info().bonus;
    dischargeable = ( dischargeable / 1000 ) + ccb::sim::random::ratio( here.world(),
                    dischargeable % 1000, 1000 );

    bool is_running = false;
    for( item &n : cur_veh.get_items( vp ) ) {
        if( is_running && dischargeable <= 0 ) {
            break;
        }
        if( !n.has_flag( flag_RECHARGE ) && !n.has_flag( flag_USE_UPS ) ) {
            continue;
        }

        int chargeable = {};
        if( ccb::domains::items::is_vehicle_battery( n ) ) {
            chargeable = std::ceil( units::to_kilojoule<double>( n.type->battery->max_capacity -
                                    ccb::domains::items::energy_remaining( n, nullptr ) ) );
        } else if( ccb::domains::items::ammo_capacity( n, ammo_battery, false, here.world() ) ) {
            chargeable = ccb::domains::items::ammo_capacity( n, ammo_battery, false,
                         here.world() ) - n.ammo_remaining();
        }

        if( !is_running && chargeable > 0 ) {
            is_running = true;
            if( dischargeable <= 0 ) {
                break;
            }
        }

        if( chargeable > 0 ) {
            const int needed_for_full_charge = ( chargeable * 7 / 6 ) + ccb::sim::random::ratio( here.world(),
                                               chargeable * 7 % 6, 6 );
            const int to_discharge = std::min( needed_for_full_charge, dischargeable );
            const int discharged = to_discharge -
                                   ccb::domains::vehicles::power_grid::discharge_battery( cur_veh, here, to_discharge );

            int charged = {};
            if( discharged < to_discharge || needed_for_full_charge >= dischargeable ) {
                charged = ( discharged * 6 / 7 ) + ccb::sim::random::ratio( here.world(),  discharged * 6 % 7, 7 );
                dischargeable = 0;
            } else {
                charged = chargeable;
                dischargeable -= needed_for_full_charge;
            }

            if( ccb::domains::items::is_vehicle_battery( n ) ) {
                ccb::domains::items::mod_energy( n, units::from_kilojoule( static_cast<std::int64_t>( charged ) ) );
            } else {
                n.ammo_set( itype_battery, n.ammo_remaining() + charged );
            }
        }
    }

    if( is_running ) {
        cur_veh.recharge_epower_this_turn -= units::from_watt( static_cast<std::int64_t>
                                             ( recharge_part.info().bonus ) );
    }
}

static void process_vehicle_items( vehicle &cur_veh, int part, map &here )
{
    vehicle_part &vp = cur_veh.part( part );
    const vpart_info &vpi = vp.info();

    if( vpi.has_flag( VPFLAG_AUTO_COOKER ) && vp.enabled ) {
        process_auto_cooker( cur_veh, part, here );
    }
    if( vpi.has_flag( VPFLAG_AUTO_DRYER ) && vp.enabled ) {
        ccb::domains::vehicles::interaction::process_auto_dryer_part( cur_veh, here, part );
    }
    process_vehicle_washer_and_autoclave( cur_veh, vp, vpi );
    if( vpi.has_flag( VPFLAG_MWS ) && vp.enabled ) {
        process_vehicle_mws( cur_veh, vp, vpi, here );
    }
    process_vehicle_recharger( cur_veh, part, vp, here );
}


void ccb::domains::maps::process_items( map &map_self,  const map_simulation_regions *regions )
{
    CATA_PROFILE_SCOPE();
    const int minz = map_self.supports_zlevels() ? map_self.min_z() : map_self.abs_sub.z();
    const int maxz = map_self.supports_zlevels() ? map_self.max_z() : map_self.abs_sub.z();
    std::vector<tripoint_rel_sm> submaps_with_vehicles;
    for( int gz = minz; gz <= maxz; ++gz ) {
        level_cache *const cache = map_self.get_cache_lazy( gz );
        if( cache == nullptr || cache->vehicle_list.empty() ) {
            continue;
        }
        submaps_with_vehicles.clear();
        for( vehicle *const this_vehicle : cache->vehicle_list ) {
            if( this_vehicle == nullptr ||
                ( !this_vehicle->has_fluid_tanks && this_vehicle->active_items.empty() &&
                  this_vehicle->item_processor_parts.empty() ) ) {
                continue;
            }
            const tripoint_bub_ms pos = this_vehicle->pos_bub( map_self );
            submaps_with_vehicles.emplace_back( pos.x() / SEEX, pos.y() / SEEY, pos.z() );
        }
        if( submaps_with_vehicles.empty() ) {
            continue;
        }
        if( submaps_with_vehicles.size() > 1U ) {
            std::sort( submaps_with_vehicles.begin(), submaps_with_vehicles.end(),
            []( const tripoint_rel_sm & a, const tripoint_rel_sm & b ) {
                if( a.x() != b.x() ) {
                    return a.x() < b.x();
                }
                if( a.y() != b.y() ) {
                    return a.y() < b.y();
                }
                return a.z() < b.z();
            } );
            submaps_with_vehicles.erase(
                std::unique( submaps_with_vehicles.begin(), submaps_with_vehicles.end() ),
                submaps_with_vehicles.end() );
        }
        for( const tripoint_rel_sm &local : submaps_with_vehicles ) {
            if( regions && !regions->owns( map_self, map_self.abs_sub.xy() + local ) ) {
                continue;
            }
            submap *const current_submap = map_self.get_submap_at_grid( local );
            if( current_submap == nullptr ) {
                debugmsg( "Tried to process items at (%d,%d,%d) but the submap is not loaded",
                          local.x(), local.y(), local.z() );
                continue;
            }
            // Vehicles first in case they get blown up and drop active items on the map.
            ccb::domains::maps::process_items_in_vehicles( map_self,  *current_submap );
        }
    }
    if( regions ) {
        // The usual active-submap index belongs to one view. A neighboring
        // view can activate items in shared storage without touching it.
        // Read the actual submaps in the same x, y, z order as that index.
        for( int x = 0; x < map_self.getmapsize(); ++x ) {
            for( int y = 0; y < map_self.getmapsize(); ++y ) {
                for( int z = minz; z <= maxz; ++z ) {
                    const tripoint_rel_sm local( x, y, z );
                    submap *const sm = map_self.get_submap_at_grid( local );
                    if( sm && !sm->active_items.empty() && regions->owns( map_self, map_self.abs_sub.xy() + local ) ) {
                        ccb::domains::maps::process_items_in_submap( map_self,  *sm, local );
                    }
                }
            }
        }
        return;
    }
    ccb::domains::maps::update_submaps_with_active_items( map_self );
    for( auto iter = map_self.indices().submaps_with_active_items.begin();
         iter != map_self.indices().submaps_with_active_items.end(); ) {
        tripoint_abs_sm const abs_pos = *iter;
        if( !map_self.inbounds( project_to<coords::ms>( abs_pos ) ) ) {
            iter = map_self.indices().submaps_with_active_items.erase( iter );
            continue;
        }
        const tripoint_rel_sm local_pos = abs_pos - map_self.abs_sub.xy();
        submap *const current_submap = map_self.get_submap_at_grid( local_pos );
        if( current_submap == nullptr ) {
            debugmsg( "Tried to process items at %s but the submap is not loaded",
                      local_pos.to_string() );
            ++iter;
            continue;
        }
        // TODO: fix point types
        ccb::domains::maps::process_items_in_submap( map_self,  *current_submap, local_pos );
        if( current_submap->active_items.empty() ) {
            iter = map_self.indices().submaps_with_active_items.erase( iter );
        } else {
            ++iter;
        }
    }
}


void ccb::domains::maps::process_items_in_submap( map &map_self, submap &current_submap,
        const tripoint_rel_sm &gridp, bool process_all )
{
    // Get a COPY of the active item list for this submap.
    // If more are added as a side effect of processing, they are ignored this turn.
    // If they are destroyed before processing, they don't get processed.
    std::vector<item_reference> active_items =
        process_all ? current_submap.active_items.get() : current_submap.active_items.get_for_processing();
    const point_bub_ms grid_offset( gridp.x() * SEEX, gridp.y() * SEEY );
    for( item_reference &active_item_ref : active_items ) {
        if( !active_item_ref.item_ref ) {
            // The item was destroyed, so skip it.
            continue;
        }

        const tripoint_bub_ms map_location = tripoint_bub_ms( grid_offset + active_item_ref.location,
                                             gridp.z() );
        const point_sm_ms sm_loc( active_item_ref.location.x(), active_item_ref.location.y() );
        const ter_id tid = current_submap.get_ter( sm_loc );
        const ter_t &ter = tid.obj();
        const furn_t &furn = current_submap.get_furn( sm_loc ).obj();

        if( furn.has_flag( ter_furn_flag::TFLAG_DONT_REMOVE_ROTTEN ) ) {
            // plants contain a seed item which must not be removed under any circumstances.
            // Lets not process it at all.
            continue;
        }
        // root cellars are special
        temperature_flag flag = temperature_flag::NORMAL;
        if( tid == ter_t_rootcellar ) {
            flag = temperature_flag::ROOT_CELLAR;
        }

        float spoil_multiplier = 1.0f;

        if( ter.has_flag( ter_furn_flag::TFLAG_NO_SPOIL ) ||
            furn.has_flag( ter_furn_flag::TFLAG_NO_SPOIL ) ) {
            spoil_multiplier = 0.0f;
        }

        bool furniture_is_sealed = ter.has_flag( ter_furn_flag::TFLAG_SEALED ) ||
                                   furn.has_flag( ter_furn_flag::TFLAG_SEALED );

        map_stack items = map_self.i_at( map_location );
        process_map_items( map_self, items, active_item_ref.item_ref, active_item_ref.parent,
                           map_location, active_item_ref.insulation(), flag,
                           spoil_multiplier * active_item_ref.spoil_multiplier(),
                           furniture_is_sealed || active_item_ref.has_watertight_container() );
    }
}


std::vector<item_reference> ccb::domains::maps::item_network_connections( map &map_self,
        vehicle *power_grid )
{
    std::vector<item_reference> result;
    ccb::domains::maps::update_submaps_with_active_items( map_self );
    for( const auto &iter : map_self.indices().submaps_with_active_items ) {
        tripoint_abs_sm const abs_pos = iter;
        // Shifting the bubble leaves old entries until process_items prunes
        // them. Appliance merging can run before that next processing pass.
        if( !map_self.inbounds( project_to<coords::ms>( abs_pos ) ) ) {
            continue;
        }
        const tripoint_rel_sm local_pos = abs_pos - map_self.abs_sub.xy();
        submap *const current_submap = map_self.get_submap_at_grid( local_pos );
        if( current_submap == nullptr ) {
            continue;
        }
        std::vector<item_reference> active_items = current_submap->active_items.get();
        for( item_reference &active_item_ref : active_items ) {
            if( !active_item_ref.item_ref ) {
                continue;
            }

            if( ccb::domains::items::has_link_data( *( active_item_ref.item_ref ) ) &&
                ccb::domains::items::link( *( active_item_ref.item_ref ) ).t_veh.get() == power_grid ) {
                result.emplace_back( active_item_ref );
            }
        }
    }

    return result;
}


void ccb::domains::maps::process_items_in_vehicles( map &map_self, submap &current_submap,
        bool process_all )
{
    // a copy, important if the vehicle list changes because a
    // vehicle got destroyed by a bomb (an active item!), this list
    // won't change, but veh_in_nonant will change.
    std::vector<vehicle *> vehicles;
    vehicles.reserve( current_submap.vehicles.size() );
    for( const auto &veh : current_submap.vehicles ) {
        vehicles.push_back( veh.get() );
    }
    for( vehicle *&cur_veh : vehicles ) {
        if( !current_submap.contains_vehicle( cur_veh ) ) {
            // vehicle not in the vehicle list of the nonant, has been
            // destroyed (or moved to another nonant?)
            // Can't be sure that it still exists, so skip it
            continue;
        }

        ccb::domains::maps::process_items_in_vehicle( map_self, *cur_veh, current_submap, process_all );
    }
}


void ccb::domains::maps::process_items_in_vehicle( map &map_self, vehicle &cur_veh,
        submap &current_submap, bool process_all )
{
    if( !cur_veh.has_fluid_tanks && cur_veh.active_items.empty() &&
        cur_veh.item_processor_parts.empty() ) {
        return;
    }
    const bool engine_heater_is_on = cur_veh.has_part( "E_HEATER", true ) && cur_veh.engine_on;
    for( const vpart_reference &vp : cur_veh.get_any_parts( VPFLAG_FLUIDTANK ) ) {
        vp.part().process_contents( map_self, vp.pos_bub( map_self ), engine_heater_is_on );
    }

    if( cur_veh.active_items.empty() && cur_veh.item_processor_parts.empty() ) {
        return;
    }
    const bool had_active_items = !cur_veh.active_items.empty();
    auto cargo_parts = cur_veh.get_parts_including_carried( VPFLAG_CARGO );
    if( !cur_veh.item_processor_parts.empty() ) {
        for( const vpart_reference &vp : cargo_parts ) {
            process_vehicle_items( cur_veh, vp.part_index(), map_self );
        }
    }

    if( !had_active_items ) {
        return;
    }
    cur_veh.cargo_light_cache_dirty = true;
    std::vector<item_reference> active_items =
        process_all ? cur_veh.active_items.get() : cur_veh.active_items.get_for_processing();
    for( item_reference &active_item_ref : active_items ) {
        if( empty( cargo_parts ) ) {
            return;
        } else if( !active_item_ref.item_ref ) {
            // The item was destroyed, so skip it.
            continue;
        }
        const auto it = std::find_if( begin( cargo_parts ),
        end( cargo_parts ), [&]( const vpart_reference & part ) {
            return active_item_ref.location == part.mount_pos() &&
                   active_item_ref.mount_level == part.part().mount_level;
        } );

        if( it == end( cargo_parts ) ) {
            continue; // Can't find a cargo part matching the active item.
        }
        const item &target = *active_item_ref.item_ref;
        // Find the cargo part and coordinates corresponding to the current active item.
        const vehicle_part &pt = it->part();
        const tripoint_bub_ms item_loc = it->pos_bub( map_self );
        vehicle_stack items = cur_veh.get_items( pt );
        float it_insulation = 1.0f;
        temperature_flag flag = temperature_flag::NORMAL;
        if( ccb::domains::items::has_temperature( target ) ||
            ccb::domains::items::is_food_container( target ) ) {
            const vpart_info &pti = pt.info();
            if( engine_heater_is_on ) {
                flag = temperature_flag::HEATER;
            }
            // some vehicle parts provide insulation, default is 1
            it_insulation = item::find_type( pti.base_item )->insulation_factor;

            if( pt.enabled && pti.has_flag( VPFLAG_FRIDGE ) ) {
                it_insulation = 1; // ignore fridge insulation if on
                flag = temperature_flag::FRIDGE;
            } else if( pt.enabled && pti.has_flag( VPFLAG_FREEZER ) ) {
                it_insulation = 1; // ignore freezer insulation if on
                flag = temperature_flag::FREEZER;
            } else if( pt.enabled && pti.has_flag( VPFLAG_HEATED_TANK ) ) {
                it_insulation = 1; // ignore tank insulation if on
                flag = temperature_flag::HEATER;
            }
        }
        bool in_tank = pt.info().has_flag( VPFLAG_FLUIDTANK );
        if( !process_map_items( map_self, items, active_item_ref.item_ref, active_item_ref.parent,
                                item_loc, it_insulation, flag,
                                active_item_ref.spoil_multiplier() *
                                pt.info().cargo_spoil_multiplier / 100.0f,
                                in_tank || active_item_ref.has_watertight_container() ) ) {
            // If the item was NOT destroyed, we can skip the remainder,
            // which handles fallout from the vehicle being damaged.
            continue;
        }

        // item does not exist anymore, might have been an exploding bomb,
        // check if the vehicle is still valid (does exist)
        if( !current_submap.contains_vehicle( &cur_veh ) ) {
            // Nope, vehicle is not in the vehicle list of the submap,
            // it might have moved to another submap (unlikely)
            // or be destroyed, anyway it does not need to be processed here
            return;
        }

        // Vehicle still valid, reload the list of cargo parts,
        // the list of cargo parts might have changed (imagine a part with
        // a low index has been removed by an explosion, all the other
        // parts would move up to fill the gap).
        cargo_parts = cur_veh.get_any_parts( VPFLAG_CARGO );
    }
}
