#include <cassert>
#include <cstdint>
#include <vector>

#include "sim/scripting/domain_script_port.h"
#include "sim/world/choice_session.h"
#include "sim/world/content_database.h"
#include "sim/world/sim_config.h"
#include "sim/world/world_runtime.h"

class mission_store;
class options_manager;
class zone_manager;

int main()
{
    using namespace ccb::sim;

    ContentDatabase content_db;
    SimConfig sim_cfg;
    WorldRuntime rt_a = WorldRuntime::create_standalone( content_db, sim_cfg );
    WorldRuntime rt_b = WorldRuntime::create_standalone( content_db, sim_cfg );

    // 1. Independent ChoiceSession slots
    std::vector<ccb::protocol::ChoiceAnswer> answers_a;
    std::vector<ccb::protocol::ChoiceAnswer> answers_b;
    ChoiceSession session_a( answers_a );
    ChoiceSession session_b( answers_b );

    assert( active_choice_session( &rt_a ) == nullptr );
    assert( active_choice_session( &rt_b ) == nullptr );

    {
        const ScopedChoiceSession bind_a( rt_a, &session_a );
        assert( active_choice_session( &rt_a ) == &session_a );
        assert( active_choice_session( &rt_b ) == nullptr );

        const ScopedChoiceSession bind_b( rt_b, &session_b );
        assert( active_choice_session( &rt_a ) == &session_a );
        assert( active_choice_session( &rt_b ) == &session_b );
    }
    assert( active_choice_session( &rt_a ) == nullptr );
    assert( active_choice_session( &rt_b ) == nullptr );

    // 2. Independent WorldCommandExecContext slots
    int dummy_ctx_a = 1;
    int dummy_ctx_b = 2;
    rt_a.set_command_exec_ctx( &dummy_ctx_a );
    assert( rt_a.command_exec_ctx() == &dummy_ctx_a );
    assert( rt_b.command_exec_ctx() == nullptr );
    rt_b.set_command_exec_ctx( &dummy_ctx_b );
    assert( rt_a.command_exec_ctx() == &dummy_ctx_a );
    assert( rt_b.command_exec_ctx() == &dummy_ctx_b );
    rt_a.set_command_exec_ctx( nullptr );
    assert( rt_a.command_exec_ctx() == nullptr );
    assert( rt_b.command_exec_ctx() == &dummy_ctx_b );

    // 3. Independent IDomainScriptPort slots
    scripting::NullDomainScriptPort port_a;
    scripting::NullDomainScriptPort port_b;
    scripting::mount_domain_script_port( rt_a, &port_a );
    assert( &scripting::domain_script_port( &rt_a ) == &port_a );
    assert( &scripting::domain_script_port( &rt_b ) != &port_a );
    assert( &scripting::domain_script_port( &rt_b ) != &port_b );
    scripting::mount_domain_script_port( rt_b, &port_b );
    assert( &scripting::domain_script_port( &rt_a ) == &port_a );
    assert( &scripting::domain_script_port( &rt_b ) == &port_b );
    scripting::mount_domain_script_port( rt_a, nullptr );
    assert( &scripting::domain_script_port( &rt_a ) != &port_a );
    assert( &scripting::domain_script_port( &rt_b ) == &port_b );

    // 4. Independent mission_store*, zone_manager*, and options_manager* slots
    mission_store *ms_a = reinterpret_cast<mission_store *>( static_cast<std::uintptr_t>( 0x1000 ) );
    mission_store *ms_b = reinterpret_cast<mission_store *>( static_cast<std::uintptr_t>( 0x2000 ) );
    zone_manager *zm_a = reinterpret_cast<zone_manager *>( static_cast<std::uintptr_t>( 0x3000 ) );
    zone_manager *zm_b = reinterpret_cast<zone_manager *>( static_cast<std::uintptr_t>( 0x4000 ) );
    options_manager *om_a = reinterpret_cast<options_manager *>( static_cast<std::uintptr_t>
        ( 0x5000 ) );
    options_manager *om_b = reinterpret_cast<options_manager *>( static_cast<std::uintptr_t>
        ( 0x6000 ) );

    rt_a.set_missions( ms_a );
    rt_b.set_missions( ms_b );
    assert( rt_a.missions() == ms_a );
    assert( rt_b.missions() == ms_b );

    rt_a.set_zones( zm_a );
    rt_b.set_zones( zm_b );
    assert( rt_a.zones() == zm_a );
    assert( rt_b.zones() == zm_b );

    rt_a.set_options( om_a );
    rt_b.set_options( om_b );
    assert( rt_a.options() == om_a );
    assert( rt_b.options() == om_b );

    // 5. Independent per-world WorldMessages logs
    rt_a.messages().push( "alpha one" );
    rt_a.messages().push( "alpha two" );
    rt_b.messages().push( "beta one" );
    assert( rt_a.messages().size() == 2 );
    assert( rt_b.messages().size() == 1 );
    const auto rec_a = rt_a.messages().recent( 10 );
    const auto rec_b = rt_b.messages().recent( 10 );
    assert( rec_a.size() == 2 );
    assert( rec_a[0].second == "alpha one" );
    assert( rec_a[1].second == "alpha two" );
    assert( rec_b.size() == 1 );
    assert( rec_b[0].second == "beta one" );

    rt_a.messages().clear();
    assert( rt_a.messages().size() == 0 );
    assert( rt_b.messages().size() == 1 );

    rt_b.messages().deactivate();
    rt_b.messages().push( "ignored while inactive" );
    assert( rt_b.messages().size() == 1 );
    rt_a.messages().push( "alpha still active" );
    assert( rt_a.messages().size() == 1 );
    assert( rt_b.messages().size() == 1 );

    // 6. Independent per-world SimRandomEngine streams and bit-identical replay
    WorldRuntime rng_world_a = WorldRuntime::create_standalone( content_db, sim_cfg, 424242 );
    WorldRuntime rng_world_b = WorldRuntime::create_standalone( content_db, sim_cfg, 424242 );
    WorldRuntime rng_world_replay = WorldRuntime::create_standalone( content_db, sim_cfg, 424242 );

    std::vector<WorldRuntime::SimRandomEngine::result_type> draws_a;
    std::vector<WorldRuntime::SimRandomEngine::result_type> draws_replay;
    for( int i = 0; i < 8; ++i ) {
        draws_a.push_back( rng_world_a.rng_engine()() );
    }
    rng_world_b.seed_rng( 999999 );
    for( int i = 0; i < 100; ++i ) {
        ( void )rng_world_b.rng_engine()();
    }
    for( int i = 0; i < 8; ++i ) {
        draws_a.push_back( rng_world_a.rng_engine()() );
    }
    for( int i = 0; i < 16; ++i ) {
        draws_replay.push_back( rng_world_replay.rng_engine()() );
    }
    assert( draws_a == draws_replay );
    assert( rng_world_a.rng_engine() == rng_world_replay.rng_engine() );
    assert( !( rng_world_a.rng_engine() == rng_world_b.rng_engine() ) );

    // 7. Two simultaneous WorldRuntime instances stepped interleaved for 100 turns:
    //    both must preserve complete isolation AND deterministic same-seed parity.
    WorldRuntime w1 = WorldRuntime::create_standalone( content_db, sim_cfg, 777777ULL );
    WorldRuntime w2 = WorldRuntime::create_standalone( content_db, sim_cfg, 888888ULL );
    WorldRuntime w1_clone = WorldRuntime::create_standalone( content_db, sim_cfg, 777777ULL );

    w1.calendar_state().start_of_cataclysm_turns = 100;
    w1.calendar_state().cur_season_length = 14;
    w1.calendar_state().eternal_night = true;
    w1.distractions().distraction_noise = false;
    w1.overmap_ui().overmap_debug_weather = true;
    w1.activity_ui().ags_pay_gas_selected_pump = 2;
    w1.transient_state().current_winddir = 45;

    w1_clone.calendar_state().start_of_cataclysm_turns = 100;
    w1_clone.calendar_state().cur_season_length = 14;
    w1_clone.calendar_state().eternal_night = true;
    w1_clone.distractions().distraction_noise = false;
    w1_clone.overmap_ui().overmap_debug_weather = true;
    w1_clone.activity_ui().ags_pay_gas_selected_pump = 2;
    w1_clone.transient_state().current_winddir = 45;

    w2.calendar_state().start_of_cataclysm_turns = 500;
    w2.calendar_state().cur_season_length = 91;
    w2.calendar_state().eternal_day = true;
    w2.distractions().distraction_pain = false;
    w2.overmap_ui().overmap_debug_mongroup = true;
    w2.activity_ui().iexamine_atm_selected = 5;
    w2.transient_state().current_winddir = 270;
    w2.transient_state().secondary_lang = "zh_CN";

    auto register_wait_cmd = []( WorldRuntime & rt ) {
        rt.commands().register_handler<ccb::protocol::WaitCmd>(
            []( WorldRuntime & world, ccb::sim::WorldMutationLog & log,
                const ccb::protocol::WorldCommand & cmd,
        const ccb::protocol::WaitCmd & wait_cmd ) -> ccb::protocol::CommandResult {
            const ccb::protocol::ChoiceAnswer *ans = ChoiceSession::query_active(
                &world,
                ccb::protocol::ChoiceSpec::confirm( "wait_confirm", "Confirm wait" ) );
            if( ans == nullptr ) {
                return ccb::protocol::CommandResult::need_choice(
                    ccb::protocol::ChoiceSpec::confirm( "wait_confirm", "Confirm wait" ) );
            }
            if( ans->cancelled || !ans->confirmed ) {
                return ccb::protocol::CommandResult::rejected( "cancelled", "Wait cancelled" );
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
                "wait_wind_step",
                wait_cmd.moves,
                {}
            } );
            return ccb::protocol::CommandResult::applied( wait_cmd.moves );
        } );
    };
    register_wait_cmd( w1 );
    register_wait_cmd( w2 );
    register_wait_cmd( w1_clone );

    auto make_step_hooks = []( const int tag ) {
        ccb::sim::TurnPhaseHooks hooks;
        hooks.on_advance_clock = []( WorldRuntime & rt ) {
            rt.clock().advance( 1 );
        };
        hooks.on_pre_turn_systems = []( WorldRuntime & rt ) {
            rt.transient_state().mon_info_previous_turn = rt.clock().current_turn();
        };
        hooks.on_actor_turns = [tag]( WorldRuntime & rt ) {
            ( void )rt.assign_item_uid();
            const std::int64_t t = rt.clock().current_turn();
            if( tag == 1 && ( t % 2 ) == 0 ) {
                rt.messages().push( "w1_even" );
            } else if( tag == 2 && ( t % 3 ) == 0 ) {
                rt.messages().push( "w2_mod3" );
                ( void )rt.assign_monster_uid();
            }
            // Exercise per-world activity_choices() independently with zero cross-talk
            ccb::protocol::ChoiceAnswer act_ans;
            act_ans.choice_id = "tick_act_step";
            act_ans.confirmed = true;
            act_ans.int_value = static_cast<int>( tag * 1000 + t );
            rt.activity_choices().push_answer( act_ans );
            {
                const ScopedChoiceSession bind_act( rt, &rt.activity_choices() );
                const std::optional<ccb::protocol::ChoiceAnswer> consumed =
                    ChoiceSession::consume_active(
                        &rt, ccb::protocol::ChoiceSpec::integer_input(
                            "tick_act_step", "Tick activity step" ) );
                assert( consumed.has_value() );
                assert( consumed->int_value == static_cast<int>( tag * 1000 + t ) );
            }
            assert( rt.activity_choices().empty() );

            // Exercise CommandDispatcher need_choice -> replay apply isolation
            const int wind_before = rt.transient_state().current_winddir;
            const ccb::protocol::ActorRef actor = ccb::protocol::ActorRef::from_character( tag );
            const int move_delta = ( tag == 1 ) ? 1 : 3;
            const ccb::protocol::WorldCommand probe_cmd(
                static_cast<std::uint64_t>( t ),
                actor,
                ccb::protocol::command_authority::player,
                ccb::protocol::WaitCmd{ move_delta } );
            const ccb::protocol::CommandResult prompt_res =
                rt.commands().dispatch( rt, rt.mutation_log(), probe_cmd );
            assert( prompt_res.status == ccb::protocol::CommandStatus::need_choice );
            assert( prompt_res.choice.has_value() );
            assert( prompt_res.choice->choice_id == "wait_confirm" );
            assert( rt.transient_state().current_winddir == wind_before );

            ccb::protocol::ChoiceAnswer confirm_ans;
            confirm_ans.choice_id = "wait_confirm";
            confirm_ans.confirmed = true;
            const ccb::protocol::WorldCommand replay_cmd(
                static_cast<std::uint64_t>( t ),
                actor,
                ccb::protocol::command_authority::player,
                ccb::protocol::WaitCmd{ move_delta },
                { confirm_ans } );
            const ccb::protocol::CommandResult applied_res =
                rt.commands().dispatch( rt, rt.mutation_log(), replay_cmd );
            assert( applied_res.status == ccb::protocol::CommandStatus::applied );
            assert( applied_res.moves_spent == move_delta );
            assert( rt.transient_state().current_winddir == wind_before + move_delta );
        };
        hooks.on_world_systems = []( WorldRuntime & rt ) {
            ( void )rt.random().range( 1, 1000 );
            ( void )rt.rng_engine()();
        };
        hooks.on_post_turn_commit = []( WorldRuntime & rt ) {
            rt.increment_user_action_counter();
        };
        return hooks;
    };

    const ccb::sim::TurnPhaseHooks hooks_w1 = make_step_hooks( 1 );
    const ccb::sim::TurnPhaseHooks hooks_w2 = make_step_hooks( 2 );

    for( int turn = 0; turn < 100; ++turn ) {
        w1.turn_scheduler().execute_turn( w1, hooks_w1 );
        w2.turn_scheduler().execute_turn( w2, hooks_w2 );
        w1_clone.turn_scheduler().execute_turn( w1_clone, hooks_w1 );
    }

    assert( w1.turn_scheduler().turns_completed() == 100 );
    assert( w2.turn_scheduler().turns_completed() == 100 );
    assert( w1.turn_scheduler().last_phases_mask() == ccb::sim::kAllTurnPhasesMask );
    assert( w2.turn_scheduler().last_phases_mask() == ccb::sim::kAllTurnPhasesMask );
    assert( w1.clock().current_turn() == 100 );
    assert( w2.clock().current_turn() == 100 );
    assert( w1.messages().size() == 50 );
    assert( w2.messages().size() == 33 );
    assert( w1.next_monster_uid() == 1 );
    assert( w2.next_monster_uid() == 34 );
    assert( w1.calendar_state().eternal_night && !w1.calendar_state().eternal_day );
    assert( !w2.calendar_state().eternal_night && w2.calendar_state().eternal_day );
    assert( !w1.distractions().distraction_noise && w2.distractions().distraction_noise );
    assert( w1.distractions().distraction_pain && !w2.distractions().distraction_pain );
    assert( w1.transient_state().current_winddir == 145 );
    assert( w2.transient_state().current_winddir == 570 );
    assert( w1.transient_state().secondary_lang == "en" );
    assert( w2.transient_state().secondary_lang == "zh_CN" );
    assert( w1.mutation_log().events().size() == 100 );
    assert( w2.mutation_log().events().size() == 100 );

    // Field-by-field parity between interleaved w1 and identical-seed w1_clone:
    assert( w1.clock().current_turn() == w1_clone.clock().current_turn() );
    assert( w1.turn_scheduler().turns_completed() == w1_clone.turn_scheduler().turns_completed() );
    assert( w1.turn_scheduler().last_completed_turn() ==
            w1_clone.turn_scheduler().last_completed_turn() );
    assert( w1.turn_scheduler().last_phases_mask() ==
            w1_clone.turn_scheduler().last_phases_mask() );
    assert( w1.next_item_uid() == w1_clone.next_item_uid() );
    assert( w1.next_monster_uid() == w1_clone.next_monster_uid() );
    assert( w1.next_vehicle_uid() == w1_clone.next_vehicle_uid() );
    assert( w1.next_construction_uid() == w1_clone.next_construction_uid() );
    assert( w1.user_action_counter() == w1_clone.user_action_counter() );
    assert( w1.messages().size() == w1_clone.messages().size() );
    assert( w1.rng_engine() == w1_clone.rng_engine() );
    assert( w1.random().next_u64() == w1_clone.random().next_u64() );
    assert( w1.transient_state().current_winddir == w1_clone.transient_state().current_winddir );
    assert( w1.transient_state().secondary_lang == w1_clone.transient_state().secondary_lang );
    assert( w1.transient_state().mon_info_previous_turn ==
            w1_clone.transient_state().mon_info_previous_turn );
    assert( w1.mutation_log().events().size() == w1_clone.mutation_log().events().size() );

    return 0;
}
