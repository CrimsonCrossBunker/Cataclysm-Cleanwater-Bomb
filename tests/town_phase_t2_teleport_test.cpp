#include <atomic>
#include <chrono>
#include <optional>
#include <thread>

#include "avatar.h"
#include "cata_catch.h"
#include "domains/game/gamemode.h"
#include "domains/game/sim_world.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapbuffer.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/sounds.h"
#include "domains/worldgen/weather.h"
#include "game.h"
#include "legacy_frontends/input/pending_teleport.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "map_helpers_tests.h"
#include "options_helpers.h"
#include "player_helpers.h"
#include "session/sim_thread_runner.h"
#include "sim/session/sim_ui_marshal_port.h"

namespace
{

void setup_clean_test_world()
{
    sounds::reset_sounds( g->runtime() );
    sounds::reset_markers( g->runtime() );
    g->clear_zombies();
    clear_vehicles();
    clear_avatar();
    clear_map_without_vision();
    set_time( calendar::turn_zero + 12_hours );
    get_weather().forced_temperature = 20_C;
    get_weather().windspeed = 0;
    g->sim_world().safe_mode = SAFE_MODE_OFF;
    g->sim_world().new_game = false;
    if( !g->sim_world().gamemode ) {
        g->sim_world().gamemode = std::make_unique<special_game>();
    }
}

} // namespace

TEST_CASE( "town_phase_t2_teleport_decouples_from_ui_sync_and_publishes_progress",
           "[town][t2][teleport]" )
{
    const restore_on_out_of_scope restore_turn( calendar::turn );
    const override_option no_autosave( "AUTOSAVE", "false" );
    const on_out_of_scope cleanup( []() {
        ccb::legacy_frontends::consume_pending_overmap_teleport();
        ccb::sim::session::set_loading_progress( false, 0, 0, {} );
        setup_clean_test_world();
        MAPBUFFER.clear();
        clear_overmaps();
    } );

    setup_clean_test_world();
    MAPBUFFER.clear();
    clear_overmaps();
    ccb::legacy_frontends::consume_pending_overmap_teleport();

    const tripoint_abs_omt tp_dest( 340, 340, 0 );
    std::atomic<bool> observed_active_progress{ false };
    std::atomic<bool> sync_inside_marshal{ false };
    std::atomic<int> completed_total_observed{ 0 };

    // Normal idle state must report inactive loading progress cleanly.
    CHECK( !ccb::sim::session::read_loading_progress().active );
    CHECK( !ccb::sim::session::is_in_sim_ui_sync_call() );

    const ccb::session::SimThreadStats stats = ccb::session::run_with_sim_thread(
    [&]() {
        ccb::sim::session::marshal_to_ui_if_on_sim( [&]() {
            sync_inside_marshal.store( ccb::sim::session::is_in_sim_ui_sync_call(),
                                       std::memory_order_release );
            ccb::legacy_frontends::execute_or_queue_overmap_teleport( *g, tp_dest, true, true );
        } );
        REQUIRE( !ccb::sim::session::is_in_sim_ui_sync_call() );
        const auto pending = ccb::legacy_frontends::consume_pending_overmap_teleport();
        REQUIRE( pending.has_value() );
        CHECK( pending->dest == tp_dest );
        g->place_player_overmap( pending->dest, pending->force, pending->auto_safe );
    },
    [&]( bool & rendered ) {
        const auto prog = ccb::sim::session::read_loading_progress();
        if( prog.active ) {
            observed_active_progress.store( true, std::memory_order_release );
            if( prog.total > 0 ) {
                completed_total_observed.store( prog.total, std::memory_order_release );
            }
        }
        std::this_thread::sleep_for( std::chrono::milliseconds( 4 ) );
        rendered = true;
    },
    std::chrono::microseconds( 16667 ) );

    CHECK( sync_inside_marshal.load( std::memory_order_acquire ) );
    CHECK( stats.ui_sync_call_max_us < 50000 );
    CHECK( stats.ui_frames_while_sim_busy > 0 );
    CHECK( observed_active_progress.load( std::memory_order_acquire ) );
    CHECK( completed_total_observed.load( std::memory_order_acquire ) == MAPSIZE );
    CHECK( !ccb::sim::session::read_loading_progress().active );
    CHECK( get_player_character().pos_abs_omt().xy() == tp_dest.xy() );

    // Clearing a queued teleport (e.g. on quit or death) discards it cleanly.
    ccb::legacy_frontends::queue_pending_overmap_teleport(
        ccb::legacy_frontends::PendingOvermapTeleport{ tripoint_abs_omt( 350, 350, 0 ), true, true } );
    ccb::legacy_frontends::clear_pending_overmap_teleport();
    CHECK_FALSE( ccb::legacy_frontends::consume_pending_overmap_teleport().has_value() );
}
