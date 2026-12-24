#include "session/multiplayer/mp_internal.h"
#include "session/multiplayer/mp_inventory_activity.h"

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "activities/activity_actor.h"
#include "activities/actor_defs_build_camp.h"
#include "activities/actor_defs_combat_tech.h"
#include "activities/actor_defs_common.h"
#include "activities/actor_defs_craft_farm.h"
#include "activities/actor_defs_mining_daily.h"
#include "activities/actor_defs_study_loot.h"
#include "activities/actor_defs_tools_medical.h"
#include "activities/actor_defs_vehicle_leisure.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/coordinates.h"
#include "domains/items/item_location.h"
#include "domains/systems/json.h"
#include "domains/systems/messages.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_world_session.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/iexamine/iexamine_actors.h"
#include "domains/crafting/construction.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/crafting.h"
#include "domains/items/item_disposition.h"
#include "domains/items/item_repair.h"
#include "domains/items/item_source.h"
#include "sim/world/choice_session.h"
#include "domains/character/martialarts.h"
#include "domains/character/martial_style_selection.h"
#include "domains/combat/melee.h"
#include "session/multiplayer/mp_equipment.h"
#include "session/multiplayer/mp_item_source.h"
#include "domains/vehicles/radio_car_control.h"
#include "activities/remote_vehicle_activity.h"
#include "activities/repair_activity.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/systems/cata_scope_helpers.h"
#include "protocol/handles.h"
#include "sim/session/session_domain_ops.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

namespace cata_mp
{
using namespace ccb::internal::mp_split;

void client_start_construction( ccb::sim::WorldRuntime &rt, const construction_selection &selected )
{
    if( !begin_client_inventory_activity( rt, build_construction_activity_actor::client_view() ) ) {
        return;
    }
    send_inventory_activity( rt, "start", [&]( JsonOut & out ) {
        out.member( "kind", "construction" );
        out.member( "selection", selected );
    } );
}

bool client_start_blueprint_construction( ccb::sim::WorldRuntime &rt, const construction_str_id &id,
        const tripoint_abs_ms &position )
{
    if( !begin_client_inventory_activity( rt, build_construction_activity_actor::client_view() ) ) {
        return false;
    }
    send_inventory_activity( rt, "start", [&]( JsonOut & out ) {
        out.member( "kind", "construction_auto" );
        out.member( "construction", id );
        out.member( "position", position );
    } );
    return true;
}

bool client_change_construction( ccb::sim::WorldRuntime &rt, const tripoint_abs_ms &position,
                                 int64_t uid, bool remove )
{
    if( !begin_client_inventory_activity( rt, build_construction_activity_actor::client_view() ) ) {
        return false;
    }
    send_inventory_activity( rt, "start", [&]( JsonOut & out ) {
        out.member( "kind", remove ? "construction_cancel" : "construction_resume" );
        out.member( "position", position );
        out.member( "site", uid );
    } );
    return true;
}

void client_start_craft( ccb::sim::WorldRuntime &rt, const craft_command &command )
{
    inventory_activity_client_state &view = rt.multiplayer_session()->client_inventory_activity;
    const bool repeat = view.active && view.craft_decision == "repeat";
    if( !repeat && !begin_client_inventory_activity( rt, craft_activity_actor::client_view() ) ) {
        return;
    }
    send_inventory_activity( rt, repeat ? "restart" : "start", [&]( JsonOut & out ) {
        out.member( "kind", "craft" );
        out.member( "selection" );
        command.serialize_selection( out );
    } );
}

void client_resume_craft( ccb::sim::WorldRuntime &rt, const item_location &source )
{
    world_session &session = *rt.multiplayer_session();
    Character &who = rt.u();
    const auto *ops = rt.session_domain_ops();
    static const itype_id itype_disassembly( "disassembly" );
    if( !source || !source->is_craft() || source->typeId() == itype_disassembly ||
        !is_client_mode( session ) || is_client_waiting_for_ack( session ) ||
        who.get_moves() <= 0 || ( ops != nullptr && ops->cant_do_mounted( who ) ) ) {
        return;
    }
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( &rt ) );
    if( !query_consumption_ownership( *source, who ) ) {
        return;
    }
    std::optional<item_disposition> disposition;
    item_source weapon;
    if( !who.is_wielding( *source ) ) {
        if( !who.can_wield( *source ).success() ) {
            return;
        }
        if( who.is_armed() ) {
            const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active( &rt,
                    ccb::protocol::ChoiceSpec::confirm(
                        "mp::resume_craft_wield",
                        string_format( _( "Wield the %s and start working?" ), source->tname() ) ) );
            if( ans == nullptr || !ans->confirmed || ans->cancelled ) {
                return;
            }
        }
        if( who.has_wield_conflicts( *source ) ) {
            weapon = capture_item_source( who, who.get_wielded_item() );
            disposition = query_item_disposition( who, who.get_wielded_item() );
            if( !disposition ) {
                return;
            }
        }
    }
    if( !begin_client_inventory_activity( rt, craft_activity_actor::client_view() ) ) {
        return;
    }
    send_inventory_activity( rt, "start", [&]( JsonOut & out ) {
        out.member( "kind", "craft_resume" );
        out.member( "source", capture_item_source( who, source ) );
        out.member( "allow_theft", !source->is_owned_by( who, true ) );
        out.member( "weapon", weapon );
        if( disposition ) {
            out.member( "disposition" );
            out.start_object();
            out.member( "action", disposition->action );
            out.member( "container", disposition->container );
            out.member( "pocket", disposition->pocket );
            out.end_object();
        }
    } );
}

