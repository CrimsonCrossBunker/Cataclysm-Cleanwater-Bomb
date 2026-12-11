#include <cstdint>
#include <string>
#include <vector>

#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/combat/explosion.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "sim/world/choice_session.h"
#include "sim/world/command_dispatcher.h"
#include "sim/world/content_database.h"
#include "sim/world/sim_config.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/sounds.h"

TEST_CASE( "dual_world_runtime_100_turn_interleaved_isolation_and_parity", "[sim][world_runtime]" )
{
    ccb::sim::ContentDatabase content_db;
    ccb::sim::SimConfig sim_cfg;

    auto init_world = []( ccb::sim::WorldRuntime &rt, int season_len, int winddir, bool night_mode,
    const std::string &sec_lang ) {
        calendar::set_start_of_cataclysm( rt, calendar::turn_zero );
        calendar::set_start_of_game( rt, calendar::turn_zero + 1_hours );
        calendar::set_season_length( rt, season_len );
        calendar::set_eternal_night( rt, night_mode );
        rt.transient_state().current_winddir = winddir;
        rt.transient_state().secondary_lang = sec_lang;
        rt.distractions().distraction_noise = !night_mode;
        sounds::reset_sounds( rt );
        sounds::reset_markers( rt );
    };

    ccb::sim::WorldRuntime w_alpha =
        ccb::sim::WorldRuntime::create_standalone( content_db, sim_cfg, 101010ULL );
    init_world( w_alpha, 14, 90, true, "en" );
    ccb::sim::WorldRuntime w_beta =
        ccb::sim::WorldRuntime::create_standalone( content_db, sim_cfg, 202020ULL );
    init_world( w_beta, 91, 270, false, "fr" );
    ccb::sim::WorldRuntime w_alpha_parity =
        ccb::sim::WorldRuntime::create_standalone( content_db, sim_cfg, 101010ULL );
    init_world( w_alpha_parity, 14, 90, true, "en" );

    auto register_wait_cmd = []( ccb::sim::WorldRuntime & rt ) {
        rt.commands().register_handler<ccb::protocol::WaitCmd>(
            []( ccb::sim::WorldRuntime & world, ccb::sim::WorldMutationLog & log,
                const ccb::protocol::WorldCommand & cmd,
        const ccb::protocol::WaitCmd & wait_cmd ) -> ccb::protocol::CommandResult {
            const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active(
                &world,
                ccb::protocol::ChoiceSpec::confirm( "dual_wait", "Confirm dual wait" ) );
            if( ans == nullptr ) {
                return ccb::protocol::CommandResult::need_choice(
                    ccb::protocol::ChoiceSpec::confirm( "dual_wait", "Confirm dual wait" ) );
            }
            if( ans->cancelled || !ans->confirmed ) {
                return ccb::protocol::CommandResult::rejected( "cancelled", "Cancelled" );
            }
            world.transient_state().current_winddir += wait_cmd.moves;
            log.emit( ccb::sim::DomainEvent{
                cmd.sequence,
                world.clock().current_turn(),
                ccb::sim::DomainEventKind::custom,
                cmd.actor.entity,
                {},
                {},
                {},
                "dual_wait_step",
                wait_cmd.moves,
                {}
            } );
            return ccb::protocol::CommandResult::applied( wait_cmd.moves );
        } );
    };
    register_wait_cmd( w_alpha );
    register_wait_cmd( w_beta );
    register_wait_cmd( w_alpha_parity );

    const auto make_hooks = []( int uid_tag ) {
        ccb::sim::TurnPhaseHooks hooks;
        hooks.on_advance_clock = []( ccb::sim::WorldRuntime & rt ) {
            calendar::advance( rt, 1_turns );
        };
        hooks.on_pre_turn_systems = []( ccb::sim::WorldRuntime & rt ) {
            craft_reservation::note_search_expansion( &rt );
        };
        hooks.on_actor_turns = [uid_tag]( ccb::sim::WorldRuntime & rt ) {
            const std::int64_t t = rt.clock().current_turn();
            if( t % 5 == 0 ) {
                craft_reservation_index::record rec;
                rec.craft_uid = uid_tag * 1000 + t;
                rec.expires_at = calendar::now( rt ) + 10_turns;
                rec.provider_item_uids.push_back( rec.craft_uid + 1 );
                get_craft_reservations( rt ).set( rec );
            }
            ccb::protocol::ChoiceAnswer act_ans;
            act_ans.choice_id = "dual_act_choice";
            act_ans.confirmed = true;
            act_ans.int_value = static_cast<int>( uid_tag * 500 + t );
            rt.activity_choices().push_answer( act_ans );
            {
                const ccb::sim::ScopedChoiceSession bind_act( rt, &rt.activity_choices() );
                const std::optional<ccb::protocol::ChoiceAnswer> consumed =
                    ccb::sim::ChoiceSession::consume_active(
                        &rt, ccb::protocol::ChoiceSpec::integer_input(
                            "dual_act_choice", "Dual act step" ) );
                REQUIRE( consumed.has_value() );
                CHECK( consumed->int_value == static_cast<int>( uid_tag * 500 + t ) );
            }
            CHECK( rt.activity_choices().empty() );

            const int move_delta = ( uid_tag == 1 ) ? 1 : 2;
            const ccb::protocol::ActorRef actor = ccb::protocol::ActorRef::from_character( uid_tag );
            const ccb::protocol::CommandResult need = rt.commands().dispatch(
                rt, rt.mutation_log(),
                ccb::protocol::WorldCommand(
                    static_cast<std::uint64_t>( t ), actor,
                    ccb::protocol::command_authority::player,
                    ccb::protocol::WaitCmd{ move_delta } ) );
            CHECK( need.status == ccb::protocol::CommandStatus::need_choice );
            ccb::protocol::ChoiceAnswer yes;
            yes.choice_id = "dual_wait";
            yes.confirmed = true;
            const ccb::protocol::CommandResult ok = rt.commands().dispatch(
                rt, rt.mutation_log(),
                ccb::protocol::WorldCommand(
                    static_cast<std::uint64_t>( t ), actor,
                    ccb::protocol::command_authority::player,
                    ccb::protocol::WaitCmd{ move_delta }, { yes } ) );
            CHECK( ok.status == ccb::protocol::CommandStatus::applied );
        };
        hooks.on_world_systems = []( ccb::sim::WorldRuntime & rt ) {
            ( void )ccb::sim::random::range( &rt, 1, 100 );
            CHECK( sounds::get_footstep_markers( rt ).empty() );
            sfx::end_activity_sounds( &rt );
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
    CHECK( w_alpha.transient_state().current_winddir == 190 );
    CHECK( w_beta.transient_state().current_winddir == 470 );
    CHECK( w_alpha.transient_state().secondary_lang == "en" );
    CHECK( w_beta.transient_state().secondary_lang == "fr" );
    CHECK( w_alpha.mutation_log().events().size() == 100 );
    CHECK( w_beta.mutation_log().events().size() == 100 );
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
    CHECK( ccb::sim::random::range( &w_alpha, 1, 10000 ) ==
           ccb::sim::random::range( &w_alpha_parity, 1, 10000 ) );
    CHECK( get_craft_reservations( w_alpha ).generation() ==
           get_craft_reservations( w_alpha_parity ).generation() );
    CHECK( craft_reservation::search_expansions_total( &w_alpha ) ==
           craft_reservation::search_expansions_total( &w_alpha_parity ) );
    CHECK( w_alpha.transient_state().current_winddir ==
           w_alpha_parity.transient_state().current_winddir );
    CHECK( w_alpha.transient_state().secondary_lang ==
           w_alpha_parity.transient_state().secondary_lang );
    CHECK( w_alpha.mutation_log().events().size() ==
           w_alpha_parity.mutation_log().events().size() );
}
