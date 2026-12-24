#include "activities/activity_actor.h"
#include "activities/actor_defs_common.h"
#include "activities/actor_defs_wait_service.h"

#include <cmath>
#include <cstddef>
#include <set>
#include <sstream>
#include <stdexcept>
#include <unordered_set>

#include "domains/systems/cata_utility.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/enums.h"
#include "domains/npc/faction.h"
#include "domains/items/item_group.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/map/map.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/messages.h"
#include "activities/player_activity.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/calendar.h"
#include "domains/systems/translations.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/vehicles/vehicle_work_types.h"
#include "domains/character/character.h"
#include "domains/npc/npc.h"
#include "domains/vehicles/vehicle.h"

static const efftype_id effect_currently_busy( "currently_busy" );
static const furn_str_id furn_f_counter( "f_counter" );
static const vpart_location_id vpart_location_structure( "structure" );
static const zone_type_id zone_type_VEHICLE_SERVICE_OUTPUT( "VEHICLE_SERVICE_OUTPUT" );

namespace
{
map &target_map( const Creature &who )
{
    if( who.world() == nullptr ) {
        throw std::logic_error( "Activity character has no bound WorldRuntime" );
    }
    return who.world()->current_map();
}
} // namespace

void vehicle_part_repair_service_activity_actor::start( player_activity &act, Character &who )
{
    wait_activity_actor::start( act, who );
    act.index = mechanic_id.get_value();
}

static bool vehicle_service_part_needs_repair( const vehicle_part &part )
{
    return !part.removed && !part.is_fake && part.max_damage() > 0 &&
           ( part.damage() > 0 || part.degradation() > 0 || !part.faults().empty() );
}

static void restore_vehicle_service_part( vehicle_part &part )
{
    item restored_base( part.get_base() );
    restored_base.faults.clear();
    restored_base.set_degradation( 0 );
    ccb::domains::items::force_set_damage( restored_base,  0 );
    part.set_base( std::move( restored_base ) );
}

void vehicle_part_repair_service_activity_actor::settle_failed_part_order( Character &who,
        const std::string &status )
{
    npc *mechanic = ( who.world() != nullptr && who.world()->creatures() != nullptr ) ?
                    who.world()->creatures()->find_npc( mechanic_id ) : nullptr;
    if( mechanic != nullptr ) {
        if( paid_cost > 0 ) {
            mechanic->op_of_u.owed += paid_cost;
        }
        mechanic->set_value( "vehicle_part_service_status", status );
        mechanic->remove_effect( effect_currently_busy );
    }
}

void vehicle_part_repair_service_activity_actor::finish( player_activity &act, Character &who )
{
    npc *mechanic = ( who.world() != nullptr && who.world()->creatures() != nullptr ) ?
                    who.world()->creatures()->find_npc( mechanic_id ) : nullptr;
    if( full_vehicle && mechanic != nullptr ) {
        talk_function::finish_vehicle_full_repair( *mechanic );
    } else if( full_vehicle ) {
        who.add_msg_if_player( m_bad,
                               _( "The mechanic is no longer available, so the vehicle part was not repaired." ) );
    } else {
        map &here = target_map( who );
        const optional_vpart_position ovp = here.veh_at( vehicle_pos );
        vehicle *target = ovp ? &ovp->vehicle() : nullptr;
        const diag_value *marker = target ? target->maybe_get_value( "vehicle_part_repair_target" ) :
                                   nullptr;
        Character *u = who.world() != nullptr ? who.world()->primary_avatar() : nullptr;
        const bool valid_target = target != nullptr && target->pos_abs() == vehicle_pos &&
                                  u != nullptr &&
                                  marker != nullptr && marker->is_str() && marker->str() == "yes" &&
                                  target->is_owned_by( *u ) &&
                                  !target->player_in_control( here, *u ) &&
                                  talk_function::vehicle_service_state_snapshot( *target ) == vehicle_snapshot;
        const bool valid_part = valid_target && part_index >= 0 && part_index < target->part_count() &&
                                vehicle_service_part_needs_repair( target->part( part_index ) );
        if( !valid_part ) {
            settle_failed_part_order( who, "invalidated" );
            who.add_msg_if_player( m_bad,
                                   _( "The selected vehicle part changed while repairs were underway.  "
                                      "The order was canceled and fully credited." ) );
            act.set_to_null();
            return;
        }

        const std::string part_name = target->part( part_index ).name();
        const std::string vehicle_name = target->name;
        restore_vehicle_service_part( target->part( part_index ) );
        target->refresh();
        if( mechanic != nullptr ) {
            mechanic->set_value( "vehicle_part_service_status", "complete" );
            mechanic->remove_effect( effect_currently_busy );
            who.add_msg_if_player( m_good, _( "%1$s completely repairs the %2$s's %3$s." ),
                                   mechanic->get_name(), vehicle_name, part_name );
        } else {
            who.add_msg_if_player( m_good, _( "The %1$s's %2$s is completely repaired." ),
                                   vehicle_name, part_name );
        }
    }
    act.set_to_null();
}

