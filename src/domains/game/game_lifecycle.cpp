#define MP_ENABLED
#include "domains/game/game_internal.h"
#include "game.h"

#include <chrono>
#include <ctime>
#include <exception>
#include <functional>
#include <memory>
#include <sstream>
#include <string>
#include <thread>
#include <utility>

#include "achievement.h"
#include "action.h"
#include "activity_actor_definitions.h"
#include "activity_item_handling.h"
#include "android_ui_mode.h"
#include "avatar.h"
#include "avatar_action.h"
#include "basecamp.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_scope_helpers.h"
#include "cata_utility.h"
#include "character.h"
#include "character_attire.h"
#include "clzones.h"
#include "color.h"
#include "computer.h"
#include "coordinates.h"
#include "creature_tracker.h"
#include "current_map.h"
#include "debug.h"
#include "debug_capture.h"
#include "dialogue.h"
#include "diary.h"
#include "editmap.h"
#include "end_screen.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "faction.h"
#include "flexbuffer_json-inl.h"
#include "gamemode.h"
#include "gates.h"
#include "global_vars.h"
#include "iexamine.h"
#include "init.h"
#include "input.h"
#include "inventory.h"
#include "item.h"
#include "item_contents.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_stack.h"
#include "item_wakeup.h"
#include "itype.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "json.h"
#include "kill_tracker.h"
#include "line.h"
#include "legacy_frontends/menus/gameplay_prompts.h"
#include "live_view.h"
#include "loading_ui.h"
#include "lua_platform_hooks.h"
#include "lua_platform_loader.h"
#include "lua_platform_runtime.h"
#include "magic.h"
#include "map.h"
#include "map_selector.h"
#include "map_viewpoint.h"
#include "mapbuffer.h"
#include "memorial_logger.h"
#include "messages.h"
#include "mission.h"
#include "mod_manager.h"
#include "mongroup.h"
#include "monster.h"
#include "mp_client_conn.h"
#include "mp_inventory_activity.h"
#include "mp_world_session.h"
#include "north_america.h"
#include "npc.h"
#include "npc_lifetime.h"
#include "npctrade.h"
#include "omdata.h"
#include "options.h"
#include "output.h"
#include "overmap.h"
#include "overmapbuffer.h"
#include "panels.h"
#include "past_achievements_info.h"
#include "path_info.h"
#include "pathfinding.h"
#include "player_control.h"
#include "popup.h"
#include "power_network.h"
#include "render_backend.h"
#include "rng.h"
#include "scenario.h"
#include "scent_map.h"
#include "scores_ui.h"
#include "sim/world/content_database.h"
#include "sim/world/sim_config.h"
#include "sim/world/simulation_region.h"
#include "sim/world/world_runtime.h"
#include "sounds.h"
#include "stats_tracker.h"
#include "surroundings_menu.h"
#include "talker.h"
#include "temp_crafting_inventory.h"
#include "timed_event.h"
#include "tool_activity_target.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "ui_manager.h"
#include "veh_appliance.h"
#include "veh_interact.h"
#include "vehicle.h"
#include "vehicle_control.h"
#include "vertical_movement.h"
#include "viewer.h"
#include "vpart_position.h"
#include "walking.h"
#include "weather.h"
#include "weather_type.h"
#include "worldfactory.h"
#if defined(__ANDROID__)
    #include "android_hud.h"
#endif
#ifdef MP_ENABLED
    #include "mp_gamestate.h"
    #include "mp_melee.h"
    #include "mp_unload.h"
    #include "mp_equipment.h"
#endif
#define dbg(x) DebugLog((x),D_GAME) << __FILE__ << ":" << __LINE__ << ": "

static const dimension_id dimension_world_default( "default" );

