#include <cassert>
#include <cstdint>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "protocol/command.h"
#include "protocol/handles.h"
#include "sim/scripting/script_hook_registry.h"
#include "sim/world/command_dispatcher.h"
#include "sim/world/content_database.h"
#include "sim/world/message_sink.h"
#include "sim/world/sim_config.h"
#include "sim/world/simulation_region.h"
#include "sim/world/world_mutation_log.h"
#include "sim/world/world_runtime.h"

namespace ccb::sim
{
struct SimWorld {
    int marker = 0;
    bool *destroyed_flag = nullptr;
    ~SimWorld() {
        if( destroyed_flag != nullptr ) {
            *destroyed_flag = true;
        }
    }
};
} // namespace ccb::sim

namespace
{

void test_world_runtime_sim_world_ownership()
{
    bool destroyed = false;
    ccb::sim::ContentDatabase db;
    const ccb::sim::SimConfig cfg = ccb::sim::SimConfig::defaults();
    {
        ccb::sim::WorldRuntime rt = ccb::sim::WorldRuntime::create_standalone( db, cfg, 7 );
        assert( rt.sim_world() == nullptr );
        auto world = std::make_shared<ccb::sim::SimWorld>();
        world->marker = 42;
        world->destroyed_flag = &destroyed;
        rt.attach_sim_world( std::move( world ) );
        assert( rt.sim_world() != nullptr );
        assert( rt.sim_world()->marker == 42 );
        assert( !destroyed );
    }
    assert( destroyed );
}

class recording_script_hooks final : public ccb::sim::IScriptHookRegistry
{
    public:
        bool has_hook( const std::string_view hook_id ) const override {
            return hook_id == "on_custom_item" || hook_id == "on_custom_event";
        }

        ccb::sim::HookResult invoke_item_use(
            const std::string_view hook_id, const ccb::sim::HookArgs &args ) override {
            last_hook = std::string( hook_id );
            last_args_count = args.entries.size();
            return ccb::sim::HookResult{ false, { "item_blocked" }, {} };
        }

        ccb::sim::HookResult invoke_mapgen_hook(
            const std::string_view hook_id, const ccb::sim::HookArgs &args ) override {
            last_hook = std::string( hook_id );
            last_args_count = args.entries.size();
            return ccb::sim::HookResult{ true, { "mapgen_ran" }, {} };
        }

        ccb::sim::HookResult invoke_event_hook(
            const std::string_view hook_id, const ccb::sim::HookArgs &args ) override {
            last_hook = std::string( hook_id );
            last_args_count = args.entries.size();
            return ccb::sim::HookResult{ true, { "event_ran" }, {} };
        }

