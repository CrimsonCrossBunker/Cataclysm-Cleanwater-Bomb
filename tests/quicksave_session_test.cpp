#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <string>
#include <system_error>
#include <vector>

#include "cata_catch.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/player_session_state.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/game/game_io_internal.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"
#include "domains/game/worldfactory.h"
#include "domains/map/clzones.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/mapbuffer.h"
#include "domains/npc/faction.h"
#include "domains/savegame/async_save_writer.h"
#include "domains/savegame/save_snapshot.h"
#include "domains/savegame/savegame.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/systems/event_subscriber.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "domains/systems/rng.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_structures.h"
#include "domains/worldgen/plant_climate.h"
#include "domains/worldgen/weather.h"
#include "game.h"
#include "legacy_frontends/avatar.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "map_helpers_tests.h"
#include "options_helpers.h"
#include "player_helpers.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_queue.h"

namespace
{
struct save_observer : event_subscriber {
    using event_subscriber::notify;
    void notify( const cata::event &e ) override {
        if( e.type() == event_type::game_save ) {
            ++saves;
        }
    }
    int saves = 0;
};
} // namespace

TEST_CASE( "quicksave_ignores_a_session_still_loading", "[save][regression]" )
{
    REQUIRE( world_generator != nullptr );
    REQUIRE( world_generator->current_world != nullptr );
    restore_on_out_of_scope restore_saves( world_generator->current_world->world_saves );
    world_generator->current_world->world_saves.clear();
    restore_on_out_of_scope restore_should_draw( g->should_draw );
    restore_on_out_of_scope restore_quit( g->sim_world().uquit );
    restore_on_out_of_scope restore_new_game( g->sim_world().new_game );
    restore_on_out_of_scope restore_checkpoint( g->sim_world().dimension_checkpoint_pending );
    g->sim_world().dimension_checkpoint_pending = GENERATE( false, true );
    const bool pending = g->sim_world().dimension_checkpoint_pending;
    g->should_draw = true;
    g->sim_world().uquit = QUIT_NO;
    g->sim_world().new_game = true;
    save_observer observer;
    get_event_bus().subscribe( &observer );
    CHECK( capture_debugmsg_during( []() {
        g->quicksave();
    } ).empty() );
    CHECK( observer.saves == 0 );
    CHECK( g->sim_world().dimension_checkpoint_pending == pending );
    CHECK( world_generator->current_world->world_saves.empty() );
}

namespace
{
struct checkpoint_save_started {};

struct stop_checkpoint_before_writing : event_subscriber {
    using event_subscriber::notify;
    void notify( const cata::event &e ) override {
        if( e.type() == event_type::game_save ) {
            throw checkpoint_save_started{};
        }
    }
};
} // namespace

TEST_CASE( "dimension_checkpoint_ignores_periodic_autosave_settings", "[save][dimension]" )
{
    clear_avatar();
    REQUIRE( world_generator != nullptr );
    REQUIRE( world_generator->current_world != nullptr );
    const override_option autosave( "AUTOSAVE", "false" );
    restore_on_out_of_scope restore_should_draw( g->should_draw );
    restore_on_out_of_scope restore_quit( g->sim_world().uquit );
    restore_on_out_of_scope restore_new_game( g->sim_world().new_game );
    restore_on_out_of_scope restore_checkpoint( g->sim_world().dimension_checkpoint_pending );
    g->should_draw = true;
    g->sim_world().uquit = QUIT_NO;
    g->sim_world().new_game = false;
    g->sim_world().dimension_checkpoint_pending = true;
    // Stop at the save event, before any test-world files are written. This
    // also verifies that an interrupted checkpoint remains pending for retry.
    stop_checkpoint_before_writing observer;
    get_event_bus().subscribe( &observer );
    REQUIRE_THROWS_AS( g->save_pending_dimension_checkpoint(), checkpoint_save_started );
    CHECK( g->sim_world().dimension_checkpoint_pending );

    g->sim_world().new_game = true;
    CHECK_NOTHROW( g->save_pending_dimension_checkpoint() );
    CHECK( g->sim_world().dimension_checkpoint_pending );
}