void client_start_mending( ccb::sim::WorldRuntime &rt, const item_location &target,
                           item_repair::mending_selection selection )
{
    world_session &session = *rt.multiplayer_session();
    if( !is_client_mode( session ) || is_client_waiting_for_ack( session ) ||
        !item_repair::confirm_target_ownership( rt.u(), target, selection.target ) ) {
        return;
    }
    player_activity view( activity_id( "ACT_MEND_ITEM" ), 1 );
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( rt, view ) ) {
        send_inventory_activity( rt, "start", [&]( JsonOut & out ) {
            out.member( "kind", "mend_fault" );
            out.member( "mend", selection );
        } );
    }
}

bool client_start_selected_repair( ccb::sim::WorldRuntime &rt, const item_location &tool,
                                   const std::string &method,
                                   const item_repair::repair_target &target )
{
    if( !tool ) {
        return false;
    }
    const item_source source = capture_item_source( rt.u(), tool );
    player_activity view{ repair_activity_actor() };
    view.set_execution( activity_execution::presentation );
    if( !begin_client_inventory_activity( rt, view ) ) {
        return false;
    }
    send_inventory_activity( rt, "start", [&]( JsonOut & out ) {
        out.member( "kind", "repair_selected" );
        out.member( "tool", source );
        out.member( "method", method );
        out.member( "workpiece", target );
    } );
    return true;
}

void client_start_item_move( ccb::sim::WorldRuntime &rt, const item_move_selection &selection )
{
    player_activity view{ move_items_activity_actor( {}, {}, false, tripoint_rel_ms::zero ) };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( rt, view ) ) {
        send_inventory_activity( rt, "start", [&]( JsonOut & out ) {
            out.member( "kind", "item_move" );
            out.member( "move", selection );
        } );
    }
}