void vehicle_part_repair_service_activity_actor::canceled( player_activity &, Character &who )
{
    npc *mechanic = ( who.world() != nullptr && who.world()->creatures() != nullptr ) ?
                    who.world()->creatures()->find_npc( mechanic_id ) : nullptr;
    if( full_vehicle && mechanic != nullptr ) {
        talk_function::cancel_vehicle_full_repair( *mechanic );
    } else if( full_vehicle ) {
        who.add_msg_if_player( m_bad,
                               _( "The mechanic is no longer available, so the repair service could not be settled." ) );
    } else {
        settle_failed_part_order( who, "cancelled" );
        who.add_msg_if_player( m_info,
                               _( "The vehicle repair is canceled and the order is fully credited." ) );
    }
}

void vehicle_part_repair_service_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "mechanic_id", mechanic_id );
    jsout.member( "repair_time", initial_wait_time );
    jsout.member( "full_vehicle", full_vehicle );
    jsout.member( "vehicle_pos", vehicle_pos );
    jsout.member( "vehicle_snapshot", vehicle_snapshot );
    jsout.member( "part_index", part_index );
    jsout.member( "paid_cost", paid_cost );
    jsout.end_object();
}

std::unique_ptr<activity_actor> vehicle_part_repair_service_activity_actor::deserialize(
    JsonValue &jsin )
{
    vehicle_part_repair_service_activity_actor actor;
    JsonObject data = jsin.get_object();
    data.read( "mechanic_id", actor.mechanic_id );
    data.read( "repair_time", actor.initial_wait_time );
    data.read( "full_vehicle", actor.full_vehicle );
    data.read( "vehicle_pos", actor.vehicle_pos );
    data.read( "vehicle_snapshot", actor.vehicle_snapshot );
    data.read( "part_index", actor.part_index );
    data.read( "paid_cost", actor.paid_cost );
    return actor.clone();
}

void vehicle_part_install_service_activity_actor::start( player_activity &act, Character &who )
{
    wait_activity_actor::start( act, who );
    act.index = mechanic_id.get_value();
}