TEST_CASE( "dimension_rollback_restores_the_last_complete_world_save", "[save][dimension]" )
{
    const std::filesystem::path temporary_root = std::filesystem::temp_directory_path();
    std::filesystem::path world_root;
    std::error_code ec;
    for( int i = 0; i < 100; ++i ) {
        const std::filesystem::path candidate = temporary_root /
                                                std::filesystem::u8path( "ccb-dimension-rollback-test-存档-" + std::to_string( i ) );
        if( std::filesystem::create_directory( candidate, ec ) ) {
            world_root = candidate;
            break;
        }
        REQUIRE( ( !ec || ec == std::errc::file_exists ) );
        ec.clear();
    }
    REQUIRE_FALSE( world_root.empty() );
    on_out_of_scope cleanup( [&world_root]() {
        std::error_code remove_error;
        std::filesystem::remove_all( world_root, remove_error );
    } );
    const cata_path world_dir( cata_path::root_path::unknown, world_root );
    const std::filesystem::path character_file = world_root /
            std::filesystem::u8path( "character.sav" );
    const std::filesystem::path map_dir = world_root / std::filesystem::u8path( "maps" );
    REQUIRE( std::filesystem::create_directory( map_dir ) );
    const std::filesystem::path map_file = map_dir / std::filesystem::u8path( "submap" );

    auto write_state = [&]( const std::string & value ) {
        std::ofstream( character_file ) << value;
        std::ofstream( map_file ) << value;
    };
    auto read_state = []( const std::filesystem::path & path ) {
        std::ifstream input( path );
        std::string value;
        input >> value;
        return value;
    };

    write_state( "manual" );
    CHECK_FALSE( save_snapshot::begin_dimension_transition( world_dir ) );
    REQUIRE( save_snapshot::make_dimension_rollback( world_dir, "survivor", 1 ) );
    REQUIRE( save_snapshot::begin_dimension_transition( world_dir ) );
    // Source maps and the character save are separate writes. A crash between
    // them must never load the old position in the new dimension's world.
    std::ofstream( character_file ) << "destination";
    std::ofstream( map_file ) << "partial";
    REQUIRE( save_snapshot::dimension_transition_pending( world_dir ) );
    REQUIRE( save_snapshot::recover_dimension_transition( world_dir ) );
    CHECK( read_state( character_file ) == "manual" );
    CHECK( read_state( map_file ) == "manual" );
    CHECK_FALSE( save_snapshot::dimension_transition_pending( world_dir ) );

    // The restore itself can be interrupted after moving the marker into its
    // backup directory. A new process must still detect that pending trip.
    REQUIRE( save_snapshot::begin_dimension_transition( world_dir ) );
    const std::filesystem::path backup_dir = world_root /
            std::filesystem::u8path( ".snapshot_restore_backup" );
    REQUIRE( std::filesystem::create_directory( backup_dir ) );
    std::filesystem::rename( world_root / std::filesystem::u8path( ".ccb-dimension-transition" ),
                             backup_dir / std::filesystem::u8path( ".ccb-dimension-transition" ) );
    write_state( "interrupted_restore" );
    REQUIRE( save_snapshot::dimension_transition_pending( world_dir ) );
    REQUIRE( save_snapshot::recover_dimension_transition( world_dir ) );
    CHECK( read_state( character_file ) == "manual" );
    CHECK_FALSE( std::filesystem::exists( backup_dir ) );

    REQUIRE( save_snapshot::begin_dimension_transition( world_dir ) );
    write_state( "interrupted_restore" );
    REQUIRE( save_snapshot::restore_dimension_rollback( world_dir ) );
    CHECK( std::filesystem::exists( world_root /
                                    std::filesystem::u8path( ".ccb-dimension-transition" ) ) );
    REQUIRE( save_snapshot::recover_dimension_transition( world_dir ) );
    CHECK_FALSE( save_snapshot::dimension_transition_pending( world_dir ) );

    REQUIRE( save_snapshot::begin_dimension_transition( world_dir ) );
    write_state( "checkpoint" );
    REQUIRE( save_snapshot::finish_dimension_transition( world_dir ) );
    REQUIRE( save_snapshot::recover_dimension_transition( world_dir ) );
    CHECK( read_state( character_file ) == "checkpoint" );
    CHECK( read_state( map_file ) == "checkpoint" );
    CHECK( save_snapshot::dimension_rollback_exists( world_dir ) );
    REQUIRE( save_snapshot::restore_dimension_rollback( world_dir ) );
    CHECK( read_state( character_file ) == "manual" );
    CHECK( read_state( map_file ) == "manual" );
    CHECK( save_snapshot::dimension_rollback_exists( world_dir ) );

    REQUIRE( save_snapshot::delete_dimension_rollback( world_dir ) );
    CHECK_FALSE( save_snapshot::dimension_rollback_exists( world_dir ) );

    REQUIRE( save_snapshot::make_dimension_rollback( world_dir, "survivor", 1 ) );
    write_state( "new" );
    REQUIRE( save_snapshot::make_snapshot( world_dir, "chosen", "survivor", 2 ) );
    REQUIRE( save_snapshot::restore_snapshot( world_dir, "chosen" ) );
    CHECK( read_state( character_file ) == "new" );
    CHECK( read_state( map_file ) == "new" );
    CHECK_FALSE( save_snapshot::dimension_rollback_exists( world_dir ) );

    // Transient *.tmp files must be skipped by dimension rollback snapshots.
    const std::filesystem::path tmp_file = world_root / std::filesystem::u8path( "pending.tmp" );
    std::ofstream( tmp_file ) << "partial";
    REQUIRE( save_snapshot::make_dimension_rollback( world_dir, "survivor", 3 ) );
    std::filesystem::remove( tmp_file );
    write_state( "after_clear" );
    REQUIRE( save_snapshot::restore_dimension_rollback( world_dir ) );
    CHECK( read_state( character_file ) == "new" );
    CHECK_FALSE( std::filesystem::exists( tmp_file ) );
}