static void achievement_attained( const achievement *a, bool achievements_enabled )
{
    if( achievements_enabled ) {
        add_msg( m_good, _( "You completed the achievement \"%s\"." ),
                 a->name() );
        std::string popup_option = get_option<std::string>( "ACHIEVEMENT_COMPLETED_POPUP" );
        bool show_popup;
        if( test_mode || popup_option == "never" ) {
            show_popup = false;
        } else if( popup_option == "always" ) {
            show_popup = true;
        } else if( popup_option == "first" ) {
            show_popup = !get_past_achievements().is_completed( a->id );
        } else {
            debugmsg( "Unexpected ACHIEVEMENT_COMPLETED_POPUP option value %s", popup_option );
            show_popup = false;
        }

        if( show_popup ) {
            std::string message = colorize( _( "Achievement completed!" ), c_light_green );
            message += "\n\n";
            message += get_achievements().ui_text_for( a );
            message += "\n";
            message += colorize( _( "Achievement completion popups can be\nconfigured via the "
                                    "Interface options" ), c_dark_gray );
            ( void )ccb::internal::game_split::notify_popup_or_headless( "game::achievement_attained",
                    message );
        }
    }
    get_event_bus().send<event_type::player_gets_achievement>( a->id, achievements_enabled );
}

static void achievement_failed( const achievement *a, bool achievements_enabled )
{
    if( !a->is_conduct() ) {
        return;
    }
    if( achievements_enabled ) {
        add_msg( m_bad, _( "You lost the conduct \"%s\"." ), a->name() );
    }
    get_event_bus().send<event_type::player_fails_conduct>( a->id, achievements_enabled );
}

// This is the main game set-up process.
game::game() :
    liveview( *liveview_ptr ),
    scent_ptr( *this ),
    achievements_tracker_ptr( *stats_tracker_ptr, achievement_attained, achievement_failed, true ),
    m( *map_ptr ),
    current_map( *current_map_ptr ),
    u( *u_ptr ),
    scent( *scent_ptr ),
    timed_events( *timed_event_manager_ptr ),
    uquit( QUIT_NO ),
    safe_mode( SAFE_MODE_ON ),
    u_shared_ptr( &u, null_deleter{} ),
    next_npc_id( 1 ),
    next_mission_id( 1 ),
    next_item_uid( 1 ),
    next_monster_uid( 1 ),
    next_vehicle_uid( 1 ),
    last_mouse_edge_scroll( std::chrono::steady_clock::now() ),
    dimension_prefix( dimension_world_default )
{
    current_map.set( &m );
    first_redraw_since_waiting_started = true;
    reset_light_level();
    events().subscribe( &*stats_tracker_ptr );
    events().subscribe( &*kill_tracker_ptr );
    events().subscribe( &*memorial_logger_ptr );
    events().subscribe( &*achievements_tracker_ptr );
    events().subscribe( &*spell_events_ptr );
    debug_menu::debug_capture::instance().on_game_load( events() );
    world_generator = std::make_unique<worldfactory>();
    // Create the render backend.  For HEADLESS builds this is a null no-op;
    // for TILES builds this returns nullptr because SDL is not yet
    // initialised at this point (the SDL backend will be created later,
    // after init_ui() sets up the SDL window and tilecontext).
    render_backend_ptr = create_render_backend();
    content_db_ptr = std::make_unique<ccb::sim::ContentDatabase>( ccb::sim::ContentDatabase::empty() );
    sim_config_ptr = std::make_unique<ccb::sim::SimConfig>( ccb::sim::SimConfig::defaults() );
    primary_region_ptr = std::make_unique<ccb::sim::SimulationRegion>(
                             ccb::sim::ObserverId::primary() );
    primary_region_ptr->bind( &m, &scent, ccb::protocol::world_coord{}, 11 );
    ccb::sim::WorldRuntimeServices services;
    services.content = content_db_ptr.get();
    services.config = sim_config_ptr.get();
    services.primary_map = &m;
    services.active_map = &current_map;
    services.primary_scent = &scent;
    services.creatures = &*critter_tracker;
    services.weather = &weather;
    services.events = &*event_bus_ptr;
    services.timed_events = &timed_events;
    services.stats = &*stats_tracker_ptr;
    services.achievements = &*achievements_tracker_ptr;
    services.memorial = &*memorial_logger_ptr;
    services.globals = &global_variables_instance;
    services.item_wakeups = &*item_wakeup_manager_ptr;
    services.controls = &*player_controls_ptr;
    services.npc_lifetimes = &*npc_lifetimes_ptr;
    services.primary_avatar = &u;
    services.player_view = &u;
    services.active_scenario = scen;
    world_runtime_ptr = std::make_unique<ccb::sim::WorldRuntime>( services, 1 );
    world_runtime_ptr->regions().register_primary( primary_region_ptr.get() );
    world_runtime_ptr->bind_owner_thread(
        static_cast<std::uint64_t>( std::hash<std::thread::id> {}( std::this_thread::get_id() ) ) );
    // do nothing, everything that was in here is moved to init_data() which is called immediately after g = new game; in main.cpp
    // The reason for this move is so that g is not uninitialized when it gets to installing the parts into vehicles.
}