bool vehicle_part_install_service_activity_actor::can_install_order( map &here,
        const vehicle &target, const vpart_id &part_id,
        const std::vector<vehicle_part_install_service_entry> &entries )
{
    if( !part_id.is_valid() || entries.empty() ) {
        return false;
    }
    if( entries.size() == 1 ) {
        const vehicle_part_install_service_entry &entry = entries.front();
        return !entry.reserved_part.is_null() &&
               entry.reserved_part.typeId() == part_id->base_item &&
               !vehicle_service_installation_position_denial( here, target, entry.mount,
                       part_id.obj(), entry.mount_level ) &&
               !vehicle_service_installation_denial( target, entry.mount, part_id.obj(),
                       entry.mount_level );
    }

    std::vector<vehicle_part> preview_parts;
    for( const vpart_reference &part : target.get_all_parts() ) {
        if( !part.part().removed && !part.part().is_fake ) {
            preview_parts.push_back( part.part() );
        }
    }
    std::ostringstream buffer;
    JsonOut jsout( buffer );
    jsout.write( preview_parts );
    vehicle preview{ vproto_id() };
    preview.deserialize_parts( json_loader::from_string( buffer.str() ).get_array() );
    preview.refresh();
    // Validation must not play engine startup sounds when a smart controller is enabled.
    preview.engine_on = true;
    // Installing on a preview can remove fake parts from map caches.  Keep those
    // changes on a separate unloaded map, away from the customer's vehicle.
    tinymap preview_map( here.world() );
    for( const vehicle_part_install_service_entry &entry : entries ) {
        if( entry.reserved_part.is_null() || entry.reserved_part.typeId() != part_id->base_item ) {
            return false;
        }
        if( vehicle_service_installation_position_denial( here, target, entry.mount,
                part_id.obj(), entry.mount_level ) ) {
            return false;
        }
        if( vehicle_service_installation_denial( preview, entry.mount, part_id.obj(),
                entry.mount_level ) ) {
            return false;
        }
        if( ccb::domains::vehicles::topology::install_part( preview,  *preview_map.cast_to_map(),
                tripoint_rel_ms( entry.mount, entry.mount_level ), part_id,
                item( entry.reserved_part ) ) < 0 ) {
            return false;
        }
    }
    return true;
}

void vehicle_part_install_service_activity_actor::settle_failed_order( Character &who,
        const std::string &status )
{
    if( settled ) {
        return;
    }
    settled = true;
    npc *mechanic = ( who.world() != nullptr && who.world()->creatures() != nullptr ) ?
                    who.world()->creatures()->find_npc( mechanic_id ) : nullptr;
    for( vehicle_part_install_service_entry &entry : entries ) {
        if( mechanic != nullptr ) {
            if( entry.paid_cost > 0 ) {
                mechanic->op_of_u.owed += entry.paid_cost;
            }
            if( !entry.reserved_part.is_null() ) {
                if( entry.supplied_by_mechanic ) {
                    entry.reserved_part.set_owner( *mechanic );
                    bool returned_to_shop = false;
                    if( mechanic->is_shopkeeper() && who.world() != nullptr &&
                        who.world()->zones() != nullptr ) {
                        zone_manager &zones = *who.world()->zones();
                        const std::unordered_set<tripoint_bub_ms> shop_tiles =
                            zones.get_point_set_loot( mechanic->pos_abs(), pickup_range,
                                                      mechanic->get_fac_id() );
                        if( !shop_tiles.empty() ) {
                            target_map( *mechanic ).add_item_or_charges( *shop_tiles.begin(), entry.reserved_part );
                            returned_to_shop = true;
                        }
                    }
                    if( !returned_to_shop ) {
                        mechanic->i_add( entry.reserved_part );
                    }
                } else {
                    who.i_add_or_drop( entry.reserved_part );
                }
            }
        } else if( !entry.reserved_part.is_null() ) {
            who.i_add_or_drop( entry.reserved_part );
        }
    }
    entries.clear();
    if( mechanic != nullptr ) {
        mechanic->set_value( "vehicle_part_service_status", status );
        mechanic->remove_effect( effect_currently_busy );
    }
}

