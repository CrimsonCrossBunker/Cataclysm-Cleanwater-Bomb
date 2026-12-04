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
#include "string_formatter.h"
#include "translations.h"
#include "type_id.h"
#include "iexamine_actors.h"
#include "arc_furnace.h"
#include "autoclave.h"
#include "butchery.h"
#include "charcoal_kiln.h"
#include "clzones.h"
#include "zone_edit.h"
#include "deployed_furniture.h"
#include "disassembly.h"
#include "farming.h"
#include "fermentation_vessel.h"
#include "fireplace.h"
#include "furniture_reload.h"
#include "grab.h"
#include "hauling.h"
#include "keg.h"
#include "mill.h"
#include "sleep.h"
#include "smoking_rack.h"
#include "stook.h"
#include "terrain_examine.h"
#include "vertical_movement.h"
#include "walking.h"
#include "domains/game/world_ops.h"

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
    if( !peeking && !ccb::domains::game::check_safe_mode_allowed( rt ) ) {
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

// STEP3-LEGACY-WRAPPER
void client_start_sleep( const sleep_selection &choice )
{
    if( g != nullptr ) {
        client_start_sleep( g->runtime(), choice );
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

// STEP3-LEGACY-WRAPPER
void client_start_wait( const wait_selection &choice )
{
    if( g != nullptr ) {
        client_start_wait( g->runtime(), choice );
    }
}

void client_sync_rest_activity( ccb::sim::WorldRuntime &rt, const JsonObject &state )
{
    world_session &session = *rt.multiplayer_session();
    inventory_activity_client_state &view = session.client_inventory_activity;
    avatar &who = rt.u();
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

// STEP3-LEGACY-WRAPPER
void client_sync_rest_activity( const JsonObject &state )
{
    if( g != nullptr ) {
        client_sync_rest_activity( g->runtime(), state );
    }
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
        avatar &who = rt.u();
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

// STEP3-LEGACY-WRAPPER
bool client_walk( const tripoint_rel_ms &direction, const walk_move_choices &choices )
{
    return g != nullptr && client_walk( g->runtime(), direction, choices );
}

bool client_query_vertical_move( ccb::sim::WorldRuntime &rt, int direction,
                                 const std::optional<tripoint_abs_ms> &ledge )
{
    return query_vertical_choices( rt, direction, ledge, false );
}

// STEP3-LEGACY-WRAPPER
bool client_query_vertical_move( int direction, const std::optional<tripoint_abs_ms> &ledge )
{
    return g != nullptr && client_query_vertical_move( g->runtime(), direction, ledge );
}

bool client_query_peek( ccb::sim::WorldRuntime &rt, int direction )
{
    return query_vertical_choices( rt, direction, std::nullopt, false, true );
}

// STEP3-LEGACY-WRAPPER
bool client_query_peek( int direction )
{
    return g != nullptr && client_query_peek( g->runtime(), direction );
}

bool client_query_ledge_move( ccb::sim::WorldRuntime &rt, const tripoint_abs_ms &ledge )
{
    return query_vertical_choices( rt, -1, ledge, true );
}

// WAVE2-CROSS-SHARD
bool client_query_ledge_move( const tripoint_abs_ms &ledge )
{
    return g != nullptr && client_query_ledge_move( g->runtime(), ledge );
}

std::optional<peek_authorization> client_peek_authorization( const ccb::sim::WorldRuntime &rt )
{
    const world_session &session = *rt.multiplayer_session();
    return is_client_mode( session ) ? session.client_inventory_activity.peek : std::nullopt;
}

// WAVE2-CROSS-SHARD
std::optional<peek_authorization> client_peek_authorization()
{
    return g != nullptr ? client_peek_authorization( g->runtime() ) : std::nullopt;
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

// STEP3-LEGACY-WRAPPER
bool client_peek_over_ledge( const tripoint_abs_ms &origin, const tripoint_abs_ms &ledge )
{
    return g != nullptr && client_peek_over_ledge( g->runtime(), origin, ledge );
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

// STEP3-LEGACY-WRAPPER
bool client_peek( const tripoint_abs_ms &origin, const tripoint_abs_ms &target, int direction )
{
    return g != nullptr && client_peek( g->runtime(), origin, target, direction );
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
        avatar &who = rt.u();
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

// STEP3-LEGACY-WRAPPER
bool client_vertical_move( const vertical_move_selection &choice )
{
    return g != nullptr && client_vertical_move( g->runtime(), choice );
}

bool client_take_down_furniture( ccb::sim::WorldRuntime &rt,
                                 const deployed_furniture_selection &choice )
{
    return start_world_command( rt, "take_down_furniture", "furniture", choice );
}

// WAVE2-CROSS-SHARD
bool client_take_down_furniture( const deployed_furniture_selection &choice )
{
    return g != nullptr && client_take_down_furniture( g->runtime(), choice );
}

bool client_terrain_examine( ccb::sim::WorldRuntime &rt, const terrain_examine_selection &choice )
{
    return start_world_command( rt, "terrain_examine", "examine", choice );
}

// WAVE2-CROSS-SHARD
bool client_terrain_examine( const terrain_examine_selection &choice )
{
    return g != nullptr && client_terrain_examine( g->runtime(), choice );
}

bool client_safe_interaction( ccb::sim::WorldRuntime &rt, const safe_interaction &choice )
{
    return start_world_command( rt, "safe_interaction", "safe", choice );
}

// WAVE2-CROSS-SHARD
bool client_safe_interaction( const safe_interaction &choice )
{
    return g != nullptr && client_safe_interaction( g->runtime(), choice );
}

bool client_fireplace_selection( ccb::sim::WorldRuntime &rt, const fireplace_selection &choice )
{
    return start_world_command( rt, "fireplace", "fireplace", choice );
}

// WAVE2-CROSS-SHARD
bool client_fireplace_selection( const fireplace_selection &choice )
{
    return g != nullptr && client_fireplace_selection( g->runtime(), choice );
}

bool client_appliance_conversion( ccb::sim::WorldRuntime &rt,
                                  const appliance_conversion_selection &choice )
{
    return start_world_command( rt, "appliance_conversion", "conversion", choice );
}

// WAVE2-CROSS-SHARD
bool client_appliance_conversion( const appliance_conversion_selection &choice )
{
    return g != nullptr && client_appliance_conversion( g->runtime(), choice );
}

bool client_finish_arc_furnace( ccb::sim::WorldRuntime &rt, const arc_furnace::completion &choice )
{
    return start_world_command( rt, "finish_arc_furnace", "furnace", choice );
}

// WAVE2-CROSS-SHARD
bool client_finish_arc_furnace( const arc_furnace::completion &choice )
{
    return g != nullptr && client_finish_arc_furnace( g->runtime(), choice );
}

bool client_stook_command( ccb::sim::WorldRuntime &rt, const stook::command &choice )
{
    return start_world_command( rt, "stook", "stook", choice );
}

// WAVE2-CROSS-SHARD
bool client_stook_command( const stook::command &choice )
{
    return g != nullptr && client_stook_command( g->runtime(), choice );
}

bool client_autoclave_command( ccb::sim::WorldRuntime &rt, const autoclave::command &choice )
{
    return start_world_command( rt, "autoclave", "autoclave", choice );
}

// WAVE2-CROSS-SHARD
bool client_autoclave_command( const autoclave::command &choice )
{
    return g != nullptr && client_autoclave_command( g->runtime(), choice );
}

bool client_mill_command( ccb::sim::WorldRuntime &rt, const mill::command &choice )
{
    return start_world_command( rt, "mill", "mill", choice );
}

// WAVE2-CROSS-SHARD
bool client_mill_command( const mill::command &choice )
{
    return g != nullptr && client_mill_command( g->runtime(), choice );
}

bool client_grab( ccb::sim::WorldRuntime &rt, const grab_selection &choice )
{
    return start_world_command( rt, "grab", "grab", choice );
}

// WAVE2-CROSS-SHARD
bool client_grab( const grab_selection &choice )
{
    return g != nullptr && client_grab( g->runtime(), choice );
}

bool client_hauling( ccb::sim::WorldRuntime &rt, const hauling_selection &choice )
{
    return start_world_command( rt, "haul", "haul", choice );
}

// WAVE2-CROSS-SHARD
bool client_hauling( const hauling_selection &choice )
{
    return g != nullptr && client_hauling( g->runtime(), choice );
}

bool client_query_zones( ccb::sim::WorldRuntime &rt, bool actions )
{
    return start_world_command( rt, "zone_query", "zone_actions", actions );
}

// STEP3-LEGACY-WRAPPER
bool client_query_zones( bool actions )
{
    return g != nullptr && client_query_zones( g->runtime(), actions );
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

// STEP3-LEGACY-WRAPPER
bool client_submit_zone_edits( const zone_edit_batch &batch )
{
    return g != nullptr && client_submit_zone_edits( g->runtime(), batch );
}

bool client_start_butchery( ccb::sim::WorldRuntime &rt,
                            const std::vector<butchery_selection> &selected )
{
    if( selected.empty() ) {
        return is_client_mode( *rt.multiplayer_session() );
    }
    return start_world_command( rt, "butcher", "corpses", selected );
}

// STEP3-LEGACY-WRAPPER
bool client_start_butchery( const std::vector<butchery_selection> &selected )
{
    return g != nullptr && client_start_butchery( g->runtime(), selected );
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

// WAVE2-CROSS-SHARD
bool client_start_disassembly( const std::vector<disassembly_selection> &selected, bool recursive )
{
    return g != nullptr && client_start_disassembly( g->runtime(), selected, recursive );
}

bool client_farming_command( ccb::sim::WorldRuntime &rt, const farming_command &command )
{
    return start_world_command( rt, "farming", "farm", command );
}

// WAVE2-CROSS-SHARD
bool client_farming_command( const farming_command &command )
{
    return g != nullptr && client_farming_command( g->runtime(), command );
}

bool client_kiln_command( ccb::sim::WorldRuntime &rt, const charcoal_kiln::command &command )
{
    return start_world_command( rt, "kiln", "kiln", command );
}

// WAVE2-CROSS-SHARD
bool client_kiln_command( const charcoal_kiln::command &command )
{
    return g != nullptr && client_kiln_command( g->runtime(), command );
}

bool client_smoking_rack_command( ccb::sim::WorldRuntime &rt, const smoking_rack::command &command )
{
    return start_world_command( rt, "smoking_rack", "rack", command );
}

// WAVE2-CROSS-SHARD
bool client_smoking_rack_command( const smoking_rack::command &command )
{
    return g != nullptr && client_smoking_rack_command( g->runtime(), command );
}

bool client_fermentation_command( ccb::sim::WorldRuntime &rt,
                                  const fermentation_vessel::command &command )
{
    return start_world_command( rt, "fermentation", "vessel", command );
}

// WAVE2-CROSS-SHARD
bool client_fermentation_command( const fermentation_vessel::command &command )
{
    return g != nullptr && client_fermentation_command( g->runtime(), command );
}

bool client_keg_command( ccb::sim::WorldRuntime &rt, const keg::command &command )
{
    return start_world_command( rt, "keg", "keg", command );
}

// WAVE2-CROSS-SHARD
bool client_keg_command( const keg::command &command )
{
    return g != nullptr && client_keg_command( g->runtime(), command );
}

bool client_furniture_reload( ccb::sim::WorldRuntime &rt, const furniture_reload::command &command )
{
    return start_world_command( rt, "furniture_reload", "reload", command );
}

// WAVE2-CROSS-SHARD
bool client_furniture_reload( const furniture_reload::command &command )
{
    return g != nullptr && client_furniture_reload( g->runtime(), command );
}

bool client_start_zone_work( ccb::sim::WorldRuntime &rt, const std::string &action )
{
    return start_world_command( rt, "zone_work", "zone_action", action );
}

// STEP3-LEGACY-WRAPPER
bool client_start_zone_work( const std::string &action )
{
    return g != nullptr && client_start_zone_work( g->runtime(), action );
}

bool client_zone_sort( ccb::sim::WorldRuntime &rt, zone_scope scope )
{
    return start_world_activity( rt, player_activity{ zone_sort_activity_actor( scope ) },
    [&]( JsonOut & out ) {
        out.member( "kind", "zone_sort" );
        out.member( "scope", static_cast<int>( scope ) );
    } );
}

// WAVE2-CROSS-SHARD
bool client_zone_sort( zone_scope scope )
{
    return g != nullptr && client_zone_sort( g->runtime(), scope );
}
} // namespace cata_mp

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