namespace
{

struct isolated_dimension_load_world {
    std::filesystem::path root;
    std::string old_savedir;
    WORLD *old_world = nullptr;
    std::string old_last_world;
    std::string old_last_character;
    std::string world_name;
    WORLD *world = nullptr;
    time_point old_turn = calendar::turn;
    bool old_eternal_season = calendar::eternal_season( &g->runtime() );
    time_duration old_season_length = calendar::season_length( &g->runtime() );
    time_point old_start_cat = calendar::start_of_cataclysm_for( &g->runtime() );
    time_point old_start_game = calendar::start_of_game_for( &g->runtime() );
    season_type old_initial_season = calendar::initial_season_for( &g->runtime() );
    unsigned int old_seed = g->get_seed();
    bool old_na = g->sim_world().north_america_world;
    std::optional<point_abs_ms> old_climate_origin = get_weather().climate_origin;
    std::optional<units::temperature> old_forced_temp = get_weather().forced_temperature;
    overmap_global_state old_om_state = overmap_buffer.global_state;
    restore_on_out_of_scope<time_point> restore_turn{ calendar::turn };
    restore_on_out_of_scope<cata_default_random_engine> restore_rng{ rng_get_engine() };
    restore_on_out_of_scope<quit_status> restore_quit{ g->sim_world().uquit };
    restore_on_out_of_scope<bool> restore_new_game{ g->sim_world().new_game };
    restore_on_out_of_scope<bool> restore_should_draw{ g->should_draw };

