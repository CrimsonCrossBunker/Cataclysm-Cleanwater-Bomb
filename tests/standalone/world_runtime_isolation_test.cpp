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

    return 0;
}
