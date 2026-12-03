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

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

namespace
{
using namespace cata_mp;
using namespace ccb::internal::mp_split;
static bool query_vertical_choices( int direction, const std::optional<tripoint_abs_ms> &ledge,
                                    bool ledge_menu, bool peeking = false )
{
    if( !is_client_mode() ) {
        return false;
    }
    if( !peeking && !g->check_safe_mode_allowed() ) {
        return true;
    }
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( view ) ) {
        send_inventory_activity( "start", [&]( JsonOut & out ) {
            out.member( "kind", "vertical_query" );
            out.member( "origin", g->runtime().u().pos_abs() );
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

void client_start_sleep( const sleep_selection &choice )
{
    player_activity view{ try_sleep_activity_actor( 0_turns ) };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( view ) ) {
        send_inventory_activity( "start", [&]( JsonOut & out ) {
            out.member( "kind", "sleep" );
            out.member( "sleep", choice );
        } );
    }
}

void client_start_wait( const wait_selection &choice )
{
    player_activity view{ wait_activity_actor( 0_turns ) };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( view ) ) {
        send_inventory_activity( "start", [&]( JsonOut & out ) {
            out.member( "kind", "wait" );
            out.member( "wait", choice );
        } );
    }
}

void client_sync_rest_activity( const JsonObject &state )
{
    inventory_activity_client_state &view = g->multiplayer_session().client_inventory_activity;
    avatar &who = g->runtime().u();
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
        set_client_turn_activity( kind );
    }
    who.mind().activity.moves_total = total;
    who.mind().activity.moves_left = left;
    view.item_use_progress = who.mind().activity.get_verb().translated();
}

bool client_walk( const tripoint_rel_ms &direction, const walk_move_choices &choices )
{
    if( !is_client_mode() ) {
        return false;
    }
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( view ) ) {
        avatar &who = g->runtime().u();
        map &here = ( who.world() != nullptr &&
                      who.world()->active_map_context() != nullptr ) ? who.world()->current_map() :
                    g->runtime().current_map();
        g->multiplayer_session().client_inventory_activity.pending_automove =
            capture_automove_step( who, here, who.pos_abs() + direction );
        send_inventory_activity( "start", [&]( JsonOut & out ) {
            out.member( "kind", "walk" );
            out.member( "origin", who.pos_abs() );
            out.member( "direction", direction );
            out.member( "mode", who.get_desired_move_mode().str() );
            out.member( "choices", choices );
        } );
    }
    return true;
}

bool client_query_vertical_move( int direction, const std::optional<tripoint_abs_ms> &ledge )
{
    return query_vertical_choices( direction, ledge, false );
}

bool client_query_peek( int direction )
{
    return query_vertical_choices( direction, std::nullopt, false, true );
}

bool client_query_ledge_move( const tripoint_abs_ms &ledge )
{
    return query_vertical_choices( -1, ledge, true );
}

std::optional<peek_authorization> client_peek_authorization()
{
    return is_client_mode() ? g->multiplayer_session().client_inventory_activity.peek : std::nullopt;
}

bool client_peek_over_ledge( const tripoint_abs_ms &origin, const tripoint_abs_ms &ledge )
{
    if( !is_client_mode() ) {
        return false;
    }
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( view ) ) {
        send_inventory_activity( "start", [&]( JsonOut & out ) {
            out.member( "kind", "ledge_peek" );
            out.member( "origin", origin );
            out.member( "ledge", ledge );
        } );
    }
    return true;
}

bool client_peek( const tripoint_abs_ms &origin, const tripoint_abs_ms &target, int direction )
{
    if( !is_client_mode() ) {
        return false;
    }
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( view ) ) {
        send_inventory_activity( "start", [&]( JsonOut & out ) {
            out.member( "kind", "peek" );
            out.member( "origin", origin );
            out.member( "target", target );
            out.member( "direction", direction );
        } );
    }
    return true;
}

