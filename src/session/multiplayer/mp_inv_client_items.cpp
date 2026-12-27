#include "session/multiplayer/mp_internal.h"
#include "session/multiplayer/mp_inventory_activity.h"

#include <cstdint>
#include <functional>
#include <iterator>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "activities/activity_actor.h"
#include "activities/actor_defs_build_camp.h"
#include "activities/actor_defs_common.h"
#include "activities/actor_defs_craft_farm.h"
#include "activities/actor_defs_mining_daily.h"
#include "activities/actor_defs_tools_medical.h"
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
#include "sim/world/world_runtime.h"
#include "domains/systems/calendar.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/character/bionic_activation.h"
#include "domains/systems/options.h"
#include "domains/items/flag.h"
#include "activities/hacksaw_activity.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_source.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "sim/world/choice_session.h"
#include "domains/systems/magic.h"
#include "domains/character/martialarts.h"
#include "domains/character/martial_style_selection.h"
#include "session/multiplayer/mp_firearm.h"
#include "session/multiplayer/mp_item_source.h"
#include "activities/remote_vehicle_activity.h"
#include "domains/movement/walking.h"
#include "domains/systems/cata_scope_helpers.h"

#include "domains/iuse/iuse_actor.h"
#include "session/multiplayer/mp_unload.h"
#include "sim/session/session_domain_ops.h"
#include "domains/character/character.h"
#include "domains/map/map.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

static const json_character_flag json_flag_BIONIC_GUN( "BIONIC_GUN" );

