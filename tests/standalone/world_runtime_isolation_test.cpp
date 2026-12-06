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
            if( tag == 1 && ( rt.clock().current_turn() % 2 ) == 0 ) {
                rt.messages().push( "w1_even" );
            } else if( tag == 2 && ( rt.clock().current_turn() % 3 ) == 0 ) {
                rt.messages().push( "w2_mod3" );
                ( void )rt.assign_monster_uid();
            }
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
    assert( w1.transient_state().current_winddir == 45 );
    assert( w2.transient_state().current_winddir == 270 );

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
    assert( w1.transient_state().mon_info_previous_turn ==
            w1_clone.transient_state().mon_info_previous_turn );

    return 0;
}
