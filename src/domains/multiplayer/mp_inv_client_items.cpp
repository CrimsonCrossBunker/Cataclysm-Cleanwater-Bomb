#include "domains/multiplayer/mp_internal.h"
#include "mp_inventory_activity.h"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#include "activity_actor.h"
#include "activity_actor_definitions.h"
#include "avatar.h"
#include "character_action_guard.h"
#include "coordinates.h"
#include "game.h"
#include "item_location.h"
#include "json.h"
#include "messages.h"
#include "mp_gamestate.h"
#include "mp_world_session.h"
#include "player_activity.h"
#include "point.h"
#include "rng.h"
#include "safe_reference.h"
#include "sim/world/world_runtime.h"
#include "calendar.h"
#include "string_formatter.h"
#include "translations.h"
#include "type_id.h"
#include "avatar_action.h"
#include "bionics.h"
#include "bionic_activation.h"
#include "options.h"
#include "flag.h"
#include "hacksaw_activity.h"
#include "item_activation.h"
#include "item_source.h"
#include "itype.h"
#include "iuse.h"
#include "sim/world/choice_session.h"
#include "magic.h"
#include "martialarts.h"
#include "martial_style_selection.h"
#include "mp_firearm.h"
#include "mp_item_source.h"
#include "output.h"
#include "remote_vehicle_activity.h"
#include "walking.h"
#include "cata_scope_helpers.h"

#include "iuse_actor.h"
#include "mp_unload.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"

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
    if( !is_client_mode( session ) || !source ||
        ( kind == "item_use" && ccb::domains::items::has_relic_activation( *(source) ) ) ) {
        return false;
    }
    avatar &who = rt.u();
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
        const item *tool = ccb::domains::items::get_usable_item( *(source),  method );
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
        const item *tool = examine_pry ? source.get_item() : ccb::domains::items::get_usable_item( *(source),  method );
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
        const std::string warning = ccb::domains::game::local_faction_action_warning( rt, who );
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

std::optional<bool> client_bionic_action( ccb::sim::WorldRuntime &rt, const bionic &bio,
        bionic_action action, const bionic_activation_choices *choices )
{
    world_session &session = *rt.multiplayer_session();
    if( !is_client_mode( session ) ) {
        return std::nullopt;
    }
    avatar &who = rt.u();
    const character_action_guard lifetime( who );
    if( is_client_waiting_for_ack( session ) || who.get_moves() <= 0 ||
        session.client_inventory_activity.active ) {
        return true;
    }
    if( action == bionic_action::activate &&
        bio.info().has_flag( json_flag_BIONIC_GUN ) ) {
        const item *gun = bionic_firearm_source( who, bio.get_uid() );
        if( who.mind().activity || !gun || ccb::domains::items::get_gun_bionic_drain( *(gun) ) > who.get_power_level() ||
            ( choices && !valid_bionic_activation_choices( who, bio, *choices ) ) ) {
            return false;
        }
        const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( &rt ) );
        avatar_action::fire_ranged_bionic( who, *gun, bio.get_uid() );
        return true;
    }
    if( !supports_owned_bionic_action( bio, action ) ) {
        ccb::sim::messages::push( &rt, m_info,
                 _( "This bionic action is not supported in multiplayer yet." ) );
        return false;
    }
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( &rt ) );
    const unsigned int uid = bio.get_uid();
    const bionic_id type = bio.id;
    const auto selected = action == bionic_action::deactivate ?
                          std::make_optional( bionic_activation_choices{} ) :
                          choices ? std::make_optional( *choices ) : query_bionic_activation_choices( who, bio );
    const auto current = lifetime ? who.find_bionic_by_uid( uid ) : std::nullopt;
    if( !selected || !current || ( *current )->id != type ||
        !supports_owned_bionic_action( **current, action ) ||
        ( action == bionic_action::activate &&
          !valid_bionic_activation_choices( who, **current, *selected ) ) ) {
        return false;
    }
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
        if( selected->target ) {
            out.member( "target", *selected->target );
        }
        if( selected->martial_style ) {
            out.member( "martial_style", *selected->martial_style );
        }
        if( selected->water_corpse ) {
            out.member( "water_corpse", *selected->water_corpse );
        }
        out.member( "weapon", selected->weapon );
        if( selected->remote_vehicle ) {
            out.member( "remote_vehicle_action", selected->remote_vehicle->remote_vehicle_action );
            out.member( "remote_vehicle_uid", selected->remote_vehicle->remote_vehicle_uid );
        }
        if( selected->radio ) {
            out.member( "radio", *selected->radio );
        }
        if( selected->unwield ) {
            out.member( "unwield" );
            out.start_object();
            out.member( "action", selected->unwield->action );
            out.member( "container", selected->unwield->container );
            out.member( "pocket", selected->unwield->pocket );
            out.end_object();
        }
    } );
    return true;
}
} // namespace

