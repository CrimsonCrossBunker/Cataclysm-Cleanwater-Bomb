#include "domains/vehicles/vehicle_turret_control.h"
#include "sim/session/viewport_presentation_port.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <optional>
#include <set>
#include <utility>

#include "activities/actor_defs_combat_tech.h"
#include "activities/actor_defs_common.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/enums.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/items/gun_mode.h"
#include "item.h"
#include "domains/items/item_uid.h"
#include "domains/systems/json.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "domains/map/map.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/options.h"
#include "sim/world/world_session_hooks.h"
#include "activities/player_activity.h"
#include "domains/combat/ranged.h"
#include "domains/combat/ranged_actions.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/vehicles/vehicle_uid.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/npc/npc.h"

static const efftype_id effect_incorporeal( "incorporeal" );

static const json_character_flag json_flag_CANNOT_ATTACK( "CANNOT_ATTACK" );

turret_cpu::~turret_cpu() = default;
turret_cpu::turret_cpu( turret_cpu && ) noexcept = default;
turret_cpu &turret_cpu::operator=( turret_cpu && ) noexcept = default;

// rhs is intentionally ignored; assignment resets the cached brain.
// NOLINTNEXTLINE(bugprone-unhandled-self-assignment,cert-oop54-cpp)
turret_cpu &turret_cpu::operator=( const turret_cpu & )
{
    brain = nullptr;
    return *this;
}

turret_cpu::turret_cpu( const turret_cpu & ) {}

static const trait_id trait_BRAWLER( "BRAWLER" );
static const trait_id trait_GUNSHY( "GUNSHY" );

namespace
{
bool aiming( const std::string &operation )
{
    return operation == "aim_manual" || operation == "aim_auto" ||
           operation == "aim_single" || operation == "fire_direct";
}

vehicle_part *find_turret( vehicle &target, const vehicle_turret_choice &choice )
{
    for( const vpart_reference &part : target.get_all_parts() ) {
        if( !part.part().removed && part.part().is_turret() &&
            part.part().get_base().uid().get_value() == choice.part &&
            part.pos_abs() == choice.position ) {
            return &part.part();
        }
    }
    return nullptr;
}

// A preview borrows only the vehicle's resource queries. Its gun and ammo
// preference are owned copies; no fake gunner, callbacks or live parts change.
vehicle_part preview_part( const vehicle_part &source )
{
    // Keep rotated coordinates without copying cargo, tools or a targeting NPC.
    vehicle_part result( source.info().id, item( source.get_base() ) );
    result.mount = source.mount;
    result.precalc = source.precalc;
    result.enabled = source.enabled;
    return result;
}

item &preview_gun( vehicle_part &part )
{
    // get_base exposes a const reference to protect mounted hardware. This
    // part is an owned, unmounted preview, so editing its gun is intentional.
    return const_cast<item &>( part.get_base() );
}

bool set_preview_choice( vehicle &target, vehicle_part &preview,
                         const vehicle_turret_choice &choice )
{
    item &gun = preview_gun( preview );
    const auto modes = ccb::domains::items::gun_all_modes( gun );
    const auto mode = modes.find( choice.mode );
    if( mode == modes.end() || mode->second.melee() ) {
        return false;
    }
    ccb::domains::items::gun_set_mode( gun,  choice.mode );
    turret_data data = ccb::domains::vehicles::interaction::turret_query( target,  preview );
    if( !data ) {
        return false;
    }
    return choice.ammo.is_null() ? data.ammo_current().is_null() : data.ammo_select( choice.ammo );
}

bool can_aim( const Character &who, bool direct )
{
    return !who.has_trait( trait_BRAWLER ) &&
           ( direct || !who.has_trait( trait_GUNSHY ) ) &&
           !who.has_flag( json_flag_CANNOT_ATTACK );
}

std::vector<vehicle_part *> aim_options( vehicle &target, const std::string &operation,
        const tripoint_abs_ms &position )
{
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( target.world() ) );
    std::vector<vehicle_part *> result;
    for( vehicle_part *part : ccb::domains::vehicles::interaction::turrets( target ) ) {
        if( ( operation == "aim_manual" && part->enabled ) ||
            ( operation == "aim_auto" && !part->enabled ) ||
            ( operation == "fire_direct" && target.abs_part_pos( *part ) != position ) ) {
            continue;
        }
        if( ccb::domains::vehicles::interaction::turret_query( target,
                *part ).query() == turret_data::status::ready ) {
            result.push_back( part );
        }
    }
    return result;
}
} // namespace

