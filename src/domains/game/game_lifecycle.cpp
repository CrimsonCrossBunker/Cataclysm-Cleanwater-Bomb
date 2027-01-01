#include "domains/game/game_internal.h"
#include "domains/savegame/async_save_writer.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"
#include "domains/character/player_session_state.h"
#include "domains/savegame/savegame.h"

#include <ctime>
#include <exception>
#include <functional>
#include <memory>
#include <sstream>
#include <string>
#include <utility>

#include "domains/systems/achievement.h"
#include "domains/game/action.h"
#include "activities/activity_item_handling.h"
#include "domains/character/avatar_action.h"
#include "domains/camp/basecamp.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_attire.h"
#include "domains/map/clzones.h"
#include "domains/systems/color.h"
#include "domains/computer/computer.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/current_map.h"
#include "domains/systems/debug.h"
#include "domains/systems/debug_capture.h"
#include "domains/character/diary.h"
#include "domains/systems/end_screen.h"
#include "sim/prompts/session_prompt_port.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/systems/filesystem.h"
#include "domains/game/gamemode.h"
#include "domains/map/gates.h"
#include "domains/systems/global_vars.h"
#include "domains/iexamine/iexamine.h"
#include "domains/game/init.h"
#include "domains/items/ammo.h"
#include "domains/items/inventory.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_stack.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/map/line.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/systems/magic.h"
#include "domains/map/map.h"
#include "domains/map/map_selector.h"
#include "domains/map/map_viewpoint.h"
#include "domains/map/mapbuffer.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/systems/mod_id_compat.h"
#include "domains/systems/mod_manager.h"
#include "domains/creatures/mongroup.h"
#include "sim/world/world_session_hooks.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_transport.h"
#include "domains/npc/npc_lifetime.h"
#include "domains/npc/npctrade.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "sim/session/viewport_presentation_port.h"
#include "domains/systems/path_info.h"
#include "domains/map/pathfinding.h"
#include "domains/character/player_control.h"
#include "domains/map/power_network.h"
#include "domains/systems/rng.h"
#include "domains/systems/scenario.h"
#include "domains/creatures/scent_map.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/sounds.h"
#include "domains/systems/stats_tracker.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/requirements.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/timed_event.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/movement/vertical_movement.h"
#include "domains/game/viewer.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/movement/walking.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"
#include "domains/game/worldfactory.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "domains/character/character.h"
#define dbg(x) DebugLog((x),D_GAME) << __FILE__ << ":" << __LINE__ << ": "

