#include "domains/vehicles/vehicle_use_internal.h"
#include "domains/vehicles/vehicle_turret_control.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/vehicles/vehicle_harness.h"
#include "domains/vehicles/vehicle_electronics.h"
#include "domains/vehicles/vehicle_appliance.h"
#include "domains/vehicles/vehicle_water.h"
#include "domains/vehicles/vehicle_toolstation.h"
#include "domains/vehicles/vehicle_tool_use.h"
#include "domains/character/character_action_guard.h"
#include "domains/map/map_selector.h"
#include "sim/world/world_session_hooks.h"

#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/character/effect.h"
#include "domains/items/item_location.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "domains/game/action.h"
#include "activities/actor_defs_combat_tech.h"
#include "domains/map/clzones.h"
#include "domains/npc/faction.h"
#include "domains/systems/color.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/game/world_ops.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/items/game_inventory.h"
#include "domains/map/gates.h"
#include "domains/items/handle_liquid.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "sim/world/world_runtime.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/player_control.h"
#include "activities/player_activity.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/veh_utils.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/vehicles/vehicle_sleep.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/character/character.h"
#include "domains/vehicles/vehicle.h"
#include "domains/map/map.h"

/**
 * Opens an openable part at the specified index. If it's a multipart, opens
 * all attached parts as well.
 * @param part_index The index in the parts list of the part to open.
 */
void ccb::domains::vehicles::interaction::open( vehicle &veh_self,  map &here, int part_index )
{
    vehicle_part &vp = veh_self.part( part_index );
    if( !vp.info().has_flag( VPFLAG_OPENABLE ) ) {
        debugmsg( "Attempted to open non-openable part %d (%s) on a %s!", part_index, vp.name(),
                  veh_self.name );
    } else {
        ccb::domains::vehicles::interaction::open_or_close( veh_self,  here, part_index, true );
    }
}

/**
 * Closes an openable part at the specified index. If it's a multipart, closes
 * all attached parts as well.
 * @param part_index The index in the parts list of the part to close.
 */
void ccb::domains::vehicles::interaction::close( vehicle &veh_self,  map &here, int part_index )
{
    vehicle_part &vp = veh_self.part( part_index );
    if( !vp.info().has_flag( VPFLAG_OPENABLE ) ) {
        debugmsg( "Attempted to close non-closeable part %d (%s) on a %s!", part_index, vp.name(),
                  veh_self.name );
    } else {
        ccb::domains::vehicles::interaction::open_or_close( veh_self,  here, part_index, false );
    }
}

/**
 * Unlocks a lockable, closed part at the specified index. If it's a multipart, unlocks
 * all attached parts as well. Does not affect vehicle is_locked flag.
 * @param part_index The index in the parts list of the part to unlock.
 */
void ccb::domains::vehicles::interaction::unlock( vehicle &veh_self,  int part_index )
{
    vehicle_part &vp = veh_self.part( part_index );
    if( !vp.info().has_flag( "LOCKABLE_DOOR" ) ) {
        debugmsg( "Attempted to unlock non-lockable part %d (%s) on a %s!", part_index, vp.name(),
                  veh_self.name );
    } else {
        ccb::domains::vehicles::interaction::lock_or_unlock( veh_self,  part_index, false );
    }
}

/**
 * Locks a lockable, closed part at the specified index. If it's a multipart, locks
 * all attached parts as well. Does not affect vehicle is_locked flag.
 * @param part_index The index in the parts list of the part to lock.
 */
void ccb::domains::vehicles::interaction::lock( vehicle &veh_self,  int part_index )
{
    vehicle_part &vp = veh_self.part( part_index );
    if( !vp.info().has_flag( "LOCKABLE_DOOR" ) ) {
        debugmsg( "Attempted to lock non-lockable part %d (%s) on a %s!", part_index, vp.name(),
                  veh_self.name );
    } else if( vp.open ) {
        debugmsg( "Attempted to lock open part %d (%s) on a %s!", part_index, vp.name(), veh_self.name );
    } else {
        ccb::domains::vehicles::interaction::lock_or_unlock( veh_self,  part_index, true );
    }
}