void vehicle_turret_choice::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "part", part );
    out.member( "position", position );
    out.member( "mode", mode );
    out.member( "ammo", ammo );
    out.member( "automatic", automatic );
    out.end_object();
}

void vehicle_turret_choice::deserialize( const JsonObject &data )
{
    data.read( "part", part, true );
    data.read( "position", position, true );
    data.read( "mode", mode, true );
    data.read( "ammo", ammo, true );
    data.read( "automatic", automatic, true );
}

void vehicle_turret_selection::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "operation", operation );
    out.member( "operator_position", operator_position );
    out.member( "turrets", turrets );
    out.member( "target", target );
    if( sweep_end ) {
        out.member( "sweep_end", sweep_end );
        out.member( "sweep_speed", sweep_speed );
    }
    out.end_object();
}

void vehicle_turret_selection::deserialize( const JsonObject &data )
{
    data.read( "operation", operation, true );
    data.read( "operator_position", operator_position, true );
    data.read( "turrets", turrets, true );
    target.reset();
    data.read( "target", target );
    sweep_end.reset();
    data.read( "sweep_end", sweep_end );
    sweep_speed = data.get_int( "sweep_speed", 0 );
}

vehicle_turret_choice capture_vehicle_turret( vehicle &target, vehicle_part &part )
{
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( target.world() ) );
    const turret_data data = ccb::domains::vehicles::interaction::turret_query( target,  part );
    return { part.get_base().uid().get_value(), target.abs_part_pos( part ),
             ccb::domains::items::gun_get_mode_id( part.get_base() ), data ? data.ammo_current() : itype_id::NULL_ID(), part.enabled };
}

bool valid_vehicle_turret_control( Character &who, map &here, vehicle &target,
                                   const vehicle_turret_selection &choice )
{
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( who.world() ) );
    const bool aim = aiming( choice.operation );
    const bool direct = choice.operation == "fire_direct";
    if( who.is_dead_state() || who.has_effect( effect_incorporeal ) ||
        who.pos_abs() != choice.operator_position || choice.turrets.empty() ||
        ( !aim && choice.operation != "targeting" && choice.operation != "mode" ) ||
        ( aim != choice.target.has_value() ) ||
        ( choice.sweep_end && ( !direct || who.world() == nullptr ||
                                &who != &who.world()->u() ||
                                !here.inbounds( *choice.sweep_end ) ) ) ||
        ( !choice.sweep_end && choice.sweep_speed != 0 ) ||
        ( ( direct || choice.operation == "aim_single" ) && choice.turrets.size() != 1 ) ||
        ( aim && ( !can_aim( who, direct ) || !here.inbounds( *choice.target ) ||
                   *choice.target == who.pos_abs() ) ) ) {
        return false;
    }
    std::set<int64_t> identities;
    bool in_range = false;
    for( const vehicle_turret_choice &selected : choice.turrets ) {
        vehicle_part *part = find_turret( target, selected );
        if( !part || !identities.insert( selected.part ).second ) {
            return false;
        }
        if( choice.operation == "targeting" ) {
            if( selected.automatic && !target.has_part( selected.position, "TURRET_CONTROLS" ) ) {
                return false;
            }
            continue;
        }
        if( choice.operation == "mode" ) {
            const auto modes = ccb::domains::items::gun_all_modes( part->get_base() );
            if( modes.count( selected.mode ) == 0 ) {
                return false;
            }
            continue;
        }
        vehicle_part preview = preview_part( *part );
        if( !set_preview_choice( target, preview, selected ) ) {
            return false;
        }
        if( !aim ) {
            continue;
        }
        turret_data data = ccb::domains::vehicles::interaction::turret_query( target,  preview );
        if( !data || data.query() != turret_data::status::ready ||
            ( direct && selected.position != who.pos_abs() ) ||
            ( choice.operation == "aim_manual" && part->enabled ) ||
            ( choice.operation == "aim_auto" && !part->enabled ) ) {
            return false;
        }
        if( direct ) {
            std::vector<std::string> messages;
            if( !gunmode_checks_common( who, here, messages,
                                        ccb::domains::items::gun_current_mode( preview.get_base() ) ) ) {
                return false;
            }
        }
        if( choice.sweep_end ) {
            const firearm_sweep sweep{ here.get_bub( *choice.target ), here.get_bub( *choice.sweep_end ),
                                       choice.sweep_speed };
            const gun_mode mode = ccb::domains::items::gun_current_mode( preview.get_base() );
            if( !mode.full_auto() || !data.in_range( *choice.sweep_end ) ||
                sweep.rounds( here.get_bub( selected.position ), mode.rpm ) == 0 ) {
                return false;
            }
        }
        in_range = in_range || data.in_range( *choice.target );
    }
    return !aim || in_range;
}