namespace
{

template<typename CurrentFn>
bool prompt_vehicle_install_options( ccb::sim::WorldRuntime &rt, const vehicle &target,
                                     const vpart_info &info,
                                     vehicle_work_selection &selection,
                                     const CurrentFn &current )
{
    if( info.variants.size() > 1 ) {
        std::vector<std::string> choices;
        std::vector<ccb::protocol::ChoiceOption> options;
        choices.reserve( info.variants.size() );
        options.reserve( info.variants.size() );
        for( const auto &[id, variant] : info.variants ) {
            options.push_back( { id, variant.get_label(), true } );
            choices.push_back( id );
        }
        const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active( &rt,
                ccb::protocol::ChoiceSpec::select_one(
                    "mp::vehicle_part_variant", _( "Choose cosmetic variant:" ), std::move( options ) ) );
        if( !current() ) {
            return false;
        }
        if( ans != nullptr && !ans->cancelled && ans->selected_index &&
            *ans->selected_index >= 0 &&
            static_cast<size_t>( *ans->selected_index ) < choices.size() ) {
            selection.variant = choices[*ans->selected_index];
        }
    }
    if( info.has_flag( VPFLAG_CONE_LIGHT ) || info.has_flag( VPFLAG_WIDE_CONE_LIGHT ) ||
        info.has_flag( VPFLAG_HALF_CIRCLE_LIGHT ) ) {
        const int default_dir = static_cast<int>( units::to_degrees( target.face.dir() ) );
        const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active( &rt,
                ccb::protocol::ChoiceSpec::integer_input(
                    "mp::vehicle_part_direction_deg",
                    _( "Choose direction in degrees (0-359):" ),
                    true, default_dir ) );
        if( ans == nullptr &&
            ccb::sim::active_choice_session( &rt ) != nullptr &&
            ccb::sim::active_choice_session( &rt )->has_pending_choice() ) {
            return false;
        }
        if( ans != nullptr && !ans->cancelled && ans->int_value ) {
            selection.direction = *ans->int_value;
        } else {
            selection.direction = default_dir;
        }
    }
    return true;
}

} // namespace

void client_start_vehicle_work( map &here, vehicle_action action, vehicle &target,
                                const tripoint_rel_ms &mount, const vpart_info &info,
                                const vehicle_part *part, const item_location &refill,
                                bool allow_flight_loss, bool allow_fold_loss, const std::string &variant )
{
    ccb::sim::WorldRuntime *const world = here.world();
    if( world == nullptr ) {
        return;
    }
    ccb::sim::WorldRuntime &rt = *world;
    world_session &session = *rt.multiplayer_session();
    Character &who = rt.u();
    if( !is_client_mode( session ) || is_client_waiting_for_ack( session ) || who.get_moves() <= 0 ||
        ( action != VEHICLE_INSTALL && !part ) ) {
        return;
    }
    const auto *ops = rt.session_domain_ops();
    if( action == VEHICLE_INSTALL && ops == nullptr ) {
        return;
    }
    vehicle_work_selection selection;
    selection.action = action;
    selection.origin = who.pos_abs();
    const ccb::protocol::world_coord abs_mount =
        action == VEHICLE_INSTALL
        ? ops->mount_to_abs( target, ccb::protocol::world_coord{ mount.x(), mount.y(), 0 } )
        : ccb::protocol::world_coord{};
    selection.position = action == VEHICLE_INSTALL
                         ? tripoint_abs_ms{ abs_mount.x, abs_mount.y, abs_mount.z }
                         :
                         target.abs_part_pos( *part );
    selection.mount = mount;
    selection.vehicle_uid = target.uid().get_value();
    selection.part_uid = action == VEHICLE_INSTALL ? 0 : part->get_base().uid().get_value();
    selection.owner = target.get_owner();
    selection.part_type = info.id;
    selection.allow_flight_loss = allow_flight_loss;
    selection.allow_fold_loss = allow_fold_loss;
    selection.variant = variant;

    item_location fuel;
    if( action == VEHICLE_REFILL ) {
        if( !refill || !can_refill_vehicle_part( *part, *refill ) ) {
            return;
        }
        item_location source = refill;
        fuel = part->is_tank() ? item_location( source, &source->only_item() ) : source;
        selection.refill = capture_item_source( who, fuel );
        if( selection.refill.path.empty() ) {
            return;
        }
    }

    const character_action_guard actor( who );
    const auto context = here.get_context_reference();
    const auto vehicle_ref = target.get_safe_reference();
    const auto current = [&]() {
        return actor && context && vehicle_ref && who.pos_abs() == selection.origin;
    };
    if( target.has_owner() && !target.is_owned_by( who ) ) {
        const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active( &rt,
                ccb::protocol::ChoiceSpec::confirm(
                    "mp::vehicle_work_theft",
                    string_format(
                        _( "This vehicle belongs to: %s, there may be consequences if you are observed interacting with it, continue?" ),
                        target.get_owner_name() ) ) );
        const bool proceed = ans != nullptr && ans->confirmed && !ans->cancelled;
        if( !proceed || !current() ) {
            return;
        }
        selection.allow_theft = true;
    }
    if( fuel && !fuel->is_owned_by( who, true ) ) {
        if( !query_consumption_ownership( *fuel, who ) || !current() || !fuel ) {
            return;
        }
        selection.allow_refill_theft = true;
    }

    if( action == VEHICLE_INSTALL &&
        !prompt_vehicle_install_options( rt, target, info, selection, current ) ) {
        return;
    }
    if( !current() ) {
        return;
    }
    player_activity view{ vehicle_activity_actor() };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( rt, view ) ) {
        send_inventory_activity( rt, "start", [&]( JsonOut & out ) {
            out.member( "kind", "vehicle_work" );
            out.member( "work", selection );
        } );
    }
}