void game::bind_local_player_control()
{
    if( u.is_dead_state() ) {
        local_player_control_ptr->reset();
        return;
    }
    if( local_player_control_ptr->get() == &u &&
        local_player_control_ptr->player() == u.get_player_id() ) {
        return;
    }
    *local_player_control_ptr = player_controls_ptr->claim( u.get_player_id(), u );
}

ccb::sim::WorldRuntime &game::runtime()
{
    return *world_runtime_ptr;
}

const ccb::sim::WorldRuntime &game::runtime() const
{
    return *world_runtime_ptr;
}

game::~game()
{
#if defined(__ANDROID__)
    // Invalidate gameplay state before the main menu can observe the previous
    // input context or scene controls.
    if( android_ui_mode::is_new_ui_build() ) {
        android_hud::clear_snapshot();
    }
#endif
    cata::lua_platform::shutdown();
    // event_bus_ptr about to die; let debug_capture drop its sticky
    // subscribe flag and release the JSONL file. Without this, a later
    // `game` instance would never resubscribe.
    // is_initialized guard: debug_capture's function-local static dies
    // before `g` at process exit, so unguarded access would segfault.
    if( debug_menu::debug_capture::is_initialized() ) {
        debug_menu::debug_capture::instance().on_game_shutdown();
    }
}
void game::toggle_language_to_en()
{
    // No-op if we aren't complied with localization
#if defined(LOCALIZE)
    const std::string english = "en" ;
    static std::string secondary_lang = english;
    std::string current_lang = TranslationManager::GetInstance().GetCurrentLanguage();
    secondary_lang = current_lang != english ? current_lang : secondary_lang;
    std::string new_lang = current_lang != english ? english : secondary_lang;
    set_language( new_lang );
#endif
}
/*
 * Initialize more stuff after mapbuffer is loaded.
 */
bool game::setup()
{
    // Establish durable world identity before replacing the current registries.
    // Menu/load callers already handle setup failures; activation itself stays
    // free of I/O and cannot publish an identity whose write failed.
    if( !world_generator || !world_generator->active_world ) {
        return false;
    }
    world_generator->active_world->identity();
    new_game = true;
    // A full world setup replaces every finalized registry.  Retire the
    // previous world's Platform states while their world and native content
    // are still valid, before load_core_data() unloads those registries.
    cata::lua_platform::shutdown();
    ccb::legacy_frontends::menus::with_gameplay_static_popup(
        _( "Please wait while the world data loads…\nLoading core data" ),
    [&]() {
        load_core_data();
    } );

    // invalidate calendar caches in case we were previously playing
    // a different world
    calendar::set_eternal_season( ::get_option<bool>( "ETERNAL_SEASON" ) );
    // must be called before load_world_modfiles() #81904
    calendar::set_season_length( ::get_option<int>( "SEASON_LENGTH" ) );

    if( !world_generator->get_mod_manager().check_mods_list( world_generator->active_world ) ) {
        return false;
    }
    load_world_modfiles();
    // Panel manager needs JSON data to be loaded before init
    panel_manager::get_manager().init();

    m = map();

    reset_game_state();
    // back to menu for save loading, new game etc
    return true;
}

