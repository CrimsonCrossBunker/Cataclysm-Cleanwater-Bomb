#include <cassert>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "protocol/handles.h"
#include "sim/scripting/script_hook_registry.h"
#include "sim/world/content_database.h"
#include "sim/world/sim_config.h"
#include "sim/world/simulation_region.h"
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

} // namespace

int main()
{
    test_content_database_and_sim_config();
    test_world_runtime_clock_rng_and_thread_boundary();
    test_world_runtime_sim_world_ownership();
    test_simulation_regions_solo_and_mp_overlap();
    test_script_hook_registry_headless_and_mounted();
    return 0;
}