void client_start_smash( ccb::sim::WorldRuntime &rt, const tripoint_bub_ms &position )
{
    world_session &session = *rt.multiplayer_session();
    Character &who = rt.u();
    map &here = rt.current_map();
    if( !is_client_mode( session ) || is_client_waiting_for_ack( session ) || who.get_moves() <= 0 ||
        !here.inbounds( position ) ) {
        return;
    }
    const character_action_guard actor( who );
    const auto context = here.get_context_reference();
    const tripoint_abs_ms origin = who.pos_abs();
    const tripoint_abs_ms target = here.get_abs( position );
    const ter_str_id terrain = here.ter( position ).id();
    const furn_str_id furniture = here.furn( position ).id();
    const auto at = here.veh_at( position );
    const int64_t vehicle = at ? at->vehicle().uid().get_value() : 0;
    const auto *ops = rt.session_domain_ops();
    const bool pulping = melee::has_revivable_corpse( here, position );
    const std::string warning = ( pulping || ops == nullptr ) ? std::string() :
                                ops->local_faction_action_warning( rt, who );
    const std::string owner = !pulping && at && at->vehicle().has_owner() &&
                              !at->vehicle().is_owned_by( who ) ? at->vehicle().get_owner_name() : std::string();
    if( !warning.empty() ) {
        const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active( &rt,
                ccb::protocol::ChoiceSpec::confirm( "mp::smash_faction_warning", warning ) );
        if( ans == nullptr || !ans->confirmed || ans->cancelled ) {
            return;
        }
    }
    if( !actor || !context || who.pos_abs() != origin ) {
        return;
    }
    if( !owner.empty() ) {
        const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active( &rt,
                ccb::protocol::ChoiceSpec::confirm(
                    "mp::smash_vehicle_owner",
                    string_format(
                        _( "This vehicle belongs to: %s, there may be consequences if you are observed interacting with it, continue?" ),
                        owner ) ) );
        if( ans == nullptr || !ans->confirmed || ans->cancelled ) {
            return;
        }
    }
    if( !actor || !context || who.pos_abs() != origin ) {
        return;
    }
    player_activity view{ bash_activity_actor( position ) };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( rt, view ) ) {
        send_inventory_activity( rt, "start", [&]( JsonOut & out ) {
            out.member( "kind", "smash" );
            out.member( "origin", origin );
            out.member( "target", target );
            out.member( "terrain", terrain );
            out.member( "furniture", furniture );
            out.member( "vehicle", vehicle );
            out.member( "allow_vehicle_theft", !owner.empty() );
            out.member( "allow_faction_consequences", !warning.empty() );
        } );
    }
}

