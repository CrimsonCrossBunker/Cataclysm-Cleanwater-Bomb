#include "vehicle_control.h"

#include <algorithm>
#include <set>
#include <charconv>
#include <cstdlib>
#include <string>
#include <system_error>
#include <utility>

#include "clzones.h"
#include "creature_tracker.h"
#include "faction.h"
#include "mp_client_conn.h"
#include "mp_inventory_activity.h"
#include "mp_gamestate.h"
#include "debug.h"
#include "activity_actor_definitions.h"
#include "temp_crafting_inventory.h"
#include "skill.h"
#include "itype.h"
#include "item_uid.h"
#include "veh_utils.h"
#include "vehicle_uid.h"
#include "input_enums.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/prompts/item_prompt_port.h"
#include "sim/world/world_runtime.h"
#include "veh_type.h"
#include "character_action_guard.h"
#include "cata_scope_helpers.h"
#include "game_constants.h"
#include "flag.h"
#include "item.h"
#include "item_consumption.h"
#include "item_location.h"
#include "json.h"
#include "player_activity.h"
#include "player_control.h"
#include "translations.h"
#include "map.h"
#include "line.h"
#include "npc.h"
#include "rng.h"
#include "math_parser_diag_value.h"
#include "vehicle.h"
#include "vpart_position.h"
#include "vpart_range.h"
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

