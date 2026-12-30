#include <cstddef>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "session/multiplayer/mp_internal.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "legacy_frontends/uistate.h"
#include "domains/items/item_location.h"
#include "domains/systems/json.h"
#include "scripting/lua_platform/lua_platform_loader.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    #include "scripting/lua_platform/lua_platform_handle.h"
    #include "scripting/lua_platform/lua_platform_runtime.h"
    #include "scripting/lua_platform/lua_platform_weather.h"
#endif
#include "session/multiplayer/mp_equipment.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_inventory_activity.h"
#include "session/multiplayer/mp_melee.h"
#include "session/multiplayer/mp_player_feedback.h"
#include "session/multiplayer/mp_player_view.h"
#include "session/multiplayer/mp_throw.h"
#include "session/multiplayer/mp_world_session.h"
#include "domains/items/pickup.h"
#include "sim/world/world_runtime.h"

// Legacy global `g` forwarding wrappers for Lua platform & client MP APIs.
// Host, session, turn, and partner wrappers live in legacy_world_globals_mp_host.cpp.

namespace cata::lua_platform
{
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
void install_weather_api(
    sol::table &services,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    install_weather_api(
        services, require_read, require_write,
    []() -> ccb::sim::WorldRuntime * {
        return g != nullptr ? &g->runtime() : nullptr;
    } );
}
std::shared_ptr<runtime> make_runtime( const std::string &mod_id,
                                       std::size_t generation,
                                       sol::state &lua,
                                       const std::filesystem::path &mod_root )
{
    return make_runtime( mod_id, generation, lua, mod_root,
                         g != nullptr ? &g->runtime() : nullptr );
}
void set_active_runtimes( const std::vector<std::shared_ptr<runtime>> &values )
{
    set_active_runtimes( values, g != nullptr ? &g->runtime() : nullptr );
}
void hot_swap_active_runtimes( const std::vector<std::shared_ptr<runtime>> &values )
{
    hot_swap_active_runtimes( values, g != nullptr ? &g->runtime() : nullptr );
}
void runtime_world_ready( bool new_game, const std::function<void()> &finish_native_load )
{
    runtime_world_ready( new_game, g != nullptr ? &g->runtime() : nullptr, finish_native_load );
}
bool runtime_save( std::string &error )
{
    return runtime_save( g != nullptr ? &g->runtime() : nullptr, error );
}
game_handle_runtime_owner_ptr make_game_handle_runtime_owner()
{
    return make_game_handle_runtime_owner( g != nullptr ? &g->runtime() : nullptr );
}
#endif // CATA_ENABLE_LUA_PLATFORM

bool apply_prepared_content( std::string &error )
{
    return apply_prepared_content( error, g != nullptr ? &g->runtime() : nullptr );
}
void commit_prepared_mods()
{
    commit_prepared_mods( g != nullptr ? &g->runtime() : nullptr );
}
void protect_baseline_session_for_tests()
{
    protect_baseline_session_for_tests( g != nullptr ? &g->runtime() : nullptr );
}
void on_world_ready( bool new_game, const std::function<void()> &finish_native_load )
{
    on_world_ready( new_game, g != nullptr ? &g->runtime() : nullptr, finish_native_load );
}
} // namespace cata::lua_platform

namespace cata_mp
{
// mp_gamestate_client_actions wrappers
character_id get_host_npc_character_id()
{
    return g != nullptr ? get_host_npc_character_id( g->multiplayer_session() ) : character_id();
}
bool client_uses_firearm_intents( const item &weapon )
{
    return g != nullptr && client_uses_firearm_intents( g->runtime(), weapon );
}
firearm_view_phase client_firearm_phase()
{
    return g != nullptr ? client_firearm_phase( g->multiplayer_session() ) :
           firearm_view_phase::inactive;
}
void client_request_firearm( const tripoint_bub_ms &target, const std::string &action,
                             const item_location &ammo, int burst_rounds )
{
    if( g != nullptr ) {
        client_request_firearm( g->runtime(), target, action, ammo, burst_rounds );
    }
}
void client_request_throw( const throw_intent &intent )
{
    if( g != nullptr ) {
        client_request_throw( g->runtime(), intent );
    }
}
void client_request_melee( const tripoint_bub_ms &target, melee_action action,
                           const matec_id &technique )
{
    if( g != nullptr ) {
        ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
            client_request_melee( g->runtime(), target, action, technique );
        } );
    }
}
void client_request_pickup( const Pickup::selection &selection )
{
    if( g != nullptr ) {
        ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
            client_request_pickup( g->runtime(), selection );
        } );
    }
}
void client_mark_action_sent()
{
    if( g != nullptr ) {
        client_mark_action_sent( g->multiplayer_session() );
    }
}
bool is_client_waiting_for_ack()
{
    return g != nullptr && is_client_waiting_for_ack( g->multiplayer_session() );
}
void mp_client_post_action( int pre_moves )
{
    if( g != nullptr ) {
        mp_client_post_action( g->runtime(), pre_moves );
    }
}
bool client_ctrl_veh()
{
    return g != nullptr && client_ctrl_veh( g->multiplayer_session() );
}
void client_dispatch_wait_for_activity( const activity_id &pre_id, bool force_idle )
{
    if( g != nullptr ) {
        client_dispatch_wait_for_activity( g->runtime(), pre_id, force_idle );
    }
}