void vehicle_part_install_service_activity_actor::finish( player_activity &act, Character &who )
{
    if( settled ) {
        act.set_to_null();
        return;
    }
    map &here = target_map( who );
    const optional_vpart_position ovp = here.veh_at( vehicle_pos );
    vehicle *target = ovp ? &ovp->vehicle() : nullptr;
    const diag_value *marker = target ? target->maybe_get_value( "vehicle_part_repair_target" ) :
                               nullptr;
    Character *u = who.world() != nullptr ? who.world()->primary_avatar() : nullptr;
    const bool valid_target = target != nullptr && target->pos_abs() == vehicle_pos &&
                              u != nullptr &&
                              marker != nullptr && marker->is_str() && marker->str() == "yes" &&
                              target->is_owned_by( *u ) &&
                              !target->player_in_control( here, *u ) &&
                              talk_function::vehicle_service_state_snapshot( *target ) == vehicle_snapshot;
    if( !valid_target || !can_install_order( here, *target, part_id, entries ) ) {
        settle_failed_order( who, "invalidated" );
        who.add_msg_if_player( m_bad,
                               _( "The vehicle changed while the installation was underway.  "
                                  "The order was canceled and fully credited." ) );
        act.set_to_null();
        return;
    }

    // Track installed parts even after the complete order passed validation.
    // A failed install must never leave installed copies of refunded components.
    std::vector<int> installed_indices;
    const bool original_engine_on = target->engine_on;
    for( const vehicle_part_install_service_entry &entry : entries ) {
        vehicle_part installed( part_id, item( entry.reserved_part ) );
        if( part_id->variants.count( variant ) > 0 ) {
            installed.variant = variant;
        }
        installed.direction = units::from_degrees( direction_degrees );
        const tripoint_rel_ms mount( entry.mount, entry.mount_level );
        const int index = ccb::domains::vehicles::topology::install_part( *( target ),  here, mount,
                          std::move( installed ) );
        if( index < 0 ) {
            for( const int installed_index : installed_indices ) {
                target->part( installed_index ).removed = true;
            }
            ccb::domains::vehicles::topology::part_removal_cleanup( *( target ),  here );
            target->engine_on = original_engine_on;
            target->recalculate_enchantment_cache();
            settle_failed_order( who, "invalidated" );
            who.add_msg_if_player( m_bad,
                                   _( "The vehicle parts could not be installed.  The order was fully credited." ) );
            act.set_to_null();
            return;
        }
        installed_indices.push_back( index );
    }

    const int installed_count = entries.size();
    entries.clear();
    settled = true;
    if( disable_flyable ) {
        ccb::domains::vehicles::kinematics::set_flyable( *( target ),  false );
    }
    ccb::domains::maps::add_vehicle_to_cache( here,  target );
    if( npc *mechanic = ( who.world() != nullptr && who.world()->creatures() != nullptr ) ?
                        who.world()->creatures()->find_npc( mechanic_id ) : nullptr ) {
        mechanic->set_value( "vehicle_part_service_status", "complete" );
        mechanic->remove_effect( effect_currently_busy );
        who.add_msg_if_player( m_good,
                               _( "%1$s installs %2$d × %3$s into the %4$s." ),
                               mechanic->get_name(), installed_count, part_id->name(), target->name );
    } else {
        who.add_msg_if_player( m_good, _( "%1$d × %2$s installed into the %3$s." ),
                               installed_count, part_id->name(), target->name );
    }
    act.set_to_null();
}

void vehicle_part_install_service_activity_actor::canceled( player_activity &, Character &who )
{
    if( settled ) {
        return;
    }
    settle_failed_order( who, "cancelled" );
    who.add_msg_if_player( m_info,
                           _( "The vehicle installation is canceled and the order is fully credited." ) );
}

void vehicle_part_install_service_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "mechanic_id", mechanic_id );
    jsout.member( "install_time", initial_wait_time );
    jsout.member( "vehicle_pos", vehicle_pos );
    jsout.member( "vehicle_snapshot", vehicle_snapshot );
    jsout.member( "part_id", part_id );
    jsout.member( "entries" );
    jsout.start_array();
    for( const vehicle_part_install_service_entry &entry : entries ) {
        jsout.start_object();
        jsout.member( "mount", entry.mount );
        jsout.member( "mount_level", entry.mount_level );
        jsout.member( "reserved_part", entry.reserved_part );
        jsout.member( "supplied_by_mechanic", entry.supplied_by_mechanic );
        jsout.member( "paid_cost", entry.paid_cost );
        jsout.end_object();
    }
    jsout.end_array();
    jsout.member( "variant", variant );
    jsout.member( "direction_degrees", direction_degrees );
    jsout.member( "disable_flyable", disable_flyable );
    jsout.member( "settled", settled );
    jsout.end_object();
}

