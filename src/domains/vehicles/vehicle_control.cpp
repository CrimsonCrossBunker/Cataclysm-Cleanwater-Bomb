#include "domains/vehicles/vehicle_control.h"

#include <algorithm>
#include <set>
#include <charconv>
#include <cstdlib>
#include <string>
#include <system_error>
#include <utility>

#include "domains/map/clzones.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/npc/faction.h"
#include "domains/systems/debug.h"
#include "activities/activity_actor_definitions.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/character/skill.h"
#include "domains/items/itype.h"
#include "domains/items/item_uid.h"
#include "domains/vehicles/veh_utils.h"
#include "domains/vehicles/vehicle_uid.h"
#include "domains/systems/input_enums.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/prompts/item_prompt_port.h"
#include "sim/world/world_runtime.h"
#include "domains/vehicles/veh_type.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/game_constants.h"
#include "domains/items/flag.h"
#include "domains/items/item_consumption.h"
#include "domains/items/item_location.h"
#include "domains/systems/json.h"
#include "activities/player_activity.h"
#include "domains/character/player_control.h"
#include "domains/systems/translations.h"
#include "domains/map/line.h"
#include "domains/systems/rng.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/vehicles/vehicle_autopilot_planner.h"
#include "domains/vehicles/vehicle_collision.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "domains/vehicles/vehicle_control_split_internal.h"

namespace ccb::internal::vehicle_control_split
{
bool autopilot_action( const std::string &action )
{
    return action == "autopilot_follow" || action == "autopilot_patrol" ||
           action == "autopilot_stop" || action == "precollision_on" || action == "precollision_off";
}

std::optional<tripoint_abs_ms> vehicle_access_point( const Character &who, map &here,
        const vehicle &target )
{
    if( !here.inbounds( who.pos_abs() ) ) {
        return std::nullopt;
    }
    for( const tripoint_bub_ms &position : here.points_in_radius( who.pos_bub( here ), 1 ) ) {
        const auto at = here.veh_at( position );
        if( at && &at->vehicle() == &target ) {
            return here.get_abs( position );
        }
    }
    return std::nullopt;
}
} // namespace ccb::internal::vehicle_control_split

namespace
{
constexpr const char *binding_uid = "remote_vehicle_uid";
constexpr const char *binding_position = "remote_vehicle_position";
constexpr const char *legacy_position = "remote_controlling_vehicle";

bool has_remote_controller( const Character &who )
{
    return ccb::domains::character::has_active_bionic( who,  bionic_id( "bio_remote" ) ) ||
           ccb::domains::character::has_active_item( who,  itype_id( "remotevehcontrol" ) );
}

bool connection_available( const Character &who, map &here, const vehicle &target )
{
    if( target.fuel_left( here, itype_id( "battery" ) ) <= 0 ) {
        return false;
    }
    for( const vpart_reference &part : target.get_avail_parts( "REMOTE_CONTROLS" ) ) {
        if( rl_dist( who.pos_abs(), part.pos_abs() ) <= 40 ) {
            return true;
        }
    }
    return false;
}

vehicle *bound_vehicle( const Character &who, map &here )
{
    if( const diag_value *value = who.maybe_get_value( binding_uid ) ) {
        const std::string &text = value->str();
        int64_t uid = 0;
        const auto parsed = std::from_chars( text.data(), text.data() + text.size(), uid );
        if( parsed.ec != std::errc() || parsed.ptr != text.data() + text.size() || uid <= 0 ) {
            return nullptr;
        }
        // The saved absolute position is only a lookup hint. Identity is always
        // checked, and movement can be resolved through the loaded vehicle set.
        if( const diag_value *position = who.maybe_get_value( binding_position ) ) {
            const tripoint_abs_ms at = position->tripoint();
            if( here.inbounds( at ) ) {
                const optional_vpart_position found = here.veh_at( at );
                if( found && found->vehicle().uid().get_value() == uid ) {
                    return &found->vehicle();
                }
            }
        }
        return vehicle::find_vehicle_by_uid( here, uid );
    }
    if( const diag_value *legacy = who.maybe_get_value( legacy_position ) ) {
        // Old saves stored bubble coordinates under an absolute-coordinate type.
        // Read that format once, then the mutable accessor records the real UID.
        const tripoint_bub_ms at( legacy->tripoint().raw() );
        return here.inbounds( at ) ? veh_pointer_or_null( here.veh_at( at ) ) : nullptr;
    }
    return nullptr;
}
} // namespace

