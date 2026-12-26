#include "domains/vehicles/vehicle_control.h"

#include <cstdlib>
#include <string>
#include <utility>

#include "domains/map/clzones.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/npc/faction.h"
#include "sim/world/world_session_hooks.h"
#include "domains/systems/debug.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/character/skill.h"
#include "domains/items/itype.h"
#include "domains/items/item_uid.h"
#include "domains/vehicles/veh_utils.h"
#include "domains/vehicles/vehicle_uid.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/prompts/item_prompt_port.h"
#include "sim/world/world_runtime.h"
#include "domains/vehicles/veh_type.h"
#include "domains/character/character_action_guard.h"
#include "domains/items/flag.h"
#include "domains/items/item_consumption.h"
#include "domains/items/item_location.h"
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
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "domains/vehicles/vehicle_control_internal.h"
#include "domains/map/map.h"
#include "domains/character/character.h"
#include "domains/vehicles/vehicle.h"

bool remote_vehicle_accessible( const Character &who, map &here, const vehicle &target,
                                const item_location &controller )
{
    if( who.is_dead_state() || !controller || !controller.held_by( who ) || controller->is_broken() ||
        !controller->type->can_use( "REMOTEVEH" ) ||
        !ccb::domains::items::ammo_sufficient( *( controller ),  &who, "REMOTEVEH" ) ||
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
               at->avail_part_with_feature( "ANIMAL_CTRL" ).has_value();
    }
    if( action == "turret_direct" ) {
        return position == who.pos_abs() &&
               at->avail_part_with_feature( "TURRET" ).has_value();
    }
    if( action == "turret" ) {
        return !target.is_locked && target.has_part( "TURRET" ) &&
               ( remote_source || resolve_remote_vehicle( who, here ) == &target ||
                 ( position.z() == who.pos_abs().z() && rl_dist( who.pos_abs(), position ) <= 1 &&
                   at->avail_part_with_feature( "CONTROLS" ).has_value() ) );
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
    const bool controls = at->avail_part_with_feature( "CONTROLS" ).has_value();
    const bool reins = at->avail_part_with_feature( "CONTROL_ANIMAL" ).has_value() &&
                       ccb::domains::vehicles::fuel::has_engine_type( target, itype_id( "animal" ), false ) &&
                       ccb::domains::vehicles::fuel::get_harnessed_animal( target, here );
    if( electronics ? ( !target.is_appliance() &&
                        !at->avail_part_with_feature( "CTRL_ELECTRONIC" ).has_value() &&
                        !at->avail_part_with_feature( "REMOTE_CONTROLS" ).has_value() ) :
        ( !controls && ( security || !reins ) ) ) {
        return false;
    }
    if( ccb::internal::vehicle_control_split::autopilot_action( action ) &&
        action != "autopilot_stop" &&
        !at->avail_part_with_feature( "CTRL_ELECTRONIC" ).has_value() ) {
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
                                 const item_location *remote_source, const bool allow_locked )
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
               ccb::internal::vehicle_control_split::vehicle_access_point( who, here, target ).has_value();
    }
    if( action == "horn" ) {
        return !remote_source && position.z() == who.pos_abs().z() &&
               rl_dist( who.pos_abs(), position ) <= 1 &&
               at->avail_part_with_feature( "CONTROLS" ).has_value() &&
               target.has_part( "HORN" );
    }
    if( action == "wood_gas_light" || action == "wood_gas_extinguish" ||
        action == "wood_gas_status" ) {
        return !remote_source && position.z() == who.pos_abs().z() &&
               rl_dist( who.pos_abs(), position ) <= 1 &&
               target.has_part( "WOOD_GASIFIER" ) &&
               ( at->avail_part_with_feature( "CONTROLS" ).has_value() ||
                 at->avail_part_with_feature( "WOOD_GASIFIER" ).has_value() );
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
        !ccb::internal::vehicle_control_split::autopilot_action( action ) ) {
        return false;
    }
    if( const std::optional<bool> utility_ok =
            vehicle_utility_control_accessible( who, here, target, position, at, action, remote_source ) ) {
        return *utility_ok;
    }
    if( ( target.is_locked && !security && !( electronics && allow_locked ) ) ||
        ( action == "stop_driving" && !target.player_in_control( here, who ) ) ) {
        return false;
    }
    if( appliance ) {
        return who.pos_abs().z() == position.z() && rl_dist( who.pos_abs(), position ) <= 1 &&
               has_vehicle_appliance( target, position );
    }
    if( ccb::internal::vehicle_control_split::autopilot_action( action ) &&
        action != "autopilot_stop" &&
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
        const item_location *remote_source, const bool allow_locked )
{
    if( !vehicle_control_accessible( who, here, target, position, action, remote_source,
                                     allow_locked ) ) {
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
                             ccb::internal::vehicle_control_split::autopilot_action( action );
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
        if( !ccb::domains::character::has_two_arms_lifting( who ) ||
            ccb::domains::items::is_two_handed( *( weapon ),  who ) ) {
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
                                     ( active || ccb::domains::vehicles::fuel::is_perpetual_type( target,  part ) ||
                                       target.fuel_left( here, fuel ) );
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
    std::vector<std::pair<std::string, std::string>> options = {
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
    if( target.transmission().type == "AMT" ) {
        options.emplace_back( "transmission_mode", _( "AMT shift mode" ) );
    }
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
    const bool is_client = wr != nullptr && wr->mp_hooks() != nullptr &&
                           wr->mp_hooks()->is_client_mode( *wr );
    if( selected == 0 && !is_client &&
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