namespace ccb::domains::game
{

void bind_local_player_control( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    if( sw.u.is_dead_state() ) {
        sw.local_player_control_ptr->reset();
        return;
    }
    if( !sw.u.getID().is_valid() ) {
        return;
    }
    ccb::domains::character::ensure_player_id( sw.u );
    const player_id pid = ccb::domains::character::get_player_id( sw.u );
    if( sw.local_player_control_ptr->get() == &sw.u &&
        sw.local_player_control_ptr->player() == pid ) {
        return;
    }
    sw.local_player_control_ptr->reset();
    *sw.local_player_control_ptr = sw.player_controls_ptr->claim( pid, sw.u );
}

void toggle_language_to_en( ccb::sim::WorldRuntime &wr )
{
    // No-op if we aren't complied with localization
#if defined(LOCALIZE)
    const std::string english = "en";
    std::string &secondary_lang = wr.transient_state().secondary_lang;
    std::string current_lang = TranslationManager::GetInstance().GetCurrentLanguage();
    secondary_lang = current_lang != english ? current_lang : secondary_lang;
    std::string new_lang = current_lang != english ? english : secondary_lang;
    set_language( new_lang );
#else
    ( void )wr;
#endif
}
namespace
{

std::string active_setup_language()
{
#if defined(LOCALIZE)
    return TranslationManager::GetInstance().GetCurrentLanguage();
#else
    return "en";
#endif
}

std::vector<mod_id> resolve_canonical_world_mods( const mod_manager &mman, const WORLD &cur )
{
    std::vector<mod_id> mods = cur.active_mod_order;
    canonicalize_mod_list( mods );
    if( std::none_of( mods.begin(), mods.end(), [&mman]( const mod_id & e ) {
    const MOD_INFORMATION *const mod_info = mman.find_mod( e );
        return mod_info != nullptr && mod_info->core;
    } ) ) {
        mods.insert( mods.begin(), mod_id( "ccb" ) );
    }
    return mods;
}

bool world_has_custom_mod_dir( const ccb::sim::WorldRuntime &wr, const WORLD &cur )
{
    static_cast<void>( wr );
    const std::filesystem::path custom_mods =
        ( cur.folder_path() / "mods" ).get_unrelative_path();
    return dir_exist( custom_mods ) || file_exist( custom_mods );
}

void clear_world_entities_before_setup( ccb::sim::WorldRuntime &wr, ccb::sim::SimWorld &sw )
{
    if( wr.zones() != nullptr ) {
        wr.zones()->clear();
    }
    if( wr.submaps() != nullptr ) {
        wr.submaps()->clear();
    }
    if( wr.overmaps() != nullptr ) {
        wr.overmaps()->clear();
    }
    sw.m = map();
    sw.m.bind_world( &wr );
    sw.u = Character();
    sw.u.bind_world( &wr );
    reset_game_state( wr );
}

void reapply_mod_world_options_for_reuse(
    options_manager *const opts, const mod_manager &mman,
    const std::vector<mod_id> &canonical_mods )
{
    if( opts == nullptr ) {
        return;
    }
    opts->restore_mod_world_options();
    for( const mod_id &mod : canonical_mods ) {
        const MOD_INFORMATION *const mod_info = mman.find_mod( mod );
        if( mod_info != nullptr ) {
            opts->apply_mod_world_options( mod.str(), mod_info->lua_world_options );
        }
    }
}

} // namespace

/*
 * Initialize more stuff after mapbuffer is loaded.
 */
bool setup( ccb::sim::WorldRuntime &wr )
{
    if( !ccb::domains::savegame::flush_async_saves( &wr ) ) {
        debugmsg( "Failed to flush pending async saves before world setup." );
    }
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    worldfactory *wf = wr.worlds();
    WORLD *cur = wr.current_world();
    if( wf == nullptr || cur == nullptr ) {
        return false;
    }
    cur->identity();
    sw.new_game = true;

    // Tear down all live map/overmap/character entities while current content
    // registries are still valid so no item/monster/vehicle holds dangling
    // itype/mtype pointers across unload_data().
    clear_world_entities_before_setup( wr, sw );

    const mod_manager &mman = wf->get_mod_manager();
    if( !mman.check_mods_list( cur ) ) {
        return false;
    }

    DynamicDataLoader &loader = DynamicDataLoader::get_instance();
    options_manager *const opts = wr.options();
    if( opts != nullptr ) {
        opts->restore_mod_world_options();
    }
    const std::vector<mod_id> canonical_mods = resolve_canonical_world_mods( mman, *cur );
    const bool has_custom_mods = world_has_custom_mod_dir( wr, *cur );
    const std::string lang = active_setup_language();
    const std::string base_options_sig =
        DynamicDataLoader::compute_setup_options_signature( opts, cur );
    auto &script_port = ccb::sim::scripting::domain_script_port( &wr );

    if( loader.can_reuse_finalized_setup( canonical_mods, has_custom_mods, lang,
                                          base_options_sig ) ) {
        std::string lua_reset_err;
        if( script_port.reset_active_mods_for_world_setup( &wr, lua_reset_err ) ) {
            cur->active_mod_order = canonical_mods;
            ammunition_type::set_mod_load_order( canonical_mods );
            requirement_data::set_mod_load_order( canonical_mods );
            reapply_mod_world_options_for_reuse( opts, mman, canonical_mods );
            calendar::set_eternal_season( wr, options_manager::get_option<bool>( opts,
                                          "ETERNAL_SEASON" ) );
            calendar::set_season_length( wr, options_manager::get_option<int>( opts,
                                         "SEASON_LENGTH" ) );
            ccb::sim::session::panel_manager_init();
            sw.m = map();
            sw.m.bind_world( &wr );
            reset_game_state( wr );
            return true;
        }
    }

    // Full world setup: retire active Platform states before load_core_data()
    // unloads finalized native registries.
    script_port.shutdown();
    ccb::sim::prompts::with_gameplay_static_popup(
        _( "Please wait while the world data loads…\nLoading core data" ),
    [&]() {
        load_core_data( wr );
    } );

    calendar::set_eternal_season( wr, options_manager::get_option<bool>( opts,
                                  "ETERNAL_SEASON" ) );
    // must be called before load_world_modfiles() #81904
    calendar::set_season_length( wr, options_manager::get_option<int>( opts,
                                 "SEASON_LENGTH" ) );

    load_world_modfiles( wr );
    loader.record_reusable_setup_stamp(
        resolve_canonical_world_mods( mman, *cur ), has_custom_mods,
        active_setup_language(), base_options_sig );

    // Panel manager needs JSON data to be loaded before init
    ccb::sim::session::panel_manager_init();

    sw.m = map();
    sw.m.bind_world( &wr );

    reset_game_state( wr );
    return true;
}

// Reset all per-game runtime state to a clean slate, so a fresh load can
// populate it without stale leftovers from a previously played game.
// Shared by setup() (full reload via main menu) and the in-place reloads
// (quickload / snapshot restore) which deliberately skip JSON/mod reloading.
void reset_game_state( ccb::sim::WorldRuntime &wr )
{
    if( !ccb::domains::savegame::flush_async_saves( &wr ) ) {
        debugmsg( "Failed to flush pending async saves before resetting game state." );
    }
    north_america::drain_overmap_prefetch( &wr );
    if( wr.overmaps() != nullptr ) {
        wr.overmaps()->drain_speculative_overmaps();
    }
    wr.set_domain_slot( ccb::sim::WorldDomainSlot::na_elevation_dem, nullptr );
    wr.set_domain_slot( ccb::sim::WorldDomainSlot::na_elevation_surface, nullptr );
    wr.set_domain_slot( ccb::sim::WorldDomainSlot::na_elevation_hydrology, nullptr );
    wr.set_domain_slot( ccb::sim::WorldDomainSlot::na_shore_hydrology, nullptr );
    wr.set_domain_slot( ccb::sim::WorldDomainSlot::na_transport, nullptr );
    ccb::domains::savegame::reset_save_generation_state( &wr );
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    if( wr.mp_hooks() != nullptr ) {
        wr.mp_hooks()->prepare_for_world_load( wr );
    }
    ccb::domains::character::use_local_map_memory( sw.u );
    ccb::domains::character::clear_map_memory( sw.u );
    sw.player_controls_ptr->reset();
    sw.local_player_control_ptr->reset();
    sw.npc_lifetimes_ptr->reset();
    sw.new_game = true;
    sw.north_america_world = false;
    sw.dimension_checkpoint_pending = false;

    sw.next_npc_id = character_id( 1 );
    sw.next_mission_id = 1;
    wr.reset_uids();
    sw.uquit = QUIT_NO;   // We haven't quit the game
    sw.bVMonsterLookFire = true;

    calendar::set_eternal_night( wr, options_manager::get_option<std::string>( wr.options(),
                                 "ETERNAL_TIME_OF_DAY" ) == "night" );
    calendar::set_eternal_day( wr, options_manager::get_option<std::string>( wr.options(),
                               "ETERNAL_TIME_OF_DAY" ) == "day" );

    calendar::set_location( wr, options_manager::get_option<float>( wr.options(), "LATITUDE" ),
                            options_manager::get_option<float>( wr.options(), "LONGITUDE" ) );

    sw.weather.weather_id = WEATHER_CLEAR;
    sw.weather.climate_origin.reset();
    sw.weather.climate_precipitation_mm_per_hour.reset();
    sw.weather.reset_room_heat();
    // Weather shift in 30
    sw.weather.nextweather = calendar::start_of_game_for( wr ) + 30_minutes;

    sw.turnssincelastmon = 0_turns; //Auto safe mode init

    sounds::reset_sounds( wr );
    clear_zombies( wr );
    sw.critter_tracker->clear_npcs();
    if( wr.overmaps() != nullptr ) {
        wr.overmaps()->clear_npcs();
    }
    sw.faction_manager_ptr->clear();
    sw.power_networks_ptr->clear();
    wr.missions()->clear_all();
    ccb::sim::messages::clear( &wr );
    sw.timed_events = timed_event_manager();

    SCT.vSCT.clear(); //Delete pending messages

    wr.stats()->clear();
    // reset kill counts
    ccb::domains::character::get_kill_statistics( sw.u ).clear();
    sw.achievements_tracker_ptr->clear();
    // reset follower list
    sw.scent.reset();
    ccb::domains::character::clear_turn_tasks( sw.u );
    ccb::domains::character::character_mood_face( sw.u, true );
    global_variables &globvars = *wr.global_vars();
    globvars.clear_global_values();
    sw.unique_npcs.clear();
    wr.weather()->weather_override = WEATHER_NULL;
    wr.transient_state().save_loading_failed = false;
    wr.transient_state().overmap_seen_cache_valid = false;
}

bool load_new_character_world( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    restore_on_out_of_scope restore_version( savegame_loading_version );
    wr.transient_state().save_loading_failed = false;
    on_out_of_scope mark_failed( [&wr]() {
        wr.transient_state().save_loading_failed = true;
    } );
    wr.overmaps()->clear();
    const cata_path worldpath = wr.current_world() != nullptr ?
                                wr.current_world()->folder_path() : PATH_INFO::savedir_path();
    const bool master_exists = file_exist( worldpath / SAVE_MASTER );
    if( !load_master( wr ) ) {
        return false;
    }
    if( !master_exists ) {
        sw.seed = ccb::sim::random::bits( &wr );
    }
    sw.dimension_prefix = dimension_id( "default" );
    load_dimension_data( wr, !master_exists );
    if( wr.transient_state().save_loading_failed ) {
        return false;
    }
    wr.overmaps()->init_region_layout();
    mark_failed.cancel();
    return true;
}

bool reload_active_save( ccb::sim::WorldRuntime &wr, const save_t &save_file )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    // A rollback replaces the actors/map behind every pending command. End the
    // old session before clearing those objects, then load as a solo world.
    if( wr.mp_hooks() != nullptr ) {
        wr.mp_hooks()->mp_on_world_exit( wr );
    }
    // In-place reload: tear down the current game's runtime state and reload
    // the save WITHOUT bouncing through the main menu (which would re-run the
    // expensive JSON/mod load). Used by quickload and snapshot restore.
    // Suppress rendering while state is half-cleared.
    sw.should_draw = false;
    on_out_of_scope restore_draw( [&sw]() {
        sw.should_draw = true;
    } );