    explicit isolated_dimension_load_world( const std::string &prefix )
        : old_savedir( PATH_INFO::savedir() )
        , old_world( world_generator->current_world )
        , old_last_world( world_generator->last_world_name )
        , old_last_character( world_generator->last_character_name )
        , world_name( prefix ) {
        REQUIRE( world_generator != nullptr );
        REQUIRE( old_world != nullptr );
        const std::filesystem::path temp_base = std::filesystem::temp_directory_path();
        std::error_code ec;
        for( int i = 0; i < 1000; ++i ) {
            const std::filesystem::path candidate =
                temp_base / std::filesystem::u8path( "ccb-" + prefix + "-" + std::to_string( i ) );
            if( std::filesystem::create_directory( candidate, ec ) ) {
                root = candidate;
                break;
            }
            ec.clear();
        }
        REQUIRE_FALSE( root.empty() );
        cata_mp::mp_on_world_exit();
        PATH_INFO::set_savedir( root.generic_u8string() + "/" );
        world = world_generator->make_new_world( world_name, old_world->active_mod_order );
        REQUIRE( world != nullptr );
        world_generator->set_active_world( world );

        clear_overmaps();
        clear_avatar();
        clear_map_without_vision();
        clear_npcs();
        get_creature_tracker().clear();
        g->sim_world().uquit = QUIT_NO;
        g->sim_world().new_game = false;
        g->should_draw = true;
    }

    ~isolated_dimension_load_world() {
        ( void )ccb::domains::savegame::flush_async_saves( &g->runtime() );
        cata_mp::mp_on_world_exit();
        cata_mp::get_mp_queue().clear();
        ccb::domains::character::clear_turn_tasks( get_avatar() );
        world_generator->set_active_world( old_world );
        if( !world_name.empty() && world_generator->has_world( world_name ) ) {
            world_generator->remove_world( world_name );
        }
        PATH_INFO::set_savedir( old_savedir );
        world_generator->last_world_name = old_last_world;
        world_generator->last_character_name = old_last_character;

        calendar::turn = old_turn;
        g->reset_game_state();
        calendar::set_eternal_season( g->runtime(), old_eternal_season );
        calendar::set_season_length( g->runtime(), to_days<int>( old_season_length ) );
        calendar::set_start_of_cataclysm( g->runtime(), old_start_cat );
        calendar::set_start_of_game( g->runtime(), old_start_game );
        calendar::set_initial_season( g->runtime(), old_initial_season );
        g->set_seed( old_seed );
        g->sim_world().north_america_world = old_na;
        overmap_buffer.clear();
        MAPBUFFER.clear();
        overmap_buffer.global_state = old_om_state;
        overmap_buffer.init_region_layout();
        get_map() = map();
        get_map().bind_world( &g->runtime() );
        overmap_special_batch empty_specials( point_abs_om{} );
        overmap_buffer.create_custom_overmap( point_abs_om{}, empty_specials );
        get_map().load( tripoint_abs_sm::zero, false );
        g->sim_world().faction_manager_ptr->create_if_needed();
        get_avatar() = avatar();
        get_avatar().bind_world( &g->runtime() );
        ccb::legacy_frontends::create_avatar( get_avatar(), character_type::NOW );
        ccb::domains::character::setID( get_avatar(), g->assign_npc_id(), false );
        clear_avatar();
        ccb::domains::character::ensure_player_id( get_avatar() );
        g->bind_local_player_control();
        clear_map_without_vision();
        g->reset_light_level();
        get_weather().climate_origin = old_climate_origin;
        get_weather().forced_temperature = old_forced_temp;
        get_weather().weather_id = WEATHER_CLEAR;
        get_weather().weather_override = WEATHER_NULL;
        get_weather().clear_temp_cache();
        get_weather().update_solar_location();
        get_weather().update_weather();
        clear_plant_climate_cache( &g->runtime() );
        ccb::domains::maps::build_map_cache( get_map(), 0, false );
        ccb::domains::character::recalc_sight_limits( get_avatar() );
        clear_npcs();
        get_creature_tracker().clear();
        get_zone_manager().clear();
        std::error_code ec;
        std::filesystem::remove_all( root, ec );
    }
};

} // namespace