vehicle *resolve_remote_vehicle( const Character &who, map &here )
{
    if( ( !who.maybe_get_value( binding_uid ) && !who.maybe_get_value( legacy_position ) ) ||
        !has_remote_controller( who ) ) {
        return nullptr;
    }
    vehicle *target = bound_vehicle( who, here );
    return target && connection_available( who, here, *target ) ? target : nullptr;
}

bool set_remote_vehicle( Character &who, map &here, vehicle *target )
{
    if( !target || !has_remote_controller( who ) || !connection_available( who, here, *target ) ) {
        who.remove_value( binding_uid );
        who.remove_value( binding_position );
        who.remove_value( legacy_position );
        return target == nullptr;
    }
    who.set_value( binding_uid, std::to_string( target->uid().get_value() ) );
    who.set_value( binding_position, target->pos_abs() );
    who.remove_value( legacy_position );
    return true;
}

vehicle *get_remote_vehicle( Character &who, map &here )
{
    vehicle *target = resolve_remote_vehicle( who, here );
    if( target ) {
        const diag_value *hint = who.maybe_get_value( binding_position );
        if( !who.maybe_get_value( binding_uid ) || !hint || hint->tripoint() != target->pos_abs() ) {
            set_remote_vehicle( who, here, target );
        }
    } else if( who.maybe_get_value( binding_uid ) || who.maybe_get_value( legacy_position ) ) {
        set_remote_vehicle( who, here, nullptr );
    }
    return target;
}

void write_remote_vehicle_binding( const Character &who, map &here, JsonOut &out )
{
    const vehicle *target = resolve_remote_vehicle( who, here );
    out.start_object();
    out.member( "uid", target ? target->uid().get_value() : 0 );
    if( target ) {
        out.member( "position", target->pos_abs() );
    }
    out.end_object();
}

void apply_remote_vehicle_binding( Character &who, const JsonObject &view )
{
    const int64_t uid = view.get_int64( "uid" );
    tripoint_abs_ms position;
    who.remove_value( legacy_position );
    if( uid > 0 && view.read( "position", position ) ) {
        who.set_value( binding_uid, std::to_string( uid ) );
        who.set_value( binding_position, position );
    } else {
        who.remove_value( binding_uid );
        who.remove_value( binding_position );
    }
}

Character *vehicle_operator( const vehicle &target, map &here )
{
    if( Character *driver = target.get_driver( here ) ) {
        if( !driver->is_dead_state() ) {
            return driver;
        }
    }
    // Most parked vehicles cannot be remotely controlled. Do not walk the
    // character list (or anyone's inventory) for those vehicles.
    if( empty( target.get_avail_parts( "REMOTE_CONTROLS" ) ) ) {
        return nullptr;
    }
    ccb::sim::WorldRuntime *wr = target.world() != nullptr ? target.world() : here.world();
    if( wr == nullptr ) {
        return nullptr;
    }
    Character &player_char = wr->player();
    if( !player_char.is_dead_state() && resolve_remote_vehicle( player_char, here ) == &target ) {
        return &player_char;
    }
    if( wr->creatures() != nullptr ) {
        for( npc &candidate : wr->creatures()->all_npcs() ) {
            if( !candidate.is_dead_state() && resolve_remote_vehicle( candidate, here ) == &target ) {
                return &candidate;
            }
        }
    }
    return nullptr;
}

vehicle *controlled_vehicle( const Character &who, map &here )
{
    if( who.is_dead_state() ) {
        return nullptr;
    }
    vehicle *target = resolve_remote_vehicle( who, here );
    if( !target ) {
        target = veh_pointer_or_null( here.veh_at( who.pos_bub() ) );
    }
    return target && vehicle_operator( *target, here ) == &who ? target : nullptr;
}