namespace
{
using namespace cata_mp;
using namespace ccb::internal::mp_split;
static void send_activate_item_request( ccb::sim::WorldRuntime &rt, const std::string &kind,
                                        const item_source &identity, const itype_id &type,
                                        const std::string &method, const tripoint_abs_ms &target,
                                        const bool allow_theft, const bool wet,
                                        const item_activation_choices &choices )
{
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( !begin_client_inventory_activity( rt, view ) ) {
        return;
    }
    send_inventory_activity( rt, "start", [&]( JsonOut & out ) {
        out.member( "kind", kind );
        out.member( "source", identity );
        out.member( "item_type", type );
        out.member( "method", method );
        out.member( "target", target );
        out.member( "allow_theft", allow_theft );
        out.member( "allow_wet", wet );
        if( choices.timer_seconds ) {
            out.member( "timer_seconds", *choices.timer_seconds );
        }
        if( choices.cable_link ) {
            out.member( "cable_link", *choices.cable_link );
        }
        if( choices.radio ) {
            out.member( "radio", *choices.radio );
        }
        if( !choices.remote_vehicle_action.empty() ) {
            out.member( "remote_vehicle_action", choices.remote_vehicle_action );
            out.member( "remote_vehicle_uid", choices.remote_vehicle_uid );
        }
        out.member( "fire_target", choices.fire_target );
        out.member( "fire_tinder", choices.fire_tinder );
        out.member( "lumber", choices.lumber );
        out.member( "salvage", choices.salvage );
        out.member( "salvage_batch", choices.salvage_batch );
    } );
}

static bool client_activate_item_impl( ccb::sim::WorldRuntime &rt, const item_location &source,
                                       std::string &method,
                                       std::optional<tripoint_abs_ms> explicit_target, const std::string &kind,
                                       const item_activation_choices *selected_choices = nullptr )
{
    world_session &session = *rt.multiplayer_session();
    const auto *ops = rt.session_domain_ops();
    if( !is_client_mode( session ) || !source ||
        ( kind == "item_use" && ops != nullptr && ops->has_relic_activation( *source ) ) ) {
        return false;
    }
    Character &who = rt.u();
    if( is_client_waiting_for_ack( session ) || who.get_moves() <= 0 ||
        session.client_inventory_activity.active ) {
        return true;
    }
    map &here = rt.current_map();
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( &rt ) );
    const auto &methods = source->type->use_methods;
    if( method.empty() && !methods.empty() ) {
        if( methods.size() == 1 ) {
            method = methods.begin()->first;
        } else {
            const std::string title = string_format( _( "What to do with your %s?" ), source->tname() );
            std::vector<ccb::protocol::ChoiceOption> options;
            options.reserve( methods.size() );
            for( const auto &entry : methods ) {
                const auto available = entry.second.can_call( who, *source, source.pos_bub( here ) );
                options.push_back( {
                    entry.first, entry.second.get_name(), available.success()
                } );
            }
            const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active( &rt,
                    ccb::protocol::ChoiceSpec::select_one(
                        "mp::activate_item_method", title, std::move( options ) ) );
            if( ans == nullptr || ans->cancelled || !ans->selected_index ||
                *ans->selected_index < 0 ||
                static_cast<size_t>( *ans->selected_index ) >= methods.size() ) {
                return true;
            }
            method = std::next( methods.begin(), *ans->selected_index )->first;
        }
    }
    if( kind == "item_use" && method == "SIPHON" && source->get_use( method ) ) {
        iuse::siphon( &who, nullptr, who.pos_bub() );
        return true;
    }
    const bool examine_pry = kind == "examine_pry";
    if( !examine_pry && !supports_owned_item_activation( *source, method ) ) {
        return false;
    }
    if( !query_consumption_ownership( *source, who ) ) {
        return true;
    }
    const bool wet = source->wetness && source->has_flag( flag_WATER_BREAK_ACTIVE );
    if( wet ) {
        const std::string wet_msg =
            _( "This item is still wet and it will break if you turn it on.  Proceed?" );
        const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active( &rt,
                ccb::protocol::ChoiceSpec::confirm( "mp::activate_wet_item", wet_msg ) );
        if( ans == nullptr || !ans->confirmed || ans->cancelled ) {
            return true;
        }
    }
    item_activation_choices choices = selected_choices ? *selected_choices : item_activation_choices{};
    if( selected_choices &&
        !valid_item_activation_choices( *source, method, choices, calendar::now( &rt ) ) ) {
        return true;
    }
    const bool starting_fire = method == "firestarter";
    if( !selected_choices && !examine_pry && !starting_fire &&
        !query_item_activation_choices( source, method, choices ) ) {
        return true;
    }
    if( !source ) {
        return true;
    }
    const item_source identity = capture_item_source( who, source );
    const itype_id type = source->typeId();
    bool allow_theft = !source->is_owned_by( who, true );
    tripoint_abs_ms target = source->has_flag( flag_ALLOWS_REMOTE_USE ) ? source.pos_abs() :
                             who.pos_abs();
    if( starting_fire && selected_choices ) {
        target = choices.fire_target->position;
    } else if( starting_fire ) {
        const item *tool = ops != nullptr ? ops->get_usable_item( *source, method ) : nullptr;
        const use_function *use = tool ? tool->type->get_use( method ) : nullptr;
        const iuse_actor *fire = use ? use->get_actor_ptr() : nullptr;
        tripoint_bub_ms position = here.get_bub( explicit_target.value_or( target ) );
        if( !fire || !fire->is_firestarter() ||
            !fire->query_fire_choices( who, *tool, here, position, choices ) || !source ) {
            return true;
        }
        target = here.get_abs( position );
    }
    const adjacent_tool_action action = adjacent_tool_method( method );
    if( action != adjacent_tool_action::none ) {
        const item *tool = examine_pry ? source.get_item() :
                           ( ops != nullptr ? ops->get_usable_item( *source, method ) : nullptr );
        if( !tool ) {
            return true;
        }
        const auto selected = explicit_target ? explicit_target :
                              query_adjacent_tool_target( action, who, here, *tool );
        if( !selected || !valid_adjacent_tool_target( action, who, here, *tool, *selected ) ) {
            return true;
        }
        target = *selected;
        if( action == adjacent_tool_action::saw && !explicit_target &&
            !query_hacksaw_work( who, *tool, target ) ) {
            return true;
        }
        if( action == adjacent_tool_action::torch && !explicit_target &&
            !query_oxytorch_work( who, *tool, target ) ) {
            return true;
        }
    }
    if( action == adjacent_tool_action::tree ) {
        const std::string warning = ops != nullptr ?
                                    ops->local_faction_action_warning( rt, who ) : std::string();
        if( !warning.empty() ) {
            const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active( &rt,
                    ccb::protocol::ChoiceSpec::confirm( "mp::activate_tree_warning", warning ) );
            if( ans == nullptr || !ans->confirmed || ans->cancelled ) {
                return true;
            }
            allow_theft = true;
        }
    }
    send_activate_item_request( rt, kind, identity, type, method, target, allow_theft, wet,
                                choices );
    return true;
}