        std::string last_hook;
        std::size_t last_args_count = 0;
};

void test_content_database_and_sim_config()
{
    const ccb::sim::ContentDatabase &empty_db = ccb::sim::ContentDatabase::empty();
    assert( !empty_db.is_ready() );
    assert( empty_db.content_generation == 0 );

    ccb::sim::ContentDatabase custom_db;
    custom_db.freeze( 42 );
    assert( custom_db.is_ready() );
    assert( custom_db.content_generation == 42 );

    const ccb::sim::SimConfig cfg_a = ccb::sim::SimConfig::defaults();
    ccb::sim::SimConfig cfg_b = ccb::sim::SimConfig::defaults();
    assert( cfg_a == cfg_b );
    cfg_b.season_length_days = 14;
    assert( cfg_a != cfg_b );
}

void test_world_runtime_clock_rng_and_thread_boundary()
{
    ccb::sim::ContentDatabase db;
    db.freeze( 7 );
    const ccb::sim::SimConfig cfg = ccb::sim::SimConfig::defaults();

    ccb::sim::WorldRuntime rt1 = ccb::sim::WorldRuntime::create_standalone( db, cfg, 12345 );
    ccb::sim::WorldRuntime rt2 = ccb::sim::WorldRuntime::create_standalone( db, cfg, 12345 );

    assert( rt1.content().content_generation == 7 );
    assert( rt1.config() == cfg );
    assert( rt1.clock().current_turn() == 0 );
    rt1.clock().advance( 5 );
    assert( rt1.clock().current_turn() == 5 );
    rt1.clock().set_turn( 100 );
    assert( rt1.clock().current_turn() == 100 );

    for( int i = 0; i < 8; ++i ) {
        assert( rt1.random().next_u64() == rt2.random().next_u64() );
        assert( rt1.random().range( 1, 20 ) == rt2.random().range( 1, 20 ) );
        assert( rt1.random().chance_one_in( 5 ) == rt2.random().chance_one_in( 5 ) );
        assert( rt1.random().chance_x_in_y( 2.0, 5.0 ) == rt2.random().chance_x_in_y( 2.0, 5.0 ) );
    }
    assert( rt1.random().chance_one_in( 1 ) );
    assert( !rt1.random().chance_one_in( 0 ) );
    assert( !rt1.random().chance_x_in_y( 0.0, 1.0 ) );
    assert( rt1.random().chance_x_in_y( 1.0, 1.0 ) );

    rt1.bind_owner_thread( 9001 );
    assert( rt1.owner_thread_token() == 9001 );
    assert( rt1.is_on_owner_thread( 9001 ) );
    assert( !rt1.is_on_owner_thread( 9002 ) );
}

void test_simulation_regions_solo_and_mp_overlap()
{
    ccb::sim::SimulationRegionRegistry registry;
    ccb::sim::SimulationRegion primary( ccb::sim::ObserverId::primary() );
    primary.bind( nullptr, nullptr, ccb::protocol::world_coord{ 0, 0, 0 }, 11 );
    registry.register_primary( &primary );
    assert( registry.regions().size() == 1 );
    assert( registry.primary() == &primary );

    const ccb::protocol::world_coord shared_sm{ 8, 8, 0 };
    assert( registry.owns( primary, shared_sm ) );
    assert( !registry.loaded_elsewhere( primary, shared_sm ) );

    ccb::sim::SimulationRegion peer_b( ccb::sim::ObserverId{ "peer-b", false } );
    peer_b.bind( nullptr, nullptr, ccb::protocol::world_coord{ 5, 5, 0 }, 11 );
    ccb::sim::SimulationRegion peer_a( ccb::sim::ObserverId{ "peer-a", false } );
    peer_a.bind( nullptr, nullptr, ccb::protocol::world_coord{ 5, 5, 0 }, 11 );

    // Register out of alphabetical order; registry must preserve primary first,
    // then deterministic ascending ObserverId order for peers.
    registry.register_region( &peer_b );
    registry.register_region( &peer_a );
    assert( registry.regions().size() == 3 );
    assert( registry.regions()[0] == &primary );
    assert( registry.regions()[1] == &peer_a );
    assert( registry.regions()[2] == &peer_b );

    // Overlap: primary beats remotes; remotes only own submaps outside primary.
    assert( registry.owner_at( shared_sm ) == &primary );
    assert( registry.loaded_elsewhere( primary, shared_sm ) );
    const ccb::protocol::world_coord remote_only_sm{ 13, 13, 0 };
    assert( registry.owner_at( remote_only_sm ) == &peer_a );
    assert( !registry.owns( peer_b, remote_only_sm ) );

    peer_a.set_origin( ccb::protocol::world_coord{ 20, 20, 0 } );
    assert( registry.owner_at( remote_only_sm ) == &peer_b );

    registry.unregister_region( &peer_b );
    assert( registry.owner_at( remote_only_sm ) == nullptr );
}

void test_script_hook_registry_headless_and_mounted()
{
    ccb::sim::ContentDatabase db;
    ccb::sim::SimConfig cfg;
    ccb::sim::WorldRuntime rt = ccb::sim::WorldRuntime::create_standalone( db, cfg, 99 );

    // Null / unmounted path compiles cleanly without Lua and defaults to allowed=true.
    ccb::sim::mount_default_script_hook_registry( nullptr );
    assert( rt.script_hooks() == nullptr );
    ccb::sim::HookArgs args;
    args.set( "actor", ccb::protocol::entity_ref::from_character( 7 ) );
    args.set( "pos", ccb::protocol::world_coord{ 1, 2, 0 } );
    const ccb::sim::HookResult empty_res =
        ccb::sim::dispatch_script_event_hook( rt.script_hooks(), "on_custom_event", args );
    assert( empty_res.allowed );
    assert( empty_res.results.empty() );

    ccb::sim::NullScriptHookRegistry null_hooks;
    assert( !null_hooks.has_hook( "anything" ) );
    assert( null_hooks.invoke_item_use( "anything", args ).allowed );
    assert( null_hooks.invoke_mapgen_hook( "anything", args ).allowed );
    assert( null_hooks.invoke_event_hook( "anything", args ).allowed );

    recording_script_hooks mock;
    ccb::sim::mount_default_script_hook_registry( &mock );
    assert( rt.script_hooks() == &mock );
    assert( mock.has_hook( "on_custom_event" ) );

    const ccb::sim::HookResult ev =
        ccb::sim::dispatch_script_event_hook( rt.script_hooks(), "on_custom_event", args );
    assert( ev.allowed );
    assert( ev.results.size() == 1 && ev.results[0] == "event_ran" );
    assert( mock.last_hook == "on_custom_event" && mock.last_args_count == 2 );

    rt.set_script_hooks( &mock );
    const ccb::sim::HookResult item_res =
        rt.script_hooks()->invoke_item_use( "on_custom_item", args );
    assert( !item_res.allowed );
    assert( item_res.results.size() == 1 && item_res.results[0] == "item_blocked" );

    const ccb::sim::HookResult mg_res =
        rt.script_hooks()->invoke_mapgen_hook( "on_mapgen", args );
    assert( mg_res.allowed );
    assert( mg_res.results.size() == 1 && mg_res.results[0] == "mapgen_ran" );

    ccb::sim::mount_default_script_hook_registry( nullptr );
    rt.set_script_hooks( nullptr );
    assert( rt.script_hooks() == nullptr );
}

void install_walk_trace_handler( ccb::sim::WorldRuntime &rt,
                                 ccb::sim::SimulationRegion &primary_region,
                                 const std::string &world_tag )
{
    rt.commands().register_handler<ccb::protocol::WalkMoveCmd>(
          [&primary_region, world_tag]( ccb::sim::WorldRuntime & runtime,
                                        ccb::sim::WorldMutationLog & log,
                                        const ccb::protocol::WorldCommand & cmd,
    const ccb::protocol::WalkMoveCmd & move ) -> ccb::protocol::CommandResult {
        const std::uint64_t roll_u64 = runtime.random().next_u64();
        const int roll_range = runtime.random().range( 1, 100 );
        const bool crit = runtime.random().chance_one_in( 4 );
        const bool weather_shift = runtime.random().chance_x_in_y( 3.0, 10.0 );
        runtime.clock().advance( 1 + ( roll_range % 3 ) );

        const ccb::protocol::world_coord origin = primary_region.origin_sm();
        const ccb::protocol::world_coord next_origin{
            origin.x + move.dx, origin.y + move.dy, origin.z + move.dz };
        primary_region.set_origin( next_origin );

        ccb::sim::DomainEvent ev;
        ev.turn = runtime.clock().current_turn();
        ev.kind = ccb::sim::DomainEventKind::entity_moved;
        ev.actor = cmd.actor.entity;
        ev.from_pos = origin;
        ev.to_pos = move.destination;
        ev.tag = world_tag + ":" + std::to_string( roll_range ) + ":" +
                 std::to_string( roll_u64 % 997 );
        ev.value = static_cast<std::int64_t>( roll_u64 & 0xFFFFULL ) + ( crit ? 100000 : 0 ) +
                   ( weather_shift ? 1000 : 0 );
        log.emit( std::move( ev ) );

        ccb::sim::MessageSpec msg;
        msg.template_id = world_tag + ".step";
        msg.severity = crit ? ccb::sim::MessageSeverity::good : ccb::sim::MessageSeverity::info;
        msg.subject = cmd.actor.entity;
        msg.location = move.destination;
        msg.first_person_template = "{subject} advance in " + world_tag + " roll={roll}";
        msg.third_person_template = "{subject} advances in " + world_tag + " roll={roll}";
        msg.args.push_back( ccb::sim::MessageArg{ "roll", std::to_string( roll_range ) } );
        log.emit_message( std::move( msg ), runtime.clock().current_turn() );
        runtime.message_sink().ingest( log );

        return ccb::protocol::CommandResult::applied( 100 );
    } );
}

void test_multi_world_isolation()
{
    bool destroyed_a = false;
    bool destroyed_b = false;

    ccb::sim::ContentDatabase db_a;
    db_a.freeze( 101 );
    ccb::sim::ContentDatabase db_b;
    db_b.freeze( 202 );

    ccb::sim::SimConfig cfg_a = ccb::sim::SimConfig::defaults();
    cfg_a.season_length_days = 14;
    cfg_a.eternal_season = true;

    ccb::sim::SimConfig cfg_b = ccb::sim::SimConfig::defaults();
    cfg_b.season_length_days = 91;
    cfg_b.wandering_monsters = true;

    int sentinel_a_tag = 1;
    int sentinel_b_tag = 2;
    ccb::sim::WorldRuntimeServices services_a;
    services_a.content = &db_a;
    services_a.config = &cfg_a;
    services_a.primary_map = reinterpret_cast<map *>( &sentinel_a_tag );
    services_a.submaps = reinterpret_cast<mapbuffer *>( &sentinel_a_tag );
    services_a.overmaps = reinterpret_cast<overmapbuffer *>( &sentinel_a_tag );
    services_a.worlds = reinterpret_cast<worldfactory *>( &sentinel_a_tag );
    services_a.current_world = reinterpret_cast<WORLD *>( &sentinel_a_tag );

    ccb::sim::WorldRuntimeServices services_b;
    services_b.content = &db_b;
    services_b.config = &cfg_b;
    services_b.primary_map = reinterpret_cast<map *>( &sentinel_b_tag );
    services_b.submaps = reinterpret_cast<mapbuffer *>( &sentinel_b_tag );
    services_b.overmaps = reinterpret_cast<overmapbuffer *>( &sentinel_b_tag );
    services_b.worlds = reinterpret_cast<worldfactory *>( &sentinel_b_tag );
    services_b.current_world = reinterpret_cast<WORLD *>( &sentinel_b_tag );

    constexpr std::uint64_t seed_a = 0xA11CE001ULL;
    constexpr std::uint64_t seed_b = 0xB0B00002ULL;
    ccb::sim::SeededRandomSource ref_rng_a( seed_a );
    ccb::sim::SeededRandomSource ref_rng_b( seed_b );

    std::int64_t ext_turn_a = 10;
    const auto read_ext_turn = []( void *ctx ) -> std::int64_t {
        return *static_cast<const std::int64_t *>( ctx );
    };
    const auto write_ext_turn = []( void *ctx, std::int64_t val ) {
        *static_cast<std::int64_t *>( ctx ) = val;
    };

    ccb::sim::WorldRuntime world_b( services_b, seed_b );
    auto sw_b = std::make_shared<ccb::sim::SimWorld>();
    sw_b->marker = 222;
    sw_b->destroyed_flag = &destroyed_b;
    world_b.attach_sim_world( std::move( sw_b ) );

    ccb::sim::SimulationRegion primary_b( ccb::sim::ObserverId::primary() );
    primary_b.bind( services_b.primary_map, nullptr, ccb::protocol::world_coord{ 40, 40, 0 }, 11 );
    ccb::sim::SimulationRegion peer_b( ccb::sim::ObserverId{ "peer-b", false } );
    peer_b.bind( nullptr, nullptr, ccb::protocol::world_coord{ 5, 5, 0 }, 5 );
    world_b.regions().register_primary( &primary_b );
    world_b.regions().register_region( &peer_b );
    install_walk_trace_handler( world_b, primary_b, "world_b" );

    {
        ccb::sim::WorldRuntime world_a( services_a, seed_a );
        auto sw_a = std::make_shared<ccb::sim::SimWorld>();
        sw_a->marker = 111;
        sw_a->destroyed_flag = &destroyed_a;
        world_a.attach_sim_world( std::move( sw_a ) );
        world_a.clock().bind_external( read_ext_turn, write_ext_turn, &ext_turn_a );

        ccb::sim::SimulationRegion primary_a( ccb::sim::ObserverId::primary() );
        primary_a.bind( services_a.primary_map, nullptr, ccb::protocol::world_coord{ 0, 0, 0 }, 11 );
        ccb::sim::SimulationRegion peer_a( ccb::sim::ObserverId{ "peer-a", false } );
        peer_a.bind( nullptr, nullptr, ccb::protocol::world_coord{ 8, 8, 0 }, 5 );
        world_a.regions().register_primary( &primary_a );
        world_a.regions().register_region( &peer_a );
        install_walk_trace_handler( world_a, primary_a, "world_a" );

        assert( world_a.content().content_generation == 101 );
        assert( world_b.content().content_generation == 202 );
        assert( world_a.config() != world_b.config() );
        assert( world_a.primary_map() != world_b.primary_map() );
        assert( world_a.submaps() != world_b.submaps() );
        assert( world_a.overmaps() != world_b.overmaps() );
        assert( world_a.worlds() != world_b.worlds() );
        assert( world_a.current_world() != world_b.current_world() );
        assert( world_a.sim_world()->marker == 111 );
        assert( world_b.sim_world()->marker == 222 );

        // Clock isolation
        assert( world_a.clock().current_turn() == 10 );
        assert( world_b.clock().current_turn() == 0 );
        world_a.clock().advance( 5 );
        world_b.clock().set_turn( 500 );
        assert( ext_turn_a == 15 );
        assert( world_a.clock().current_turn() == 15 );
        assert( world_b.clock().current_turn() == 500 );

        // SimulationRegion ownership isolation at overlapping coordinates
        const ccb::protocol::world_coord shared_coord{ 5, 5, 0 };
        const ccb::protocol::world_coord only_b_coord{ 42, 42, 0 };
        assert( world_a.regions().owner_at( shared_coord ) == &primary_a );
        assert( !world_a.regions().loaded_elsewhere( primary_a, shared_coord ) );
        assert( world_b.regions().owner_at( shared_coord ) == &peer_b );
        assert( world_a.regions().owner_at( only_b_coord ) == nullptr );
        assert( world_b.regions().owner_at( only_b_coord ) == &primary_b );

        // Interleaved commands, RNG draws, mutation logs, and message sinks
        ccb::protocol::WalkMoveCmd move_payload_a;
        move_payload_a.dx = 1;
        move_payload_a.destination = ccb::protocol::world_coord{ 1, 0, 0 };
        const ccb::protocol::WorldCommand move_a{
            1, ccb::protocol::ActorRef::from_character( 10 ),
            ccb::protocol::command_authority::player, move_payload_a };

        ccb::protocol::WalkMoveCmd move_payload_b;
        move_payload_b.dy = 1;
        move_payload_b.destination = ccb::protocol::world_coord{ 40, 41, 0 };
        const ccb::protocol::WorldCommand move_b{
            1, ccb::protocol::ActorRef::from_character( 20 ),
            ccb::protocol::command_authority::player, move_payload_b };

        const ccb::protocol::CommandResult r_a1 =
            world_a.commands().dispatch( world_a, world_a.mutation_log(), move_a );
        const ccb::protocol::CommandResult r_b1 =
            world_b.commands().dispatch( world_b, world_b.mutation_log(), move_b );
        const ccb::protocol::CommandResult r_a2 =
            world_a.commands().dispatch( world_a, world_a.mutation_log(), move_a );
        assert( r_a1.status == ccb::protocol::CommandStatus::applied );
        assert( r_b1.status == ccb::protocol::CommandStatus::applied );
        assert( r_a2.status == ccb::protocol::CommandStatus::applied );

        // Verify interleaved RNG streams match independent reference generators
        for( int i = 0; i < 2; ++i ) {
            ( void )ref_rng_a.next_u64();
            ( void )ref_rng_a.range( 1, 100 );
            ( void )ref_rng_a.chance_one_in( 4 );
            ( void )ref_rng_a.chance_x_in_y( 3.0, 10.0 );
        }
        ( void )ref_rng_b.next_u64();
        ( void )ref_rng_b.range( 1, 100 );
        ( void )ref_rng_b.chance_one_in( 4 );
        ( void )ref_rng_b.chance_x_in_y( 3.0, 10.0 );
        for( int i = 0; i < 6; ++i ) {
            const std::uint64_t actual_a = world_a.random().next_u64();
            const std::uint64_t expected_a = ref_rng_a.next_u64();
            const std::uint64_t actual_b = world_b.random().next_u64();
            const std::uint64_t expected_b = ref_rng_b.next_u64();
            assert( actual_a == expected_a );
            assert( actual_b == expected_b );
        }

        // Mutation logs and MessageSinks remain strictly separate
        assert( world_a.mutation_log().events().size() == 4 );
        assert( world_a.mutation_log().messages().size() == 2 );
        assert( world_a.mutation_log().next_sequence() == 5 );
        assert( world_b.mutation_log().events().size() == 2 );
        assert( world_b.mutation_log().messages().size() == 1 );
        assert( world_b.mutation_log().next_sequence() == 3 );
        assert( world_a.message_sink().size() == 3 );
        assert( world_b.message_sink().size() == 1 );

        const ccb::sim::ObserverContext actor_a_ctx{
            ccb::protocol::entity_ref::from_character( 10 ), "Other", "target",
            ccb::protocol::world_coord{ 1, 0, 0 }, 20 };
        const ccb::sim::ObserverContext actor_b_ctx{
            ccb::protocol::entity_ref::from_character( 20 ), "Other", "target",
            ccb::protocol::world_coord{ 40, 41, 0 }, 20 };
        const auto rendered_a = world_a.message_sink().render_for( actor_a_ctx );
        const auto rendered_b = world_b.message_sink().render_for( actor_b_ctx );
        assert( !rendered_a.empty() );
        assert( rendered_b.size() == 1 );
        for( const ccb::sim::RenderedMessage &m : rendered_a ) {
            assert( m.template_id == "world_a.step" );
            assert( m.text.find( "world_b" ) == std::string::npos );
            assert( m.text.find( "you advance in world_a" ) == 0 );
        }
        assert( rendered_b[0].template_id == "world_b.step" );
        assert( rendered_b[0].text.find( "world_a" ) == std::string::npos );
        assert( rendered_b[0].text.find( "you advance in world_b" ) == 0 );

        // Clearing world_a log/sink and mutating world_a regions does not affect world_b
        world_a.mutation_log().clear();
        world_a.message_sink().clear();
        world_a.regions().unregister_region( &peer_a );
        primary_a.set_origin( ccb::protocol::world_coord{ 100, 100, 0 } );

        assert( world_a.mutation_log().empty() );
        assert( world_a.message_sink().empty() );
        assert( world_b.mutation_log().events().size() == 2 );
        assert( world_b.message_sink().size() == 1 );
        assert( world_b.regions().regions().size() == 2 );
        assert( world_b.regions().owner_at( shared_coord ) == &peer_b );
        assert( !destroyed_a && !destroyed_b );
    }

    // Destroying world_a must tear down world_a's SimWorld while world_b keeps running cleanly.
    assert( destroyed_a );
    assert( !destroyed_b );
    assert( world_b.sim_world() != nullptr && world_b.sim_world()->marker == 222 );
    ccb::protocol::WalkMoveCmd teardown_payload;
    teardown_payload.dx = 1;
    teardown_payload.destination = ccb::protocol::world_coord{ 41, 41, 0 };
    const ccb::protocol::WorldCommand after_teardown{
        2, ccb::protocol::ActorRef::from_character( 20 ),
        ccb::protocol::command_authority::player, teardown_payload };
    const ccb::protocol::CommandResult teardown_res =
        world_b.commands().dispatch( world_b, world_b.mutation_log(), after_teardown );
    assert( teardown_res.status == ccb::protocol::CommandStatus::applied );
    assert( world_b.mutation_log().events().size() == 4 );
    assert( world_b.regions().owner_at( ccb::protocol::world_coord{ 41, 41, 0 } ) == &primary_b );
}

std::string step_and_snapshot_world( ccb::sim::WorldRuntime &rt,
                                     ccb::sim::SimulationRegion &region,
                                     const int step_index )
{
    ccb::protocol::WalkMoveCmd move;
    move.dx = ( step_index % 2 == 0 ) ? 1 : -1;
    move.dy = 1;
    move.destination = ccb::protocol::world_coord{ step_index * 2, step_index, 0 };
    const ccb::protocol::WorldCommand cmd{
        static_cast<std::uint64_t>( step_index + 1 ),
        ccb::protocol::ActorRef::from_character( 42 ),
        ccb::protocol::command_authority::player,
        move };
    const std::string json = ccb::protocol::to_json( cmd );
    rt.mutation_log().clear();
    const ccb::protocol::CommandResult res =
        rt.commands().dispatch_json( rt, rt.mutation_log(), json );
    assert( res.status == ccb::protocol::CommandStatus::applied );

    const std::uint64_t post_u64 = rt.random().next_u64();
    const int post_range = rt.random().range( -50, 50 );
    const ccb::sim::ObserverContext self_obs{
        ccb::protocol::entity_ref::from_character( 42 ), "Hero", "foe",
        ccb::protocol::world_coord{ step_index * 2, step_index, 0 }, 30 };
    const ccb::sim::ObserverContext remote_obs{
        ccb::protocol::entity_ref::from_character( 99 ), "Hero", "foe",
        ccb::protocol::world_coord{ step_index * 2, step_index, 0 }, 30 };

    std::ostringstream out;
    out << "step=" << step_index
        << "|turn=" << rt.clock().current_turn()
        << "|moves=" << res.moves_spent
        << "|origin=" << region.origin_sm().x << "," << region.origin_sm().y
        << "," << region.origin_sm().z
        << "|owner_here=" << ( rt.regions().owner_at( region.origin_sm() ) == &region )
        << "|u64=" << post_u64
        << "|range=" << post_range
        << "|next_seq=" << rt.mutation_log().next_sequence()
        << "|dirty_tiles=" << rt.mutation_log().dirty_tiles().size()
        << "|dirty_entities=" << rt.mutation_log().dirty_entities().size()
        << "|events=" << rt.mutation_log().events().size()
        << "|sink=" << rt.message_sink().size();
    for( const ccb::sim::DomainEvent &ev : rt.mutation_log().events() ) {
        out << "|ev=" << ev.sequence << ":" << ev.turn << ":" << ev.tag << ":" << ev.value;
    }
    const auto self_msgs = rt.message_sink().render_for( self_obs );
    const auto remote_msgs = rt.message_sink().render_for( remote_obs );
    assert( self_msgs.size() == remote_msgs.size() );
    for( std::size_t i = 0; i < self_msgs.size(); ++i ) {
        out << "|self=" << self_msgs[i].sequence << ":" << self_msgs[i].text
            << "|rem=" << remote_msgs[i].sequence << ":" << remote_msgs[i].text;
    }
    out << '\n';
    return out.str();
}

void test_multi_world_deterministic_replay()
{
    ccb::sim::ContentDatabase db;
    db.freeze( 777 );
    const ccb::sim::SimConfig cfg = ccb::sim::SimConfig::defaults();
    constexpr std::uint64_t replay_seed = 0x5EED12345ULL;
    constexpr std::uint64_t distractor_seed = 0xDEADBEEF99ULL;
    constexpr int num_steps = 12;

    // Two identical-seed worlds run concurrently interleaved with a noisy distractor world.
    ccb::sim::WorldRuntime rt_a = ccb::sim::WorldRuntime::create_standalone( db, cfg, replay_seed );
    ccb::sim::WorldRuntime rt_b = ccb::sim::WorldRuntime::create_standalone( db, cfg, replay_seed );
    ccb::sim::WorldRuntime rt_noise =
        ccb::sim::WorldRuntime::create_standalone( db, cfg, distractor_seed );

    ccb::sim::SimulationRegion reg_a( ccb::sim::ObserverId::primary() );
    reg_a.bind( nullptr, nullptr, ccb::protocol::world_coord{ 10, -5, 0 }, 11 );
    rt_a.regions().register_primary( &reg_a );
    install_walk_trace_handler( rt_a, reg_a, "replay" );

    ccb::sim::SimulationRegion reg_b( ccb::sim::ObserverId::primary() );
    reg_b.bind( nullptr, nullptr, ccb::protocol::world_coord{ 10, -5, 0 }, 11 );
    rt_b.regions().register_primary( &reg_b );
    install_walk_trace_handler( rt_b, reg_b, "replay" );

    ccb::sim::SimulationRegion reg_noise( ccb::sim::ObserverId::primary() );
    reg_noise.bind( nullptr, nullptr, ccb::protocol::world_coord{ -20, 30, 0 }, 11 );
    rt_noise.regions().register_primary( &reg_noise );
    install_walk_trace_handler( rt_noise, reg_noise, "noise" );

    std::string transcript_a;
    std::string transcript_b;
    std::string transcript_noise;

    for( int step = 0; step < num_steps; ++step ) {
        transcript_a += step_and_snapshot_world( rt_a, reg_a, step );
        transcript_noise += step_and_snapshot_world( rt_noise, reg_noise, step );
        // Extra distractor mutations to ensure noise advances differently
        rt_noise.clock().advance( 7 );
        ( void )rt_noise.random().next_u64();
        transcript_b += step_and_snapshot_world( rt_b, reg_b, step );
    }

    // Fresh sequential replay with the same seed in a clean runtime.
    ccb::sim::WorldRuntime rt_c = ccb::sim::WorldRuntime::create_standalone( db, cfg, replay_seed );
    ccb::sim::SimulationRegion reg_c( ccb::sim::ObserverId::primary() );
    reg_c.bind( nullptr, nullptr, ccb::protocol::world_coord{ 10, -5, 0 }, 11 );
    rt_c.regions().register_primary( &reg_c );
    install_walk_trace_handler( rt_c, reg_c, "replay" );

    std::string transcript_c;
    for( int step = 0; step < num_steps; ++step ) {
        transcript_c += step_and_snapshot_world( rt_c, reg_c, step );
    }

    assert( !transcript_a.empty() );
    assert( transcript_a == transcript_b );
    assert( transcript_a == transcript_c );
    assert( transcript_a != transcript_noise );
}

} // namespace

int main()
{
    test_content_database_and_sim_config();
    test_world_runtime_clock_rng_and_thread_boundary();
    test_world_runtime_sim_world_ownership();
    test_simulation_regions_solo_and_mp_overlap();
    test_script_hook_registry_headless_and_mounted();
    test_multi_world_isolation();
    test_multi_world_deterministic_replay();
    return 0;
}
