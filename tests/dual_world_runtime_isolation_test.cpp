#include <cstdint>
#include <string>
#include <vector>

#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/combat/explosion.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "sim/world/content_database.h"
#include "sim/world/sim_config.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/sounds.h"

TEST_CASE( "dual_world_runtime_100_turn_interleaved_isolation_and_parity", "[sim][world_runtime]" )
{
    ccb::sim::ContentDatabase content_db;
    ccb::sim::SimConfig sim_cfg;

    auto make_world = [&]( std::uint64_t seed, int season_len, int winddir, bool night_mode ) {
        ccb::sim::WorldRuntime rt =
            ccb::sim::WorldRuntime::create_standalone( content_db, sim_cfg, seed );
        calendar::set_start_of_cataclysm( rt, calendar::turn_zero );
        calendar::set_start_of_game( rt, calendar::turn_zero + 1_hours );
        calendar::set_season_length( rt, season_len );
        calendar::set_eternal_night( rt, night_mode );
        rt.transient_state().current_winddir = winddir;
        rt.distractions().distraction_noise = !night_mode;
        return rt;
    };

    ccb::sim::WorldRuntime w_alpha = make_world( 101010ULL, 14, 90, true );
    ccb::sim::WorldRuntime w_beta = make_world( 202020ULL, 91, 270, false );
    ccb::sim::WorldRuntime w_alpha_parity = make_world( 101010ULL, 14, 90, true );

    const auto make_hooks = []( int uid_tag ) {
        ccb::sim::TurnPhaseHooks hooks;
        hooks.on_advance_clock = []( ccb::sim::WorldRuntime & rt ) {
            calendar::advance( rt, 1_turns );
        };
        hooks.on_pre_turn_systems = []( ccb::sim::WorldRuntime & rt ) {
            get_craft_reservations( rt ).note_search_expansion();
        };
        hooks.on_actor_turns = [uid_tag]( ccb::sim::WorldRuntime & rt ) {
            if( rt.clock().current_turn() % 5 == 0 ) {
                craft_reservation_index::record rec;
                rec.craft_uid = uid_tag * 1000 + rt.clock().current_turn();
                rec.expires_at = calendar::now( rt ) + 10_turns;
                rec.provider_item_uids.push_back( rec.craft_uid + 1 );
                get_craft_reservations( rt ).set( rec );
            }
        };
        hooks.on_world_systems = []( ccb::sim::WorldRuntime & rt ) {
            ( void )rng( &rt, 1, 100 );
            ( void )sounds::get_footstep_markers( rt );
            ( void )explosion_handler::explosion_processing_active( &rt );
        };
        hooks.on_post_turn_commit = []( ccb::sim::WorldRuntime & rt ) {
            get_craft_reservations( rt ).sweep_expired_records();
            rt.increment_user_action_counter();
        };
        return hooks;
    };

    const ccb::sim::TurnPhaseHooks alpha_hooks = make_hooks( 1 );
    const ccb::sim::TurnPhaseHooks beta_hooks = make_hooks( 2 );

    for( int i = 0; i < 100; ++i ) {
        w_alpha.turn_scheduler().execute_turn( w_alpha, alpha_hooks );
        w_beta.turn_scheduler().execute_turn( w_beta, beta_hooks );
        w_alpha_parity.turn_scheduler().execute_turn( w_alpha_parity, alpha_hooks );
    }

    CHECK( w_alpha.turn_scheduler().turns_completed() == 100 );
    CHECK( w_beta.turn_scheduler().turns_completed() == 100 );
    CHECK( w_alpha.clock().current_turn() == 100 );
    CHECK( w_beta.clock().current_turn() == 100 );
    CHECK( calendar::season_length( &w_alpha ) == time_duration::from_days( 14 ) );
    CHECK( calendar::season_length( &w_beta ) == time_duration::from_days( 91 ) );
    CHECK( calendar::eternal_night( &w_alpha ) );
    CHECK_FALSE( calendar::eternal_night( &w_beta ) );
    CHECK_FALSE( w_alpha.distractions().distraction_noise );
    CHECK( w_beta.distractions().distraction_noise );
    CHECK( w_alpha.transient_state().current_winddir == 90 );
    CHECK( w_beta.transient_state().current_winddir == 270 );
    CHECK_FALSE( get_craft_reservations( w_alpha ).is_reserved_uid( 2100 + 1 ) );
    CHECK( get_craft_reservations( w_beta ).is_reserved_uid( 2100 + 1 ) );
    CHECK( get_craft_reservations( w_alpha ).is_reserved_uid( 1100 + 1 ) );
    CHECK_FALSE( get_craft_reservations( w_beta ).is_reserved_uid( 1100 + 1 ) );

    CHECK( calendar::now( w_alpha ) == calendar::now( w_alpha_parity ) );
    CHECK( calendar::start_of_game_for( w_alpha ) == calendar::start_of_game_for( w_alpha_parity ) );
    CHECK( calendar::season_length( &w_alpha ) == calendar::season_length( &w_alpha_parity ) );
    CHECK( w_alpha.turn_scheduler().turns_completed() ==
           w_alpha_parity.turn_scheduler().turns_completed() );
    CHECK( w_alpha.turn_scheduler().last_phases_mask() ==
           w_alpha_parity.turn_scheduler().last_phases_mask() );
    CHECK( w_alpha.rng_engine() == w_alpha_parity.rng_engine() );
    CHECK( rng( &w_alpha, 1, 10000 ) == rng( &w_alpha_parity, 1, 10000 ) );
    CHECK( get_craft_reservations( w_alpha ).generation() ==
           get_craft_reservations( w_alpha_parity ).generation() );
    CHECK( craft_reservation::search_expansions_total( &w_alpha ) ==
           craft_reservation::search_expansions_total( &w_alpha_parity ) );
}