TEST_CASE( "main_menu_load_after_unsaved_dimension_travel_restores_manual_save",
           "[save][dimension][regression]" )
{
    isolated_dimension_load_world env( "dim_main_menu_rollback" );
    const furn_str_id furn_rubble( "f_rubble" );
    const furn_str_id furn_none = furn_str_id::NULL_ID();
    const std::string save_id = "dim_rollback_survivor";
    const save_t save_file = save_t::from_save_id( save_id );
    const cata_path world_dir = env.world->folder_path();

    avatar &you = get_avatar();
    ccb::domains::character::set_save_id( you, save_id );
    you.set_str_base( 11 );
    const tripoint_bub_ms marker_bub = you.pos_bub() + tripoint_rel_ms::east;
    const tripoint_abs_ms marker_abs = get_map().get_abs( marker_bub );
    get_map().furn_set( marker_bub, furn_rubble );
    g->sim_world().moves_since_last_save = 2;

    REQUIRE( capture_debugmsg_during( [&]() {
        ccb::domains::game::quicksave( g->runtime(), false );
    } ).empty() );
    REQUIRE( ccb::domains::savegame::flush_async_saves( &g->runtime() ) );
    ccb::internal::game_io_split::poll_async_save_completion( g->runtime() );
    REQUIRE_FALSE( save_snapshot::dimension_rollback_exists( world_dir ) );

    // Simulate dimension travel writing its mandatory post-travel safety checkpoint
    // plus a periodic/background automatic save, without any player manual save.
    ccb::domains::game::ensure_dimension_rollback_snapshot( g->runtime() );
    REQUIRE( save_snapshot::dimension_rollback_exists( world_dir ) );
    REQUIRE( save_snapshot::begin_dimension_transition( world_dir ) );
    you.set_str_base( 17 );
    get_map().furn_set( get_map().get_bub( marker_abs ), furn_none );
    g->sim_world().dimension_checkpoint_pending = true;
    ccb::domains::game::save_pending_dimension_checkpoint( g->runtime() );
    REQUIRE_FALSE( g->sim_world().dimension_checkpoint_pending );
    REQUIRE_FALSE( save_snapshot::dimension_transition_pending( world_dir ) );
    REQUIRE( save_snapshot::dimension_rollback_exists( world_dir ) );

    g->sim_world().moves_since_last_save = 3;
    ccb::domains::game::quicksave( g->runtime(), true );
    REQUIRE( ccb::domains::savegame::flush_async_saves( &g->runtime() ) );
    ccb::internal::game_io_split::poll_async_save_completion( g->runtime() );
    REQUIRE( save_snapshot::dimension_rollback_exists( world_dir ) );

    // Quit without saving to main menu and re-enter via main-menu load():
    // must restore the pre-travel manual save (character + map) consistently with quickload.
    g->reset_game_state();
    REQUIRE( capture_debugmsg_during( [&]() {
        REQUIRE( g->load( save_file ) );
    } ).empty() );
    CHECK( get_avatar().get_str_base() == 11 );
    CHECK( get_map().furn( get_map().get_bub( marker_abs ) ) == furn_rubble.id() );
    CHECK_FALSE( save_snapshot::dimension_rollback_exists( world_dir ) );

    // If the player explicitly performs a manual save after dimension travel,
    // main-menu load() must load the new post-travel manual save.
    g->sim_world().new_game = false;
    g->should_draw = true;
    ccb::domains::game::ensure_dimension_rollback_snapshot( g->runtime() );
    REQUIRE( save_snapshot::dimension_rollback_exists( world_dir ) );
    REQUIRE( save_snapshot::begin_dimension_transition( world_dir ) );
    get_avatar().set_str_base( 19 );
    get_map().furn_set( get_map().get_bub( marker_abs ), furn_none );
    g->sim_world().dimension_checkpoint_pending = true;
    ccb::domains::game::save_pending_dimension_checkpoint( g->runtime() );
    REQUIRE( save_snapshot::dimension_rollback_exists( world_dir ) );

    g->sim_world().moves_since_last_save = 2;
    ccb::domains::game::quicksave( g->runtime(), false );
    REQUIRE( ccb::domains::savegame::flush_async_saves( &g->runtime() ) );
    ccb::internal::game_io_split::poll_async_save_completion( g->runtime() );
    REQUIRE_FALSE( save_snapshot::dimension_rollback_exists( world_dir ) );

    g->reset_game_state();
    REQUIRE( capture_debugmsg_during( [&]() {
        REQUIRE( g->load( save_file ) );
    } ).empty() );
    CHECK( get_avatar().get_str_base() == 19 );
    CHECK( get_map().furn( get_map().get_bub( marker_abs ) ) == furn_none.id() );
}