// Reset all per-game runtime state to a clean slate, so a fresh load can
// populate it without stale leftovers from a previously played game.
// Shared by setup() (full reload via main menu) and the in-place reloads
// (quickload / snapshot restore) which deliberately skip JSON/mod reloading.
void game::reset_game_state()
{
    multiplayer_session_ptr->prepare_for_world_load();
    u.use_local_map_memory();
    u.clear_map_memory();
    player_controls_ptr->reset();
    local_player_control_ptr->reset();
    npc_lifetimes_ptr->reset();
    new_game = true;
    north_america_world = false;
    dimension_checkpoint_pending = false;

    next_npc_id = character_id( 1 );
    next_mission_id = 1;
    next_item_uid = 1;
    next_monster_uid = 1;
    next_vehicle_uid = 1;
    next_construction_uid = 1;
    uquit = QUIT_NO;   // We haven't quit the game
    bVMonsterLookFire = true;

    calendar::set_eternal_night( ::get_option<std::string>( "ETERNAL_TIME_OF_DAY" ) == "night" );
    calendar::set_eternal_day( ::get_option<std::string>( "ETERNAL_TIME_OF_DAY" ) == "day" );

    calendar::set_location( ::get_option<float>( "LATITUDE" ), ::get_option<float>( "LONGITUDE" ) );

    weather.weather_id = WEATHER_CLEAR;
    weather.climate_origin.reset();
    weather.climate_precipitation_mm_per_hour.reset();
    // Weather shift in 30
    weather.nextweather = calendar::start_of_game + 30_minutes;

    turnssincelastmon = 0_turns; //Auto safe mode init

    sounds::reset_sounds();
    clear_zombies();
    critter_tracker->clear_npcs();
    faction_manager_ptr->clear();
    power_networks_ptr->clear();
    mission::clear_all();
    Messages::clear_messages();
    timed_events = timed_event_manager();

    SCT.vSCT.clear(); //Delete pending messages

    stats().clear();
    // reset kill counts
    u.get_kill_statistics().clear();
    achievements_tracker_ptr->clear();
    // reset follower list
    scent.reset();
    u.clear_turn_tasks();
    u.character_mood_face( true );
    global_variables &globvars = get_globals();
    globvars.clear_global_values();
    unique_npcs.clear();
    get_weather().weather_override = WEATHER_NULL;
}

bool game::reload_active_save( const save_t &save_file )
{
    // A rollback replaces the actors/map behind every pending command. End the
    // old session before clearing those objects, then load as a solo world.
    cata_mp::mp_on_world_exit();
    // In-place reload: tear down the current game's runtime state and reload
    // the save WITHOUT bouncing through the main menu (which would re-run the
    // expensive JSON/mod load). Used by quickload and snapshot restore.
    // Suppress rendering while state is half-cleared.
    should_draw = false;
    on_out_of_scope restore_draw( [this]() {
        should_draw = true;
    } );

    set_driving_view_offset( point_rel_ms::zero );

    sfx::fade_audio_channel( sfx::channel::any, 300 );
    sfx::fade_audio_group( sfx::group::weather, 300 );
    sfx::fade_audio_group( sfx::group::time_of_day, 300 );
    sfx::fade_audio_group( sfx::group::context_themes, 300 );
    sfx::fade_audio_group( sfx::group::low_stamina, 300 );

    zone_manager::get_manager().clear();

    // These are world-level and not reset by reset_game_state(); the full
    // main-menu reload clears them via teardown, so do it here too.
    MAPBUFFER.clear();
    overmap_buffer.clear();

    m = map();

    // Reset all per-game runtime state to a clean slate (sets new_game = true,
    // resets ID counters, trackers, EOC queues, global variables, etc.).
    reset_game_state();

    try {
        if( load( save_file ) ) {
            return true;
        }
        debugmsg( "In-place reload failed: unable to load save file '%s'", save_file.base_path() );
    } catch( const std::exception &e ) {
        debugmsg( "In-place reload failed: %s", e.what() );
    }
    // The in-place teardown already cleared the map/overmap and reset runtime
    // state, so there is nothing playable left in memory. Bail to the main menu
    // rather than leaving the player stranded in an empty world.
    uquit = QUIT_NOSAVED;
    return false;
}

