#include "legacy_frontends/game.h"

#include <chrono>
#include <ctime>
#include <iomanip>
#include <memory>
#include <sstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "core/android_ui_mode.h"
#if defined(__ANDROID__)
    #include "legacy_frontends/imgui/android_hud.h"
#endif
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug_capture.h"
#include "domains/game/sim_world.h"
#include "domains/game/sim_world_bootstrap.h"
#include "domains/game/world_ops.h"
#include "domains/map/mapbuffer.h"
#include "domains/savegame/async_save_writer.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/event_bus.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/legacy_prompt_ports.h"
#include "legacy_frontends/uistate.h"
#include "scripting/lua_platform/lua_platform_loader.h"
#include "scripting/lua_platform/lua_script_hook_adapter.h"
#include "session/multiplayer/mp_world_session.h"
#include "domains/npc/npc_lifetime.h"
#include "domains/character/player_control.h"
#include "legacy_frontends/sdl/render_backend.h"
#include "session/live_sim_session.h"
#include "session/multiplayer/mp_session_hooks_impl.h"
#include "sim/prompts/prompt_port_registry.h"
#include "sim/session/viewport_presentation_port.h"
#include "sim/world/world_runtime.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/map/map.h"

// The one and only legacy frontend game instance
std::unique_ptr<game> g;

game::game( mapbuffer *submaps, overmapbuffer *overmaps, worldfactory *worlds,
            zone_manager *zones, options_manager *opts ) :
    world_runtime_ptr( ccb::domains::game::bootstrap_world_runtime( {
    submaps, overmaps, worlds, zones, opts,
    ccb::session::mp::create_mp_session_hooks(),
    std::make_shared<cata_mp::world_session>(),
    true, 1,
    static_cast<std::uint64_t>( std::hash<std::thread::id> {}( std::this_thread::get_id() ) )
} ) ),
is_looking( world_runtime_ptr->sim_world()->is_looking ),
            async_anim_layer_curses( world_runtime_ptr->sim_world()->async_anim_layer_curses ),
            blink_layer_curses( world_runtime_ptr->sim_world()->blink_layer_curses ),
            blink_active_phase( world_runtime_ptr->sim_world()->blink_active_phase ),
            vehicle_guidance( world_runtime_ptr->sim_world()->vehicle_guidance ),
            displaying_overlays( world_runtime_ptr->sim_world()->displaying_overlays ),
            should_draw( world_runtime_ptr->sim_world()->should_draw ),
            ter_view_p( world_runtime_ptr->sim_world()->ter_view_p ),
            driving_view_offset( world_runtime_ptr->sim_world()->driving_view_offset ),
            debug_pathfinding( world_runtime_ptr->sim_world()->debug_pathfinding ),
            follower_path_to_show( world_runtime_ptr->sim_world()->follower_path_to_show ),
            displaying_visibility_creature( world_runtime_ptr->sim_world()->displaying_visibility_creature ),
            displaying_lighting_condition( world_runtime_ptr->sim_world()->displaying_lighting_condition ),
            show_panel_adm( world_runtime_ptr->sim_world()->show_panel_adm ),
            fullscreen( world_runtime_ptr->sim_world()->fullscreen ),
            was_fullscreen( world_runtime_ptr->sim_world()->was_fullscreen ),
            queue_screenshot( world_runtime_ptr->sim_world()->queue_screenshot ),
            debug_hour_timer( world_runtime_ptr->sim_world()->debug_hour_timer ),
            bVMonsterLookFire( world_runtime_ptr->sim_world()->bVMonsterLookFire ),
            first_redraw_since_waiting_started(
                world_runtime_ptr->sim_world()->first_redraw_since_waiting_started ),
            skip_mid_step_render( world_runtime_ptr->sim_world()->skip_mid_step_render ),
            zones_manager_open( world_runtime_ptr->sim_world()->zones_manager_open ),
            destination_preview( world_runtime_ptr->sim_world()->destination_preview ),
            last_mouse_edge_scroll( std::chrono::steady_clock::now() ),
            mid_step_render_state_( nullptr, &delete_game_mid_step_render_state ),
            frontend_windows_( nullptr, []( game_frontend_windows * ) {} )
{
    ccb::sim::WorldRuntime *const rt = world_runtime_ptr.get();
    if( rt->options() != nullptr ) {
        register_legacy_options_hooks( *rt->options() );
    }
    rt->services().load_session_ui_state = &legacy_load_session_ui_state;
    rt->services().save_session_ui_state = &legacy_save_session_ui_state;
    rt->services().apply_loaded_session_ui_zoom = &legacy_apply_loaded_session_ui_zoom;
    sync_uistate_to_world_runtime( *rt );
    cata::lua_platform::mount_lua_script_hook_registry( rt );
    ccb::session::shared_live_sim_session().bind_runtime( rt );
    debug_menu::debug_capture::instance().on_game_load( events() );
    if( ccb::sim::prompts::gameplay_bridge_port() == nullptr ) {
        ccb::legacy_frontends::menus::register_legacy_gameplay_bridge_port();
    }
    render_backend_ptr = create_render_backend();
}