namespace
{
constexpr const char *binding_uid = "remote_vehicle_uid";
constexpr const char *binding_position = "remote_vehicle_position";
constexpr const char *legacy_position = "remote_controlling_vehicle";

bool autopilot_action( const std::string &action )
{
    return action == "autopilot_follow" || action == "autopilot_patrol" ||
           action == "autopilot_stop" || action == "precollision_on" || action == "precollision_off";
}

bool management_requires_owner( const vehicle &target, const std::string &operation )
{
    return operation == "relabel" || operation == "crew" ||
           ( operation == "rename" && !target.is_appliance() );
}

bool valid_vehicle_text( const std::string &text )
{
    return text.size() <= 34 * 4 && std::none_of( text.begin(), text.end(), []( unsigned char c ) {
        return c < ' ' || c == 127;
    } );
}

const cata_mp::world_session *resolve_client_session( const Character &who, const map &here,
        const vehicle &target, ccb::sim::WorldRuntime *&out_wr )
{
    out_wr = who.world() != nullptr ? who.world() :
             ( target.world() != nullptr ? target.world() : here.world() );
    const cata_mp::world_session *const session =
        out_wr != nullptr ? out_wr->multiplayer_session() : nullptr;
    return session != nullptr && cata_mp::is_client_mode( *session ) ? session : nullptr;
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

int management_part( const vehicle &target, const tripoint_abs_ms &position, int64_t part_id )
{
    if( part_id <= 0 ) {
        return -1;
    }
    for( const vpart_reference &entry : target.get_all_parts() ) {
        const vehicle_part &part = entry.part();
        if( !part.removed && !part.is_fake && part.get_base().uid().get_value() == part_id &&
            entry.pos_abs() == position ) {
            return entry.part_index();
        }
    }
    return -1;
}

bool valid_vehicle_management( Character &who, map &here, vehicle &target,
                               const tripoint_abs_ms &position,
                               const vehicle_management_selection &choice, int part )
{
    if( who.pos_abs() != choice.origin || target.get_owner() != choice.owner ||
        ( management_requires_owner( target, choice.operation ) &&
          target.has_owner() && !target.is_owned_by( who ) ) ) {
        return false;
    }
    if( choice.operation == "rename" ) {
        return choice.part_id == 0 && !choice.text.empty() && valid_vehicle_text( choice.text );
    }
    if( choice.operation == "unload_fuel" ) {
        static const itype_id battery( "battery" );
        static const itype_id plutonium( "plut_cell" );
        return choice.part_id == 0 && !who.body_state().controlling_vehicle && std::abs( target.velocity ) <= 100 &&
               choice.fuel.is_valid() && choice.fuel != battery && choice.fuel->phase == phase_id::SOLID &&
               target.fuel_left( here, choice.fuel ) >= ( choice.fuel == plutonium ? PLUTONIUM_CHARGES : 1 );
    }
    if( part < 0 ) {
        return false;
    }
    const vehicle_part &selected = target.part( part );
    if( choice.operation == "relabel" ) {
        return valid_vehicle_text( choice.text );
    }
    if( choice.operation == "crew" ) {
        if( !selected.is_seat() || selected.is_broken() ) {
            return false;
        }
        if( choice.crew.get_value() == 0 ) {
            return true;
        }
        creature_tracker *creatures = who.world() != nullptr ? who.world()->creatures() :
                                      ( here.world() != nullptr ? here.world()->creatures() : nullptr );
        const npc *member = creatures != nullptr ? creatures->critter_by_id<npc>( choice.crew ) : nullptr;
        const ccb::sim::WorldRuntime *const rt = member != nullptr ?
            ( member->world() != nullptr ? member->world() : here.world() ) : nullptr;
        return member && member != &who && !member->is_dead_state() && !member->is_hallucination() &&
               !( rt != nullptr && rt->controls() != nullptr ?
                  rt->controls()->controlled( *member ) : member->has_native_player_control() ) &&
               member->is_ally( who ) &&
               ( member->is_walking_with() || member->is_player_ally() );
    }
    if( !target.is_appliance() || rl_dist( who.pos_abs(), position ) > 1 ) {
        return false;
    }
    if( choice.operation == "hide_wiring" ) {
        return selected.info().has_flag( "WIRING" );
    }
    return choice.operation == "disconnect_grid" && target.is_powergrid() &&
           target.part_count() > 1 && target.part_displayed_at( selected.mount, true ) == part &&
           !selected.info().has_flag( VPFLAG_WALL_MOUNTED ) &&
           ccb::domains::vehicles::topology::can_separate_from_grid( target,  selected.mount );
}

bool execute_vehicle_management( Character &who, map &here, vehicle &target,
                                 const vehicle_control_selection &request )
{
    const vehicle_management_selection &choice = *request.management;
    const int part = management_part( target, request.position, choice.part_id );
    const bool check_theft = choice.operation != "hide_wiring";
    if( !valid_vehicle_management( who, here, target, request.position, choice, part ) ||
        ( check_theft && target.has_owner() && !target.is_owned_by( who ) && !request.allow_theft ) ) {
        return false;
    }
    const character_action_guard actor( who );
    const auto context = here.get_context_reference();
    const auto vehicle_ref = target.get_safe_reference();
    if( check_theft &&
        ( !target.handle_potential_theft( who, false, false ) || !actor || !context ||
          !vehicle_ref || who.pos_abs() != choice.origin || who.mind().activity ) ) {
        return false;
    }

    if( choice.operation == "rename" ) {
        target.rename( choice.text );
        return true;
    }
    if( choice.operation == "unload_fuel" ) {
        return veh_utils::unload_solid_fuel( who, here, target, choice.fuel );
    }

    const int current_part = management_part( target, request.position, choice.part_id );
    if( current_part < 0 ) {
        return false;
    }
    vehicle_part &selected = target.part( current_part );
    if( choice.operation == "relabel" ) {
        vpart_position( target, current_part ).set_label( choice.text );
    } else if( choice.operation == "crew" ) {
        if( choice.crew.get_value() == 0 ) {
            selected.unset_crew();
        } else {
            creature_tracker *creatures = who.world() != nullptr ? who.world()->creatures() :
                                      ( here.world() != nullptr ? here.world()->creatures() : nullptr );
        const npc *member = creatures != nullptr ? creatures->critter_by_id<npc>( choice.crew ) : nullptr;
            return member && target.assign_seat( selected, *member );
        }
    } else if( choice.operation == "hide_wiring" ) {
        selected.hidden = choice.hidden;
        here.invalidate_map_cache( request.position.z() );
    } else if( choice.operation == "disconnect_grid" ) {
        const point_rel_ms mount = selected.mount;
        ccb::domains::vehicles::topology::separate_from_grid( target,  here, mount, who );
        if( actor && context ) {
            ccb::domains::character::pause( who );
        }
    }
    return true;
}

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

bool remote_vehicle_accessible( const Character &who, map &here, const vehicle &target,
                                const item_location &controller )
{
    if( who.is_dead_state() || !controller || !controller.held_by( who ) || controller->is_broken() ||
        !controller->type->can_use( "REMOTEVEH" ) || !ccb::domains::items::ammo_sufficient( *(controller),  &who, "REMOTEVEH" ) ||
        !here.inbounds( target.pos_abs() ) || rl_dist( who.pos_abs(), target.pos_abs() ) >= 40 ||
        target.fuel_left( here, itype_id( "battery" ) ) <= 0 ||
        ( empty( target.get_avail_parts( "REMOTE_CONTROLS" ) ) &&
          empty( target.get_avail_parts( "CTRL_ELECTRONIC" ) ) ) ) {
        return false;
    }
    const ccb::sim::WorldRuntime *const wr = who.world() != nullptr ? who.world() :
                                             ( target.world() != nullptr ? target.world() : here.world() );
    if( wr == nullptr || wr->creatures() == nullptr ) {
        return false;
    }
    return wr->creatures()->get_creatures_if( [&]( const Creature & creature ) {
        return &creature != &who && creature.is_controlling_vehicle( here, target );
    } ).empty();
}

namespace
{

std::optional<bool> vehicle_utility_control_accessible(
    const Character &who, map &here, const vehicle &target, const tripoint_abs_ms &position,
    const optional_vpart_position &at, const std::string &action,
    const item_location *remote_source )
{
    if( action == "release" ) {
        return target.player_in_control( here, who );
    }
    if( action == "fold" ) {
        return !target.is_locked && target.velocity == 0 &&
               ccb::domains::vehicles::topology::is_foldable( target ) &&
               !target.is_towing() && !target.is_towed() &&
               position.z() == who.pos_abs().z() && rl_dist( who.pos_abs(), position ) <= 1;
    }
    if( action == "harness" ) {
        return position.z() == who.pos_abs().z() && rl_dist( who.pos_abs(), position ) <= 1 &&
               target.avail_part_with_feature( at->mount_pos3(), "ANIMAL_CTRL" ) >= 0;
    }
    if( action == "turret_direct" ) {
        return position == who.pos_abs() &&
               target.avail_part_with_feature( at->mount_pos3(), "TURRET" ) >= 0;
    }
    if( action == "turret" ) {
        return !target.is_locked && target.has_part( "TURRET" ) &&
               ( remote_source || resolve_remote_vehicle( who, here ) == &target ||
                 ( position.z() == who.pos_abs().z() && rl_dist( who.pos_abs(), position ) <= 1 &&
                   target.avail_part_with_feature( at->mount_pos3(), "CONTROLS" ) >= 0 ) );
    }
    if( action == "tool_use" ) {
        return who.pos_abs().z() == position.z() && rl_dist( who.pos_abs(), position ) <= 1 &&
               !vehicle_tool_use_options( target, position ).empty();
    }
    if( action == "toolstation" ) {
        return who.pos_abs().z() == position.z() && rl_dist( who.pos_abs(), position ) <= 1 &&
               has_vehicle_toolstation( target, position );
    }
    if( action == "repair" ) {
        return who.pos_abs().z() == position.z() && rl_dist( who.pos_abs(), position ) <= 1 &&
               has_vehicle_repair_tool( target, position );
    }
    if( action == "heating" ) {
        return who.pos_abs().z() == position.z() && rl_dist( who.pos_abs(), position ) <= 1 &&
               has_vehicle_heater( target, position );
    }
    if( action == "water" ) {
        return who.pos_abs().z() == position.z() && rl_dist( who.pos_abs(), position ) <= 1 &&
               has_vehicle_water_tool( target, position );
    }
    return std::nullopt;
}

bool vehicle_direct_control_accessible( const Character &who, map &here, const vehicle &target,
                                        const tripoint_abs_ms &position,
                                        const optional_vpart_position &at,
                                        const std::string &action, const bool taking,
                                        const bool security, const bool electronics )
{
    if( rl_dist( who.pos_abs(), position ) > 1 || who.pos_abs().z() != position.z() ||
        ( taking && who.pos_abs() != position ) ) {
        return false;
    }
    const bool controls = target.avail_part_with_feature( at->mount_pos3(), "CONTROLS" ) >= 0;
    const bool reins = target.avail_part_with_feature( at->mount_pos3(), "CONTROL_ANIMAL" ) >= 0 &&
                       ccb::domains::vehicles::fuel::has_engine_type( target, itype_id( "animal" ), false ) &&
                       ccb::domains::vehicles::fuel::get_harnessed_animal( target, here );
    if( electronics ? ( !target.is_appliance() &&
                        target.avail_part_with_feature( at->mount_pos3(), "CTRL_ELECTRONIC" ) < 0 &&
                        target.avail_part_with_feature( at->mount_pos3(), "REMOTE_CONTROLS" ) < 0 ) :
        ( !controls && ( security || !reins ) ) ) {
        return false;
    }
    if( autopilot_action( action ) && action != "autopilot_stop" &&
        target.avail_part_with_feature( at->mount_pos3(), "CTRL_ELECTRONIC" ) < 0 ) {
        return false;
    }
    return true;
}

bool vehicle_security_control_accessible( const Character &who, map &here, const vehicle &target,
        const tripoint_abs_ms &position, const bool hotwire, const bool alarm,
        const bool smash_alarm )
{
    const optional_vpart_position inside = here.veh_at( who.pos_bub() );
    if( ( hotwire || smash_alarm ) && ( !inside || &inside->vehicle() != &target ||
                                        target.is_moving() ) ) {
        return false;
    }
    if( hotwire || alarm ) {
        bool immobilizer = false;
        for( const vpart_reference &part : target.get_all_parts() ) {
            if( part.pos_abs() == position && part.part().is_available() &&
                part.part().has_fault_flag( "IMMOBILIZER" ) ) {
                immobilizer = true;
            }
        }
        if( ( !target.is_locked && !immobilizer ) ||
            ( hotwire && !who.crafting_inventory( &here ).has_quality( quality_id( "SCREW" ) ) ) ) {
            return false;
        }
    }
    if( !hotwire && ( !ccb::domains::vehicles::interaction::has_security_working( target, here ) ||
                      ( alarm ? target.is_alarm_on : !target.is_alarm_on ) ) ) {
        return false;
    }
    return true;
}

} // namespace

bool vehicle_control_accessible( const Character &who, map &here, const vehicle &target,
                                 const tripoint_abs_ms &position, const std::string &action,
                                 const item_location *remote_source )
{
    if( who.is_dead_state() || !here.inbounds( position ) ) {
        return false;
    }
    const optional_vpart_position at = here.veh_at( position );
    if( !at || &at->vehicle() != &target ) {
        return false;
    }
    if( action == "siphon" ) {
        return !remote_source && !target.magic && position.z() == who.pos_abs().z() &&
               rl_dist( who.pos_abs(), position ) <= 1;
    }
    if( action == "management" ) {
        return !remote_source && !target.magic && position.z() == who.pos_abs().z() &&
               vehicle_access_point( who, here, target ).has_value();
    }
    if( action == "horn" ) {
        return !remote_source && position.z() == who.pos_abs().z() &&
               rl_dist( who.pos_abs(), position ) <= 1 &&
               target.avail_part_with_feature( at->mount_pos(), "CONTROLS" ) >= 0 &&
               target.has_part( "HORN" );
    }
    const bool releasing = action == "release";
    const bool stopping = action == "stop" || action == "stop_driving";
    const bool taking = action == "take";
    const bool hotwire = action == "hotwire";
    const bool alarm = action == "alarm";
    const bool smash_alarm = action == "smash_alarm";
    const bool security = hotwire || alarm || smash_alarm;
    const bool electronics = action == "electronics";
    const bool appliance = action == "appliance";
    const bool water = action == "water";
    const bool heating = action == "heating";
    const bool repair = action == "repair";
    const bool toolstation = action == "toolstation";
    const bool tool_use = action == "tool_use";
    const bool turret = action == "turret";
    const bool direct_turret = action == "turret_direct";
    const bool harness = action == "harness";
    const bool folding = action == "fold";
    if( remote_source &&
        ( !remote_vehicle_accessible( who, here, target, *remote_source ) || security ||
          taking || releasing || appliance || water || heating || repair || toolstation || tool_use ||
          direct_turret || harness || folding ||
          action == "stop_driving" ) ) {
        return false;
    }
    if( !releasing && !stopping && !taking && action != "start" &&
        action != "engines" && !security && !electronics && !appliance && !water && !heating && !repair &&
        !toolstation && !tool_use && !turret && !direct_turret && !harness && !folding &&
        !autopilot_action( action ) ) {
        return false;
    }
    if( const std::optional<bool> utility_ok =
            vehicle_utility_control_accessible( who, here, target, position, at, action, remote_source ) ) {
        return *utility_ok;
    }
    if( ( target.is_locked && !security ) ||
        ( action == "stop_driving" && !target.player_in_control( here, who ) ) ) {
        return false;
    }
    if( appliance ) {
        return who.pos_abs().z() == position.z() && rl_dist( who.pos_abs(), position ) <= 1 &&
               has_vehicle_appliance( target, position );
    }
    if( autopilot_action( action ) && action != "autopilot_stop" &&
        ( empty( target.get_avail_parts( "AUTOPILOT" ) ) ||
          empty( target.get_avail_parts( "CTRL_ELECTRONIC" ) ) ) ) {
        return false;
    }
    if( ( security || ( !remote_source && resolve_remote_vehicle( who, here ) != &target ) ) &&
        !vehicle_direct_control_accessible( who, here, target, position, at, action, taking,
                                            security, electronics ) ) {
        return false;
    }
    if( security && !vehicle_security_control_accessible( who, here, target, position, hotwire,
                                                          alarm, smash_alarm ) ) {
        return false;
    }
    const ccb::sim::WorldRuntime *const wr = who.world() != nullptr ? who.world() :
                                             ( target.world() != nullptr ? target.world() : here.world() );
    if( wr == nullptr || wr->creatures() == nullptr ) {
        return false;
    }
    return wr->creatures()->get_creatures_if( [&]( const Creature & creature ) {
        return &creature != &who && creature.is_controlling_vehicle( here, target );
    } ).empty();
}

std::optional<vehicle_control_selection> query_vehicle_control( Character &who, map &here,
        vehicle &target, const tripoint_abs_ms &position, const std::string &action,
        const item_location *remote_source )
{
    if( !vehicle_control_accessible( who, here, target, position, action, remote_source ) ) {
        who.add_msg_if_player( _( "You cannot operate these vehicle controls right now." ) );
        return std::nullopt;
    }
    vehicle_control_selection selection;
    selection.vehicle_id = target.uid().get_value();
    selection.position = position;
    selection.action = action;
    const bool theft_check = action == "take" || action == "engines" || action == "hotwire" ||
                             action == "alarm" || action == "smash_alarm" || action == "horn" ||
                             action == "electronics" || action == "appliance" ||
                             action == "water" || action == "siphon" || action == "heating" || action == "repair" ||
                             action == "toolstation" ||
                             action == "tool_use" || action == "turret" || action == "harness" || action == "fold" ||
                             autopilot_action( action );
    if( theft_check && target.has_owner() && !target.is_owned_by( who ) ) {
        selection.allow_theft = ccb::sim::prompts::confirm_actor_yn_or_decline(
                                    who, "vehicle_control::ownership",
                                    string_format(
                                        _( "This vehicle belongs to: %s, there may be consequences if you are observed interacting with it, continue?" ),
                                        target.get_owner_name() ) );
        if( !selection.allow_theft ) {
            return std::nullopt;
        }
    }
    const item_location weapon = who.get_wielded_item();
    if( action == "take" && weapon ) {
        if( who.worn_with_flag( flag_RESTRICT_HANDS ) ) {
            who.add_msg_if_player( _( "Something you are wearing hinders the use of both hands." ) );
            return std::nullopt;
        }
        if( !ccb::domains::character::has_two_arms_lifting( who ) || ccb::domains::items::is_two_handed( *(weapon),  who ) ) {
            selection.weapon_id = weapon->uid().get_value();
            selection.unwield = query_item_disposition( who, weapon,
                                _( "Put your weapon away to use the vehicle controls?" ) );
            if( !selection.unwield ) {
                return std::nullopt;
            }
        }
    }
    return selection;
}

std::optional<vehicle_control_selection> query_vehicle_engines( Character &who, map &here,
        vehicle &target, const tripoint_abs_ms &position, const item_location *remote_source )
{
    auto selection = query_vehicle_control( who, here, target, position, "engines", remote_source );
    if( !selection ) {
        return std::nullopt;
    }
    std::vector<vehicle_engine_selection> choices;
    for( const int index : target.engines ) {
        const vehicle_part &part = target.part( index );
        choices.push_back( { part.get_base().uid().get_value(), part.fuel_current().str(), part.enabled } );
    }
    bool changed = false;
    while( true ) {
        std::vector<ccb::sim::prompts::PromptMenuOption> menu_opts;
        menu_opts.emplace_back( 0, "finish", _( "Finish engine configuration" ), true, 'q' );
        std::vector<std::pair<size_t, itype_id>> options;
        for( size_t i = 0; i < choices.size(); ++i ) {
            const vehicle_part &part = target.part( target.engines[i] );
            for( const itype_id &fuel : part.info().engine_info->fuel_opts ) {
                const bool active = choices[i].enabled && choices[i].fuel == fuel.str();
                options.emplace_back( i, fuel );
                const bool enabled = part.is_available() &&
                                     ( active || ccb::domains::vehicles::fuel::is_perpetual_type( target,  part ) || target.fuel_left( here, fuel ) );
                menu_opts.emplace_back(
                    static_cast<int>( options.size() ),
                    "engine_" + std::to_string( options.size() ),
                    string_format( "[%s] %s %s", active ? "x" : " ",
                                   part.name(), fuel->nname( 1 ) ),
                    enabled );
            }
        }
        ccb::sim::prompts::PromptMenuConfig cfg;
        cfg.title = _( "Toggle which?" );
        cfg.allow_cancel = true;
        const int ret = ccb::sim::prompts::choose_gameplay_menu(
                            "vehicle_control::engines", cfg, menu_opts );
        if( ret <= 0 || static_cast<size_t>( ret ) > options.size() ) {
            break;
        }
        const auto &option = options[ret - 1];
        vehicle_engine_selection &choice = choices[option.first];
        if( choice.fuel == option.second.str() ) {
            choice.enabled = !choice.enabled;
        } else {
            choice.fuel = option.second.str();
        }
        changed = true;
    }
    if( !changed ) {
        return std::nullopt;
    }
    // Send only changed parts. No preview mutates the vehicle or starts engines.
    for( size_t i = 0; i < choices.size(); ++i ) {
        const vehicle_part &part = target.part( target.engines[i] );
        if( choices[i].enabled != part.enabled || choices[i].fuel != part.fuel_current().str() ) {
            selection->engines.push_back( choices[i] );
        }
    }
    return selection;
}

std::optional<vehicle_control_selection> query_owned_vehicle_menu( Character &who, map &here,
        vehicle &target, const tripoint_abs_ms &position, const item_location *remote_source )
{
    const std::vector<std::pair<std::string, std::string>> options = {
        { "take", _( "Take control" ) },
        { "release", _( "Let go of controls" ) },
        { "stop_driving", _( "Stop driving" ) },
        {
            target.engine_on ? "stop" : "start", target.engine_on ?
            _( "Turn off the engine" ) : _( "Turn on the engine" )
        },
        { "engines", _( "Control individual engines" ) },
        { "horn", _( "Honk horn" ) },
        { "hotwire", _( "Hotwire" ) },
        { "alarm", _( "Trigger the alarm" ) },
        { "smash_alarm", _( "Try to smash alarm" ) },
        { "autopilot", _( "Control autopilot" ) },
        { "electronics", _( "Vehicle electronics" ) },
        { "appliance", _( "Use installed appliance" ) },
        { "water", _( "Use vehicle water" ) },
        { "heating", _( "Heat items with a vehicle tool" ) },
        { "repair", _( "Repair items with a vehicle tool" ) },
        { "toolstation", _( "Attach or detach vehicle tools" ) },
        { "tool_use", _( "Use a vehicle tool" ) },
        { "turret", _( "Turret controls" ) },
        { "turret_direct", _( "Aim this turret directly" ) },
        { "harness", _( "Harness an animal" ) },
        { "fold", _( "Fold vehicle" ) }
    };
    std::vector<ccb::sim::prompts::PromptMenuOption> menu_opts;
    menu_opts.reserve( options.size() );
    for( size_t i = 0; i < options.size(); ++i ) {
        const auto &action = options[i].first;
        const bool autopilot = action == "autopilot";
        const bool enabled = ( !autopilot || target.has_part( "AUTOPILOT" ) || target.autopilot_on ) &&
                             vehicle_control_accessible( who, here, target, position,
                                     autopilot ? "autopilot_stop" : action, remote_source );
        menu_opts.emplace_back( static_cast<int>( i ), action, options[i].second, enabled );
    }
    ccb::sim::prompts::PromptMenuConfig cfg;
    cfg.title = _( "Vehicle controls" );
    cfg.allow_cancel = true;
    const int ret = ccb::sim::prompts::choose_gameplay_menu(
                        "vehicle_control::menu", cfg, menu_opts );
    if( ret < 0 || static_cast<size_t>( ret ) >= options.size() ) {
        return std::nullopt;
    }
    const std::string &action = options[ret].first;
    return action == "autopilot" ? query_vehicle_autopilot( who, here, target,
            position, remote_source ) :
           action == "engines" ? query_vehicle_engines( who, here, target, position, remote_source ) :
           action == "electronics" ? query_vehicle_electronics( who, here, target, position, remote_source ) :
           action == "appliance" ? query_vehicle_appliance( who, here, target, position ) :
           action == "water" ? query_vehicle_water( who, here, target, position ) :
           action == "heating" ? query_vehicle_heating( who, here, target, position ) :
           action == "repair" ? query_vehicle_repair( who, here, target, position ) :
           action == "toolstation" ? query_vehicle_toolstation( who, here, target, position ) :
           action == "tool_use" ? query_vehicle_tool_use( who, here, target, position ) :
           action == "turret" ? query_vehicle_turrets( who, here, target, position, {}, remote_source ) :
           action == "turret_direct" ? query_vehicle_turrets( who, here, target, position, "fire_direct" ) :
           action == "harness" ? query_vehicle_harness( who, here, target, position ) :
           query_vehicle_control( who, here, target, position, action, remote_source );
}

std::optional<vehicle_control_selection> query_vehicle_autopilot( Character &who, map &here,
        vehicle &target, const tripoint_abs_ms &position, const item_location *remote_source )
{
    std::vector<ccb::sim::prompts::PromptMenuOption> menu_opts;
    const auto add_choice = [&]( const std::string & binding, const std::string & label,
    const std::string & description ) {
        std::string full_desc = description;
        if( target.is_locked ) {
            full_desc += "\n" + std::string( _( "Vehicle is locked." ) );
        }
        ccb::sim::prompts::PromptMenuOption opt(
            static_cast<int>( menu_opts.size() ), binding, label, !target.is_locked,
            -1, full_desc );
        opt.binding = binding;
        menu_opts.push_back( std::move( opt ) );
    };
    add_choice( "CONTROL_AUTOPILOT_PATROL", _( "Patrol…" ),
                _( "Program the autopilot to patrol a nearby vehicle patrol zone.  If no zones are nearby, you will be prompted to create one." ) );
    add_choice( "CONTROL_AUTOPILOT_FOLLOW", _( "Follow…" ),
                _( "Program the autopilot to follow you.  It might be a good idea to have a remote control available to tell it to stop, too." ) );
    add_choice( "CONTROL_AUTOPILOT_STOP", _( "Stop…" ),
                _( "Stop all autopilot related activities." ) );
    add_choice( "CONTROL_AUTOPILOT_CAS", target.precollision_on ?
                _( "Disable pre-collision system" ) : _( "Enable pre-collision system" ),
                _( "Toggle pre-collision system" ) );
    ccb::sim::prompts::PromptMenuConfig cfg;
    cfg.title = _( "Choose action for the autopilot" );
    cfg.input_category = "VEHICLE";
    cfg.hilight_disabled = true;
    cfg.desc_enabled = true;
    cfg.allow_cancel = true;
    const int selected = ccb::sim::prompts::choose_gameplay_menu(
                             "vehicle_control::autopilot", cfg, menu_opts );
    if( selected < 0 ) {
        return std::nullopt;
    }
    const ccb::sim::WorldRuntime *const wr = who.world() != nullptr ? who.world() :
                                             ( target.world() != nullptr ? target.world() : here.world() );
    const cata_mp::world_session *mp_session =
        wr != nullptr ? wr->multiplayer_session() : nullptr;
    if( selected == 0 && ( mp_session == nullptr || !cata_mp::is_client_mode( *mp_session ) ) &&
        ( wr == nullptr || wr->zones() == nullptr ||
          !wr->zones()->has_near(
              zone_type_id( "VEHICLE_PATROL" ), target.pos_abs(),
              MAX_VIEW_DISTANCE, who.get_faction()->id ) ) ) {
        // Preserve the local zone editor. A remote request uses server zones;
        // it must never open the host's editor while processing an action.
        ccb::sim::prompts::display_zone_manager_ui();
        return std::nullopt;
    }
    const std::string action = selected == 0 ? "autopilot_patrol" :
                               selected == 1 ? "autopilot_follow" : selected == 2 ? "autopilot_stop" :
                               target.precollision_on ? "precollision_off" : "precollision_on";
    return query_vehicle_control( who, here, target, position, action, remote_source );
}

namespace
{
void smash_vehicle_alarm( Character &player_character, map &here, vehicle &target )
{
    int idx_security = -1;
    int idx_controls = -1;
    for( const int p : target.speciality ) { //get security and controls location
        const vehicle_part &vp = target.part( p );
        if( vp.info().has_flag( "SECURITY" ) && !vp.is_broken() ) {
            idx_security = p;
            idx_controls = target.part_with_feature( vp.mount, "CONTROLS", true );
            break;
        }
    }
    if( idx_controls < 0 || idx_security < 0 ) {
        debugmsg( "No security system found on vehicle." );
        return; // both must be valid parts
    }
    vehicle_part &vp_controls = target.part( idx_controls );
    vehicle_part &vp_security = target.part( idx_security );
    ///\EFFECT_MECHANICS reduces chance of damaging controls when smashing security system
    const float skill = player_character.get_skill_level( skill_id( "mechanics" ) );
    const int percent_controls = 70 / ( 1 + skill );
    const int percent_alarm = ( skill + 3 ) * 10;
    const int rand = ccb::sim::random::range( player_character.world(),  1, 100 );

    if( percent_controls > rand ) {
        ccb::domains::vehicles::collision::damage_direct( target,  here, vp_controls, vp_controls.info().durability / 4 );

        if( vp_controls.removed || vp_controls.is_broken() ) {
            player_character.body_state().controlling_vehicle = false;
            target.is_alarm_on = false;
            player_character.add_msg_if_player( _( "You destroy the controls…" ) );
        } else {
            player_character.add_msg_if_player( _( "You damage the controls." ) );
        }
    }
    if( percent_alarm > rand ) {
        ccb::domains::vehicles::collision::damage_direct( target,  here, vp_security, vp_security.info().durability / 5 );
        // chance to disable alarm immediately, or disable on destruction
        if( percent_alarm / 4 > rand || vp_security.is_broken() ) {
            target.is_alarm_on = false;
        }
    }
    player_character.add_msg_if_player( target.is_alarm_on ? _( "The alarm keeps going." ) :
                                        _( "The alarm stops." ) );
}
bool validate_vehicle_control_selection( Character &who, map &here, vehicle &target,
        const vehicle_control_selection &selection )
{
    if( selection.management ) {
        return false;
    }
    if( ( selection.action == "electronics" ) != selection.electronics.has_value() ||
        ( selection.electronics &&
          !valid_vehicle_electronics_selection( who, here, target, *selection.electronics ) ) ) {
        return false;
    }
    if( ( selection.action == "appliance" ) != selection.appliance.has_value() ||
        ( selection.appliance && !valid_vehicle_appliance_selection( who, here, target,
                selection.position, *selection.appliance ) ) ) {
        return false;
    }
    const bool siphon = selection.action == "siphon";
    if( ( selection.action == "water" || siphon ) != selection.water.has_value() ||
        ( selection.water &&
          ( siphon != ( selection.water->operation == "siphon" ||
                        selection.water->operation == "siphon_drink" ) ||
            !valid_vehicle_water_selection( who, here, target,
                                            selection.position, *selection.water ) ) ) ) {
        return false;
    }
    if( ( selection.action == "heating" ) != selection.heating.has_value() ||
        ( selection.heating && !valid_vehicle_heating( who, here, target,
                selection.position, *selection.heating ) ) ) {
        return false;
    }
    if( ( selection.action == "repair" ) != selection.repair.has_value() ||
        ( selection.repair && !valid_vehicle_repair( who, here, target, selection.position,
                *selection.repair ) ) ) {
        return false;
    }
    if( ( selection.action == "toolstation" ) != selection.toolstation.has_value() ||
        ( selection.toolstation && !valid_vehicle_tool_selection( who, here, target,
                selection.position, *selection.toolstation ) ) ) {
        return false;
    }
    if( ( selection.action == "tool_use" ) != selection.tool_use.has_value() ||
        ( selection.tool_use && !valid_vehicle_tool_use( who, here, target,
                selection.position, *selection.tool_use ) ) ) {
        return false;
    }
    if( ( selection.action == "turret" || selection.action == "turret_direct" ) !=
        selection.turret.has_value() ||
        ( selection.turret &&
          ( ( selection.action == "turret_direct" ) != ( selection.turret->operation == "fire_direct" ) ||
            !valid_vehicle_turret_control( who, here, target, *selection.turret ) ) ) ) {
        return false;
    }
    if( ( selection.action == "harness" ) != selection.harness.has_value() ||
        ( selection.harness && !valid_vehicle_harness( who, here, target, selection.position,
                *selection.harness ) ) ) {
        return false;
    }
    return true;
}

std::optional<bool> execute_vehicle_subsystem_action( Character &who, map &here, vehicle &target,
        const vehicle_control_selection &selection, const character_action_guard &lifetime )
{
    if( selection.electronics ) {
        return execute_vehicle_electronics( who, here, target, *selection.electronics );
    }
    if( selection.appliance ) {
        return execute_vehicle_appliance( who, here, target, selection.position, *selection.appliance );
    }
    if( selection.repair ) {
        return execute_vehicle_repair( who, *selection.repair );
    }
    if( selection.tool_use ) {
        return execute_vehicle_tool_use( who, here, target, selection.position, *selection.tool_use );
    }
    if( selection.turret ) {
        return execute_vehicle_turret_control( who, here, target, *selection.turret );
    }
    if( selection.harness ) {
        return execute_vehicle_harness( who, here, target, selection.position, *selection.harness );
    }
    if( selection.toolstation ) {
        return execute_vehicle_tool_selection( who, here, target, selection.position,
                                               *selection.toolstation );
    }
    if( selection.heating ) {
        return execute_vehicle_heating( who, here, target, selection.position, *selection.heating );
    }
    if( selection.water ) {
        return execute_vehicle_water( who, here, target, selection.position, *selection.water,
                                      selection.allow_theft );
    }
    if( selection.action == "fold" ) {
        who.assign_activity( vehicle_folding_activity_actor( target ) );
        return lifetime && who.mind().activity.id() == activity_id( "ACT_VEHICLE_FOLD" );
    }
    if( selection.action == "horn" ) {
        ccb::domains::vehicles::interaction::honk_horn( target, here, who );
        return true;
    }
    if( selection.action == "autopilot_patrol" ) {
        const ccb::sim::WorldRuntime *const wr = who.world() != nullptr ? who.world() :
                                                 ( target.world() != nullptr ? target.world() : here.world() );
        if( wr == nullptr || wr->zones() == nullptr ||
            !wr->zones()->has_near(
                zone_type_id( "VEHICLE_PATROL" ), target.pos_abs(),
                MAX_VIEW_DISTANCE, who.get_faction()->id ) ) {
            who.add_msg_if_player( _( "No vehicle patrol zone nearby." ) );
            return false;
        }
        ccb::domains::vehicles::autopilot::enable_patrol( target, here, who );
        return true;
    }
    if( selection.action == "autopilot_follow" ) {
        ccb::domains::vehicles::autopilot::stop_autodriving( target, false );
        target.autopilot_on = true;
        target.is_following = true;
        target.following_character = who.getID();
        target.is_patrolling = false;
        if( !target.engine_on ) {
            ccb::domains::vehicles::fuel::start_engines( target, here, &who );
        }
        return true;
    }
    if( selection.action == "autopilot_stop" ) {
        ccb::domains::vehicles::autopilot::stop_autodriving( target );
        target.autopilot_on = false;
        target.following_character.reset();
        target.stop_engines( here );
        who.add_msg_if_player( _( "You turn the engine off." ) );
        return true;
    }
    if( selection.action == "precollision_on" || selection.action == "precollision_off" ) {
        target.precollision_on = selection.action == "precollision_on";
        who.add_msg_if_player( target.precollision_on ? _( "You turn on pre-collision system." ) :
                               _( "You turn off pre-collision system." ) );
        return true;
    }
    if( selection.action == "hotwire" ) {
        const float skill = std::max( 1.0f, who.get_skill_level( skill_id( "mechanics" ) ) );
        who.assign_activity( hotwire_car_activity_actor( to_moves<int>( 6000_seconds / skill ),
                             selection.position, selection.vehicle_id ) );
        return true;
    }
    if( selection.action == "alarm" ) {
        target.is_alarm_on = true;
        who.add_msg_if_player( _( "You trigger the alarm!" ) );
        return true;
    }
    if( selection.action == "smash_alarm" ) {
        smash_vehicle_alarm( who, here, target );
        return true;
    }
    return std::nullopt;
}

bool execute_vehicle_engines_selection( Character &who, map &here, vehicle &target,
                                        const vehicle_control_selection &selection )
{
    std::set<int64_t> seen;
    std::vector<std::pair<int, const vehicle_engine_selection *>> changes;
    for( const vehicle_engine_selection &choice : selection.engines ) {
        if( choice.part_id <= 0 || !seen.insert( choice.part_id ).second ) {
            return false;
        }
        const auto found = std::find_if( target.engines.begin(), target.engines.end(),
        [&]( int index ) {
            return target.part( index ).get_base().uid().get_value() == choice.part_id;
        } );
        if( found == target.engines.end() ) {
            return false;
        }
        const vehicle_part &part = target.part( *found );
        const itype_id fuel( choice.fuel );
        const auto &fuels = part.info().engine_info->fuel_opts;
        if( !part.is_available() || std::find( fuels.begin(), fuels.end(), fuel ) == fuels.end() ||
            ( choice.enabled && !ccb::domains::vehicles::fuel::is_perpetual_type( target, part ) &&
              !target.fuel_left( here, fuel ) ) ) {
            return false;
        }
        if( part.enabled != choice.enabled || part.fuel_current() != fuel ) {
            changes.emplace_back( *found, &choice );
        }
    }
    if( changes.empty() ) {
        return true;
    }
    const bool was_running = target.engine_on;
    for( const auto &change : changes ) {
        vehicle_part &part = target.part( change.first );
        part.fuel_set( itype_id( change.second->fuel ) );
        part.enabled = change.second->enabled;
    }
    ccb::domains::vehicles::kinematics::invalidate_mass( target );
    target.stop_engines( here );
    const int safe_speed = target.safe_velocity( here );
    if( target.velocity > safe_speed ) {
        target.cruise_velocity = safe_speed;
    }
    who.add_msg_if_player( was_running ?
                           _( "You turn off the %s's engines to change their configurations." ) :
                           _( "You change the %s's engine configuration." ), target.name );
    if( std::any_of( target.engines.begin(), target.engines.end(),
    [&]( int index ) {
    return target.part( index ).enabled;
    } ) ) {
        ccb::domains::vehicles::fuel::start_engines( target, here, &who );
    }
    return true;
}

bool execute_vehicle_drive_state( Character &who, map &here, vehicle &target,
                                  const vehicle_control_selection &selection, const bool taking )
{
    if( selection.action == "release" || selection.action == "stop_driving" ) {
        target.turning_arc.reset();
        if( selection.action == "stop_driving" ) {
            ccb::domains::vehicles::power_grid::disable_smart_controller_if_needed( target );
            target.stop_engines( here );
        }
        who.body_state().controlling_vehicle = false;
        if( resolve_remote_vehicle( who, here ) == &target ) {
            set_remote_vehicle( who, here, nullptr );
        }
        who.add_msg_if_player( _( "You let go of the controls." ) );
        return true;
    }
    if( selection.action == "stop" ) {
        ccb::domains::vehicles::power_grid::disable_smart_controller_if_needed( target );
        target.stop_engines( here );
        who.add_msg_if_player( _( "You turn the engine off." ) );
        return true;
    }
    if( taking ) {
        if( resolve_remote_vehicle( who, here ) != &target ) {
            const optional_vpart_position seat = here.veh_at( who.pos_bub() );
            if( seat && seat->part_with_feature( VPFLAG_BOARDABLE, false ) ) {
                ccb::domains::maps::board_vehicle( here, who.pos_bub(), &who );
            }
        }
        if( target.engine_on ) {
            who.body_state().controlling_vehicle = true;
            who.add_msg_if_player( _( "You take control of the %s." ), target.name );
        }
        target.is_following = false;
        target.following_character.reset();
        target.is_patrolling = false;
        target.autopilot_on = false;
        target.is_autodriving = false;
    }
    if( !target.engine_on ) {
        ccb::domains::vehicles::fuel::start_engines( target, here, &who, taking );
    }
    return true;
}
} // namespace

bool execute_vehicle_control( Character &who, map &here,
                              const vehicle_control_selection &selection, const item_location *remote_source )
{
    vehicle *target = vehicle::find_vehicle_by_uid( here, selection.vehicle_id );
    if( !target || who.mind().activity || who.get_moves() <= 0 ||
        !vehicle_control_accessible( who, here, *target, selection.position, selection.action,
                                     remote_source ) ) {
        return false;
    }
    if( selection.action == "management" ) {
        return selection.management && execute_vehicle_management( who, here, *target, selection );
    }
    if( !validate_vehicle_control_selection( who, here, *target, selection ) ) {
        return false;
    }
    const bool siphon = selection.action == "siphon";
    const bool taking = selection.action == "take";
    const bool theft_check = taking || selection.action == "engines" || selection.action == "hotwire" ||
                             selection.action == "alarm" || selection.action == "smash_alarm" ||
                             selection.action == "horn" || selection.action == "electronics" ||
                             selection.action == "appliance" || selection.action == "water" || siphon ||
                             selection.action == "heating" || selection.action == "repair" ||
                             selection.action == "toolstation" || selection.action == "tool_use" ||
                             selection.action == "turret" || selection.action == "harness" || selection.action == "fold" ||
                             autopilot_action( selection.action );
    if( theft_check && target->has_owner() && !target->is_owned_by( who ) && !selection.allow_theft ) {
        return false;
    }
    const character_action_guard lifetime( who );
    const on_out_of_scope retain_remote_start( [&]() {
        if( lifetime && remote_source && who.mind().activity.actor ) {
            who.mind().activity.actor->allow_remote_start(
                who, *remote_source, selection.vehicle_id );
        }
    } );
    if( taking ) {
        const item_location weapon = who.get_wielded_item();
        if( weapon && who.worn_with_flag( flag_RESTRICT_HANDS ) ) {
            return false;
        }
        if( weapon && ( !ccb::domains::character::has_two_arms_lifting( who ) ||
                        ccb::domains::items::is_two_handed( *weapon, who ) ) ) {
            if( !selection.unwield || weapon->uid().get_value() != selection.weapon_id ||
                !execute_item_disposition( who, weapon, *selection.unwield ) ) {
                return false;
            }
            if( !lifetime || who.mind().activity || who.get_wielded_item() ) {
                return false;
            }
            target = vehicle::find_vehicle_by_uid( here, selection.vehicle_id );
            if( !target ||
                !vehicle_control_accessible( who, here, *target, selection.position, selection.action,
                                             remote_source ) ) {
                return false;
            }
        }
    }
    if( theft_check ) {
        if( !target->handle_potential_theft( who, false, false ) || !lifetime ) {
            return false;
        }
        target = vehicle::find_vehicle_by_uid( here, selection.vehicle_id );
        if( !target || who.mind().activity ||
            !vehicle_control_accessible( who, here, *target, selection.position, selection.action,
                                         remote_source ) ) {
            return false;
        }
    }
    if( const std::optional<bool> handled =
            execute_vehicle_subsystem_action( who, here, *target, selection, lifetime ) ) {
        return *handled;
    }
    if( selection.action == "engines" ) {
        return execute_vehicle_engines_selection( who, here, *target, selection );
    }
    return execute_vehicle_drive_state( who, here, *target, selection, taking );
}

bool cata_mp::client_siphon_vehicle( Character &who, map &here, vehicle &target,
                                     const vehicle_part &part )
{
    ccb::sim::WorldRuntime *wr = nullptr;
    const auto *const mp_session = resolve_client_session( who, here, target, wr );
    if( mp_session == nullptr ) {
        return false;
    }
    const auto anchor = vehicle_access_point( who, here, target );
    if( !anchor || who.get_moves() <= 0 || is_client_waiting_for_ack( *mp_session ) ||
        !part.is_tank() || part.get_base().empty() ) {
        return true;
    }
    const character_action_guard actor( who );
    const auto context = here.get_context_reference();
    const auto vehicle_ref = target.get_safe_reference();
    const tripoint_abs_ms origin = who.pos_abs();
    const auto current = [&]() {
        return actor && context && vehicle_ref && who.pos_abs() == origin;
    };
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( who.world() ) );
    const item contents = part.get_base().only_item();
    vehicle_water_selection choice;
    choice.operation = "siphon";
    choice.tank = part.get_base().uid().get_value();
    choice.liquid = contents.uid().get_value();
    choice.destination = query_liquid_destination( who, contents, &part.get_base(),
                         choice.liquid, true );
    if( choice.destination->kind == LD_NULL || !current() ) {
        return true;
    }
    bool drink_theft = false;
    if( choice.destination->kind == LD_CONSUME ) {
        if( !ccb::domains::character::will_eat( who,  contents, true ).success() || !current() ||
            !query_consumption_ownership( contents, who ) || !current() ) {
            return true;
        }
        drink_theft = !contents.is_owned_by( who, true );
        choice.operation = "siphon_drink";
        choice.allow_consequences = true;
        choice.destination.reset();
    }
    auto request = query_vehicle_control( who, here, target, *anchor, "siphon" );
    if( request && current() ) {
        request->allow_theft = request->allow_theft || drink_theft;
        request->water = std::move( choice );
        client_vehicle_control( *wr, *request );
    }
    return true;
}

bool cata_mp::client_manage_vehicle( Character &who, map &here, vehicle &target,
                                     vehicle_management_selection choice, const vehicle_part *part )
{
    ccb::sim::WorldRuntime *wr = nullptr;
    const auto *const mp_session = resolve_client_session( who, here, target, wr );
    if( mp_session == nullptr ) {
        return false;
    }
    const auto anchor = vehicle_access_point( who, here, target );
    if( !anchor || who.get_moves() <= 0 || is_client_waiting_for_ack( *mp_session ) ) {
        return true;
    }
    vehicle_control_selection request;
    request.action = "management";
    request.vehicle_id = target.uid().get_value();
    request.position = part ? target.abs_part_pos( *part ) : *anchor;
    choice.origin = who.pos_abs();
    choice.owner = target.get_owner();
    choice.part_id = part ? part->get_base().uid().get_value() : 0;
    if( management_requires_owner( target, choice.operation ) && target.has_owner() &&
        !target.is_owned_by( who ) ) {
        return true;
    }
    const character_action_guard actor( who );
    const auto context = here.get_context_reference();
    const auto vehicle_ref = target.get_safe_reference();
    if( choice.operation != "hide_wiring" && target.has_owner() && !target.is_owned_by( who ) ) {
        request.allow_theft = ccb::sim::prompts::confirm_actor_yn_or_decline(
                                  who, "vehicle_control::management_ownership",
                                  string_format(
                                      _( "This vehicle belongs to: %s, there may be consequences if you are observed interacting with it, continue?" ),
                                      target.get_owner_name() ) );
        if( !request.allow_theft ) {
            return true;
        }
    }
    if( actor && context && vehicle_ref && who.pos_abs() == choice.origin ) {
        request.management = std::move( choice );
        client_vehicle_control( *wr, request );
    }
    return true;
}
