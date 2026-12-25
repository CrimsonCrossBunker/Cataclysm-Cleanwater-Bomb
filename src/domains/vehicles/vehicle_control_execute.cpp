#include "domains/vehicles/vehicle_control.h"

#include <algorithm>
#include <set>
#include <cstdlib>
#include <string>
#include <utility>

#include "domains/map/clzones.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/gates.h"
#include "domains/npc/faction.h"
#include "sim/world/world_session_hooks.h"
#include "domains/systems/debug.h"
#include "activities/actor_defs_combat_tech.h"
#include "activities/actor_defs_common.h"
#include "activities/actor_defs_vehicle_leisure.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/character/skill.h"
#include "domains/items/itype.h"
#include "domains/items/item_uid.h"
#include "domains/vehicles/veh_utils.h"
#include "domains/vehicles/vehicle_uid.h"
#include "sim/prompts/item_prompt_port.h"
#include "sim/world/world_runtime.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_sleep.h"
#include "domains/vehicles/vehicle_topology_ops.h"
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
#include "domains/systems/rng.h"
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
#include "domains/vehicles/vehicle_wood_gasifier.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "domains/vehicles/vehicle_control_internal.h"
#include "domains/character/character.h"
#include "domains/vehicles/vehicle.h"
#include "domains/map/map.h"
#include "domains/npc/npc.h"

namespace
{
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

const ccb::sim::session::IMpSessionHooks *resolve_client_hooks( const Character &who,
        const map &here, const vehicle &target, ccb::sim::WorldRuntime *&out_wr )
{
    out_wr = who.world() != nullptr ? who.world() :
             ( target.world() != nullptr ? target.world() : here.world() );
    const ccb::sim::session::IMpSessionHooks *const hooks =
        out_wr != nullptr ? out_wr->mp_hooks() : nullptr;
    return hooks != nullptr && hooks->is_client_mode( *out_wr ) ? hooks : nullptr;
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

bool hood_panels_locked( const vehicle &target, int part )
{
    for( const std::vector<int> &panels :
         ccb::domains::vehicles::topology::find_lines_of_parts( target, part, "OPENABLE" ) ) {
        for( const int panel : panels ) {
            if( target.part( panel ).locked &&
                ccb::domains::vehicles::interaction::part_has_lock( target, panel ) ) {
                return true;
            }
        }
    }
    return false;
}

bool valid_hood_management( const Character &who, const vehicle &target,
                            const tripoint_abs_ms &position, const std::string &operation,
                            int part, const vehicle_part &selected )
{
    const bool opening = operation == "open_hood";
    const point size = target.effective_sub_size( selected );
    const int reach = 1 + ( target.is_subtile() ?
                            ( std::max( size.x, size.y ) + 15 ) / 16 : 0 );
    if( opening && hood_panels_locked( target, part ) ) {
        return false;
    }
    return selected.info().has_flag( "ENGINE_HOOD" ) && selected.is_available() &&
           selected.open != opening && rl_dist( who.pos_abs(), position ) <= reach &&
           ( !opening || !selected.locked ||
             !ccb::domains::vehicles::interaction::part_has_lock( target, part ) );
}
} // namespace

namespace ccb::internal::vehicle_control_split
{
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
        return choice.part_id == 0 && !who.body_state().controlling_vehicle &&
               std::abs( target.velocity ) <= 100 &&
               choice.fuel.is_valid() && choice.fuel != battery && choice.fuel->phase == phase_id::SOLID &&
               target.fuel_left( here, choice.fuel ) >= ( choice.fuel == plutonium ? PLUTONIUM_CHARGES : 1 );
    }
    if( part < 0 ) {
        return false;
    }
    const vehicle_part &selected = target.part( part );
    if( choice.operation == "open_hood" || choice.operation == "close_hood" ) {
        return valid_hood_management( who, target, position, choice.operation, part, selected );
    }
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
} // namespace ccb::internal::vehicle_control_split