std::unique_ptr<activity_actor> vehicle_part_install_service_activity_actor::deserialize(
    JsonValue &jsin )
{
    vehicle_part_install_service_activity_actor actor;
    JsonObject data = jsin.get_object();
    data.read( "mechanic_id", actor.mechanic_id );
    data.read( "install_time", actor.initial_wait_time );
    data.read( "vehicle_pos", actor.vehicle_pos );
    data.read( "vehicle_snapshot", actor.vehicle_snapshot );
    data.read( "part_id", actor.part_id );
    const auto read_entry = [&actor]( const JsonObject & entry_data ) {
        vehicle_part_install_service_entry entry;
        entry_data.read( "mount", entry.mount );
        entry_data.read( "mount_level", entry.mount_level );
        entry_data.read( "reserved_part", entry.reserved_part );
        entry_data.read( "supplied_by_mechanic", entry.supplied_by_mechanic );
        entry_data.read( "paid_cost", entry.paid_cost );
        actor.entries.push_back( std::move( entry ) );
    };
    if( data.has_array( "entries" ) ) {
        for( const JsonObject entry : data.get_array( "entries" ) ) {
            read_entry( entry );
        }
    } else {
        // Old saves contain one reserved part at the top level.
        read_entry( data );
    }
    data.read( "variant", actor.variant );
    data.read( "direction_degrees", actor.direction_degrees );
    data.read( "disable_flyable", actor.disable_flyable );
    data.read( "settled", actor.settled );
    return actor.clone();
}

namespace
{
class vehicle_service_remove_handler : public DefaultRemovePartHandler
{
    public:
        using DefaultRemovePartHandler::DefaultRemovePartHandler;
        void add_item_or_charges( map *, const tripoint_bub_ms &, item, bool ) override {
            // Outputs are captured before removal and placed on the service counter afterwards.
        }
};

void collect_vehicle_service_removal_side_outputs( map &here, vehicle &veh, const int part_index,
        const bool include_base, std::vector<item> &outputs, std::set<int> &affected_parts )
{
    if( part_index < 0 || part_index >= veh.part_count() ||
        !affected_parts.insert( part_index ).second ) {
        return;
    }
    vehicle_part &part = veh.part( part_index );
    if( part.removed || part.is_fake ) {
        return;
    }
    if( include_base ) {
        outputs.push_back( ccb::domains::vehicles::topology::part_to_item( veh,  here, part ) );
    }
    const std::vector<item> &tools = veh.get_tools( part );
    outputs.insert( outputs.end(), tools.begin(), tools.end() );
    vehicle_stack contents = veh.get_items( part );
    outputs.insert( outputs.end(), contents.begin(), contents.end() );

    const auto collect_dependent = [&]( const std::string & parent_flag,
    const std::string & child_flag ) {
        if( !part.info().has_flag( parent_flag ) ) {
            return;
        }
        const int dependent = veh.part_with_feature( part.mount, child_flag, false );
        if( dependent >= 0 ) {
            collect_vehicle_service_removal_side_outputs( here, veh, dependent, true,
                    outputs, affected_parts );
        }
    };
    collect_dependent( "WINDOW", "CURTAIN" );
    collect_dependent( "SEAT", "SEATBELT" );
    collect_dependent( "BATTERY_MOUNT", "NEEDS_BATTERY_MOUNT" );
    collect_dependent( "HANDHELD_BATTERY_MOUNT", "NEEDS_HANDHELD_BATTERY_MOUNT" );
}
} // namespace

void vehicle_part_remove_service_activity_actor::start( player_activity &act, Character &who )
{
    wait_activity_actor::start( act, who );
    act.index = mechanic_id.get_value();
}