namespace cata_mp
{
using namespace ccb::internal::mp_split;

bool client_start_read( ccb::sim::WorldRuntime &rt, const item_location &book,
                        const item_location &ereader, bool continuous, int learner_id )
{
    if( !is_client_mode( *rt.multiplayer_session() ) ) {
        return false;
    }
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( rt, view ) ) {
        avatar &you = rt.u();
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

// WAVE2-CROSS-SHARD
bool client_start_read( const item_location &book, const item_location &ereader,
                        bool continuous, int learner_id )
{
    return g != nullptr && client_start_read( g->runtime(), book, ereader, continuous, learner_id );
}

void client_start_reload( ccb::sim::WorldRuntime &rt, const item_location &selected,
                          const item_location &target, const item_location &ammo, int quantity,
                          int pocket, bool allow_theft, bool allow_hammer )
{
    if( !begin_client_inventory_activity( rt, reload_activity_actor::client_view() ) ) {
        return;
    }
    avatar &you = rt.u();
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

// STEP3-LEGACY-WRAPPER
void client_start_reload( const item_location &selected, const item_location &target,
                          const item_location &ammo, int quantity, int pocket,
                          bool allow_theft, bool allow_hammer )
{
    if( g != nullptr ) {
        client_start_reload( g->runtime(), selected, target, ammo, quantity, pocket,
                             allow_theft, allow_hammer );
    }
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

// STEP3-LEGACY-WRAPPER
void client_start_unload( const unload_intent &intent )
{
    if( g != nullptr ) {
        client_start_unload( g->runtime(), intent );
    }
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

// WAVE2-CROSS-SHARD
void client_start_insert( const insert_selection &selection )
{
    if( g != nullptr ) {
        client_start_insert( g->runtime(), selection );
    }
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

// WAVE2-CROSS-SHARD
void client_start_consume( const item_location &source, bool allow_consequences, bool allow_theft,
                           bool reprompt )
{
    if( g != nullptr ) {
        client_start_consume( g->runtime(), source, allow_consequences, allow_theft, reprompt );
    }
}

void client_start_consume_ground( ccb::sim::WorldRuntime &rt, const ground_food_target &target,
                                  bool allow_consequences )
{
    avatar &who = rt.u();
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

// WAVE2-CROSS-SHARD
void client_start_consume_ground( const ground_food_target &target, bool allow_consequences )
{
    if( g != nullptr ) {
        client_start_consume_ground( g->runtime(), target, allow_consequences );
    }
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

// STEP3-LEGACY-WRAPPER
bool client_query_spellbook( bool recast )
{
    return g != nullptr && client_query_spellbook( g->runtime(), recast );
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

// WAVE2-CROSS-SHARD
std::optional<bool> client_cast_spell( const spell_id &id,
                                       const std::optional<tripoint_abs_ms> &target )
{
    if( g == nullptr ) {
        return std::nullopt;
    }
    return client_cast_spell( g->runtime(), id, target );
}

std::optional<bool> client_activate_bionic( ccb::sim::WorldRuntime &rt, const bionic &bio,
        const bionic_activation_choices *choices )
{
    return client_bionic_action( rt, bio, bionic_action::activate, choices );
}

// STEP3-LEGACY-WRAPPER
std::optional<bool> client_activate_bionic( const bionic &bio,
        const bionic_activation_choices *choices )
{
    if( g == nullptr ) {
        return std::nullopt;
    }
    return client_activate_bionic( g->runtime(), bio, choices );
}

std::optional<bool> client_deactivate_bionic( ccb::sim::WorldRuntime &rt, const bionic &bio )
{
    return client_bionic_action( rt, bio, bionic_action::deactivate, nullptr );
}

// STEP3-LEGACY-WRAPPER
std::optional<bool> client_deactivate_bionic( const bionic &bio )
{
    if( g == nullptr ) {
        return std::nullopt;
    }
    return client_deactivate_bionic( g->runtime(), bio );
}

bool client_activate_item( ccb::sim::WorldRuntime &rt, const item_location &source,
                           std::string &method, std::optional<tripoint_abs_ms> target,
                           const item_activation_choices *choices )
{
    return client_activate_item_impl( rt, source, method, target, "item_use", choices );
}

// WAVE2-CROSS-SHARD
bool client_activate_item( const item_location &source, std::string &method,
                           std::optional<tripoint_abs_ms> target, const item_activation_choices *choices )
{
    return g != nullptr && client_activate_item( g->runtime(), source, method, target, choices );
}

bool client_examine_pry( ccb::sim::WorldRuntime &rt, const item_location &tool,
                         const tripoint_abs_ms &target )
{
    std::string method = "CROWBAR";
    return client_activate_item_impl( rt, tool, method, target, "examine_pry" );
}

// WAVE2-CROSS-SHARD
bool client_examine_pry( const item_location &tool, const tripoint_abs_ms &target )
{
    return g != nullptr && client_examine_pry( g->runtime(), tool, target );
}

bool client_auto_mine( ccb::sim::WorldRuntime &rt, const tripoint_abs_ms &target )
{
    world_session &session = *rt.multiplayer_session();
    if( !is_client_mode( session ) || rt.sim_world()->mostseen != 0 ||
        !options_manager::get_option<bool>( rt.options(), "AUTO_FEATURES" ) ||
        !options_manager::get_option<bool>( rt.options(), "AUTO_MINING" ) ) {
        return false;
    }
    avatar &who = rt.u();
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

// STEP3-LEGACY-WRAPPER
bool client_auto_mine( const tripoint_abs_ms &target )
{
    return g != nullptr && client_auto_mine( g->runtime(), target );
}

void client_start_firstaid( ccb::sim::WorldRuntime &rt, const item_location &source,
                            Character &patient, const bodypart_str_id &part, bool allow_theft,
                            bool reprompt )
{
    if( !begin_client_inventory_activity( rt, firstaid_activity_actor::client_view( reprompt ) ) ) {
        return;
    }
    avatar &you = rt.u();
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

// WAVE2-CROSS-SHARD
void client_start_firstaid( const item_location &source, Character &patient,
                            const bodypart_str_id &part, bool allow_theft, bool reprompt )
{
    if( g != nullptr ) {
        client_start_firstaid( g->runtime(), source, patient, part, allow_theft, reprompt );
    }
}
} // namespace cata_mp

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