    set_driving_view_offset( wr, point_rel_ms::zero );

    sfx::fade_audio_channel( sfx::channel::any, 300 );
    sfx::fade_audio_group( sfx::group::weather, 300 );
    sfx::fade_audio_group( sfx::group::time_of_day, 300 );
    sfx::fade_audio_group( sfx::group::context_themes, 300 );
    sfx::fade_audio_group( sfx::group::low_stamina, 300 );

    wr.zones()->clear();

    // These are world-level and not reset by reset_game_state(); the full
    // main-menu reload clears them via teardown, so do it here too.
    wr.submaps()->clear();
    wr.overmaps()->clear();

    sw.m = map();
    sw.m.bind_world( &wr );

    // Reset all per-game runtime state to a clean slate (sets new_game = true,
    // resets ID counters, trackers, EOC queues, global variables, etc.).
    reset_game_state( wr );

    try {
        if( load( wr, save_file ) ) {
            return true;
        }
        debugmsg( "In-place reload failed: unable to load save file '%s'", save_file.base_path() );
    } catch( const std::exception &e ) {
        debugmsg( "In-place reload failed: %s", e.what() );
    }
    // The in-place teardown already cleared the map/overmap and reset runtime
    // state, so there is nothing playable left in memory. Bail to the main menu
    // rather than leaving the player stranded in an empty world.
    sw.uquit = QUIT_NOSAVED;
    return false;
}