void vehicle_part_remove_service_activity_actor::settle_failed_order( Character &who,
        const std::string &status )
{
    if( npc *mechanic = ( who.world() != nullptr && who.world()->creatures() != nullptr ) ?
                        who.world()->creatures()->find_npc( mechanic_id ) : nullptr ) {
        if( paid_cost > 0 ) {
            mechanic->op_of_u.owed += paid_cost;
        }
        mechanic->set_value( "vehicle_part_service_status", status );
        mechanic->remove_effect( effect_currently_busy );
    }
}

void vehicle_part_remove_service_activity_actor::finish( player_activity &act, Character &who )
{
    map &here = target_map( who );
    npc *mechanic = ( who.world() != nullptr && who.world()->creatures() != nullptr ) ?
                    who.world()->creatures()->find_npc( mechanic_id ) : nullptr;
    const optional_vpart_position ovp = here.veh_at( vehicle_pos );
    vehicle *target = ovp ? &ovp->vehicle() : nullptr;
    const diag_value *marker = target ? target->maybe_get_value( "vehicle_part_repair_target" ) :
                               nullptr;
    Character *player_character = who.world() != nullptr ? who.world()->primary_avatar() : nullptr;
    const bool valid_target = target != nullptr && target->pos_abs() == vehicle_pos &&
                              player_character != nullptr &&
                              marker != nullptr && marker->is_str() && marker->str() == "yes" &&
                              target->is_owned_by( *player_character ) &&
                              !target->player_in_control( here, *player_character ) &&
                              talk_function::vehicle_service_state_snapshot( *target ) == vehicle_snapshot;
    const bool valid_part = valid_target && part_index >= 0 && part_index < target->part_count() &&
                            !vehicle_service_removal_denial( *target, part_index );
    const faction_id mechanic_faction = mechanic != nullptr ? mechanic->get_fac_id() : faction_id();
    const tripoint_bub_ms output_bub = here.get_bub( output_pos );
    const bool valid_output = mechanic != nullptr && here.inbounds( output_bub ) &&
                              here.furn( output_bub ) == furn_f_counter &&
                              who.world() != nullptr && who.world()->zones() != nullptr &&
                              who.world()->zones()->has( zone_type_VEHICLE_SERVICE_OUTPUT,
                                      output_pos, mechanic_faction );
    if( !valid_part || !valid_output ) {
        settle_failed_order( who, "invalidated" );
        who.add_msg_if_player( m_bad,
                               _( "The vehicle or service counter changed while removal was underway.  "
                                  "The order was canceled and fully credited." ) );
        act.set_to_null();
        return;
    }

    vehicle_part &part = target->part( part_index );
    const vpart_info &info = part.info();
    const bool broken = part.is_broken();
    const bool smash_remove = info.has_flag( "SMASH_REMOVE" );
    std::vector<item> outputs;
    std::set<int> affected_parts;
    collect_vehicle_service_removal_side_outputs( here, *target, part_index, false,
            outputs, affected_parts );
    if( broken || smash_remove ) {
        item_group::ItemList pieces = part.pieces_for_broken_part( calendar::now( here.world() ) );
        outputs.insert( outputs.end(), pieces.begin(), pieces.end() );
    } else {
        outputs.push_back( ccb::domains::vehicles::topology::removed_part( *( target ),  here, part ) );
        const double component_success_chance = std::pow( 0.8, part.damage_level() );
        const double charges_min = std::clamp( component_success_chance, 0.0, 1.0 );
        const double charges_max = std::clamp( component_success_chance + 0.1, 0.0, 1.0 );
        for( item salvage : part.get_salvageable( calendar::now( here.world() ) ) ) {
            if( salvage.count_by_charges() ) {
                salvage.charges *= rng_float( who.world(),  charges_min, charges_max );
                if( salvage.charges > 0 ) {
                    outputs.push_back( std::move( salvage ) );
                }
            } else if( component_success_chance > rng_float( who.world(),  0.0, 1.0 ) ) {
                outputs.push_back( std::move( salvage ) );
            }
        }
    }

    const map_stack counter_items = here.i_at( output_bub );
    units::volume output_volume = 0_ml;
    for( const item &output : outputs ) {
        output_volume += output.volume();
    }
    const bool counter_has_room = here.can_put_items( output_bub ) &&
                                  counter_items.size() + outputs.size() <=
                                  static_cast<size_t>( counter_items.count_limit() ) &&
                                  output_volume <= counter_items.free_volume() &&
    std::none_of( outputs.begin(), outputs.end(), []( const item & output ) {
        return item_is_blacklisted( output.typeId() );
    } );
    if( !counter_has_room ) {
        settle_failed_order( who, "invalidated" );
        who.add_msg_if_player( m_bad,
                               _( "The service counter no longer has room for the complete removal order.  "
                                  "The vehicle was left unchanged and the order was fully credited." ) );
        act.set_to_null();
        return;
    }
    for( item &output : outputs ) {
        output.set_owner( *player_character );
    }

    const std::string part_name = part.name();
    const std::string vehicle_name = target->name;
    const tripoint_rel_ms part_mount = part.mount_pos3();
    bool removes_entire_vehicle = true;
    for( int index = 0; index < target->part_count(); ++index ) {
        const vehicle_part &candidate = target->part( index );
        if( !candidate.removed && !candidate.is_fake && affected_parts.count( index ) == 0 ) {
            removes_entire_vehicle = false;
            break;
        }
    }
    if( removes_entire_vehicle ) {
        here.destroy_vehicle( target );
    } else {
        ccb::domains::vehicles::topology::unlink_cables( *( target ), here, part_mount, *player_character,
                false,
                info.location == vpart_location_structure,
                info.has_flag( VPFLAG_CABLE_PORTS ) || info.has_flag( VPFLAG_BATTERY ) );
        vehicle_service_remove_handler handler( here );
        ccb::domains::vehicles::topology::remove_part( *( target ),  part, handler );
        ccb::domains::vehicles::topology::part_removal_cleanup( *( target ),  here );
        if( disable_flyable ) {
            ccb::domains::vehicles::kinematics::set_flyable( *( target ),  false );
        }
    }

    for( item &output : outputs ) {
        here.add_item( output_bub, std::move( output ) );
    }
    if( mechanic != nullptr ) {
        mechanic->set_value( "vehicle_part_service_status", "complete" );
        mechanic->remove_effect( effect_currently_busy );
        who.add_msg_if_player( m_good,
                               _( "%1$s removes the %2$s from the %3$s and places the results on the counter." ),
                               mechanic->get_name(), part_name, vehicle_name );
    }
    act.set_to_null();
}