namespace
{
bool is_door_part_chain_clear( const vehicle &veh_self, int partID, Character &who,
                               int pass_part, const creature_tracker *creatures )
{
    while( partID >= 0 ) {
        const tripoint_abs_ms part_pos = veh_self.abs_part_pos( veh_self.parts[partID] );
        // On 0.125-tile cabins a seated occupant can share the rounded 1m world tile
        // with an adjacent perimeter door mounted on a different sub-tile coordinate.
        const bool self_in_separate_seat = veh_self.is_subtile() && pass_part >= 0 &&
                                           veh_self.parts[pass_part].mount != veh_self.parts[partID].mount &&
                                           creatures != nullptr &&
                                           creatures->creature_at( part_pos ) == &who;
        if( !self_in_separate_seat && doors::check_mon_blocking_door( who, part_pos ) ) {
            return false;
        }
        if( veh_self.parts[partID].has_fake &&
            veh_self.parts[partID].fake_part_at < static_cast<int>( veh_self.parts.size() ) &&
            veh_self.parts[veh_self.parts[partID].fake_part_at].is_active_fake ) {
            partID = veh_self.parts[partID].fake_part_at;
        } else {
            partID = -1;
        }
    }
    return true;
}
} // namespace

bool ccb::domains::vehicles::interaction::can_close( vehicle &veh_self,  int part_index,
        Character &who )
{
    part_index = veh_self.get_non_fake_part( part_index );
    std::vector<std::vector<int>> openable_parts =
                                   ccb::domains::vehicles::topology::find_lines_of_parts( veh_self,  part_index, "OPENABLE" );
    if( openable_parts.empty() ) {
        std::vector<int> base_element;
        base_element.push_back( part_index );
        openable_parts.emplace_back( base_element );
    }
    const int pass_part = veh_self.is_subtile() ? veh_self.find_passenger_part( who ) : -1;
    const ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() :
            who.world();
    const creature_tracker *const creatures = wr != nullptr ? wr->creatures() : nullptr;
    for( const std::vector<int> &vec : openable_parts ) {
        for( const int partID : vec ) {
            if( !is_door_part_chain_clear( veh_self, partID, who, pass_part, creatures ) ) {
                return false;
            }
        }
    }
    return true;
}

void ccb::domains::vehicles::interaction::open_all_at( vehicle &veh_self,  map &here, int p )
{
    for( const int elem : veh_self.parts_at_relative( veh_self.parts[p].mount_pos3(), true, true ) ) {
        const vehicle_part &vp = veh_self.parts[elem];
        if( vp.info().has_flag( VPFLAG_OPENABLE ) && !vp.info().has_flag( "CABIN_WINDOW" ) ) {
            // Note that this will open multi-square and non-multipart parts in the tile. This
            // means that adjacent open multi-square openables can still have closed stuff
            // on same tile after this function returns
            ccb::domains::vehicles::interaction::open( veh_self,  here, elem );
        }
    }
}