bool has_gametype( const ccb::sim::WorldRuntime &wr )
{
    const ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    return sw.gamemode && sw.gamemode->id() != special_game_type::NONE;
}

special_game_type gametype( const ccb::sim::WorldRuntime &wr )
{
    const ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    return sw.gamemode ? sw.gamemode->id() : special_game_type::NONE;
}

void legacy_migrate_npctalk_var_prefix( global_variables::impl_t &map_of_vars )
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

bool is_game_over( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    if( wr.mp_hooks() != nullptr && wr.mp_hooks()->is_client_mode( wr ) ) {
        if( sw.uquit == QUIT_NO && !sw.u.is_dead_state() ) {
            return false;
        }
        sw.uquit = QUIT_NOSAVED;
        return true;
    }
    map &here = wr.current_map();

    if( sw.uquit == QUIT_DIED || sw.uquit == QUIT_WATCH ) {
        Creature *player_killer = sw.u.get_killer();
        if( const std::optional<int> killer_id = player_killer != nullptr ?
                player_killer->character_stable_id() : std::nullopt ) {
            wr.events()->send<event_type::character_kills_character>(
                character_id( *killer_id ), sw.u.getID(), sw.u.get_name(), "" );
        }
        wr.events()->send<event_type::character_dies>( sw.u.getID() );
        wr.events()->send<event_type::avatar_dies>();
    }
    if( sw.uquit == QUIT_WATCH ) {
        // deny player movement and dodging
        sw.u.set_moves( 0 );
        // prevent pain from updating
        sw.u.set_pain( 0 );
        // prevent dodging
        ccb::domains::character::set_dodges_left( sw.u,  0 );
        return false;
    }
    if( sw.uquit == QUIT_DIED ) {
        if( sw.u.body_state().in_vehicle ) {
            ccb::domains::maps::unboard_vehicle( here,  sw.u.pos_bub() );
        }
        ccb::domains::character::place_corpse( sw.u,  &here );
        return true;
    }
    if( sw.uquit == QUIT_SUICIDE ) {
        bury_screen( wr );
        if( sw.u.body_state().in_vehicle ) {
            ccb::domains::maps::unboard_vehicle( here,  sw.u.pos_bub() );
        }
        return true;
    }
    if( sw.uquit != QUIT_NO ) {
        return true;
    }
    // is_dead_state() already checks hp_torso && hp_head, no need to for loop it
    if( sw.u.is_dead_state() ) {
        ccb::sim::scripting::domain_script_port( &wr ).dispatch_avatar_fatal( sw.u,
                sw.u.get_killer() );
        if( !sw.u.is_dead_state() ) {
            return false;
        }
        bury_screen( wr );
        ccb::sim::scripting::domain_script_port( &wr ).notify_avatar_death( sw.u );
        ccb::sim::messages::deactivate( &wr );
        if( options_manager::get_option<std::string>( wr.options(),  "DEATHCAM" ) == "always" ) {
            sw.uquit = QUIT_WATCH;
        } else if( options_manager::get_option<std::string>( wr.options(),  "DEATHCAM" ) == "ask" ) {
            sw.uquit = ccb::sim::prompts::confirm_gameplay_yn( "game::deathcam",
                       _( "Watch the last moments of your life…?" ) ) ?
                       QUIT_WATCH : QUIT_DIED;
        } else if( options_manager::get_option<std::string>( wr.options(),
                   "DEATHCAM" ) == "never" ) {
            sw.uquit = QUIT_DIED;
        } else {
            // Something funky happened here, just die.
            dbg( D_ERROR ) << "no deathcam option given to options, defaulting to QUIT_DIED";
            sw.uquit = QUIT_DIED;
        }
        return is_game_over( wr );
    }
    return false;
}