bool send_bionic_inventory_activity( ccb::sim::WorldRuntime &rt, const bionic_id &type,
                                     unsigned int uid, bionic_action action,
                                     const bionic_activation_choices &selected )
{
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( !begin_client_inventory_activity( rt, view ) ) {
        return true;
    }
    send_inventory_activity( rt, "start", [&]( JsonOut & out ) {
        out.member( "kind", action == bionic_action::activate ? "bionic_activation" :
                    "bionic_deactivation" );
        out.member( "bionic_uid", uid );
        out.member( "bionic_type", type );
        if( selected.target ) {
            out.member( "target", *selected.target );
        }
        if( selected.martial_style ) {
            out.member( "martial_style", *selected.martial_style );
        }
        if( selected.water_corpse ) {
            out.member( "water_corpse", *selected.water_corpse );
        }
        out.member( "weapon", selected.weapon );
        if( selected.remote_vehicle ) {
            out.member( "remote_vehicle_action", selected.remote_vehicle->remote_vehicle_action );
            out.member( "remote_vehicle_uid", selected.remote_vehicle->remote_vehicle_uid );
        }
        if( selected.radio ) {
            out.member( "radio", *selected.radio );
        }
        if( selected.unwield ) {
            out.member( "unwield" );
            out.start_object();
            out.member( "action", selected.unwield->action );
            out.member( "container", selected.unwield->container );
            out.member( "pocket", selected.unwield->pocket );
            out.end_object();
        }
    } );
    return true;
}

std::optional<bool> client_bionic_action( ccb::sim::WorldRuntime &rt, const bionic &bio,
        bionic_action action, const bionic_activation_choices *choices )
{
    world_session &session = *rt.multiplayer_session();
    if( !is_client_mode( session ) ) {
        return std::nullopt;
    }
    Character &who = rt.u();
    const character_action_guard lifetime( who );
    if( is_client_waiting_for_ack( session ) || who.get_moves() <= 0 ||
        session.client_inventory_activity.active ) {
        return true;
    }
    if( action == bionic_action::activate &&
        bio.info().has_flag( json_flag_BIONIC_GUN ) ) {
        const item *gun = bionic_firearm_source( who, bio.get_uid() );
        const auto *ops = rt.session_domain_ops();
        if( who.mind().activity || !gun || ops == nullptr ||
            !ops->has_power_for_bionic_gun( who, *gun ) ||
            ( choices && !valid_bionic_activation_choices( who, bio, *choices ) ) ) {
            return false;
        }
        const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( &rt ) );
        avatar_action::fire_ranged_bionic( who, *gun, bio.get_uid() );
        return true;
    }
    if( action == bionic_action::activate && !bio.info().activated &&
        !bio.info().activate_remove_cbm ) {
        return false;
    }
    if( !supports_owned_bionic_action( bio, action ) ) {
        const std::string prompt_text = action == bionic_action::activate ?
                                        _( "Activate this bionic?" ) :
                                        _( "Deactivate this bionic?" );
        const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active( &rt,
                ccb::protocol::ChoiceSpec::confirm( "mp::bionic_action", prompt_text ) );
        if( ans != nullptr && ( !ans->confirmed || ans->cancelled ) ) {
            return false;
        }
    }
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( &rt ) );
    const unsigned int uid = bio.get_uid();
    const bionic_id type = bio.id;
    const auto selected = action == bionic_action::deactivate ?
                          std::make_optional( bionic_activation_choices{} ) :
                          choices ? std::make_optional( *choices ) : query_bionic_activation_choices( who, bio );
    if( !lifetime ) {
        return false;
    }
    const auto current = who.find_bionic_by_uid( uid );
    if( !selected || !current || ( *current )->id != type ||
        !supports_owned_bionic_action( **current, action ) ||
        ( action == bionic_action::activate &&
          !valid_bionic_activation_choices( who, **current, *selected ) ) ) {
        return false;
    }
    return send_bionic_inventory_activity( rt, type, uid, action, *selected );
}
} // namespace