// mp_gamestate_client_apply, client_state, host_msgs wrappers
bool client_apply_message( const std::string &msg )
{
    return g != nullptr && client_apply_message( g->runtime(), msg );
}
void client_process_incoming()
{
    if( g != nullptr ) {
        client_process_incoming( g->runtime() );
    }
}
std::string client_enrich_action( const std::string &json )
{
    return g != nullptr ? client_enrich_action( g->runtime(), json ) : json;
}
void process_mp_events()
{
    if( g != nullptr ) {
        process_mp_events( g->runtime() );
    }
}

// mp_inv_client_apply wrappers
bool client_start_radio_dialogue( character_id target )
{
    return g != nullptr && client_start_radio_dialogue( g->runtime(), target );
}
bool client_choose_dialogue_response( uint64_t session_id, uint64_t response_revision,
                                      std::size_t index )
{
    return g != nullptr && client_choose_dialogue_response(
               g->runtime(), session_id, response_revision, index );
}
bool client_dialogue_special_action( uint64_t session_id, uint64_t response_revision,
                                     const std::string &action )
{
    return g != nullptr && client_dialogue_special_action(
               g->runtime(), session_id, response_revision, action );
}

// mp_inv_client_craft_veh wrappers
bool client_start_blueprint_construction( const construction_str_id &id,
        const tripoint_abs_ms &position )
{
    return g != nullptr &&
    ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
        return client_start_blueprint_construction( g->runtime(), id, position );
    } );
}
void client_start_smash( const tripoint_bub_ms &position )
{
    if( g != nullptr ) {
        ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
            client_start_smash( g->runtime(), position );
        } );
    }
}
bool client_drive_radio_car( const point_rel_ms &direction )
{
    return g != nullptr && client_drive_radio_car( g->runtime(), direction );
}
void client_plug_appliance( const appliance_connection_selection &selection )
{
    if( g != nullptr ) {
        client_plug_appliance( g->runtime(), selection );
    }
}
bool client_vehicle_control( const vehicle_control_selection &choice )
{
    return g != nullptr && client_vehicle_control( g->runtime(), choice );
}
void client_query_vehicle_control()
{
    if( g != nullptr ) {
        ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
            client_query_vehicle_control( g->runtime() );
        } );
    }
}
bool client_select_martial_style( const martial_style_choice &choice )
{
    return g != nullptr &&
    ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
        return client_select_martial_style( g->runtime(), choice );
    } );
}

// mp_inv_client_items wrappers
bool client_query_spellbook( bool recast )
{
    return g != nullptr &&
    ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
        return client_query_spellbook( g->runtime(), recast );
    } );
}
bool client_activate_item( const item_location &source, std::string &method,
                           std::optional<tripoint_abs_ms> target,
                           const item_activation_choices *choices )
{
    return g != nullptr &&
    ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
        return client_activate_item( g->runtime(), source, method, target, choices );
    } );
}
bool client_auto_mine( const tripoint_abs_ms &target )
{
    return g != nullptr && client_auto_mine( g->runtime(), target );
}

