#include "session/multiplayer/mp_internal.h"
#include "session/multiplayer/mp_inventory_activity.h"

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

#include "activities/activity_actor.h"
#include "activities/activity_actor_definitions.h"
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
#include "domains/crafting/arc_furnace.h"
#include "domains/crafting/autoclave.h"
#include "domains/crafting/butchery.h"
#include "domains/crafting/charcoal_kiln.h"
#include "domains/map/clzones.h"
#include "domains/map/zone_edit.h"
#include "domains/map/deployed_furniture.h"
#include "domains/crafting/disassembly.h"
#include "domains/crafting/farming.h"
#include "domains/crafting/fermentation_vessel.h"
#include "domains/crafting/fireplace.h"
#include "domains/items/furniture_reload.h"
#include "domains/movement/grab.h"
#include "domains/items/hauling.h"
#include "domains/crafting/keg.h"
#include "domains/crafting/mill.h"
#include "domains/character/sleep.h"
#include "domains/crafting/smoking_rack.h"
#include "domains/crafting/stook.h"
#include "domains/iexamine/terrain_examine.h"
#include "domains/movement/vertical_movement.h"
#include "domains/movement/walking.h"
#include "sim/session/session_domain_ops.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

namespace
{
using namespace cata_mp;
using namespace ccb::internal::mp_split;
template<typename T>
static bool start_world_command( ccb::sim::WorldRuntime &rt, const char *kind,
                                 const char *member, const T &value )
{
    if( !is_client_mode( *rt.multiplayer_session() ) ) {
        return false;
    }
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( rt, view ) ) {
        send_inventory_activity( rt, "start", [&]( JsonOut & out ) {
            out.member( "kind", kind );
            out.member( member, value );
        } );
    }
    return true;
}

template<typename WriteFields>
static bool start_world_activity( ccb::sim::WorldRuntime &rt, player_activity view,
                                  WriteFields &&write_fields )
{
    if( !is_client_mode( *rt.multiplayer_session() ) ) {
        return false;
    }
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( rt, view ) ) {
        send_inventory_activity( rt, "start", std::forward<WriteFields>( write_fields ) );
    }
    return true;
}

static bool query_vertical_choices( ccb::sim::WorldRuntime &rt, int direction,
                                    const std::optional<tripoint_abs_ms> &ledge,
                                    bool ledge_menu, bool peeking = false )
{
    if( !is_client_mode( *rt.multiplayer_session() ) ) {
        return false;
    }
    const auto *ops = rt.session_domain_ops();
    if( !peeking && ops != nullptr && !ops->check_safe_mode_allowed( rt ) ) {
        return true;
    }
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( rt, view ) ) {
        send_inventory_activity( rt, "start", [&]( JsonOut & out ) {
            out.member( "kind", "vertical_query" );
            out.member( "origin", rt.u().pos_abs() );
            out.member( "direction", direction );
            out.member( "ledge_menu", ledge_menu );
            out.member( "peeking", peeking );
            if( ledge ) {
                out.member( "ledge", *ledge );
            }
        } );
    }
    return true;
}
} // namespace

namespace cata_mp
{
using namespace ccb::internal::mp_split;

void client_start_sleep( ccb::sim::WorldRuntime &rt, const sleep_selection &choice )
{
    player_activity view{ try_sleep_activity_actor( 0_turns ) };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( rt, view ) ) {
        send_inventory_activity( rt, "start", [&]( JsonOut & out ) {
            out.member( "kind", "sleep" );
            out.member( "sleep", choice );
        } );
    }
}

void client_start_wait( ccb::sim::WorldRuntime &rt, const wait_selection &choice )
{
    player_activity view{ wait_activity_actor( 0_turns ) };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( rt, view ) ) {
        send_inventory_activity( rt, "start", [&]( JsonOut & out ) {
            out.member( "kind", "wait" );
            out.member( "wait", choice );
        } );
    }
}