bool game::has_gametype() const
{
    return gamemode && gamemode->id() != special_game_type::NONE;
}

special_game_type game::gametype() const
{
    return gamemode ? gamemode->id() : special_game_type::NONE;
}

void game::legacy_migrate_npctalk_var_prefix( global_variables::impl_t &map_of_vars )
{
    // migrate existing variables with npctalk_var prefix to no prefix (npctalk_var_foo to just foo)
    // remove after 0.J

    if( savegame_loading_version >= 36 ) {
        return;
    }

    const std::string prefix = "npctalk_var_";
    for( auto i = map_of_vars.begin(); i != map_of_vars.end(); ) {
        if( i->first.rfind( prefix, 0 ) == 0 ) {
            auto extracted =  map_of_vars.extract( i++ );
            std::string new_key = extracted.key().substr( prefix.size() );
            extracted.key() = new_key;
            map_of_vars.insert( std::move( extracted ) );
        } else {
            ++i;
        }
    }
}
bool game::is_game_over()
{
    if( cata_mp::is_client_mode() ) {
        if( uquit == QUIT_NO && !u.is_dead_state() ) {
            return false;
        }
        uquit = QUIT_NOSAVED;
        return true;
    }
    map &here = get_map();

    if( uquit == QUIT_DIED || uquit == QUIT_WATCH ) {
        Creature *player_killer = u.get_killer();
        if( player_killer && player_killer->as_character() ) {
            events().send<event_type::character_kills_character>(
                player_killer->as_character()->getID(), u.getID(), u.get_name(), "" );
        }
        events().send<event_type::character_dies>( u.getID() );
        events().send<event_type::avatar_dies>();
    }
    if( uquit == QUIT_WATCH ) {
        // deny player movement and dodging
        u.set_moves( 0 );
        // prevent pain from updating
        u.set_pain( 0 );
        // prevent dodging
        u.set_dodges_left( 0 );
        return false;
    }
    if( uquit == QUIT_DIED ) {
        if( u.in_vehicle ) {
            here.unboard_vehicle( u.pos_bub() );
        }
        u.place_corpse( &here );
        return true;
    }
    if( uquit == QUIT_SUICIDE ) {
        bury_screen();
        if( u.in_vehicle ) {
            here.unboard_vehicle( u.pos_bub() );
        }
        return true;
    }
    if( uquit != QUIT_NO ) {
        return true;
    }
    // is_dead_state() already checks hp_torso && hp_head, no need to for loop it
    if( u.is_dead_state() ) {
        cata::lua_platform::dispatch_avatar_fatal( u, u.get_killer() );
        if( !u.is_dead_state() ) {
            return false;
        }
        bury_screen();
        cata::lua_platform::notify_avatar_death( u );
        Messages::deactivate();
        if( get_option<std::string>( "DEATHCAM" ) == "always" ) {
            uquit = QUIT_WATCH;
        } else if( get_option<std::string>( "DEATHCAM" ) == "ask" ) {
            uquit = ccb::internal::game_split::confirm_yn_or_headless( "game::deathcam",
                _( "Watch the last moments of your life…?" ) ) ?
                    QUIT_WATCH : QUIT_DIED;
        } else if( get_option<std::string>( "DEATHCAM" ) == "never" ) {
            uquit = QUIT_DIED;
        } else {
            // Something funky happened here, just die.
            dbg( D_ERROR ) << "no deathcam option given to options, defaulting to QUIT_DIED";
            uquit = QUIT_DIED;
        }
        return is_game_over();
    }
    return false;
}