// mp_inv_client_world wrappers
void client_start_sleep( const sleep_selection &choice )
{
    if( g != nullptr ) {
        client_start_sleep( g->runtime(), choice );
    }
}
void client_start_wait( const wait_selection &choice )
{
    if( g != nullptr ) {
        client_start_wait( g->runtime(), choice );
    }
}
void client_sync_rest_activity( const JsonObject &state )
{
    if( g != nullptr ) {
        client_sync_rest_activity( g->runtime(), state );
    }
}
bool client_walk( const tripoint_rel_ms &direction, const walk_move_choices &choices )
{
    return g != nullptr && client_walk( g->runtime(), direction, choices );
}
bool client_query_vertical_move( int direction, const std::optional<tripoint_abs_ms> &ledge )
{
    return g != nullptr &&
    ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
        return client_query_vertical_move( g->runtime(), direction, ledge );
    } );
}
bool client_query_ledge_move( const tripoint_abs_ms &ledge )
{
    return g != nullptr &&
    ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
        return client_query_ledge_move( g->runtime(), ledge );
    } );
}
bool client_peek_over_ledge( const tripoint_abs_ms &origin, const tripoint_abs_ms &ledge )
{
    return g != nullptr && client_peek_over_ledge( g->runtime(), origin, ledge );
}
bool client_vertical_move( const vertical_move_selection &choice )
{
    return g != nullptr && client_vertical_move( g->runtime(), choice );
}
bool client_take_down_furniture( const deployed_furniture_selection &choice )
{
    return g != nullptr && client_take_down_furniture( g->runtime(), choice );
}
bool client_grab( const grab_selection &choice )
{
    return g != nullptr && client_grab( g->runtime(), choice );
}
bool client_hauling( const hauling_selection &choice )
{
    return g != nullptr && client_hauling( g->runtime(), choice );
}
bool client_query_zones( bool actions )
{
    return g != nullptr && client_query_zones( g->runtime(), actions );
}
bool client_submit_zone_edits( const zone_edit_batch &batch )
{
    return g != nullptr && client_submit_zone_edits( g->runtime(), batch );
}
bool client_start_butchery( const std::vector<butchery_selection> &selected )
{
    return g != nullptr && client_start_butchery( g->runtime(), selected );
}
bool client_kiln_command( const charcoal_kiln::command &command )
{
    return g != nullptr && client_kiln_command( g->runtime(), command );
}
bool client_start_zone_work( const std::string &action )
{
    return g != nullptr && client_start_zone_work( g->runtime(), action );
}

// mp_inv_host_starters, mp_equipment, mp_inventory_activity, feedback & view wrappers
static ccb::sim::WorldRuntime *resolve_world_from_state( const JsonObject &state )
{
    return state.world() != nullptr ? state.world() : ( g != nullptr ? &g->runtime() : nullptr );
}
void notify_craft_owner( character_id owner, const std::string &message, bool alarm )
{
    if( g != nullptr ) {
        notify_craft_owner( g->multiplayer_session(), owner, message, alarm );
    }
}
void apply_craft_notifications( const JsonObject &state )
{
    if( ccb::sim::WorldRuntime *const world = resolve_world_from_state( state ) ) {
        apply_craft_notifications( *world, state );
    }
}
void client_request_equipment( const equipment_intent &intent )
{
    if( g != nullptr ) {
        client_request_equipment( g->runtime(), intent );
    }
}
void client_update_inventory_activity_view()
{
    if( g != nullptr ) {
        ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
            client_update_inventory_activity_view( g->runtime() );
        } );
        flush_pending_world_ui_requests_to_uistate( g->runtime() );
    }
}
void apply_player_feedback( const JsonObject &state )
{
    if( ccb::sim::WorldRuntime *const world = resolve_world_from_state( state ) ) {
        apply_player_feedback( *world, state );
    }
}
void apply_observer_messages( const JsonObject &state )
{
    if( ccb::sim::WorldRuntime *const world = resolve_world_from_state( state ) ) {
        apply_observer_messages( *world, state );
    }
}
void remove_player_view( player_view &view )
{
    if( g != nullptr ) {
        remove_player_view( g->runtime(), view );
    }
}
void remove_npc_view( npc_view &view )
{
    if( g != nullptr ) {
        remove_npc_view( g->runtime(), view );
    }
}
void apply_npc_view( const JsonObject &message, npc_view &view )
{
    if( ccb::sim::WorldRuntime *const world = resolve_world_from_state( message ) ) {
        apply_npc_view( *world, message, view );
    }
}
} // namespace cata_mp