bool client_vertical_move( const vertical_move_selection &choice )
{
    if( !is_client_mode() ) {
        return false;
    }
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( view ) ) {
        avatar &who = g->runtime().u();
        map &here = ( who.world() != nullptr &&
                      who.world()->active_map_context() != nullptr ) ? who.world()->current_map() :
                    g->runtime().current_map();
        g->multiplayer_session().client_inventory_activity.pending_automove =
            capture_automove_step( who, here, choice.choices.landing.value_or(
                                       choice.origin + tripoint_rel_ms( 0, 0, choice.direction ) ) );
        send_inventory_activity( "start", [&]( JsonOut & out ) {
            out.member( "kind", "vertical_move" );
            out.member( "vertical", choice );
            out.member( "mode", who.get_desired_move_mode().str() );
        } );
    }
    return true;
}

bool client_take_down_furniture( const deployed_furniture_selection &choice )
{
    if( !is_client_mode() ) {
        return false;
    }
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( view ) ) {
        send_inventory_activity( "start", [&]( JsonOut & out ) {
            out.member( "kind", "take_down_furniture" );
            out.member( "furniture", choice );
        } );
    }
    return true;
}

bool client_terrain_examine( const terrain_examine_selection &choice )
{
    if( !is_client_mode() ) {
        return false;
    }
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( view ) ) {
        send_inventory_activity( "start", [&]( JsonOut & out ) {
            out.member( "kind", "terrain_examine" );
            out.member( "examine", choice );
        } );
    }
    return true;
}

bool client_safe_interaction( const safe_interaction &choice )
{
    if( !is_client_mode() ) {
        return false;
    }
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( view ) ) {
        send_inventory_activity( "start", [&]( JsonOut & out ) {
            out.member( "kind", "safe_interaction" );
            out.member( "safe", choice );
        } );
    }
    return true;
}

bool client_fireplace_selection( const fireplace_selection &choice )
{
    if( !is_client_mode() ) {
        return false;
    }
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( view ) ) {
        send_inventory_activity( "start", [&]( JsonOut & out ) {
            out.member( "kind", "fireplace" );
            out.member( "fireplace", choice );
        } );
    }
    return true;
}

bool client_appliance_conversion( const appliance_conversion_selection &choice )
{
    if( !is_client_mode() ) {
        return false;
    }
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( view ) ) {
        send_inventory_activity( "start", [&]( JsonOut & out ) {
            out.member( "kind", "appliance_conversion" );
            out.member( "conversion", choice );
        } );
    }
    return true;
}

bool client_finish_arc_furnace( const arc_furnace::completion &choice )
{
    if( !is_client_mode() ) {
        return false;
    }
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( view ) ) {
        send_inventory_activity( "start", [&]( JsonOut & out ) {
            out.member( "kind", "finish_arc_furnace" );
            out.member( "furnace", choice );
        } );
    }
    return true;
}

bool client_stook_command( const stook::command &choice )
{
    if( !is_client_mode() ) {
        return false;
    }
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( view ) ) {
        send_inventory_activity( "start", [&]( JsonOut & out ) {
            out.member( "kind", "stook" );
            out.member( "stook", choice );
        } );
    }
    return true;
}

bool client_autoclave_command( const autoclave::command &choice )
{
    if( !is_client_mode() ) {
        return false;
    }
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( view ) ) {
        send_inventory_activity( "start", [&]( JsonOut & out ) {
            out.member( "kind", "autoclave" );
            out.member( "autoclave", choice );
        } );
    }
    return true;
}

bool client_mill_command( const mill::command &choice )
{
    if( !is_client_mode() ) {
        return false;
    }
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( view ) ) {
        send_inventory_activity( "start", [&]( JsonOut & out ) {
            out.member( "kind", "mill" );
            out.member( "mill", choice );
        } );
    }
    return true;
}

bool client_grab( const grab_selection &choice )
{
    if( !is_client_mode() ) {
        return false;
    }
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( view ) ) {
        send_inventory_activity( "start", [&]( JsonOut & out ) {
            out.member( "kind", "grab" );
            out.member( "grab", choice );
        } );
    }
    return true;
}

bool client_hauling( const hauling_selection &choice )
{
    if( !is_client_mode() ) {
        return false;
    }
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( view ) ) {
        send_inventory_activity( "start", [&]( JsonOut & out ) {
            out.member( "kind", "haul" );
            out.member( "haul", choice );
        } );
    }
    return true;
}

