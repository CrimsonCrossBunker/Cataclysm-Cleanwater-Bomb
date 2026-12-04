#define MP_ENABLED
#include "domains/game/game_internal.h"
#include "game.h"
#include "domains/game/sim_world.h"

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
#include "end_screen.h"
#include "sim/prompts/session_prompt_port.h"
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
#include "loading_ui.h"
#include "sim/scripting/domain_script_port.h"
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
#include "sim/session/viewport_presentation_port.h"
#include "past_achievements_info.h"
#include "path_info.h"
#include "pathfinding.h"
#include "player_control.h"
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
#include "talker.h"
#include "temp_crafting_inventory.h"
#include "timed_event.h"
#include "tool_activity_target.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "veh_appliance.h"
#include "vehicle_control.h"
#include "vertical_movement.h"
#include "viewer.h"
#include "vpart_position.h"
#include "walking.h"
#include "weather.h"
#include "weather_type.h"
#include "worldfactory.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/prompts/prompt_port_registry.h"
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

void game::bind_local_player_control()
{
    if( sim_world().u.is_dead_state() ) {
        sim_world().local_player_control_ptr->reset();
        return;
    }
    if( !sim_world().u.getID().is_valid() ) {
        return;
    }
    sim_world().u.ensure_player_id();
    if( sim_world().local_player_control_ptr->get() == &sim_world().u &&
        sim_world().local_player_control_ptr->player() == sim_world().u.get_player_id() ) {
        return;
    }
    sim_world().local_player_control_ptr->reset();
    *sim_world().local_player_control_ptr = sim_world().player_controls_ptr->claim(
            sim_world().u.get_player_id(), sim_world().u );
}

ccb::sim::WorldRuntime &game::runtime()
{
    return *world_runtime_ptr;
}

const ccb::sim::WorldRuntime &game::runtime() const
{
    return *world_runtime_ptr;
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
    worldfactory *wf = runtime().worlds();
    WORLD *cur = runtime().current_world();
    if( wf == nullptr || cur == nullptr ) {
        return false;
    }
    cur->identity();
    sim_world().new_game = true;
    // A full world setup replaces every finalized registry.  Retire the
    // previous world's Platform states while their world and native content
    // are still valid, before load_core_data() unloads those registries.
    ccb::sim::scripting::domain_script_port( &runtime() ).shutdown();
    ccb::sim::prompts::with_gameplay_static_popup(
        _( "Please wait while the world data loads…\nLoading core data" ),
    [&]() {
        load_core_data();
    } );

    // invalidate calendar caches in case we were previously playing
    // a different world
    calendar::set_eternal_season( options_manager::get_option<bool>( runtime().options(),
            "ETERNAL_SEASON" ) );
    // must be called before load_world_modfiles() #81904
    calendar::set_season_length( options_manager::get_option<int>( runtime().options(),
            "SEASON_LENGTH" ) );

    if( !wf->get_mod_manager().check_mods_list( cur ) ) {
        return false;
    }
    load_world_modfiles();
    // Panel manager needs JSON data to be loaded before init
    ccb::sim::session::panel_manager_init();

    sim_world().m = map();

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
    sim_world().multiplayer_session_ptr->prepare_for_world_load();
    sim_world().u.use_local_map_memory();
    sim_world().u.clear_map_memory();
    sim_world().player_controls_ptr->reset();
    sim_world().local_player_control_ptr->reset();
    sim_world().npc_lifetimes_ptr->reset();
    sim_world().new_game = true;
    sim_world().north_america_world = false;
    sim_world().dimension_checkpoint_pending = false;

    sim_world().next_npc_id = character_id( 1 );
    sim_world().next_mission_id = 1;
    sim_world().next_item_uid = 1;
    sim_world().next_monster_uid = 1;
    sim_world().next_vehicle_uid = 1;
    sim_world().next_construction_uid = 1;
    sim_world().uquit = QUIT_NO;   // We haven't quit the game
    bVMonsterLookFire = true;

    calendar::set_eternal_night( options_manager::get_option<std::string>( runtime().options(),
            "ETERNAL_TIME_OF_DAY" ) == "night" );
    calendar::set_eternal_day( options_manager::get_option<std::string>( runtime().options(),
            "ETERNAL_TIME_OF_DAY" ) == "day" );

    calendar::set_location( options_manager::get_option<float>( runtime().options(),  "LATITUDE" ),
                            options_manager::get_option<float>( runtime().options(),  "LONGITUDE" ) );

    sim_world().weather.weather_id = WEATHER_CLEAR;
    sim_world().weather.climate_origin.reset();
    sim_world().weather.climate_precipitation_mm_per_hour.reset();
    // Weather shift in 30
    sim_world().weather.nextweather = calendar::start_of_game + 30_minutes;

    sim_world().turnssincelastmon = 0_turns; //Auto safe mode init

    sounds::reset_sounds();
    clear_zombies();
    sim_world().critter_tracker->clear_npcs();
    sim_world().faction_manager_ptr->clear();
    sim_world().power_networks_ptr->clear();
    runtime().missions()->clear_all();
    ccb::sim::messages::clear( &runtime() );
    sim_world().timed_events = timed_event_manager();

    SCT.vSCT.clear(); //Delete pending messages

    stats().clear();
    // reset kill counts
    ccb::domains::character::get_kill_statistics( sim_world().u ).clear();
    sim_world().achievements_tracker_ptr->clear();
    // reset follower list
    sim_world().scent.reset();
    ccb::domains::character::clear_turn_tasks( sim_world().u );
    sim_world().u.character_mood_face( true );
    global_variables &globvars = *runtime().global_vars();
    globvars.clear_global_values();
    sim_world().unique_npcs.clear();
    runtime().weather()->weather_override = WEATHER_NULL;
}