void bury_screen( const ccb::sim::WorldRuntime &wr )
{
    const ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    end_screen_data new_instance;
    const std::string last_words =
        ccb::sim::prompts::show_end_screen_ui( new_instance, true );
    const bool is_suicide = sw.uquit == QUIT_SUICIDE;
    wr.events()->send<event_type::game_avatar_death>( sw.u.getID(),
            sw.u.identity().name, is_suicide,
            last_words );

    sfx::do_player_death_hurt( sw.u, true );
    sfx::fade_audio_group( sfx::group::weather, 2000 );
    sfx::fade_audio_group( sfx::group::time_of_day, 2000 );
    sfx::fade_audio_group( sfx::group::context_themes, 2000 );
    sfx::fade_audio_group( sfx::group::low_stamina, 2000 );
}

void death_screen( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    sw.gamemode->game_over( &wr );
    ccb::sim::messages::display( &wr );
    diary *const av_diary = ccb::domains::character::get_avatar_diary( sw.u );
    bool open_diary = false;
    if( wr.choice_session() != nullptr ) {
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    &wr, ccb::protocol::ChoiceSpec::confirm(
                        "diary::death_entry", _( "Open diary for the last time?" ), false ) );
        if( ans == nullptr && ccb::sim::active_choice_session( &wr ) != nullptr &&
            ccb::sim::active_choice_session( &wr )->has_pending_choice() ) {
            return;
        }
        open_diary = ans != nullptr && ans->confirmed;
    } else {
        open_diary = ccb::sim::prompts::confirm_gameplay_yn(
                         "diary::death_entry", _( "Open diary for the last time?" ) );
    }
    if( open_diary ) {
        ccb::sim::prompts::show_diary_ui( av_diary );
    }
    av_diary->export_death_entry( &wr );
    ccb::sim::prompts::show_scores_ui();
    disp_NPC_epilogues( wr );
    display_faction_epilogues( wr );
}