bool execute_vehicle_turret_control( Character &who, map &here, vehicle &target,
                                     const vehicle_turret_selection &choice )
{
    if( !valid_vehicle_turret_control( who, here, target, choice ) ) {
        return false;
    }
    const bool aim = aiming( choice.operation );
    const bool direct = choice.operation == "fire_direct";
    const int64_t vehicle_id = target.uid().get_value();
    const character_action_guard lifetime( who );
    if( aim ) {
        who.mind().last_target_pos = *choice.target;
        const ccb::sim::WorldRuntime *const world = who.world() != nullptr ? who.world() : here.world();
        creature_tracker *creatures = world != nullptr ? world->creatures() : nullptr;
        Creature *victim = creatures != nullptr ? creatures->creature_at( here.get_bub( *choice.target ),
                           true ) : nullptr;
        who.mind().last_target = ( victim != nullptr && creatures != nullptr )
                                 ? creatures->shared_from( *victim )
                                 : shared_ptr_fast<Creature>();
        mark_ranged_target( who, true );
        if( !lifetime ) {
            return false;
        }
        if( !direct ) {
            // Same native control-console aiming cost, charged to its operator.
            who.set_moves( std::min( 0, who.get_moves() - 100 + 5 * who.get_int() ) );
        }
    }
    for( const vehicle_turret_choice &selected : choice.turrets ) {
        vehicle *live = vehicle::find_vehicle_by_uid( here, vehicle_id );
        if( !lifetime || !live ) {
            break;
        }
        vehicle_part *part = find_turret( *live, selected );
        if( !part ) {
            continue;
        }
        if( choice.operation == "targeting" ) {
            part->enabled = selected.automatic;
            for( const vpart_reference &control : live->get_avail_parts( "TURRET_CONTROLS" ) ) {
                if( control.part().mount == part->mount ) {
                    control.part().enabled = selected.automatic;
                }
            }
            part->reset_target( selected.position );
            continue;
        }
        // The access-checked command is the mutation boundary for mounted guns.
        ccb::domains::items::gun_set_mode( const_cast<item &>( part->get_base() ),  selected.mode );
        if( !aim ) {
            continue;
        }
        turret_data data = ccb::domains::vehicles::interaction::turret_query( *( live ),  *part );
        if( !data ) {
            continue;
        }
        data.ammo_select( selected.ammo );
        part->reset_target( selected.position );
        if( data.query() != turret_data::status::ready || !data.in_range( *choice.target ) ) {
            continue;
        }
        part->target.second = *choice.target;
        if( choice.operation == "aim_auto" ) {
            continue;
        }
        // Native grouped fire treats a turret's own mount as an empty target.
        if( part->target.first == part->target.second ) {
            continue;
        }
        int shots = 0;
        if( direct ) {
            const auto sweep = choice.sweep_end
                               ? std::optional<firearm_sweep>( firearm_sweep{ here.get_bub( *choice.target ),
                                       here.get_bub( *choice.sweep_end ), choice.sweep_speed } )
                               : std::nullopt;
            shots = data.fire( who, &here, here.get_bub( *choice.target ), sweep ? &*sweep : nullptr );
        } else {
            npc &gunner = part->get_targeting_npc( *live );
            data.fire( gunner, &here, here.get_bub( *choice.target ) );
        }
        // Shooting can run gameplay callbacks. Reacquire mounted identities
        // before touching targets or proceeding to another turret.
        live = vehicle::find_vehicle_by_uid( here, vehicle_id );
        if( live ) {
            if( vehicle_part *remaining = find_turret( *live, selected ) ) {
                remaining->reset_target( live->abs_part_pos( *remaining ) );
                if( direct && shots > 0 && !choice.sweep_end && lifetime &&
                    who.world() != nullptr && &who == &who.world()->u() &&
                    !who.mind().activity &&
                    !( who.world()->mp_hooks() != nullptr &&
                       who.world()->mp_hooks()->is_client_mode( *who.world() ) ) &&
                    options_manager::get_option<bool>( who.world()->options(), "AIM_AFTER_FIRING" ) &&
                    who.pos_abs() == selected.position &&
                    ccb::domains::vehicles::interaction::turret_query( *( live ),
                            *remaining ).query() == turret_data::status::ready ) {
                    who.assign_activity( aim_activity_actor::reaim_turret( vehicle_id, selected.part ) );
                }
            }
        }
    }
    return true;
}