void game::bury_screen() const
{
    if( ccb::legacy_frontends::menus::is_gameplay_prompt_headless() ) {
        const bool is_suicide = g->uquit == QUIT_SUICIDE;
        get_event_bus().send<event_type::game_avatar_death>( u.getID(), u.name, is_suicide,
                std::string() );
    } else {
        end_screen_data new_instance;
        new_instance.draw_end_screen_ui();
    }

    sfx::do_player_death_hurt( get_player_character(), true );
    sfx::fade_audio_group( sfx::group::weather, 2000 );
    sfx::fade_audio_group( sfx::group::time_of_day, 2000 );
    sfx::fade_audio_group( sfx::group::context_themes, 2000 );
    sfx::fade_audio_group( sfx::group::low_stamina, 2000 );
}

void game::death_screen()
{
    gamemode->game_over();
    if( ccb::legacy_frontends::menus::is_gameplay_prompt_headless() ) {
        return;
    }
    Messages::display_messages();
    u.get_avatar_diary()->death_entry();
    show_scores_ui();
    disp_NPC_epilogues();
    display_faction_epilogues();
}

// A timestamp that can be used to make unique file names
// Date format is a somewhat ISO-8601 compliant local time date (except we use '-' instead of ':' probably because of Windows file name rules).
// XXX: removed the timezone suffix due to an mxe bug
// See: https://github.com/mxe/mxe/issues/2749
std::string game::timestamp_now()
{
    std::time_t time = std::time( nullptr );
    std::stringstream date_buffer;
    date_buffer << std::put_time( std::localtime( &time ), "%Y-%m-%dT%H-%M-%S" );
    return date_buffer.str();
}
event_bus &game::events()
{
    return *event_bus_ptr;
}

stats_tracker &game::stats()
{
    return *stats_tracker_ptr;
}

achievements_tracker &game::achievements()
{
    return *achievements_tracker_ptr;
}

memorial_logger &game::memorial()
{
    return *memorial_logger_ptr;
}

void game::update_unique_npc_location( const std::string &id, point_abs_om loc )
{
    unique_npcs[id] = loc;
}

point_abs_om game::get_unique_npc_location( const std::string &id )
{
    if( unique_npc_exists( id ) ) {
        return unique_npcs[id];
    } else {
        debugmsg( "Tried to find npc %s which doesn't exist.", id );
        return point_abs_om();
    }
}

bool game::unique_npc_exists( const std::string &id )
{
    return unique_npcs.count( id ) > 0;
}

void game::unique_npc_despawn( const std::string &id )
{
    unique_npcs.erase( id );
}

spell_events &game::spell_events_subscriber()
{
    return *spell_events_ptr;
}

power_network_manager &game::power_networks()
{
    return *power_networks_ptr;
}
int game::get_moves_since_last_save() const
{
    return moves_since_last_save;
}

int game::get_user_action_counter() const
{
    return user_action_counter;
}
void game::start_calendar()
{
    calendar::start_of_cataclysm = scen->start_of_cataclysm();
    calendar::start_of_game = scen->start_of_game();
    calendar::turn = calendar::start_of_game;
    calendar::initial_season = static_cast<season_type>( ( to_days<int>( calendar::start_of_game -
        calendar::turn_zero ) / get_option<int>( "SEASON_LENGTH" ) ) % season_type::NUM_SEASONS );
}

overmap &game::get_cur_om() const
{
    map &here = get_map();

    // The player is located in the middle submap of the map.
    const tripoint_abs_sm sm = here.get_abs_sub() + tripoint( HALF_MAPSIZE, HALF_MAPSIZE, 0 );
    const tripoint_abs_om pos_om = project_to<coords::om>( sm );
    return overmap_buffer.get( pos_om.xy() );
}