// A timestamp that can be used to make unique file names
// Date format is a somewhat ISO-8601 compliant local time date (except we use '-' instead of ':' probably because of Windows file name rules).
// XXX: removed the timezone suffix due to an mxe bug
// See: https://github.com/mxe/mxe/issues/2749
std::string timestamp_now()
{
    std::time_t time = std::time( nullptr );
    std::stringstream date_buffer;
    date_buffer << std::put_time( std::localtime( &time ), "%Y-%m-%dT%H-%M-%S" );
    return date_buffer.str();
}

void update_unique_npc_location( ccb::sim::WorldRuntime &wr, const std::string &id,
                                 point_abs_om loc )
{
    ccb::internal::game_split::sim_world_ref( wr ).unique_npcs[id] = loc;
}

point_abs_om get_unique_npc_location( ccb::sim::WorldRuntime &wr, const std::string &id )
{
    if( unique_npc_exists( wr, id ) ) {
        return ccb::internal::game_split::sim_world_ref( wr ).unique_npcs[id];
    } else {
        debugmsg( "Tried to find npc %s which doesn't exist.", id );
        return point_abs_om();
    }
}

bool unique_npc_exists( ccb::sim::WorldRuntime &wr, const std::string &id )
{
    return ccb::internal::game_split::sim_world_ref( wr ).unique_npcs.count( id ) > 0;
}

void unique_npc_despawn( ccb::sim::WorldRuntime &wr, const std::string &id )
{
    ccb::internal::game_split::sim_world_ref( wr ).unique_npcs.erase( id );
}

void start_calendar( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    const time_point cataclysm_start = sw.scen->start_of_cataclysm();
    const time_point game_start = sw.scen->start_of_game();
    calendar::set_start_of_cataclysm( wr, cataclysm_start );
    calendar::set_start_of_game( wr, game_start );
    calendar::set_now( wr, game_start );
    calendar::set_initial_season( wr, static_cast<season_type>( ( to_days<int>( game_start -
                                  calendar::turn_zero ) / options_manager::get_option<int>( wr.options(),
                                          "SEASON_LENGTH" ) ) % season_type::NUM_SEASONS ) );
}

overmap &get_cur_om( const ccb::sim::WorldRuntime &wr )
{
    map &here = wr.current_map();

    // The player is located in the middle submap of the map.
    const tripoint_abs_sm sm = here.get_abs_sub() + tripoint( HALF_MAPSIZE, HALF_MAPSIZE, 0 );
    const tripoint_abs_om pos_om = project_to<coords::om>( sm );
    return wr.overmaps()->get( pos_om.xy() );
}

} // namespace ccb::domains::game
