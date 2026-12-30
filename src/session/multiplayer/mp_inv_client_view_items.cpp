#include "session/multiplayer/mp_internal.h"
#include "sim/world/choice_session.h"
#include "session/multiplayer/mp_inventory_activity.h"

#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "domains/character/character.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/crafting.h"
#include "domains/crafting/recipe.h"
#include "domains/items/handle_liquid.h"
#include "domains/items/item_location.h"
#include "domains/items/item_source.h"
#include "domains/map/map.h"
#include "domains/map/point.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/json.h"
#include "domains/systems/rng.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/vehicles/vpart_range.h"
#include "session/multiplayer/mp_world_session.h"
#include "sim/session/session_domain_ops.h"
#include "sim/world/world_runtime.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

namespace
{
using namespace cata_mp;
using namespace ccb::internal::mp_split;

void handle_client_craft_repeat(
    ccb::sim::WorldRuntime &rt,
    Character &who,
    inventory_activity_client_state &view )
{
    if( who.get_moves() <= 0 ) {
        return;
    }
    const auto *ops = rt.session_domain_ops();
    if( view.craft_recipe.is_valid() && ops != nullptr &&
        ops->making_would_work( who, view.craft_recipe.str(), view.craft_batch ) ) {
        const map *here = view.craft_location ? &rt.current_map() : nullptr;
        const auto target = here != nullptr ?
                            std::make_optional( here->get_bub( *view.craft_location ) ) : std::nullopt;
        craft_command next( &view.craft_recipe.obj(), view.craft_batch, true, &who, target );
        next.execute();
    }
    if( view.pending_request == 0 ) {
        view.cancel_requested = true;
        send_inventory_activity( rt, "cancel" );
    }
}

void handle_client_craft_resume_or_repair(
    ccb::sim::WorldRuntime &rt,
    Character &who,
    inventory_activity_client_state &view )
{
    const auto *ops = rt.session_domain_ops();
    std::string serialized_plans;
    if( view.craft_decision == "resume" ) {
        if( ops == nullptr ) {
            view.cancel_requested = true;
            send_inventory_activity( rt, "cancel" );
            return;
        }
        std::ostringstream plans_oss;
        JsonOut plans_out( plans_oss );
        if( !ops->prompt_and_serialize_craft_plans( who, *view.preview, plans_out ) ) {
            view.cancel_requested = true;
            send_inventory_activity( rt, "cancel" );
            return;
        }
        serialized_plans = plans_oss.str();
    }
    const auto selection = craft_resume_selection::prepare( who, *view.preview );
    if( !selection ) {
        view.cancel_requested = true;
        send_inventory_activity( rt, "cancel" );
        return;
    }
    send_inventory_activity( rt, "choose", [&]( JsonOut & out ) {
        out.member( "decision", view.craft_decision );
        out.member( "selection", *selection );
        if( !serialized_plans.empty() ) {
            out.write_raw_value( serialized_plans );
        }
    } );
}

void handle_client_craft_practice(
    ccb::sim::WorldRuntime &rt,
    const inventory_activity_client_state &view )
{
    const bool stopping = view.craft_decision == "practice_stop";
    const std::string msg = stopping ?
                            _( "Your proficiency has increased.  Stop practicing?" ) :
                            _( "Keep practicing until proficiency increases?" );
    const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active( &rt,
            ccb::protocol::ChoiceSpec::confirm( "mp::practice_prompt", msg ) );
    const bool answer = ans != nullptr && ans->confirmed && !ans->cancelled;
    send_inventory_activity( rt, "choose", [&]( JsonOut & out ) {
        out.member( "decision", view.craft_decision );
        out.member( stopping ? "stop" : "repeat", answer );
    } );
}

bool select_craft_liquid_result(
    Character &who,
    const item &result,
    const item *excluded,
    std::vector<unload_liquid_choice> &liquids )
{
    if( !result.made_of( phase_id::LIQUID ) ) {
        return true;
    }
    unload_liquid_choice selected = query_liquid_destination(
                                        who, result, excluded, result.uid().get_value() );
    if( selected.kind == LD_NULL ) {
        return false;
    }
    liquids.push_back( selected );
    return true;
}

void collect_component_craft_liquids(
    Character &who,
    inventory_activity_client_state &view,
    std::vector<unload_liquid_choice> &liquids,
    bool &canceled )
{
    for( auto &group : view.preview->components ) {
        for( item &component : group.second ) {
            if( !craft_command::safe_to_unload_comp( component ) ) {
                continue;
            }
            for( const item *contained : component.all_items_top() ) {
                if( !select_craft_liquid_result( who, *contained, &component, liquids ) ) {
                    canceled = true;
                    return;
                }
            }
        }
    }
}

void handle_client_craft_liquid_results(
    ccb::sim::WorldRuntime &rt,
    Character &who,
    inventory_activity_client_state &view )
{
    std::vector<unload_liquid_choice> liquids;
    bool canceled = false;
    if( view.craft_decision == "components" ) {
        collect_component_craft_liquids( who, view, liquids, canceled );
    } else if( const auto *ops = rt.session_domain_ops() ) {
        for( const item &result : ops->craft_pending_results( *view.preview ) ) {
            if( !select_craft_liquid_result( who, result, view.preview.get(), liquids ) ) {
                canceled = true;
                break;
            }
        }
    }
    if( canceled ) {
        view.cancel_requested = true;
        send_inventory_activity( rt, "cancel" );
        return;
    }
    send_inventory_activity( rt, "results", [&]( JsonOut & out ) {
        out.member( "liquids", liquids );
    } );
}

} // namespace