namespace
{

std::string resolve_vehicle_open_close_variant( const ccb::sim::WorldRuntime *const wr,
        const std::string &sound_id, const vpart_info &vpi )
{
    const std::string id = vpi.id.str();
    if( wr == nullptr || sfx::has_exact_variant_sound( wr, sound_id, id ) ) {
        return id;
    }
    const auto try_sound = [&]( const std::string & candidate ) {
        return !candidate.empty() && sfx::has_exact_variant_sound( wr, sound_id, candidate );
    };
    static const std::array<std::pair<const char *, std::array<const char *, 4>>, 14> table = {{
            { "door_subtile", { "door", "door_internal", nullptr, nullptr } },
            { "door_subtile_opaque", { "door_opaque", "door", "door_internal", nullptr } },
            { "door_subtile_heavy", { "hddoor", "door", "door_internal", nullptr } },
            { "hdfrunk", { "hddoor_trunk", "door_trunk", "hatchback_trunk", "hdhatch" } },
            { "frunk", { "door_trunk", "hatchback_trunk", "hatch", nullptr } },
            { "xlfrunk", { "door_trunk", "hatchback_trunk", "hatch", nullptr } },
            { "hdhood", { "hddoor_trunk", "door_trunk", "hatchback_trunk", "hddoor" } },
            { "hood", { "door_trunk", "hatchback_trunk", "door", nullptr } },
            { "xlhood", { "door_trunk", "hatchback_trunk", "door", nullptr } },
            { "hatchback_trunk", { "door_trunk", "hatch", "door", nullptr } },
            { "door_wood", { "door", "door_internal", nullptr, nullptr } },
            { "door_wood_opaque", { "door_opaque", "door", "door_internal", nullptr } },
            { "cloth_flap_door", { "v_curtain", nullptr, nullptr, nullptr } },
            { "cloth_curtain_door", { "v_curtain", nullptr, nullptr, nullptr } },
        }
    };
    for( const auto &[key, fallbacks] : table ) {
        if( id == key ) {
            for( const char *fb : fallbacks ) {
                if( fb != nullptr && try_sound( fb ) ) {
                    return fb;
                }
            }
        }
    }
    for( const char *suffix : {
             "_5", "_7", "_glass"
         } ) {
        const std::string sfx( suffix );
        if( id.size() > sfx.size() && id.compare( id.size() - sfx.size(), sfx.size(), sfx ) == 0 ) {
            const std::string base = id.substr( 0, id.size() - sfx.size() );
            if( try_sound( base ) ) {
                return base;
            }
        }
    }
    if( vpi.has_flag( "CABIN_WINDOW" ) ) {
        return id;
    }
    if( vpi.has_flag( "ENGINE_HOOD" ) || vpi.has_flag( "LOCKABLE_CARGO" ) ) {
        for( const char *fb : {
                 "door_trunk", "hddoor_trunk", "hatch", "door"
             } ) {
            if( try_sound( fb ) ) {
                return fb;
            }
        }
    } else if( vpi.has_flag( "CURTAIN" ) ) {
        if( try_sound( "v_curtain" ) ) {
            return "v_curtain";
        }
    } else if( vpi.has_flag( "DOOR" ) ) {
        const char *preferred = vpi.has_flag( "OPAQUE" ) ? "door_opaque" : "door";
        if( try_sound( preferred ) ) {
            return preferred;
        }
        if( try_sound( "door" ) ) {
            return "door";
        }
    }
    return id;
}

} // namespace

/**
 * Opens or closes an openable part at the specified index based on the @opening value passed.
 * If it's a multipart, opens or closes all attached parts as well.
 * @param part_index The index in the parts list of the part to open or close.
 */
void ccb::domains::vehicles::interaction::open_or_close( vehicle &veh_self,  map &here,
        const int part_index, const bool opening )
{
    const auto part_open_or_close = [&]( const int parti, const bool opening ) {
        vehicle_part &prt = veh_self.parts.at( parti );
        // Opening a linked panel must never unlock another locked door.
        if( opening && prt.locked ) {
            return;
        }
        const auto set_open = [&]( vehicle_part & vp ) {
            vp.open = opening;
            const tripoint_bub_ms location = veh_self.bub_part_pos( here, vp );
            if( here.inbounds( location ) ) {
                here.set_transparency_cache_dirty( location );
                here.set_seen_cache_dirty( location );
            }
        };
        set_open( prt );
        if( prt.is_fake ) {
            set_open( veh_self.parts.at( prt.fake_part_to ) );
        } else if( prt.has_fake ) {
            set_open( veh_self.parts.at( prt.fake_part_at ) );
        }
    };
    //find_lines_of_parts() doesn't return the part_index we passed, so we set it on its own
    part_open_or_close( part_index, opening );
    veh_self.insides_dirty = true;
    if( veh_self.map_cache_revision < UINT64_MAX ) {
        ++veh_self.map_cache_revision;
    }
    ccb::domains::vehicles::sleep::wake_vehicle( here, veh_self );
    const tripoint_abs_ms part_location = veh_self.abs_part_pos( part_index );
    const ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() :
            here.world();
    const int dist = wr != nullptr ? rl_dist( wr->player().pos_abs(), part_location ) : 20;
    if( dist < 20 ) {
        const std::string sound_id = opening ? "vehicle_open" : "vehicle_close";
        const std::string variant = resolve_vehicle_open_close_variant(
                                        wr, sound_id, veh_self.parts[part_index].info() );
        sfx::play_variant_sound( wr, sound_id, variant, 100 - dist * 3 );
    }
    for( const std::vector<int> &vec : ccb::domains::vehicles::topology::find_lines_of_parts( veh_self,
            part_index, "OPENABLE" ) ) {
        for( const int &partID : vec ) {
            part_open_or_close( partID, opening );
        }
    }

    veh_self.coeff_air_changed = true;
    veh_self.coeff_air_dirty = true;
    ccb::domains::maps::on_vehicle_opening_changed( here,  veh_self, part_location );
}