bool client_query_zones( bool actions )
{
    if( !is_client_mode() ) {
        return false;
    }
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( view ) ) {
        send_inventory_activity( "start", [&]( JsonOut & out ) {
            out.member( "kind", "zone_query" );
            out.member( "zone_actions", actions );
        } );
    }
    return true;
}

bool client_submit_zone_edits( const zone_edit_batch &batch )
{
    if( !is_client_mode() ) {
        return false;
    }
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( !begin_client_inventory_activity( view ) ) {
        return false;
    }
    send_inventory_activity( "start", [&]( JsonOut & out ) {
        out.member( "kind", "zone_edit" );
        out.member( "zones", batch );
    } );
    return true;
}

bool client_start_butchery( const std::vector<butchery_selection> &selected )
{
    if( !is_client_mode() ) {
        return false;
    }
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( !selected.empty() && begin_client_inventory_activity( view ) ) {
        send_inventory_activity( "start", [&]( JsonOut & out ) {
            out.member( "kind", "butcher" );
            out.member( "corpses", selected );
        } );
    }
    return true;
}

bool client_start_disassembly( const std::vector<disassembly_selection> &selected, bool recursive )
{
    if( !is_client_mode() ) {
        return false;
    }
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( !selected.empty() && begin_client_inventory_activity( view ) ) {
        send_inventory_activity( "start", [&]( JsonOut & out ) {
            out.member( "kind", "disassemble" );
            out.member( "disassembly", selected );
            out.member( "recursive", recursive );
        } );
    }
    return true;
}

bool client_farming_command( const farming_command &command )
{
    if( !is_client_mode() ) {
        return false;
    }
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( view ) ) {
        send_inventory_activity( "start", [&]( JsonOut & out ) {
            out.member( "kind", "farming" );
            out.member( "farm", command );
        } );
    }
    return true;
}

bool client_kiln_command( const charcoal_kiln::command &command )
{
    if( !is_client_mode() ) {
        return false;
    }
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( view ) ) {
        send_inventory_activity( "start", [&]( JsonOut & out ) {
            out.member( "kind", "kiln" );
            out.member( "kiln", command );
        } );
    }
    return true;
}

bool client_smoking_rack_command( const smoking_rack::command &command )
{
    if( !is_client_mode() ) {
        return false;
    }
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( view ) ) {
        send_inventory_activity( "start", [&]( JsonOut & out ) {
            out.member( "kind", "smoking_rack" );
            out.member( "rack", command );
        } );
    }
    return true;
}

bool client_fermentation_command( const fermentation_vessel::command &command )
{
    if( !is_client_mode() ) {
        return false;
    }
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( view ) ) {
        send_inventory_activity( "start", [&]( JsonOut & out ) {
            out.member( "kind", "fermentation" );
            out.member( "vessel", command );
        } );
    }
    return true;
}

bool client_keg_command( const keg::command &command )
{
    if( !is_client_mode() ) {
        return false;
    }
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( view ) ) {
        send_inventory_activity( "start", [&]( JsonOut & out ) {
            out.member( "kind", "keg" );
            out.member( "keg", command );
        } );
    }
    return true;
}

bool client_furniture_reload( const furniture_reload::command &command )
{
    if( !is_client_mode() ) {
        return false;
    }
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( view ) ) {
        send_inventory_activity( "start", [&]( JsonOut & out ) {
            out.member( "kind", "furniture_reload" );
            out.member( "reload", command );
        } );
    }
    return true;
}

bool client_start_zone_work( const std::string &action )
{
    if( !is_client_mode() ) {
        return false;
    }
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( view ) ) {
        send_inventory_activity( "start", [&]( JsonOut & out ) {
            out.member( "kind", "zone_work" );
            out.member( "zone_action", action );
        } );
    }
    return true;
}

bool client_zone_sort( zone_scope scope )
{
    if( !is_client_mode() ) {
        return false;
    }
    player_activity view{ zone_sort_activity_actor( scope ) };
    view.set_execution( activity_execution::presentation );
    if( begin_client_inventory_activity( view ) ) {
        send_inventory_activity( "start", [&]( JsonOut & out ) {
            out.member( "kind", "zone_sort" );
            out.member( "scope", static_cast<int>( scope ) );
        } );
    }
    return true;
}
} // namespace cata_mp

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