void client_start_owned_wear( ccb::sim::WorldRuntime &rt,
                              const std::vector<equipment_intent> &selection )
{
    player_activity view{ wear_activity_actor( {}, {} ) };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( rt, view ) ) {
        send_inventory_activity( rt, "start", [&]( JsonOut & out ) {
            out.member( "kind", "wear" );
            out.member( "equipment", selection );
        } );
    }
}

bool client_drive_radio_car( ccb::sim::WorldRuntime &rt, const point_rel_ms &direction )
{
    if( !is_client_mode( *rt.multiplayer_session() ) ) {
        return false;
    }
    Character &who = rt.u();
    map &here = rt.current_map();
    const auto binding = read_radio_car_binding( who, here );
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( binding && begin_client_inventory_activity( rt, view ) ) {
        send_inventory_activity( rt, "start", [&]( JsonOut & out ) {
            out.member( "kind", "radio_car_drive" );
            out.member( "car", binding->car );
            out.member( "position", binding->position );
            out.member( "direction", direction );
        } );
    }
    return true;
}

void client_plug_appliance( ccb::sim::WorldRuntime &rt,
                            const appliance_connection_selection &selection )
{
    player_activity view( activity_id( "ACT_VEHICLE" ), 1 );
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( rt, view ) ) {
        send_inventory_activity( rt, "start", [&]( JsonOut & out ) {
            out.member( "kind", "plug_appliance" );
            out.member( "connection", selection );
        } );
    }
}

bool client_vehicle_control( ccb::sim::WorldRuntime &rt, const vehicle_control_selection &choice )
{
    if( !is_client_mode( *rt.multiplayer_session() ) ) {
        return false;
    }
    player_activity view = choice.action == "hotwire" ?
                           player_activity( hotwire_car_activity_actor( 0, choice.position, choice.vehicle_id ) ) :
                           player_activity( start_engines_activity_actor( 0_seconds, tripoint_rel_ms::zero, false ) );
    if( choice.water && ( choice.water->operation == "drink" ||
                          choice.water->operation == "siphon_drink" ) ) {
        view = player_activity( consume_activity_actor::client_view() );
    } else if( choice.action == "siphon" ) {
        const auto *ops = rt.session_domain_ops();
        if( ops == nullptr ) {
            return false;
        }
        view = ops->make_fill_liquid_activity();
        view.moves_total = view.moves_left = 1;
    }
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( rt, view ) ) {
        send_inventory_activity( rt, "start", [&]( JsonOut & out ) {
            out.member( "kind", "vehicle_control" );
            out.member( "vehicle_control", choice );
        } );
    }
    return true;
}

void client_query_vehicle_control( ccb::sim::WorldRuntime &rt )
{
    Character &who = rt.u();
    map &here = rt.current_map();
    vehicle *target = controlled_vehicle( who, here );
    tripoint_abs_ms position = who.pos_abs();
    if( target ) {
        if( resolve_remote_vehicle( who, here ) == target ) {
            position = target->pos_abs();
        }
    } else if( const optional_vpart_position at = here.veh_at( who.pos_bub() ) ) {
        target = &at->vehicle();
    }
    if( !target ) {
        ccb::sim::messages::push( &rt, _( "No vehicle here to control." ) );
        return;
    }
    const auto selection = query_owned_vehicle_menu( who, here, *target, position );
    if( selection ) {
        client_vehicle_control( rt, *selection );
    }
}

bool client_select_martial_style( ccb::sim::WorldRuntime &rt, const martial_style_choice &choice )
{
    Character &who = rt.u();
    if( !is_client_mode( *rt.multiplayer_session() ) || !valid_martial_style_choice( who, choice ) ) {
        return false;
    }
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( !begin_client_inventory_activity( rt, view ) ) {
        return false;
    }
    send_inventory_activity( rt, "start", [&]( JsonOut & out ) {
        out.member( "kind", "martial_style" );
        out.member( "martial_style", choice );
    } );
    return true;
}
} // namespace cata_mp

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