/**
 * Locks or unlocks a lockable door part at the specified index based on the @locking value passed.
 * Part must have the OPENABLE and LOCKABLE_DOOR flags, and be closed.
 * If it's a multipart, locks or unlocks all attached parts as well.
 * @param part_index The index in the parts list of the part to lock or unlock.
 */
void ccb::domains::vehicles::interaction::lock_or_unlock( vehicle &veh_self,  const int part_index,
        const bool locking )
{
    const auto part_lock_or_unlock = [&]( const int parti, const bool locking ) {
        vehicle_part &prt = veh_self.parts.at( parti );
        prt.locked = locking;
        if( prt.is_fake ) {
            veh_self.parts.at( prt.fake_part_to ).locked = locking;
        } else if( prt.has_fake ) {
            veh_self.parts.at( prt.fake_part_at ).locked = locking;
        }
    };
    //find_lines_of_parts() doesn't return the part_index we passed, so we set it on its own
    part_lock_or_unlock( part_index, locking );
    for( const std::vector<int> &vec : ccb::domains::vehicles::topology::find_lines_of_parts( veh_self,
            part_index, "LOCKABLE_DOOR" ) ) {
        for( const int &partID : vec ) {
            part_lock_or_unlock( partID, locking );
        }
    }
}

void ccb::domains::vehicles::interaction::use_autoclave( vehicle &veh_self,  map &here, int p )
{
    if( ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() :
                                           here.world() ) {
        use_vehicle_appliance( wr->player(), here, veh_self, p );
    }
}

void ccb::domains::vehicles::interaction::use_washing_machine( vehicle &veh_self,  map &here,
        int p )
{
    if( ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() :
                                           here.world() ) {
        use_vehicle_appliance( wr->player(), here, veh_self, p );
    }
}

void ccb::domains::vehicles::interaction::use_dishwasher( vehicle &veh_self,  map &here, int p )
{
    if( ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() :
                                           here.world() ) {
        use_vehicle_appliance( wr->player(), here, veh_self, p );
    }
}

void ccb::domains::vehicles::interaction::use_mws( vehicle &veh_self,  map &here, int p )
{
    if( ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() :
                                           here.world() ) {
        use_vehicle_appliance( wr->player(), here, veh_self, p );
    }
}

void ccb::domains::vehicles::interaction::use_auto_cooker( vehicle &veh_self,  map &here, int p )
{
    if( ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() :
                                           here.world() ) {
        use_vehicle_appliance( wr->player(), here, veh_self, p );
    }
}

void ccb::domains::vehicles::interaction::use_auto_dryer( vehicle &veh_self, map &here, int p )
{
    if( ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() :
                                           here.world() ) {
        use_vehicle_appliance( wr->player(), here, veh_self, p );
    }
}

void ccb::domains::vehicles::interaction::use_nl_boiler( vehicle &veh_self,  map &here, int p )
{
    if( ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() :
                                           here.world() ) {
        use_vehicle_appliance( wr->player(), here, veh_self, p );
    }
}

void ccb::domains::vehicles::interaction::use_monster_capture( vehicle &veh_self,  int part,
        map *here, const tripoint_bub_ms &pos )
{
    ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() :
                                       ( here != nullptr ? here->world() : nullptr );
    if( wr == nullptr || veh_self.parts[part].is_broken() || veh_self.parts[part].removed ) {
        return;
    }
    item base = item( veh_self.parts[part].get_base() );
    // TODO: Use map aware invoke when available
    base.type->invoke( &wr->u(), base, pos );
    if( base.has_var( "contained_name" ) ) {
        veh_self.parts[part].set_flag( vp_flag::animal_flag );
    } else {
        veh_self.parts[part].remove_flag( vp_flag::animal_flag );
    }
    veh_self.parts[part].set_base( std::move( base ) );
    ccb::domains::vehicles::kinematics::invalidate_mass( veh_self );
}