namespace ccb::internal::mp_split
{
using namespace cata_mp;

void handle_client_remote_vehicle_prompt(
    ccb::sim::WorldRuntime &rt,
    Character &who,
    inventory_activity_client_state &view )
{
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( &rt ) );
    map &here = rt.current_map();
    vehicle *target = vehicle::find_vehicle_by_uid( here, view.remote_vehicle_target );
    const item_location source = view.remote_controller_preview ?
                                 item_location( who, view.remote_controller_preview.get() ) :
                                 resolve_item_source( who, here, view.remote_controller );
    std::optional<vehicle_control_selection> selection;
    if( target && source ) {
        const auto controls = target->get_avail_parts( "REMOTE_CONTROLS" );
        const auto electronics = target->get_avail_parts( "CTRL_ELECTRONIC" );
        if( !empty( controls ) || !empty( electronics ) ) {
            const tripoint_abs_ms position = empty( controls ) ?
                                             electronics.begin()->pos_abs() :
                                             controls.begin()->pos_abs();
            selection = query_owned_vehicle_menu( who, here, *target, position, &source );
        }
    }
    if( selection ) {
        send_inventory_activity( rt, "choose", [&]( JsonOut & out ) {
            out.member( "vehicle_control", *selection );
        } );
    } else {
        view.cancel_requested = true;
        send_inventory_activity( rt, "cancel" );
    }
}

void handle_client_liquid_prompt(
    ccb::sim::WorldRuntime &rt,
    Character &who,
    inventory_activity_client_state &view )
{
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( &rt ) );
    const item water = *view.preview;
    const unload_liquid_choice choice = query_liquid_destination(
                                            who, water, nullptr, view.liquid_source_uid, true );
    const auto *ops = rt.session_domain_ops();
    if( choice.kind == LD_NULL ) {
        view.cancel_requested = true;
        send_inventory_activity( rt, "cancel" );
    } else if( choice.kind != LD_CONSUME ||
               ( ops != nullptr && ops->will_eat_succeeds( who, water, true ) ) ) {
        send_inventory_activity( rt, "choose", [&]( JsonOut & out ) {
            out.member( "liquid", choice );
            out.member( "allow_consequences", true );
        } );
    }
}

void handle_client_craft_decision(
    ccb::sim::WorldRuntime &rt,
    Character &who,
    inventory_activity_client_state &view )
{
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( &rt ) );
    if( view.craft_decision == "repeat" ) {
        handle_client_craft_repeat( rt, who, view );
    } else if( ( view.craft_decision == "repair" || view.craft_decision == "resume" ) &&
               view.preview ) {
        handle_client_craft_resume_or_repair( rt, who, view );
    } else if( view.craft_decision == "practice_continue" ||
               view.craft_decision == "practice_stop" ) {
        handle_client_craft_practice( rt, view );
    } else if( ( view.craft_decision == "results" || view.craft_decision == "components" ) &&
               view.preview && who.get_moves() > 0 ) {
        handle_client_craft_liquid_results( rt, who, view );
    }
}

} // namespace ccb::internal::mp_split

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