bool drive_vehicle( Character &who, map &here, const tripoint_rel_ms &input )
{
    if( input.x() < -1 || input.x() > 1 || input.y() < -1 || input.y() > 1 ||
        input.z() < -1 || input.z() > 1 || input == tripoint_rel_ms::zero ||
        ( input.z() != 0 && ( input.x() != 0 || input.y() != 0 ) ) ) {
        return false;
    }
    vehicle *target = controlled_vehicle( who, here );
    if( !target ) {
        who.body_state().controlling_vehicle = false;
        who.add_msg_if_player( m_info, _( "You cannot operate these vehicle controls right now." ) );
        return false;
    }
    if( target->is_on_ramp && input.x() != 0 ) {
        who.add_msg_if_player( m_bad, _( "You can't turn the vehicle while on a ramp." ) );
        return false;
    }
    if( input.z() != 0 ) {
        if( !ccb::domains::vehicles::kinematics::can_control_in_air( *(target),  who ) ) {
            who.add_msg_if_player( m_info, _( "You have no idea how to make the vehicle fly." ) );
            return false;
        }
        if( !target->is_flyable() ) {
            who.add_msg_if_player( m_info, _( "This vehicle doesn't look very airworthy." ) );
            return false;
        }
        if( input.z() < 0 ) {
            if( !ccb::domains::vehicles::kinematics::check_heli_descend( *(target),  here, who ) ) {
                return false;
            }
            who.add_msg_if_player( m_info, _( "You steer the vehicle into a descent." ) );
        } else {
            if( !ccb::domains::vehicles::kinematics::check_heli_ascend( *(target),  here, who ) ) {
                return false;
            }
            who.add_msg_if_player( m_info, _( "You steer the vehicle into an ascent." ) );
        }
    }
    if( !target->is_flying_in_air() && !ccb::domains::vehicles::kinematics::can_control_on_land( *(target),  who ) ) {
        who.add_msg_if_player( m_info, _( "You have no idea how to make the vehicle move." ) );
        return false;
    }
    const character_action_guard lifetime( who );
    ccb::domains::vehicles::kinematics::pldrive( *(target),  here, who, input.x(), input.y(), input.z() );
    return true;
}

bool adjust_vehicle_cruise( Character &who, map &here, int direction )
{
    if( direction < -1 || direction > 1 ) {
        return false;
    }
    vehicle *target = controlled_vehicle( who, here );
    if( !target || ( !target->is_flying_in_air() && !ccb::domains::vehicles::kinematics::can_control_on_land( *(target),  who ) ) ) {
        return false;
    }
    ccb::domains::vehicles::kinematics::cruise_thrust( *(target),  here, -direction * 400 );
    return true;
}

bool brake_vehicle( Character &who, map &here )
{
    vehicle *target = controlled_vehicle( who, here );
    if( !target ) {
        return false;
    }
    target->turning_arc.reset();
    who.add_msg_player_or_npc( _( "You pull a handbrake." ), _( "<npcname> pulls a handbrake." ) );
    target->cruise_velocity = 0;
    if( target->last_turn != 0_degrees &&
        ccb::sim::random::range( who.world(),  15, 60 ) * 100 < std::abs( target->velocity ) ) {
        target->skidding = true;
        who.add_msg_player_or_npc( m_warning, _( "You lose control of %s." ),
                                   _( "<npcname> loses control of %s." ), target->name );
        ccb::domains::vehicles::kinematics::turn( *(target),  target->last_turn > 0_degrees ? 60_degrees : -60_degrees );
    } else {
        const int braking_power = std::abs( target->velocity ) / 2 + 1000;
        if( std::abs( target->velocity ) < braking_power ) {
            target->stop( here );
        } else {
            const int sign = target->velocity > 0 ? 1 : -1;
            target->velocity = sign * ( std::abs( target->velocity ) - braking_power );
        }
    }
    who.set_moves( 0 );
    return true;
}