static void place_carried_furniture( map &here, vehicle_part &part )
{
    static const std::string item_var_string = "tied_down_furniture";
    furn_str_id tied_down_furniture( part.get_base().get_var( item_var_string ) );
    if( !tied_down_furniture.is_valid() ) {
        debugmsg( "Invalid stored furniture %s", tied_down_furniture.str() );
        item base_copy( part.get_base() );
        base_copy.erase_var( item_var_string ); // to prevent bricking the item
        part.set_base( std::move( base_copy ) );
        return;
    }

    const std::function<bool( const tripoint_bub_ms & )> tile_without_furniture_obstruction =
    [&here]( const tripoint_bub_ms & target ) {
        // target does not have furniture or any vehicle part
        // TODO: Where else can't we place a new furniture? There must be a common function for this
        if( !here.has_furn( target ) && !here.veh_at( target ) ) {
            return true;
        }
        return false;
    };

    // doesn't actually display for choose_adjacent_highlight since we don't allow auto selection
    std::string fail_msg =
        _( "Can't put furniture there.  There is a vehicle or another furniture in the way." );

    const std::optional<ccb::protocol::world_coord> selected_tile =
        ccb::sim::prompts::choose_adjacent_highlight_pred( here,
                string_format( _( "Select where to place the %s." ), tied_down_furniture->name() ),
                fail_msg,
    [&tile_without_furniture_obstruction]( const ccb::protocol::world_coord c ) {
        return tile_without_furniture_obstruction( tripoint_bub_ms( c.x, c.y, c.z ) );
    }, false, false );

    if( selected_tile ) {
        part.unload_furniture( here, tripoint_bub_ms( selected_tile->x, selected_tile->y,
                               selected_tile->z ) );
    } else {
        ccb::sim::messages::push( here.world(),  fail_msg ); // user cancelled or picked invalid tile
    }
}

static void pickup_furniture_for_carry( map &here, vehicle_part &part )
{
    const std::optional<ccb::protocol::world_coord> selected_tile =
        ccb::sim::prompts::choose_adjacent_highlight_pred( here,
                _( "Select a furniture to load into the vehicle." ),
                _( "No adjacent furniture." ),
    [&here]( const ccb::protocol::world_coord c ) {
        return here.has_furn( tripoint_bub_ms( c.x, c.y, c.z ) );
    }, false, true );

    if( !selected_tile ) {
        return; // no adjacent furniture (they got msg) or they cancelled on purpose, so just return
    }

    const tripoint_bub_ms tile_bub( selected_tile->x, selected_tile->y, selected_tile->z );
    const furn_str_id picked_up_furn = here.furn( tile_bub )->id;

    if( here.world() == nullptr ) {
        return;
    }
    const Character &you = here.world()->player();
    // FURNITURE_LIFT_ASSIST gives 5 bonus strength for the lift check
    const int part_lifting_bonus = part.info().has_flag( "FURNITURE_LIFT_ASSIST" ) ? 5 : 0;
    const int lifting_str_available = ccb::domains::character::get_lift_str(
                                          you ) + ccb::domains::character::get_lift_assist( you ) + part_lifting_bonus;

    // This handles cranes, the actual "LIFT" quality, and all that. Sure, you can boom crane a freezer onto the back of a truck. Why not.
    const bool crane_lift = ccb::domains::character::best_nearby_lifting_assist(
                                you ) >= picked_up_furn->mass;

    if( picked_up_furn->move_str_req < 0 ) {
        ccb::sim::messages::push( you.world(),  _( "That furniture can't be moved." ) );
        return;
    } else if( !crane_lift && picked_up_furn->move_str_req > lifting_str_available ) {
        if( ccb::domains::character::get_lift_assist( you ) > 0 ) {
            ccb::sim::messages::push( you.world(),
                                      string_format( _( "Even working together, you are unable to lift the %s." ),
                                              picked_up_furn->name() ) );
        } else {
            ccb::sim::messages::push( you.world(),
                                      string_format( _( "You aren't able to lift the %s on your own." ),
                                              picked_up_furn->name() ) );
        }
        return;
    }

    part.load_furniture( here, tile_bub );
}