void client_sync_rest_activity( ccb::sim::WorldRuntime &rt, const JsonObject &state )
{
    world_session &session = *rt.multiplayer_session();
    inventory_activity_client_state &view = session.client_inventory_activity;
    Character &who = rt.u();
    const bool rest_view = who.mind().activity.execution() == activity_execution::presentation &&
                           is_rest_activity( who.mind().activity.id().str() );
    if( !state.has_object( "rest_activity" ) ) {
        if( view.active && view.pending_request == 0 && rest_view ) {
            view.finished = true;
        }
        return;
    }
    if( view.finished || view.pending_request != 0 ||
        ( view.active ? !rest_view : static_cast<bool>( who.mind().activity ) ) ) {
        return;
    }
    const JsonObject rest = state.get_object( "rest_activity" );
    const std::string kind = rest.get_string( "kind" );
    if( !is_rest_activity( kind ) ) {
        return;
    }
    const int total = rest.get_int( "moves_total" );
    const int left = rest.get_int( "moves_left" );
    view.activity = rest.get_string( "activity" );
    if( !view.active || who.mind().activity.id().str() != kind ) {
        // A reconnect or the selected wait mode can change the displayed actor.
        player_activity presentation( activity_id( kind ), total );
        presentation.set_execution( activity_execution::presentation );
        view.active = true;
        who.mind().activity = std::move( presentation );
        set_client_turn_activity( session, kind );
    }
    who.mind().activity.moves_total = total;
    who.mind().activity.moves_left = left;
    view.item_use_progress = who.mind().activity.get_verb().translated();
}

bool client_walk( ccb::sim::WorldRuntime &rt, const tripoint_rel_ms &direction,
                  const walk_move_choices &choices )
{
    world_session &session = *rt.multiplayer_session();
    if( !is_client_mode( session ) ) {
        return false;
    }
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( rt, view ) ) {
        Character &who = rt.u();
        map &here = rt.current_map();
        session.client_inventory_activity.pending_automove =
            capture_automove_step( who, here, who.pos_abs() + direction );
        send_inventory_activity( rt, "start", [&]( JsonOut & out ) {
            out.member( "kind", "walk" );
            out.member( "origin", who.pos_abs() );
            out.member( "direction", direction );
            out.member( "mode", who.get_desired_move_mode().str() );
            out.member( "choices", choices );
        } );
    }
    return true;
}

bool client_query_vertical_move( ccb::sim::WorldRuntime &rt, int direction,
                                 const std::optional<tripoint_abs_ms> &ledge )
{
    return query_vertical_choices( rt, direction, ledge, false );
}

bool client_query_peek( ccb::sim::WorldRuntime &rt, int direction )
{
    return query_vertical_choices( rt, direction, std::nullopt, false, true );
}

bool client_query_ledge_move( ccb::sim::WorldRuntime &rt, const tripoint_abs_ms &ledge )
{
    return query_vertical_choices( rt, -1, ledge, true );
}

std::optional<peek_authorization> client_peek_authorization( const ccb::sim::WorldRuntime &rt )
{
    const world_session &session = *rt.multiplayer_session();
    return is_client_mode( session ) ? session.client_inventory_activity.peek : std::nullopt;
}

bool client_peek_over_ledge( ccb::sim::WorldRuntime &rt, const tripoint_abs_ms &origin,
                             const tripoint_abs_ms &ledge )
{
    if( !is_client_mode( *rt.multiplayer_session() ) ) {
        return false;
    }
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( rt, view ) ) {
        send_inventory_activity( rt, "start", [&]( JsonOut & out ) {
            out.member( "kind", "ledge_peek" );
            out.member( "origin", origin );
            out.member( "ledge", ledge );
        } );
    }
    return true;
}

bool client_peek( ccb::sim::WorldRuntime &rt, const tripoint_abs_ms &origin,
                  const tripoint_abs_ms &target, int direction )
{
    if( !is_client_mode( *rt.multiplayer_session() ) ) {
        return false;
    }
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( rt, view ) ) {
        send_inventory_activity( rt, "start", [&]( JsonOut & out ) {
            out.member( "kind", "peek" );
            out.member( "origin", origin );
            out.member( "target", target );
            out.member( "direction", direction );
        } );
    }
    return true;
}

bool client_vertical_move( ccb::sim::WorldRuntime &rt, const vertical_move_selection &choice )
{
    world_session &session = *rt.multiplayer_session();
    if( !is_client_mode( session ) ) {
        return false;
    }
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( rt, view ) ) {
        Character &who = rt.u();
        map &here = rt.current_map();
        session.client_inventory_activity.pending_automove =
            capture_automove_step( who, here, choice.choices.landing.value_or(
                                       choice.origin + tripoint_rel_ms( 0, 0, choice.direction ) ) );
        send_inventory_activity( rt, "start", [&]( JsonOut & out ) {
            out.member( "kind", "vertical_move" );
            out.member( "vertical", choice );
            out.member( "mode", who.get_desired_move_mode().str() );
        } );
    }
    return true;
}

bool client_take_down_furniture( ccb::sim::WorldRuntime &rt,
                                 const deployed_furniture_selection &choice )
{
    return start_world_command( rt, "take_down_furniture", "furniture", choice );
}

bool client_terrain_examine( ccb::sim::WorldRuntime &rt, const terrain_examine_selection &choice )
{
    return start_world_command( rt, "terrain_examine", "examine", choice );
}