namespace
{

std::optional<std::string> choose_turret_operation()
{
    const std::vector<std::pair<std::string, std::string>> options = {
        { "targeting", _( "Set turret targeting modes" ) },
        { "mode", _( "Set turret firing modes" ) },
        { "aim_manual", _( "Aim turrets manually" ) },
        { "aim_auto", _( "Aim automatic turrets" ) },
        { "aim_single", _( "Aim individual turret" ) }
    };
    std::vector<ccb::sim::prompts::PromptMenuOption> menu_opts;
    menu_opts.reserve( options.size() );
    for( std::size_t i = 0; i < options.size(); ++i ) {
        menu_opts.emplace_back( static_cast<int>( i ), options[i].first, options[i].second );
    }
    ccb::sim::prompts::PromptMenuConfig cfg;
    cfg.title = _( "Turret controls" );
    cfg.allow_cancel = true;
    const int ret = ccb::sim::prompts::choose_gameplay_menu(
                        "vehicle_turret_control::menu", cfg, menu_opts );
    if( ret < 0 || static_cast<std::size_t>( ret ) >= options.size() ) {
        return std::nullopt;
    }
    return options[ret].first;
}

bool query_turret_mode_changes( map &here, vehicle &target, const std::string &selected_operation,
                                vehicle_turret_selection &choice )
{
    std::vector<vehicle_turret_choice> original;
    std::vector<tripoint_bub_ms> locations;
    for( const vpart_reference &part : target.get_all_parts() ) {
        if( !part.part().removed && part.part().is_turret() ) {
            original.push_back( capture_vehicle_turret( target, part.part() ) );
            locations.push_back( here.get_bub( original.back().position ) );
        }
    }
    auto desired = original;
    int current = 0;
    while( !desired.empty() ) {
        ccb::sim::prompts::PromptMenuConfig cfg;
        cfg.text = selected_operation == "targeting" ? _( "Set turret targeting" ) :
                   _( "Set turret firing modes" );
        cfg.initial_selected = current;
        cfg.allow_cancel = true;
        std::vector<ccb::sim::prompts::PromptMenuOption> menu_opts;
        menu_opts.reserve( desired.size() );
        for( std::size_t i = 0; i < desired.size(); ++i ) {
            vehicle_part *part = find_turret( target, desired[i] );
            if( !part ) {
                return false;
            }
            if( selected_operation == "targeting" ) {
                const bool controls = target.has_part( desired[i].position, "TURRET_CONTROLS" );
                const std::string label = string_format( "%s [%s]", part->name(),
                                          desired[i].automatic ? _( "auto -> manual" ) :
                                          controls ? _( "manual -> auto" ) :
                                          _( "manual (turret control unit required for auto mode)" ) );
                menu_opts.emplace_back( static_cast<int>( i ), std::to_string( i ), label,
                                        desired[i].automatic || controls );
            } else {
                vehicle_part preview = preview_part( *part );
                ccb::domains::items::gun_set_mode( preview_gun( preview ), desired[i].mode );
                const std::string label = string_format( "%s [%s]", part->name(),
                                          ccb::domains::items::gun_current_mode( preview.get_base() ).tname() );
                menu_opts.emplace_back( static_cast<int>( i ), std::to_string( i ), label );
            }
        }
        std::vector<ccb::protocol::world_coord> loc_coords;
        loc_coords.reserve( locations.size() );
        for( const tripoint_bub_ms &pt : locations ) {
            loc_coords.push_back( { pt.x(), pt.y(), pt.z() } );
        }
        const int ret = ccb::sim::prompts::choose_gameplay_point_menu(
                            "vehicle_turret_control::mode", cfg, menu_opts, loc_coords );
        if( ret < 0 || static_cast<std::size_t>( ret ) >= desired.size() ) {
            break;
        }
        current = ret;
        if( selected_operation == "targeting" ) {
            desired[current].automatic = !desired[current].automatic;
        } else {
            vehicle_part preview = preview_part( *find_turret( target, desired[current] ) );
            item &gun = preview_gun( preview );
            ccb::domains::items::gun_set_mode( gun, desired[current].mode );
            ccb::domains::items::gun_cycle_mode( gun );
            desired[current].mode = ccb::domains::items::gun_get_mode_id( gun );
        }
    }
    for( std::size_t i = 0; i < desired.size(); ++i ) {
        if( desired[i].automatic != original[i].automatic || desired[i].mode != original[i].mode ) {
            choice.turrets.push_back( desired[i] );
        }
    }
    return true;
}

bool query_turret_aim_target( Character &who, map &here, vehicle &target,
                              const tripoint_abs_ms &position, const std::string &selected_operation,
                              bool sweeping, bool reaiming, vehicle_turret_selection &choice )
{
    if( !can_aim( who, selected_operation == "fire_direct" ) ) {
        who.add_msg_if_player( _( "You refuse to use a firearm even when it's mounted." ) );
        return false;
    }
    auto options = aim_options( target, selected_operation, position );
    if( options.empty() ) {
        who.add_msg_if_player( m_warning, _( "None of the turrets are ready to fire." ) );
        return false;
    }
    if( selected_operation == "aim_single" ) {
        std::vector<std::string> names;
        names.reserve( options.size() );
        for( const vehicle_part *part : options ) {
            names.push_back( part->name() );
        }
        const int index = ccb::sim::prompts::choose_gameplay_label(
                              "vehicle_turret_control::aim_single", _( "Aim which turret?" ), names );
        if( index < 0 || static_cast<std::size_t>( index ) >= options.size() ) {
            return false;
        }
        options = { options[index] };
    }
    for( vehicle_part *part : options ) {
        choice.turrets.push_back( capture_vehicle_turret( target, *part ) );
    }
    Character &viewer = who;
    const restore_on_out_of_scope last_target( who.mind().last_target );
    const restore_on_out_of_scope last_position( who.mind().last_target_pos );
    const restore_on_out_of_scope recoil( who.body_state().recoil );
    target_handler::trajectory trajectory;
    if( selected_operation == "fire_direct" ) {
        vehicle_part preview = preview_part( *options.front() );
        if( sweeping && !select_full_auto_mode( preview_gun( preview ) ) ) {
            who.add_msg_if_player( _( "This turret has no full-auto mode." ) );
            return false;
        }
        turret_data data = ccb::domains::vehicles::interaction::turret_query( target, preview );
        data.ammo_select( choice.turrets.front().ammo );
        std::optional<firearm_sweep> sweep;
        ccb::sim::session::temp_exit_fullscreen();
        trajectory = target_handler::mode_turret_manual( viewer, data, preview_gun( preview ),
                     sweeping ? &sweep : nullptr, reaiming );
        ccb::sim::session::reenter_fullscreen();
        if( sweep ) {
            choice.sweep_end = here.get_abs( sweep->end );
            choice.sweep_speed = sweep->speed;
        }
        choice.turrets.front().mode = ccb::domains::items::gun_get_mode_id( preview.get_base() );
        choice.turrets.front().ammo = data.ammo_current();
    } else {
        trajectory = target_handler::mode_turrets( viewer, target, options );
    }
    if( trajectory.empty() ) {
        return false;
    }
    choice.target = here.get_abs( trajectory.back() );
    return true;
}

} // namespace