void ccb::domains::vehicles::interaction::use_tiedown_furniture( vehicle &veh_self,  int part,
        map *here, const tripoint_bub_ms & )
{
    if( !here ) {
        // should never happen!
        debugmsg( "vehicle::use_tiedown_furniture() called without a map pointer, please report this error" );
        return;
    }

    if( veh_self.parts[part].is_broken() || veh_self.parts[part].removed ) {
        ccb::sim::messages::push( ( here != nullptr ? here->world() : nullptr ),
                                  _( "The %s is broken and cannot be used." ), veh_self.parts[part].name() );
        return;
    }


    const bool will_unload_furniture = veh_self.parts[part].get_base().has_var( "tied_down_furniture" );

    if( !veh_self.get_items( veh_self.parts[part] ).empty() && !will_unload_furniture ) {
        ccb::sim::messages::push( ( here != nullptr ? here->world() : nullptr ),  m_warning,
                                  _( "Can't store furniture while there are items in the way." ) );
        return;
    }

    if( will_unload_furniture ) {
        place_carried_furniture( *here, veh_self.parts[part] );
    } else {
        pickup_furniture_for_carry( *here, veh_self.parts[part] );
    }

    ccb::domains::vehicles::kinematics::invalidate_mass( veh_self );
}

void ccb::domains::vehicles::interaction::use_harness( vehicle &veh_self,  int part, map *here,
        const tripoint_bub_ms &pos )
{
    if( !here || part < 0 || part >= veh_self.part_count() ) {
        debugmsg( "use_harness called on invalid part" );
        return;
    }
    ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() : here->world();
    if( wr == nullptr ) {
        return;
    }
    Character &who = wr->player();
    if( auto choice = query_vehicle_harness( who, *here, veh_self, here->get_abs( pos ),
                      veh_self.parts[part].get_base().uid().get_value() ) ) {
        if( wr->mp_hooks() == nullptr ||
            !wr->mp_hooks()->client_vehicle_control( *wr, *choice ) ) {
            execute_vehicle_control( who, *here, *choice );
        }
    }
}

void ccb::domains::vehicles::interaction::build_bike_rack_menu( vehicle &veh_self,  map &here,
        veh_menu &menu, int part )
{
    // prevent racking two vehicles with same name on single vehicle
    // @returns true if vehicle already has a vehicle with this name racked
    const auto has_veh_name_racked = [&veh_self]( const std::string & name ) {
        for( const vpart_reference &vpr : veh_self.get_any_parts( "BIKE_RACK_VEH" ) ) {
            for( const vehicle::unrackable_vehicle &unrackable :
                 ccb::domains::vehicles::topology::find_vehicles_to_unrack( veh_self,  vpr.part_index() ) ) {
                if( unrackable.name == name ) {
                    return true;
                }
            }
        }
        return false;
    };

    menu.desc_lines_hint = std::max( 1, menu.desc_lines_hint );
    bool has_rack_actions = false;

    for( const vehicle::rackable_vehicle &rackable :
         ccb::domains::vehicles::topology::find_vehicles_to_rack( veh_self,  &here,  part ) ) {
        const bool has_this_name_racked = has_veh_name_racked( rackable.name );

        menu.add( string_format( _( "Attach the %s to the rack" ), rackable.name ) )
        .desc( has_this_name_racked
               ? string_format( _( "This vehicle already has '%s' racked.  "
                                   "Please rename before racking." ), rackable.name )
               : "" )
        .enable( !has_this_name_racked )
        .hotkey_auto()
        .skip_locked_check()
        .on_submit( [&veh_self, &here, rackable] {
            if( ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() : here.world() )
            {
                bikerack_racking_activity_actor rack( veh_self, *rackable.veh, rackable.racks );
                wr->player().assign_activity( rack );
            }
        } );

        has_rack_actions = true;
    }

    for( const vehicle::unrackable_vehicle &unrackable :
         ccb::domains::vehicles::topology::find_vehicles_to_unrack( veh_self,
                 part, /*only_healthy=*/ false ) ) {
        menu.add( string_format( _( "Remove the %s from the rack" ), unrackable.name ) )
        .hotkey_auto()
        .skip_locked_check()
        .on_submit( [&veh_self, &here, unrackable] {
            if( ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() : here.world() )
            {
                bikerack_unracking_activity_actor unrack( veh_self, unrackable.parts, unrackable.racks );
                wr->player().assign_activity( unrack );
            }
        } );

        has_rack_actions = true;
    }

    if( !has_rack_actions ) {
        menu.add( _( "Bike rack is empty" ) )
        .desc( _( "Nothing to take off or put on the rack is nearby." ) )
        .enable( false )
        .skip_locked_check();
    }
}