void vehicle_engine_selection::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "part", part_id );
    out.member( "fuel", fuel );
    out.member( "enabled", enabled );
    out.end_object();
}

void vehicle_engine_selection::deserialize( const JsonObject &data )
{
    data.read( "part", part_id, true );
    data.read( "fuel", fuel, true );
    data.read( "enabled", enabled, true );
}

void vehicle_management_selection::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "operation", operation );
    out.member( "origin", origin );
    out.member( "part", part_id );
    out.member( "owner", owner );
    if( operation == "rename" || operation == "relabel" ) {
        out.member( "text", text );
    } else if( operation == "crew" ) {
        out.member( "crew", crew );
    } else if( operation == "unload_fuel" ) {
        out.member( "fuel", fuel );
    } else if( operation == "hide_wiring" ) {
        out.member( "hidden", hidden );
    }
    out.end_object();
}

void vehicle_management_selection::deserialize( const JsonObject &data )
{
    data.read( "operation", operation, true );
    data.read( "origin", origin, true );
    data.read( "part", part_id, true );
    data.read( "owner", owner, true );
    if( operation == "rename" || operation == "relabel" ) {
        data.read( "text", text, true );
    } else if( operation == "crew" ) {
        data.read( "crew", crew, true );
    } else if( operation == "unload_fuel" ) {
        data.read( "fuel", fuel, true );
    } else if( operation == "hide_wiring" ) {
        data.read( "hidden", hidden, true );
    }
}

void vehicle_control_selection::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "vehicle", vehicle_id );
    out.member( "position", position );
    out.member( "action", action );
    out.member( "allow_theft", allow_theft );
    out.member( "weapon", weapon_id );
    out.member( "engines", engines );
    if( electronics ) {
        out.member( "electronics", *electronics );
    }
    if( appliance ) {
        out.member( "appliance", *appliance );
    }
    if( water ) {
        out.member( "water", *water );
    }
    if( heating ) {
        out.member( "heating", *heating );
    }
    if( repair ) {
        out.member( "repair", *repair );
    }
    if( toolstation ) {
        out.member( "toolstation", *toolstation );
    }
    if( tool_use ) {
        out.member( "tool_use", *tool_use );
    }
    if( turret ) {
        out.member( "turret", *turret );
    }
    if( harness ) {
        out.member( "harness", *harness );
    }
    if( management ) {
        out.member( "management", *management );
    }
    if( unwield ) {
        out.member( "unwield" );
        out.start_object();
        out.member( "action", unwield->action );
        out.member( "container", unwield->container );
        out.member( "pocket", unwield->pocket );
        out.end_object();
    }
    out.end_object();
}

void vehicle_control_selection::deserialize( const JsonObject &data )
{
    data.read( "vehicle", vehicle_id, true );
    data.read( "position", position, true );
    data.read( "action", action, true );
    data.read( "allow_theft", allow_theft );
    data.read( "weapon", weapon_id );
    data.read( "engines", engines );
    electronics.reset();
    data.read( "electronics", electronics );
    appliance.reset();
    data.read( "appliance", appliance );
    water.reset();
    data.read( "water", water );
    heating.reset();
    data.read( "heating", heating );
    repair.reset();
    data.read( "repair", repair );
    toolstation.reset();
    data.read( "toolstation", toolstation );
    tool_use.reset();
    data.read( "tool_use", tool_use );
    turret.reset();
    data.read( "turret", turret );
    harness.reset();
    data.read( "harness", harness );
    management.reset();
    data.read( "management", management );
    unwield.reset();
    if( data.has_object( "unwield" ) ) {
        const JsonObject choice = data.get_object( "unwield" );
        unwield = item_disposition{ choice.get_string( "action" ), choice.get_int64( "container" ),
                                    choice.get_int64( "pocket" ) };
    }
}

bool Character::is_controlling_vehicle( const map &here, const vehicle &target ) const
{
    return target.player_in_control( here, *this );
}