void vehicle_part_remove_service_activity_actor::canceled( player_activity &, Character &who )
{
    settle_failed_order( who, "cancelled" );
    who.add_msg_if_player( m_info,
                           _( "The vehicle part removal is canceled and the order is fully credited." ) );
}

void vehicle_part_remove_service_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "mechanic_id", mechanic_id );
    jsout.member( "removal_time", initial_wait_time );
    jsout.member( "vehicle_pos", vehicle_pos );
    jsout.member( "vehicle_snapshot", vehicle_snapshot );
    jsout.member( "part_index", part_index );
    jsout.member( "paid_cost", paid_cost );
    jsout.member( "output_pos", output_pos );
    jsout.member( "disable_flyable", disable_flyable );
    jsout.end_object();
}

std::unique_ptr<activity_actor> vehicle_part_remove_service_activity_actor::deserialize(
    JsonValue &jsin )
{
    vehicle_part_remove_service_activity_actor actor;
    JsonObject data = jsin.get_object();
    data.read( "mechanic_id", actor.mechanic_id );
    data.read( "removal_time", actor.initial_wait_time );
    data.read( "vehicle_pos", actor.vehicle_pos );
    data.read( "vehicle_snapshot", actor.vehicle_snapshot );
    data.read( "part_index", actor.part_index );
    data.read( "paid_cost", actor.paid_cost );
    data.read( "output_pos", actor.output_pos );
    data.read( "disable_flyable", actor.disable_flyable );
    return actor.clone();
}