namespace cata_mp
{
using namespace ccb::internal::mp_split;

std::optional<bool> client_activate_bionic( ccb::sim::WorldRuntime &rt, const bionic &bio,
        const bionic_activation_choices *choices )
{
    return client_bionic_action( rt, bio, bionic_action::activate, choices );
}

std::optional<bool> client_deactivate_bionic( ccb::sim::WorldRuntime &rt, const bionic &bio )
{
    return client_bionic_action( rt, bio, bionic_action::deactivate, nullptr );
}

bool client_start_read( ccb::sim::WorldRuntime &rt, const item_location &book,
                        const item_location &ereader, bool continuous, int learner_id )
{
    if( !is_client_mode( *rt.multiplayer_session() ) ) {
        return false;
    }
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( rt, view ) ) {
        Character &you = rt.u();
        send_inventory_activity( rt, "start", [&]( JsonOut & out ) {
            out.member( "kind", "read" );
            out.member( "book", capture_item_source( you, book ) );
            if( ereader ) {
                out.member( "ereader", capture_item_source( you, ereader ) );
            }
            out.member( "continuous", continuous );
            out.member( "self", learner_id == you.getID().get_value() );
            out.member( "learner", learner_id );
        } );
    }
    return true;
}

void client_start_reload( ccb::sim::WorldRuntime &rt, const item_location &selected,
                          const item_location &target, const item_location &ammo, int quantity,
                          int pocket, bool allow_theft, bool allow_hammer )
{
    if( !begin_client_inventory_activity( rt, reload_activity_actor::client_view() ) ) {
        return;
    }
    Character &you = rt.u();
    send_inventory_activity( rt, "start", [&]( JsonOut & out ) {
        out.member( "kind", "reload" );
        out.member( "selected", capture_item_source( you, selected ) );
        out.member( "target", capture_item_source( you, target ) );
        out.member( "ammo", capture_item_source( you, ammo ) );
        out.member( "quantity", quantity );
        out.member( "pocket", pocket );
        out.member( "allow_theft", allow_theft );
        out.member( "allow_hammer", allow_hammer );
    } );
}

void client_start_unload( ccb::sim::WorldRuntime &rt, const unload_intent &intent )
{
    if( intent.destination.path.empty() ) {
        if( !begin_client_inventory_activity( rt, unload_activity_actor::client_view() ) ) {
            return;
        }
    } else {
        if( !begin_client_inventory_activity( rt, insert_item_activity_actor::client_view() ) ) {
            return;
        }
    }
    send_inventory_activity( rt, "start", [&]( JsonOut & out ) {
        out.member( "kind", "unload" );
        out.member( "unload", intent );
    } );
}

void client_start_insert( ccb::sim::WorldRuntime &rt, const insert_selection &selection )
{
    if( !begin_client_inventory_activity( rt, insert_item_activity_actor::client_view() ) ) {
        return;
    }
    send_inventory_activity( rt, "start", [&]( JsonOut & out ) {
        out.member( "kind", "insert" );
        out.member( "insert", selection );
    } );
}

void client_start_consume( ccb::sim::WorldRuntime &rt, const item_location &source,
                           bool allow_consequences, bool allow_theft, bool reprompt )
{
    if( !begin_client_inventory_activity( rt, consume_activity_actor::client_view( reprompt ) ) ) {
        return;
    }
    send_inventory_activity( rt, "start", [&]( JsonOut & out ) {
        out.member( "kind", "consume" );
        out.member( "source", capture_item_source( rt.u(), source ) );
        out.member( "allow_consequences", allow_consequences );
        out.member( "allow_theft", allow_theft );
    } );
}