bool client_safe_interaction( ccb::sim::WorldRuntime &rt, const safe_interaction &choice )
{
    return start_world_command( rt, "safe_interaction", "safe", choice );
}

bool client_fireplace_selection( ccb::sim::WorldRuntime &rt, const fireplace_selection &choice )
{
    return start_world_command( rt, "fireplace", "fireplace", choice );
}

bool client_appliance_conversion( ccb::sim::WorldRuntime &rt,
                                  const appliance_conversion_selection &choice )
{
    return start_world_command( rt, "appliance_conversion", "conversion", choice );
}

bool client_finish_arc_furnace( ccb::sim::WorldRuntime &rt, const arc_furnace::completion &choice )
{
    return start_world_command( rt, "finish_arc_furnace", "furnace", choice );
}

bool client_stook_command( ccb::sim::WorldRuntime &rt, const stook::command &choice )
{
    return start_world_command( rt, "stook", "stook", choice );
}

bool client_autoclave_command( ccb::sim::WorldRuntime &rt, const autoclave::command &choice )
{
    return start_world_command( rt, "autoclave", "autoclave", choice );
}

bool client_mill_command( ccb::sim::WorldRuntime &rt, const mill::command &choice )
{
    return start_world_command( rt, "mill", "mill", choice );
}

bool client_grab( ccb::sim::WorldRuntime &rt, const grab_selection &choice )
{
    return start_world_command( rt, "grab", "grab", choice );
}

bool client_hauling( ccb::sim::WorldRuntime &rt, const hauling_selection &choice )
{
    return start_world_command( rt, "haul", "haul", choice );
}

bool client_query_zones( ccb::sim::WorldRuntime &rt, bool actions )
{
    return start_world_command( rt, "zone_query", "zone_actions", actions );
}

bool client_submit_zone_edits( ccb::sim::WorldRuntime &rt, const zone_edit_batch &batch )
{
    if( !is_client_mode( *rt.multiplayer_session() ) ) {
        return false;
    }
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( !begin_client_inventory_activity( rt, view ) ) {
        return false;
    }
    send_inventory_activity( rt, "start", [&]( JsonOut & out ) {
        out.member( "kind", "zone_edit" );
        out.member( "zones", batch );
    } );
    return true;
}

bool client_start_butchery( ccb::sim::WorldRuntime &rt,
                            const std::vector<butchery_selection> &selected )
{
    if( selected.empty() ) {
        return is_client_mode( *rt.multiplayer_session() );
    }
    return start_world_command( rt, "butcher", "corpses", selected );
}

bool client_start_disassembly( ccb::sim::WorldRuntime &rt,
                               const std::vector<disassembly_selection> &selected, bool recursive )
{
    if( selected.empty() ) {
        return is_client_mode( *rt.multiplayer_session() );
    }
    return start_world_activity( rt,
                                 player_activity{ invoke_item_activity_actor( item_location(), std::string() ) }, [&](
    JsonOut & out ) {
        out.member( "kind", "disassemble" );
        out.member( "disassembly", selected );
        out.member( "recursive", recursive );
    } );
}

bool client_farming_command( ccb::sim::WorldRuntime &rt, const farming_command &command )
{
    return start_world_command( rt, "farming", "farm", command );
}

bool client_kiln_command( ccb::sim::WorldRuntime &rt, const charcoal_kiln::command &command )
{
    return start_world_command( rt, "kiln", "kiln", command );
}

bool client_smoking_rack_command( ccb::sim::WorldRuntime &rt, const smoking_rack::command &command )
{
    return start_world_command( rt, "smoking_rack", "rack", command );
}

bool client_fermentation_command( ccb::sim::WorldRuntime &rt,
                                  const fermentation_vessel::command &command )
{
    return start_world_command( rt, "fermentation", "vessel", command );
}

bool client_keg_command( ccb::sim::WorldRuntime &rt, const keg::command &command )
{
    return start_world_command( rt, "keg", "keg", command );
}

bool client_furniture_reload( ccb::sim::WorldRuntime &rt, const furniture_reload::command &command )
{
    return start_world_command( rt, "furniture_reload", "reload", command );
}

bool client_start_zone_work( ccb::sim::WorldRuntime &rt, const std::string &action )
{
    return start_world_command( rt, "zone_work", "zone_action", action );
}

bool client_zone_sort( ccb::sim::WorldRuntime &rt, zone_scope scope )
{
    return start_world_activity( rt, player_activity{ zone_sort_activity_actor( scope ) },
    [&]( JsonOut & out ) {
        out.member( "kind", "zone_sort" );
        out.member( "scope", static_cast<int>( scope ) );
    } );
}
} // namespace cata_mp

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