bool game::reload_active_save( const save_t &save_file )
{
    // A rollback replaces the actors/map behind every pending command. End the
    // old session before clearing those objects, then load as a solo world.
    cata_mp::mp_on_world_exit( runtime() );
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

    runtime().zones()->clear();

    // These are world-level and not reset by reset_game_state(); the full
    // main-menu reload clears them via teardown, so do it here too.
    runtime().submaps()->clear();
    runtime().overmaps()->clear();

    sim_world().m = map();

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
    sim_world().uquit = QUIT_NOSAVED;
    return false;
}

bool game::has_gametype() const
{
    return sim_world().gamemode && sim_world().gamemode->id() != special_game_type::NONE;
}

special_game_type game::gametype() const
{
    return sim_world().gamemode ? sim_world().gamemode->id() : special_game_type::NONE;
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
    if( cata_mp::is_client_mode( multiplayer_session() ) ) {
        if( sim_world().uquit == QUIT_NO && !sim_world().u.is_dead_state() ) {
            return false;
        }
        sim_world().uquit = QUIT_NOSAVED;
        return true;
    }
    map &here = runtime().current_map();

    if( sim_world().uquit == QUIT_DIED || sim_world().uquit == QUIT_WATCH ) {
        Creature *player_killer = sim_world().u.get_killer();
        if( const std::optional<int> killer_id = player_killer != nullptr ?
            player_killer->character_stable_id() : std::nullopt ) {
            events().send<event_type::character_kills_character>(
                character_id( *killer_id ), sim_world().u.getID(), sim_world().u.get_name(), "" );
        }
        events().send<event_type::character_dies>( sim_world().u.getID() );
        events().send<event_type::avatar_dies>();
    }
    if( sim_world().uquit == QUIT_WATCH ) {
        // deny player movement and dodging
        sim_world().u.set_moves( 0 );
        // prevent pain from updating
        sim_world().u.set_pain( 0 );
        // prevent dodging
        ccb::domains::character::set_dodges_left( sim_world().u,  0 );
        return false;
    }
    if( sim_world().uquit == QUIT_DIED ) {
        if( sim_world().u.body_state().in_vehicle ) {
            ccb::domains::maps::unboard_vehicle( here,  sim_world().u.pos_bub() );
        }
        ccb::domains::character::place_corpse( sim_world().u,  &here );
        return true;
    }
    if( sim_world().uquit == QUIT_SUICIDE ) {
        bury_screen();
        if( sim_world().u.body_state().in_vehicle ) {
            ccb::domains::maps::unboard_vehicle( here,  sim_world().u.pos_bub() );
        }
        return true;
    }
    if( sim_world().uquit != QUIT_NO ) {
        return true;
    }
    // is_dead_state() already checks hp_torso && hp_head, no need to for loop it
    if( sim_world().u.is_dead_state() ) {
        ccb::sim::scripting::domain_script_port( &runtime() ).dispatch_avatar_fatal( sim_world().u,
                sim_world().u.get_killer() );
        if( !sim_world().u.is_dead_state() ) {
            return false;
        }
        bury_screen();
        ccb::sim::scripting::domain_script_port( &runtime() ).notify_avatar_death( sim_world().u );
        ccb::sim::messages::deactivate( &runtime() );
        if( options_manager::get_option<std::string>( runtime().options(),  "DEATHCAM" ) == "always" ) {
            sim_world().uquit = QUIT_WATCH;
        } else if( options_manager::get_option<std::string>( runtime().options(),  "DEATHCAM" ) == "ask" ) {
            sim_world().uquit = ccb::sim::prompts::confirm_gameplay_yn( "game::deathcam",
                _( "Watch the last moments of your life…?" ) ) ?
                                QUIT_WATCH : QUIT_DIED;
        } else if( options_manager::get_option<std::string>( runtime().options(),
                "DEATHCAM" ) == "never" ) {
            sim_world().uquit = QUIT_DIED;
        } else {
            // Something funky happened here, just die.
            dbg( D_ERROR ) << "no deathcam option given to options, defaulting to QUIT_DIED";
            sim_world().uquit = QUIT_DIED;
        }
        return is_game_over();
    }
    return false;
}