namespace
{
bool execute_vehicle_management( Character &who, map &here, vehicle &target,
                                 const vehicle_control_selection &request )
{
    const vehicle_management_selection &choice = *request.management;
    const int part = management_part( target, request.position, choice.part_id );
    const bool check_theft = choice.operation != "hide_wiring";
    if( !ccb::internal::vehicle_control_split::valid_vehicle_management(
            who, here, target, request.position, choice, part ) ||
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
    if( choice.operation == "open_hood" || choice.operation == "close_hood" ) {
        if( !ccb::internal::vehicle_control_split::valid_vehicle_management(
                who, here, target, request.position, choice, current_part ) ) {
            return false;
        }
        const bool opening = choice.operation == "open_hood";
        if( opening ) {
            ccb::domains::vehicles::interaction::open( target, here, current_part );
        } else {
            if( !ccb::domains::vehicles::interaction::can_close( target, current_part, who ) ) {
                return false;
            }
            ccb::domains::vehicles::interaction::close( target, here, current_part );
        }
        if( actor && context ) {
            who.mod_moves( -doors::opening_moves() );
        }
        return true;
    }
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
} // namespace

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
            if( idx_controls < 0 && target.is_subtile() ) {
                const auto subtile_ctrl = vpart_position( target, p ).part_with_feature( "CONTROLS", true );
                idx_controls = subtile_ctrl ? subtile_ctrl->part_index() : -1;
            }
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
        ccb::domains::vehicles::collision::damage_direct( target,  here, vp_controls,
                vp_controls.info().durability / 4 );

        if( vp_controls.removed || vp_controls.is_broken() ) {
            player_character.body_state().controlling_vehicle = false;
            target.is_alarm_on = false;
            player_character.add_msg_if_player( _( "You destroy the controls…" ) );
        } else {
            player_character.add_msg_if_player( _( "You damage the controls." ) );
        }
    }
    if( percent_alarm > rand ) {
        ccb::domains::vehicles::collision::damage_direct( target,  here, vp_security,
                vp_security.info().durability / 5 );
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
    if( selection.action == "wood_gas_light" ) {
        return ccb::domains::vehicles::gasifier::light_wood_gasifier( target, here, who );
    }
    if( selection.action == "wood_gas_extinguish" ) {
        return ccb::domains::vehicles::gasifier::extinguish_wood_gasifier( target, here, who );
    }
    if( selection.action == "wood_gas_status" ) {
        ccb::domains::vehicles::gasifier::report_wood_gasifier_status( target, here, who );
        return true;
    }
    if( selection.action == "transmission_manual" || selection.action == "transmission_auto" ) {
        target.set_transmission_manual_mode( selection.action == "transmission_manual" );
        who.mod_moves( -25 );
        who.add_msg_if_player( target.is_manual_transmission() ?
                               _( "You select manual shifting.  Use - and = to change gear." ) :
                               _( "You select automatic shifting." ) );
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
    target.enchantment_cache_dirty = true;
    ccb::domains::vehicles::sleep::wake_vehicle( here, target, false );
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

void board_operator_at_seat( Character &who, map &here )
{
    const optional_vpart_position seat = here.veh_at( who.pos_bub() );
    if( !seat ) {
        return;
    }
    if( seat->vehicle().is_subtile() ) {
        const std::optional<vpart_reference> ctrl = seat->avail_part_with_feature( "CONTROLS" );
        const std::optional<vpart_reference> board_part =
            ctrl ? ctrl->part_with_feature( VPFLAG_BOARDABLE, true ) : std::nullopt;
        if( board_part ) {
            ccb::domains::maps::board_vehicle_part( here, seat->vehicle(), board_part->part_index(), &who );
            return;
        }
    }
    if( seat->part_with_feature( VPFLAG_BOARDABLE, true ) ) {
        ccb::domains::maps::board_vehicle( here, who.pos_bub(), &who );
    }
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
            board_operator_at_seat( who, here );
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
    const bool allow_locked_electronics = selection.action == "electronics" &&
                                          selection.electronics.has_value() &&
                                          vehicle_electronics_allowed_when_locked( *selection.electronics );
    if( !target || who.mind().activity || who.get_moves() <= 0 ||
        !vehicle_control_accessible( who, here, *target, selection.position, selection.action,
                                     remote_source, allow_locked_electronics ) ) {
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
                             ccb::internal::vehicle_control_split::autopilot_action( selection.action ) ||
                             ccb::internal::vehicle_control_split::transmission_mode_action( selection.action );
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
                                             remote_source, allow_locked_electronics ) ) {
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
                                         remote_source, allow_locked_electronics ) ) {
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
    const auto *const mp_hooks = resolve_client_hooks( who, here, target, wr );
    if( mp_hooks == nullptr ) {
        return false;
    }
    const auto anchor = ccb::internal::vehicle_control_split::vehicle_access_point( who, here, target );
    if( !anchor || who.get_moves() <= 0 || mp_hooks->is_client_waiting_for_ack( *wr ) ||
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
        mp_hooks->client_vehicle_control( *wr, *request );
    }
    return true;
}

bool cata_mp::client_manage_vehicle( Character &who, map &here, vehicle &target,
                                     vehicle_management_selection choice, const vehicle_part *part )
{
    ccb::sim::WorldRuntime *wr = nullptr;
    const auto *const mp_hooks = resolve_client_hooks( who, here, target, wr );
    if( mp_hooks == nullptr ) {
        return false;
    }
    const auto anchor = ccb::internal::vehicle_control_split::vehicle_access_point( who, here, target );
    if( !anchor || who.get_moves() <= 0 || mp_hooks->is_client_waiting_for_ack( *wr ) ) {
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
        mp_hooks->client_vehicle_control( *wr, request );
    }
    return true;
}