void client_start_consume_ground( ccb::sim::WorldRuntime &rt, const ground_food_target &target,
                                  bool allow_consequences )
{
    Character &who = rt.u();
    map &here = rt.current_map();
    if( !target.matches( who, here ) ||
        !begin_client_inventory_activity( rt, consume_activity_actor::client_view() ) ) {
        return;
    }
    send_inventory_activity( rt, "start", [&]( JsonOut & out ) {
        out.member( "kind", "consume_ground" );
        out.member( "ground", target );
        out.member( "allow_consequences", allow_consequences );
    } );
}

bool client_query_spellbook( ccb::sim::WorldRuntime &rt, bool recast )
{
    if( !is_client_mode( *rt.multiplayer_session() ) ) {
        return false;
    }
    player_activity presentation{ invoke_item_activity_actor( item_location(), std::string() ) };
    presentation.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( rt, presentation ) ) {
        send_inventory_activity( rt, "start", [&]( JsonOut & out ) {
            out.member( "kind", "spellbook" );
            out.member( "recast", recast );
        } );
    }
    return true;
}

std::optional<bool> client_cast_spell( ccb::sim::WorldRuntime &rt, const spell_id &id,
                                       const std::optional<tripoint_abs_ms> &target )
{
    if( !is_client_mode( *rt.multiplayer_session() ) ) {
        return std::nullopt;
    }
    player_activity presentation{ invoke_item_activity_actor( item_location(), std::string() ) };
    presentation.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( rt, presentation ) ) {
        send_inventory_activity( rt, "start", [&]( JsonOut & out ) {
            out.member( "kind", "spell" );
            out.member( "spell", id );
            out.member( "target", target );
        } );
    }
    return true;
}

bool client_activate_item( ccb::sim::WorldRuntime &rt, const item_location &source,
                           std::string &method, std::optional<tripoint_abs_ms> target,
                           const item_activation_choices *choices )
{
    return client_activate_item_impl( rt, source, method, target, "item_use", choices );
}

bool client_examine_pry( ccb::sim::WorldRuntime &rt, const item_location &tool,
                         const tripoint_abs_ms &target )
{
    std::string method = "CROWBAR";
    return client_activate_item_impl( rt, tool, method, target, "examine_pry" );
}

bool client_auto_mine( ccb::sim::WorldRuntime &rt, const tripoint_abs_ms &target )
{
    world_session &session = *rt.multiplayer_session();
    const auto *ops = rt.session_domain_ops();
    if( !is_client_mode( session ) || ( ops != nullptr && ops->mostseen( rt ) != 0 ) ||
        !options_manager::get_option<bool>( rt.options(), "AUTO_FEATURES" ) ||
        !options_manager::get_option<bool>( rt.options(), "AUTO_MINING" ) ) {
        return false;
    }
    Character &who = rt.u();
    map &here = rt.current_map();
    std::string method = automatic_mining_method( who, here, target );
    if( method.empty() ) {
        return false;
    }
    const auto automove = capture_automove_step( who, here, target, true );
    const int64_t sequence = session.client_inventory_activity.next_request;
    if( !client_activate_item_impl( rt, who.get_wielded_item(), method, target, "auto_mine" ) ) {
        return false;
    }
    inventory_activity_client_state &view = session.client_inventory_activity;
    if( view.active && view.next_request != sequence && view.pending_request != 0 ) {
        view.pending_automove = automove;
        view.automatic_mining = true;
    } else if( automove ) {
        automove->finish( who, here, true );
    }
    return true;
}

void client_start_firstaid( ccb::sim::WorldRuntime &rt, const item_location &source,
                            Character &patient, const bodypart_str_id &part, bool allow_theft,
                            bool reprompt )
{
    if( !begin_client_inventory_activity( rt, firstaid_activity_actor::client_view( reprompt ) ) ) {
        return;
    }
    Character &you = rt.u();
    send_inventory_activity( rt, "start", [&]( JsonOut & out ) {
        out.member( "kind", "firstaid" );
        out.member( "source", capture_item_source( you, source ) );
        out.member( "self", &patient == &you );
        out.member( "target", patient.pos_abs() );
        out.member( "target_player", partner_identity( rt, patient.getID() ).str() );
        out.member( "target_npc", patient.getID().get_value() );
        out.member( "bodypart", part.str() );
        out.member( "allow_theft", allow_theft );
    } );
}
} // namespace cata_mp

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