void game::bury_screen() const
{
    end_screen_data new_instance;
    const std::string last_words =
        ccb::sim::prompts::show_end_screen_ui( new_instance, true );
    const bool is_suicide = sim_world().uquit == QUIT_SUICIDE;
    runtime().events()->send<event_type::game_avatar_death>( sim_world().u.getID(),
            sim_world().u.identity().name, is_suicide,
            last_words );

    sfx::do_player_death_hurt( sim_world().u, true );
    sfx::fade_audio_group( sfx::group::weather, 2000 );
    sfx::fade_audio_group( sfx::group::time_of_day, 2000 );
    sfx::fade_audio_group( sfx::group::context_themes, 2000 );
    sfx::fade_audio_group( sfx::group::low_stamina, 2000 );
}

void game::death_screen()
{
    sim_world().gamemode->game_over();
    ccb::sim::messages::display( &runtime() );
    sim_world().u.get_avatar_diary()->death_entry();
    ccb::sim::prompts::show_scores_ui();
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

void game::update_unique_npc_location( const std::string &id, point_abs_om loc )
{
    sim_world().unique_npcs[id] = loc;
}

point_abs_om game::get_unique_npc_location( const std::string &id )
{
    if( unique_npc_exists( id ) ) {
        return sim_world().unique_npcs[id];
    } else {
        debugmsg( "Tried to find npc %s which doesn't exist.", id );
        return point_abs_om();
    }
}

bool game::unique_npc_exists( const std::string &id )
{
    return sim_world().unique_npcs.count( id ) > 0;
}

void game::unique_npc_despawn( const std::string &id )
{
    sim_world().unique_npcs.erase( id );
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
void game::start_calendar()
{
    calendar::start_of_cataclysm = sim_world().scen->start_of_cataclysm();
    calendar::start_of_game = sim_world().scen->start_of_game();
    calendar::set_now( runtime(), calendar::start_of_game );
    calendar::initial_season = static_cast<season_type>( ( to_days<int>( calendar::start_of_game -
        calendar::turn_zero ) / options_manager::get_option<int>( runtime().options(),
            "SEASON_LENGTH" ) ) % season_type::NUM_SEASONS );
}

overmap &game::get_cur_om() const
{
    map &here = runtime().current_map();

    // The player is located in the middle submap of the map.
    const tripoint_abs_sm sm = here.get_abs_sub() + tripoint( HALF_MAPSIZE, HALF_MAPSIZE, 0 );
    const tripoint_abs_om pos_om = project_to<coords::om>( sm );
    return runtime().overmaps()->get( pos_om.xy() );
}