game::~game()
{
    ccb::sim::session::release_game_windows( this );
    ccb::session::shared_live_sim_session().bind_runtime( nullptr );
#if defined(__ANDROID__)
    if( android_ui_mode::is_new_ui_build() ) {
        android_hud::clear_snapshot();
    }
#endif
    cata::lua_platform::shutdown();
    cata::lua_platform::unmount_lua_script_hook_registry( world_runtime_ptr.get() );
    if( debug_menu::debug_capture::is_initialized() ) {
        debug_menu::debug_capture::instance().on_game_shutdown();
    }
    // Flush pending async saves and tear down map and static buffer vehicles/submaps
    // before world_runtime_ptr is destroyed.
    if( world_runtime_ptr ) {
        ( void )ccb::domains::savegame::flush_async_saves( world_runtime_ptr.get() );
        if( world_runtime_ptr->sim_world() != nullptr ) {
            world_runtime_ptr->sim_world()->m = map();
        }
        if( world_runtime_ptr->submaps() != nullptr ) {
            world_runtime_ptr->submaps()->clear();
            world_runtime_ptr->submaps()->bind_world( nullptr );
        }
        if( world_runtime_ptr->overmaps() != nullptr ) {
            world_runtime_ptr->overmaps()->clear();
            world_runtime_ptr->overmaps()->bind_world( nullptr );
        }
    }
}

ccb::sim::WorldRuntime &game::runtime()
{
    return *world_runtime_ptr;
}

const ccb::sim::WorldRuntime &game::runtime() const
{
    return *world_runtime_ptr;
}

ccb::sim::SimWorld &game::sim_world()
{
    return *world_runtime_ptr->sim_world();
}

const ccb::sim::SimWorld &game::sim_world() const
{
    return *world_runtime_ptr->sim_world();
}

cata_mp::world_session &game::multiplayer_session()
{
    return *sim_world().multiplayer_session_ptr;
}

npc_lifetime_registry &game::npc_lifetimes()
{
    return *sim_world().npc_lifetimes_ptr;
}

player_control_registry &game::player_controls()
{
    return *sim_world().player_controls_ptr;
}

player_control &game::local_player_controller()
{
    return *sim_world().local_player_control_ptr;
}

dimension_id game::get_dimension_prefix()
{
    return sim_world().dimension_prefix;
}

void game::set_seed( unsigned int s )
{
    sim_world().seed = s;
}

unsigned int game::get_seed() const
{
    return sim_world().seed;
}

void game::set_npcs_dirty()
{
    sim_world().npcs_dirty = true;
}

void game::set_critter_died()
{
    sim_world().critter_died = true;
}

event_bus &game::events()
{
    return *sim_world().event_bus_ptr;
}

stats_tracker &game::stats()
{
    return *sim_world().stats_tracker_ptr;
}

achievements_tracker &game::achievements()
{
    return *sim_world().achievements_tracker_ptr;
}

memorial_logger &game::memorial()
{
    return *sim_world().memorial_logger_ptr;
}

spell_events &game::spell_events_subscriber()
{
    return *sim_world().spell_events_ptr;
}

power_network_manager &game::power_networks()
{
    return *sim_world().power_networks_ptr;
}

int game::get_moves_since_last_save() const
{
    return sim_world().moves_since_last_save;
}

int game::get_user_action_counter() const
{
    return runtime().user_action_counter();
}

std::string game::timestamp_now()
{
    std::time_t time = std::time( nullptr );
    std::stringstream date_buffer;
    date_buffer << std::put_time( std::localtime( &time ), "%Y-%m-%dT%H-%M-%S" );
    return date_buffer.str();
}

game::Creature_range game::all_creatures()
{
    return Creature_range( runtime() );
}

game::monster_range game::all_monsters()
{
    return monster_range( runtime() );
}

game::npc_range game::all_npcs()
{
    return npc_range( runtime() );
}

Creature *game::get_creature_if( const std::function<bool( const Creature & )> &pred )
{
    return ccb::domains::game::get_creature_if( runtime(), pred );
}

std::vector<Creature *> game::get_creatures_if( const std::function<bool( const Creature & )>
        &pred )
{
    return ccb::domains::game::get_creatures_if( runtime(), pred );
}

std::vector<Character *> game::get_characters_if( const std::function<bool( const Character & )>
        &pred )
{
    return ccb::domains::game::get_characters_if( runtime(), pred );
}

std::vector<npc *> game::get_npcs_if( const std::function<bool( const npc & )> &pred )
{
    return ccb::domains::game::get_npcs_if( runtime(), pred );
}

std::vector<vehicle *> game::get_vehicles_if( const std::function<bool( const vehicle & )> &pred )
{
    return ccb::domains::game::get_vehicles_if( runtime(), pred );
}

template<typename T>
T *game::critter_by_id( const character_id &id )
{
    return ccb::domains::game::critter_by_id<T>( runtime(), id );
}

template Creature *game::critter_by_id<Creature>( const character_id & );
template Character *game::critter_by_id<Character>( const character_id & );
template npc *game::critter_by_id<npc>( const character_id & );

template<typename T>
shared_ptr_fast<T> game::shared_from( const T &critter )
{
    return ccb::domains::game::shared_from<T>( runtime(), critter );
}

template shared_ptr_fast<Creature> game::shared_from<Creature>( const Creature & );
template shared_ptr_fast<Character> game::shared_from<Character>( const Character & );
template shared_ptr_fast<monster> game::shared_from<monster>( const monster & );
template shared_ptr_fast<npc> game::shared_from<npc>( const npc & );