std::optional<vehicle_control_selection> query_vehicle_turrets( Character &who, map &here,
        vehicle &target, const tripoint_abs_ms &position, const std::string &operation,
        const item_location *remote_source, bool sweeping, bool reaiming )
{
    if( who.world() == nullptr ||
        &who != &who.world()->u() ||
        ( sweeping && who.world()->mp_hooks() != nullptr &&
          who.world()->mp_hooks()->is_client_mode( *who.world() ) ) ) {
        return std::nullopt;
    }
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( who.world() ) );
    std::string selected_operation = operation;
    if( selected_operation.empty() ) {
        const std::optional<std::string> picked = choose_turret_operation();
        if( !picked ) {
            return std::nullopt;
        }
        selected_operation = *picked;
    }
    auto selection = query_vehicle_control( who, here, target, position,
                                            selected_operation == "fire_direct" ? "turret_direct" : "turret", remote_source );
    if( !selection ) {
        return std::nullopt;
    }
    vehicle_turret_selection choice;
    choice.operation = selected_operation;
    choice.operator_position = who.pos_abs();
    const bool ok = !aiming( selected_operation ) ?
                    query_turret_mode_changes( here, target, selected_operation, choice ) :
                    query_turret_aim_target( who, here, target, position, selected_operation,
                            sweeping, reaiming, choice );
    if( !ok || !valid_vehicle_turret_control( who, here, target, choice ) ) {
        return std::nullopt;
    }
    selection->turret = std::move( choice );
    return selection;
}

bool use_vehicle_turrets( Character &who, map &here, vehicle &target,
                          const tripoint_abs_ms &position, const std::string &operation, bool show_message,
                          bool sweeping, bool reaiming )
{
    if( aiming( operation ) && aim_options( target, operation, position ).empty() ) {
        if( show_message ) {
            who.add_msg_if_player( m_warning, _( "None of the turrets are ready to fire." ) );
        }
        return false;
    }
    if( auto choice = query_vehicle_turrets( who, here, target, position, operation, nullptr,
                      sweeping, reaiming ) ) {
        ccb::sim::WorldRuntime *wr = who.world() != nullptr ? who.world() :
                                     ( target.world() != nullptr ? target.world() : here.world() );
        if( wr == nullptr || wr->mp_hooks() == nullptr ||
            !wr->mp_hooks()->client_vehicle_control( *wr, *choice ) ) {
            execute_vehicle_control( who, here, *choice );
        }
    }
    return true;
}
