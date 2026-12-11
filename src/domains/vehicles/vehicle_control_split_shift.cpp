#include "domains/vehicles/vehicle_control.h"
#include "domains/vehicles/vehicle_control_split_internal.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/map/map.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_part.h"
#include "protocol/command.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/prompts/item_prompt_port.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"

namespace
{

ccb::sim::WorldRuntime *resolve_runtime( const Character &who, const map &here,
        const vehicle &target )
{
    if( who.world() != nullptr ) {
        return who.world();
    }
    if( target.world() != nullptr ) {
        return target.world();
    }
    return here.world();
}

std::optional<std::string> prompt_transmission_mode( ccb::sim::WorldRuntime *wr,
        const vehicle &target )
{
    if( ccb::sim::active_choice_session( wr ) != nullptr ) {
        std::vector<ccb::protocol::ChoiceOption> opts;
        opts.push_back( { "transmission_auto", _( "Automatic" ), true } );
        opts.push_back( { "transmission_manual", _( "Manual (- / = to shift)" ), true } );
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    wr, ccb::protocol::ChoiceSpec::select_one(
                        "vehicle_control::transmission_mode",
                        _( "AMT shift mode" ), std::move( opts ) ) );
        if( ans == nullptr || ans->cancelled ) {
            return std::nullopt;
        }
        if( ans->selected_id == "transmission_manual" ||
            ( ans->selected_id.empty() && ans->selected_index && *ans->selected_index == 1 ) ) {
            return std::string( "transmission_manual" );
        }
        if( ans->selected_id == "transmission_auto" ||
            ( ans->selected_id.empty() && ans->selected_index && *ans->selected_index == 0 ) ) {
            return std::string( "transmission_auto" );
        }
        return std::nullopt;
    }
    std::vector<ccb::sim::prompts::PromptMenuOption> menu_opts;
    menu_opts.emplace_back( 0, "transmission_auto", _( "Automatic" ), true, 'a' );
    menu_opts.emplace_back( 1, "transmission_manual", _( "Manual (- / = to shift)" ), true, 'm' );
    ccb::sim::prompts::PromptMenuConfig cfg;
    cfg.title = _( "AMT shift mode" );
    cfg.initial_selected = target.is_manual_transmission() ? 1 : 0;
    cfg.allow_cancel = true;
    const int ret = ccb::sim::prompts::choose_gameplay_menu(
                        "vehicle_control::transmission_mode", cfg, menu_opts );
    if( ret != 0 && ret != 1 ) {
        return std::nullopt;
    }
    return std::string( ret == 1 ? "transmission_manual" : "transmission_auto" );
}

bool prompt_hood_ownership( const Character &who, const map &here, const vehicle &target )
{
    ccb::sim::WorldRuntime *const wr = resolve_runtime( who, here, target );
    const std::string prompt_msg = string_format(
                                       _( "This vehicle belongs to: %s, there may be consequences if you are observed interacting with it, continue?" ),
                                       target.get_owner_name() );
    if( ccb::sim::active_choice_session( wr ) != nullptr ) {
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    wr, ccb::protocol::ChoiceSpec::confirm(
                        "vehicle_control::hood_ownership", prompt_msg, true ) );
        return ans != nullptr && !ans->cancelled && ans->confirmed;
    }
    return ccb::sim::prompts::confirm_actor_yn_or_decline(
               who, "vehicle_control::hood_ownership", prompt_msg );
}

} // namespace

namespace ccb::internal::vehicle_control_split
{

bool transmission_mode_action( const std::string &action )
{
    return action == "transmission_mode" || action == "transmission_manual" ||
           action == "transmission_auto";
}

std::optional<vehicle_control_selection> query_vehicle_transmission_mode( Character &who,
        map &here, vehicle &target, const tripoint_abs_ms &position,
        const item_location *remote_source )
{
    ccb::sim::WorldRuntime *const wr = resolve_runtime( who, here, target );
    const std::optional<std::string> chosen = prompt_transmission_mode( wr, target );
    if( !chosen ) {
        return std::nullopt;
    }
    return query_vehicle_control( who, here, target, position, *chosen, remote_source );
}

} // namespace ccb::internal::vehicle_control_split

bool shift_vehicle_transmission( Character &who, map &here, int direction )
{
    vehicle *target = controlled_vehicle( who, here );
    return target &&
           ccb::domains::vehicles::kinematics::can_control_on_land( *target, who ) &&
           target->shift_transmission( who, direction );
}

std::optional<vehicle_control_selection> query_vehicle_hood( Character &who, map &here,
        vehicle &target, int part_index )
{
    if( part_index < 0 || part_index >= target.part_count() ) {
        return std::nullopt;
    }
    const vehicle_part &hood = target.part( part_index );
    auto request = query_vehicle_control( who, here, target, target.abs_part_pos( hood ),
                                          "management" );
    if( !request ) {
        return std::nullopt;
    }
    vehicle_management_selection choice;
    choice.operation = hood.open ? "close_hood" : "open_hood";
    choice.origin = who.pos_abs();
    choice.owner = target.get_owner();
    choice.part_id = hood.get_base().uid().get_value();
    if( !ccb::internal::vehicle_control_split::valid_vehicle_management(
            who, here, target, request->position, choice, part_index ) ) {
        return std::nullopt;
    }
    const character_action_guard actor( who );
    const auto context = here.get_context_reference();
    const auto vehicle_ref = target.get_safe_reference();
    if( target.has_owner() && !target.is_owned_by( who ) ) {
        request->allow_theft = prompt_hood_ownership( who, here, target );
        if( !request->allow_theft ) {
            return std::nullopt;
        }
    }
    if( !actor || !context || !vehicle_ref || who.pos_abs() != choice.origin ) {
        return std::nullopt;
    }
    request->management = std::move( choice );
    return request;
}
