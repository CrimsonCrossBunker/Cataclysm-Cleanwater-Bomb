#include <atomic>
#include <chrono>
#include <condition_variable>
#include <csignal>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#if defined(__SANITIZE_THREAD__)
    #define CATA_TEST_HAS_TSAN 1
#elif defined(__has_feature)
    #if __has_feature( thread_sanitizer )
        #define CATA_TEST_HAS_TSAN 1
    #endif
#endif
// Multi-threaded fork() followed by spawning an async writer thread is unsupported under TSan.
#if !defined(CATA_TEST_HAS_TSAN) && !defined(_WIN32)
    #include <sys/wait.h>
    #include <unistd.h>
#endif

#include "cata_catch.h"
#include "core/compute_budget.h"
#include "domains/map/map.h"
#include "domains/map/map_storage_context.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/submap.h"
#include "domains/map/submap_prefetch.h"
#include "domains/savegame/async_save_writer.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/type_id.h"
#include "domains/systems/zzip.h"
#include "domains/systems/zzip_stack.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "domains/worldgen/overmap.h"
#include "domains/game/worldfactory.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "session/async_save_writer_test_hooks.h"

namespace
{

namespace ds = ccb::domains::savegame;
const dimension_id dim_default( "default" );
const ter_str_id ter_t_floor( "t_floor" );
const ter_str_id ter_t_wall( "t_wall" );

struct safety_temp_dir {
    std::filesystem::path path;
    explicit safety_temp_dir( const std::string &tag ) {
        const std::filesystem::path base = std::filesystem::temp_directory_path();
        std::error_code ec;
        for( int i = 0; i < 1000; ++i ) {
            const std::filesystem::path candidate =
                base / std::filesystem::u8path( "ccb-save-safety-" + tag + "-" + std::to_string( i ) );
            if( std::filesystem::create_directory( candidate, ec ) ) {
                path = candidate;
                return;
            }
            ec.clear();
        }
        REQUIRE_FALSE( path.empty() );
    }
    ~safety_temp_dir() {
        std::error_code ec;
        std::filesystem::remove_all( path, ec );
    }
};

std::string read_bytes( const std::filesystem::path &p )
{
    std::ifstream fin( p, std::ios::binary );
    if( !fin.is_open() ) {
        return std::string();
    }
    return std::string( std::istreambuf_iterator<char>( fin ), std::istreambuf_iterator<char>() );
}

class safety_residency_map : public map
{
    public:
        explicit safety_residency_map( const tripoint_abs_sm &origin ) {
            if( g != nullptr ) {
                bind_world( &g->runtime() );
            }
            set_abs_sub( origin );
        }
};

void add_quad( mapbuffer &buffer, const tripoint_abs_sm &base )
{
    for( int x = 0; x < 2; ++x ) {
        for( int y = 0; y < 2; ++y ) {
            auto sm = std::make_unique<submap>();
            sm->set_all_ter( ter_t_floor, true );
            sm->set_ter( point_sm_ms::zero, ter_t_wall );
            REQUIRE( buffer.add_submap( base + point_rel_sm( x, y ), sm ) );
        }
    }
}

} // namespace

TEST_CASE( "async_save_fifo_coalescing_and_read_through", "[save][async_save][save_integrity]" )
{
    safety_temp_dir tmp( "fifo" );
    std::shared_ptr<ds::async_save_writer> writer = ccb::session::make_async_save_writer();

    const std::filesystem::path plain_a = tmp.path / "a.dat";
    const std::filesystem::path plain_b = tmp.path / "b.dat";
    const std::filesystem::path zpath = tmp.path / "seg.zzip";
    const std::filesystem::path e1 = std::filesystem::u8path( "0.0.0.map" );
    const std::filesystem::path e2 = std::filesystem::u8path( "0.1.0.map" );
    const std::filesystem::path e3 = std::filesystem::u8path( "1.0.0.map" );

    ccb::session::pause_async_save_writer_for_test( *writer );
    REQUIRE( writer->enqueue_file_write( plain_a, std::make_shared<std::string>( "v1" ), true ) );
    REQUIRE( writer->enqueue_file_write( plain_a, std::make_shared<std::string>( "v2" ), true ) );
    REQUIRE( writer->enqueue_file_write( plain_b, std::make_shared<std::string>( "b1" ), true ) );

    std::shared_ptr<const std::string> looked_up;
    CHECK( writer->lookup_pending( plain_a, {}, looked_up ) ==
           ds::pending_lookup_status::payload_ready );
    REQUIRE( looked_up != nullptr );
    CHECK( *looked_up == "v2" );

    REQUIRE( writer->enqueue_file_delete( plain_a ) );
    CHECK( writer->lookup_pending( plain_a, {}, looked_up ) ==
           ds::pending_lookup_status::pending_delete );
    CHECK( looked_up == nullptr );

    std::vector<ds::zzip_entry_op> batch1;
    batch1.push_back( { e1, std::make_shared<std::string>( "[1]" ), false, false } );
    batch1.push_back( { e2, std::make_shared<std::string>( "[2]" ), false, false } );
    batch1.push_back( { e3, std::make_shared<std::string>( "[3]" ), false, false } );
    REQUIRE( writer->enqueue_zzip_batch( zpath, {}, std::move( batch1 ), 2.0 ) );

    std::vector<ds::zzip_entry_op> batch2;
    batch2.push_back( { e1, std::make_shared<std::string>( "[100]" ), false, false } );
    batch2.push_back( { e3, {}, true, false } );
    REQUIRE( writer->enqueue_zzip_batch( zpath, {}, std::move( batch2 ), 2.0 ) );

    CHECK( writer->inspect().coalesced_ops >= 2 );
    CHECK( writer->lookup_pending( zpath, e1, looked_up ) == ds::pending_lookup_status::payload_ready );
    REQUIRE( looked_up != nullptr );
    CHECK( *looked_up == "[100]" );
    CHECK( writer->lookup_pending( zpath, e3,
                                   looked_up ) == ds::pending_lookup_status::pending_delete );
    CHECK( writer->has_pending_path( zpath ) );

    ccb::session::resume_async_save_writer_for_test( *writer );
    REQUIRE( writer->flush() );
    CHECK_FALSE( writer->has_pending_path( zpath ) );
    CHECK( writer->lookup_pending( plain_a, {}, looked_up ) == ds::pending_lookup_status::not_pending );
    CHECK_FALSE( std::filesystem::exists( plain_a ) );
    CHECK( read_bytes( plain_b ) == "b1" );

    std::optional<zzip> loaded = zzip::load( zpath );
    REQUIRE( loaded.has_value() );
    const std::vector<std::byte> b1 = loaded->get_file( e1 );
    const std::vector<std::byte> b2 = loaded->get_file( e2 );
    CHECK( std::string( reinterpret_cast<const char *>( b1.data() ), b1.size() ) == "[100]" );
    CHECK( std::string( reinterpret_cast<const char *>( b2.data() ), b2.size() ) == "[2]" );
    CHECK_FALSE( loaded->has_file( e3 ) );
}

TEST_CASE( "async_save_failure_retains_payload_prevents_error_masking_and_retries",
           "[save][async_save][save_integrity]" )
{
    safety_temp_dir tmp( "failure_retain" );
    std::shared_ptr<ds::async_save_writer> writer = ccb::session::make_async_save_writer();

    const std::filesystem::path bad_file = tmp.path / "fail_first.dat";
    const std::filesystem::path ok_file = tmp.path / "succeed_later.dat";
    std::atomic<bool> fail_bad{ true };
    ccb::session::set_async_save_failure_injector_for_test(
    *writer, [&]( const std::filesystem::path & target ) -> std::string {
        if( fail_bad.load() && target == bad_file )
        {
            return "injected disk full";
        }
        return std::string();
    } );

    REQUIRE( writer->enqueue_file_write(
                 bad_file, std::make_shared<std::string>( "precious_payload" ), true ) );
    REQUIRE_FALSE( writer->flush() );
    CHECK( writer->has_error() );
    CHECK( writer->has_failed_entries() );

    // P0-2: Failed payload MUST remain readable through lookup_pending instead of being dropped!
    std::shared_ptr<const std::string> retained;
    CHECK( writer->lookup_pending( bad_file, {}, retained ) ==
           ds::pending_lookup_status::payload_ready );
    REQUIRE( retained != nullptr );
    CHECK( *retained == "precious_payload" );

    // P0-3: A later successful write to another file MUST NOT mask the earlier failure!
    REQUIRE( writer->enqueue_file_write(
                 ok_file, std::make_shared<std::string>( "later_ok" ), true ) );
    CHECK_FALSE( writer->flush() );
    CHECK( writer->has_failed_entries() );
    CHECK( read_bytes( ok_file ) == "later_ok" );

    // Even after taking the last error string, has_failed_entries() remains true until retried.
    CHECK_FALSE( writer->take_last_error().empty() );
    CHECK( writer->has_failed_entries() );
    CHECK_FALSE( writer->flush() );

    // Clear the injected failure and retry: the retained payload persists cleanly.
    fail_bad.store( false );
    writer->retry_failed();
    REQUIRE( writer->flush() );
    CHECK_FALSE( writer->has_failed_entries() );
    CHECK_FALSE( writer->has_error() );
    CHECK( read_bytes( bad_file ) == "precious_payload" );
}

TEST_CASE( "async_save_backpressure_and_terminate_timeout", "[save][async_save][save_integrity]" )
{
    safety_temp_dir tmp( "backpressure" );
    // Tiny budget (1 KiB) forces backpressure wait when multiple payloads exceed cap.
    std::shared_ptr<ds::async_save_writer> writer = ccb::session::make_async_save_writer( 1024U );
    const std::string chunk( 700U, 'Z' );
    for( int i = 0; i < 6; ++i ) {
        const std::filesystem::path p = tmp.path / ( "bp_" + std::to_string( i ) + ".dat" );
        REQUIRE( writer->enqueue_file_write( p, std::make_shared<std::string>( chunk ), true ) );
    }
    REQUIRE( writer->flush() );
    for( int i = 0; i < 6; ++i ) {
        const std::filesystem::path p = tmp.path / ( "bp_" + std::to_string( i ) + ".dat" );
        CHECK( read_bytes( p ) == chunk );
    }

    // P0-5: flush_for_terminate MUST return bounded even while worker is paused (no deadlock).
    ccb::session::pause_async_save_writer_for_test( *writer );
    REQUIRE( writer->enqueue_file_write(
                 tmp.path / "stuck.dat", std::make_shared<std::string>( "x" ), true ) );
    const auto t0 = std::chrono::steady_clock::now();
    writer->flush_for_terminate( std::chrono::milliseconds( 40 ) );
    const auto elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                                std::chrono::steady_clock::now() - t0 ).count();
    CHECK( elapsed_ms < 500 );
    ccb::session::resume_async_save_writer_for_test( *writer );
    REQUIRE( writer->flush() );
}

TEST_CASE( "async_save_prefetcher_per_archive_blocking", "[save][async_save][save_integrity]" )
{
    safety_temp_dir tmp( "prefetch" );
    const std::filesystem::path zpath_a = tmp.path / "0.0.0.zzip";
    const std::filesystem::path zpath_b = tmp.path / "1.0.0.zzip";
    const std::filesystem::path e0 = std::filesystem::u8path( "0.0.0.map" );

    {
        std::optional<zzip> za = zzip::load( zpath_a );
        std::optional<zzip> zb = zzip::load( zpath_b );
        REQUIRE( za.has_value() );
        REQUIRE( zb.has_value() );
        REQUIRE( za->add_file( e0, "[\"init-a\"]" ) );
        REQUIRE( zb->add_file( e0, "[\"init-b\"]" ) );
    }

    byte_budget budget( 4 * 1024 * 1024 );
    submap_prefetcher prefetcher( budget, 8 );
    std::shared_ptr<ds::async_save_writer> writer = ccb::session::make_async_save_writer();

    for( int round = 0; round < 8; ++round ) {
        submap_prefetcher::request_t req;
        req.om = tripoint_abs_omt( 0, 0, 0 );
        req.compressed = true;
        req.zzip_path = zpath_a;
        req.entry_name = e0;
        prefetcher.request( req, 0 );

        // Blocking archive B should not block archive A.
        std::function<void()> unblock_b = prefetcher.block_archive_path( zpath_b );
        CHECK( prefetcher.is_archive_blocked( zpath_b ) );
        CHECK_FALSE( prefetcher.is_archive_blocked( zpath_a ) );
        unblock_b();

        const std::string updated = "[\"round-" + std::to_string( round ) + "\"]";
        std::function<void()> unblock_a = prefetcher.block_archive_path( zpath_a );
        std::vector<ds::zzip_entry_op> ops;
        ops.push_back( { e0, std::make_shared<std::string>( updated ), false, false } );
        REQUIRE( writer->enqueue_zzip_batch( zpath_a, {}, std::move( ops ), 1.2, unblock_a ) );
        REQUIRE( writer->flush_path( zpath_a ) );
        CHECK_FALSE( prefetcher.is_archive_blocked( zpath_a ) );

        std::optional<zzip> check_zip = zzip::load( zpath_a );
        REQUIRE( check_zip.has_value() );
        REQUIRE( check_zip->has_file( e0 ) );
        const std::vector<std::byte> raw = check_zip->get_file( e0 );
        CHECK( std::string( reinterpret_cast<const char *>( raw.data() ), raw.size() ) == updated );
    }
    prefetcher.clear();
}

TEST_CASE( "mapbuffer_trim_refuses_eviction_while_writer_has_error",
           "[save][async_save][save_integrity]" )
{
    safety_temp_dir tmp( "trim_err" );
    const std::filesystem::path dir = tmp.path / "world";
    std::filesystem::create_directories( dir );
    std::ofstream dict( dir / "maps.dict", std::ios::binary );
    dict << std::string( 512, 'd' );
    dict.close();
    const map_storage_context ctx( world_id( std::string( 32, 'a' ) ), dim_default,
                                   cata_path( cata_path::root_path::unknown, dir ), true );
    auto uniform_lookup = []( const tripoint_abs_omt & ) {
        return oter_id( "solid_earth" );
    };

    std::shared_ptr<ds::async_save_writer> writer = ccb::session::make_async_save_writer();
    ccb::session::set_async_save_failure_injector_for_test(
    *writer, []( const std::filesystem::path & ) -> std::string {
        return "simulated read-only filesystem";
    } );
    REQUIRE( writer->enqueue_file_write(
                 tmp.path / "trigger_err.dat", std::make_shared<std::string>( "x" ), true ) );
    REQUIRE_FALSE( writer->flush() );
    REQUIRE( writer->has_failed_entries() );

    mapbuffer mb( ctx, uniform_lookup );
    mb.set_async_save_writer_for_test( writer.get() );
    const tripoint_abs_sm resident_origin( 0, 0, 0 );
    const tripoint_abs_sm distant( 40, 40, 0 );
    safety_residency_map resident( resident_origin );
    add_quad( mb, resident_origin );
    add_quad( mb, distant );
    REQUIRE( mb.submap_count() == 8 );

    // Must refuse to evict distant submaps while background writer has failed entries!
    CHECK( mb.trim( { resident }, 32 ) == 0 );
    CHECK( mb.submap_count() == 8 );
}

// Multi-threaded fork() followed by spawning an async writer thread is unsupported under TSan.
#if !defined(CATA_TEST_HAS_TSAN) && !defined(_WIN32)
TEST_CASE( "async_save_deterministic_sigkill_before_rename_preserves_zzip",
           "[save][async_save][save_integrity]" )
{
    safety_temp_dir tmp( "sigkill_det" );
    const std::filesystem::path zpath = tmp.path / "atomic.zzip";
    const std::filesystem::path plain_state = tmp.path / "state.dat";
    const std::filesystem::path seed_entry = std::filesystem::u8path( "k0.map" );

    {
        std::optional<zzip> z = zzip::load( zpath );
        REQUIRE( z.has_value() );
        REQUIRE( z->add_file( seed_entry, "VALID:k0:0\n" ) );
    }
    {
        std::ofstream fout( plain_state, std::ios::binary );
        fout << "STATE:0\n";
    }

    int ready_pipe[2];
    REQUIRE( ::pipe( ready_pipe ) == 0 );
    const pid_t pid = ::fork();
    REQUIRE( pid >= 0 );
    if( pid == 0 ) {
        ::close( ready_pipe[0] );
        std::shared_ptr<ds::async_save_writer> writer = ccb::session::make_async_save_writer();
        ccb::session::set_async_save_before_rename_hook_for_test(
        *writer, [&]( const std::filesystem::path &, const std::filesystem::path & final_path ) {
            if( final_path == zpath ) {
                const char sig = 'R';
                const ssize_t wrote = ::write( ready_pipe[1], &sig, 1 );
                ( void )wrote;
                // Wait for parent SIGKILL right before rename!
                for( ;; ) {
                    ::pause();
                }
            }
        } );
        std::vector<ds::zzip_entry_op> ops;
        ops.push_back( { seed_entry, std::make_shared<std::string>( "VALID:k0:1\n" ), false, false } );
        ( void )writer->enqueue_zzip_batch( zpath, {}, std::move( ops ), 1.1 );
        ( void )writer->flush();
        std::_Exit( 0 );
    }

    ::close( ready_pipe[1] );
    char ready_byte = 0;
    const ssize_t nread = ::read( ready_pipe[0], &ready_byte, 1 );
    ::close( ready_pipe[0] );
    REQUIRE( nread == 1 );
    REQUIRE( ready_byte == 'R' );

    ::kill( pid, SIGKILL );
    int status = 0;
    ::waitpid( pid, &status, 0 );

    // Original zzip MUST remain 100% readable with original content (never mutated in place!).
    std::optional<zzip> survivor = zzip::load( zpath );
    REQUIRE( survivor.has_value() );
    REQUIRE( survivor->has_file( seed_entry ) );
    const std::vector<std::byte> bytes = survivor->get_file( seed_entry );
    CHECK( std::string( reinterpret_cast<const char *>( bytes.data() ),
                        bytes.size() ) == "VALID:k0:0\n" );
    CHECK( read_bytes( plain_state ) == "STATE:0\n" );
}
#endif

TEST_CASE( "async_save_zzip_stack_batch_and_scoped_file_sink_roundtrip",
           "[save][async_save][zzip]" )
{
    safety_temp_dir dir( "stack" );
    const std::filesystem::path stack_dir = dir.path / "mm1";
    const std::filesystem::path aux_file = dir.path / "diary.json";
    auto writer = ccb::session::make_async_save_writer();

    ccb::session::pause_async_save_writer_for_test( *writer );
    {
        ds::scoped_async_file_sink sink( writer.get() );
        REQUIRE( write_to_file( aux_file.generic_u8string(), []( std::ostream & os ) {
            os << "{\"diary\":true}";
        }, "test diary" ) );
        std::vector<ds::zzip_entry_op> ops;
        ops.push_back( { std::filesystem::path( "0.0.0.mmr" ),
                         std::make_shared<std::string>( "{\"v\":1}" ), false, false } );
        REQUIRE( writer->enqueue_zzip_stack_batch( stack_dir, {}, std::move( ops ), 3.0 ) );
        std::vector<ds::zzip_entry_op> ops2;
        ops2.push_back( { std::filesystem::path( "0.0.0.mmr" ),
                          std::make_shared<std::string>( "{\"v\":2}" ), false, false } );
        REQUIRE( writer->enqueue_zzip_stack_batch( stack_dir, {}, std::move( ops2 ), 3.0 ) );
    }

    // While paused, read-through must return the coalesced RAM payload and aux file must be pending.
    std::shared_ptr<const std::string> pending_mmr;
    CHECK( writer->lookup_pending( stack_dir, std::filesystem::path( "0.0.0.mmr" ), pending_mmr ) ==
           ds::pending_lookup_status::payload_ready );
    REQUIRE( pending_mmr != nullptr );
    CHECK( *pending_mmr == "{\"v\":2}" );
    CHECK( writer->has_pending_path( aux_file ) );
    CHECK_FALSE( std::filesystem::exists( aux_file ) );

    ccb::session::resume_async_save_writer_for_test( *writer );
    REQUIRE( writer->flush() );
    CHECK( read_bytes( aux_file ) == "{\"diary\":true}" );

    std::shared_ptr<zzip_stack> loaded = zzip_stack::load( stack_dir );
    REQUIRE( loaded != nullptr );
    REQUIRE( loaded->has_file( std::filesystem::path( "0.0.0.mmr" ) ) );
    const std::vector<std::byte> raw = loaded->get_file( std::filesystem::path( "0.0.0.mmr" ) );
    CHECK( std::string( reinterpret_cast<const char *>( raw.data() ), raw.size() ) == "{\"v\":2}" );
}

TEST_CASE( "overmap_save_cache_parity_and_hash_skip_behavior",
           "[save][async_save][overmap]" )
{
    safety_temp_dir dir( "om_cache" );
    const std::string old_savedir = PATH_INFO::savedir();
    WORLD *const prev_world = world_generator->current_world;
    REQUIRE( prev_world != nullptr );
    PATH_INFO::set_savedir( dir.path.generic_u8string() + "/" );
    const std::string world_name = "async_om_cache";
    WORLD *const test_world = world_generator->make_new_world( world_name,
                              prev_world->active_mod_order );
    REQUIRE( test_world != nullptr );
    world_generator->set_active_world( test_world );
    const auto restore_world = [&]() {
        ( void )ds::flush_async_saves( &g->runtime() );
        overmap_buffer.clear();
        world_generator->set_active_world( prev_world );
        world_generator->delete_world( world_name, true );
        PATH_INFO::set_savedir( old_savedir );
    };

    try {
        const point_abs_om om_pos{ 0, 0 };
        overmap_special_batch batch( om_pos );
        overmap_buffer.create_custom_overmap( om_pos, batch );
        overmap &om = overmap_buffer.get( om_pos );

        const auto assert_cache_parity = [&]( const char *label ) {
            INFO( label );
            std::string cached_ter;
            std::string cached_view;
            om.serialize_to_string( cached_ter );
            om.serialize_view_to_string( cached_view );
            om.invalidate_save_caches();
            std::string fresh_ter;
            std::string fresh_view;
            om.serialize_to_string( fresh_ter );
            om.serialize_view_to_string( fresh_view );
            CHECK( cached_ter == fresh_ter );
            CHECK( cached_view == fresh_view );
        };

        assert_cache_parity( "initial" );
        om.ter_set( tripoint_om_omt( 4, 5, 0 ), oter_id( "road_ew" ) );
        assert_cache_parity( "after ter_set" );
        om.set_passable( tripoint_om_ms( 96, 120, 0 ), false );
        assert_cache_parity( "after set_passable" );
        om.set_riot_damage( tripoint_om_omt( 4, 5, 0 ) );
        assert_cache_parity( "after set_riot_damage" );
        om.add_omt_stack_argument( point_abs_omt( 4, 5 ), "param_a",
                                   cata_variant::make<cata_variant_type::int_>( 7 ) );
        assert_cache_parity( "after add_omt_stack_argument" );
        om.set_seen( tripoint_om_omt( 4, 5, 0 ), om_vision_level::full );
        assert_cache_parity( "after set_seen" );
        om.explored( tripoint_om_omt( 4, 5, 0 ) ) = true;
        assert_cache_parity( "after explored" );
        om.add_note( tripoint_om_omt( 4, 5, 0 ), "cache note" );
        om.mark_note_dangerous( tripoint_om_omt( 4, 5, 0 ), 3, true );
        om.add_extra( tripoint_om_omt( 6, 7, 0 ), map_extra_id( "mx_crater" ) );
        assert_cache_parity( "after notes and extras" );
        mongroup mg( mongroup_id( "GROUP_ZOMBIE" ), tripoint_abs_sm( 8, 10, 0 ), 12 );
        mongroup *added_mg = overmap_buffer.add_mongroup_existing( mg );
        REQUIRE( added_mg != nullptr );
        assert_cache_parity( "after add_mongroup_existing" );
        const std::vector<mongroup *> fetched_mgs = overmap_buffer.groups_at( tripoint_abs_sm( 8, 10, 0 ) );
        REQUIRE_FALSE( fetched_mgs.empty() );
        fetched_mgs.front()->population = 5;
        assert_cache_parity( "after groups_at mutation" );
        om.hordes.spawn_entity( tripoint_abs_ms( 48, 48, 0 ), mtype_id( "mon_zombie" ) );
        assert_cache_parity( "after horde spawn_entity" );
        om.vehicles[77] = om_vehicle{ tripoint_om_omt( 2, 3, 0 ), "Tracked Test" };
        assert_cache_parity( "after dynamic vehicle mutation" );

        ds::async_save_writer *const writer = ds::get_async_save_writer_or_null( g->runtime() );
        REQUIRE( writer != nullptr );
        overmap_buffer.save( true );
        REQUIRE( ds::flush_async_saves( &g->runtime() ) );
        const std::size_t batches_after_first = writer->inspect().completed_batches;

        // Second save without mutations must skip both view and terrain enqueues via XXH64 hash.
        overmap_buffer.save( true );
        REQUIRE( ds::flush_async_saves( &g->runtime() ) );
        CHECK( writer->inspect().completed_batches == batches_after_first );

        // Removing the saved file on disk must force recreation even when in-memory hash matches.
        const cata_path plr_path = overmapbuffer::player_filename( &g->runtime(), om_pos );
        REQUIRE( file_exist( plr_path ) );
        std::error_code ec;
        std::filesystem::remove( plr_path.get_unrelative_path(), ec );
        REQUIRE_FALSE( file_exist( plr_path ) );
        overmap_buffer.save( true );
        REQUIRE( ds::flush_async_saves( &g->runtime() ) );
        CHECK( file_exist( plr_path ) );
        CHECK( writer->inspect().completed_batches > batches_after_first );

        // Mutating terrain must invalidate cache and persist on reload.
        const std::size_t batches_before_mut = writer->inspect().completed_batches;
        om.ter_set( tripoint_om_omt( 8, 9, 0 ), oter_id( "house_01_north" ) );
        overmap_buffer.save( true );
        REQUIRE( ds::flush_async_saves( &g->runtime() ) );
        CHECK( writer->inspect().completed_batches > batches_before_mut );

        overmap_buffer.clear();
        overmap_buffer.init_region_layout();
        overmap &reloaded = overmap_buffer.get( om_pos );
        CHECK( reloaded.ter( tripoint_om_omt( 8, 9, 0 ) ) == oter_id( "house_01_north" ) );
        CHECK( reloaded.has_riot_damage( tripoint_om_omt( 4, 5, 0 ) ) );
        CHECK( reloaded.note( tripoint_om_omt( 4, 5, 0 ) ) == "cache note" );
        CHECK( reloaded.note_danger_radius( tripoint_om_omt( 4, 5, 0 ) ) == 3 );
    } catch( ... ) {
        restore_world();
        throw;
    }
    restore_world();
}

TEST_CASE( "async_save_inflight_stale_failure_never_overwrites_newer_success",
           "[save][async_save][save_integrity]" )
{
    safety_temp_dir tmp( "stale_fail_no_rollback" );
    const std::filesystem::path target = tmp.path / "state.json";
    auto writer = ccb::session::make_async_save_writer();

    std::mutex mu;
    std::condition_variable cv;
    bool v1_in_flight = false;
    bool v2_enqueued = false;
    int attempts = 0;

    ccb::session::set_async_save_failure_injector_for_test(
    *writer, [&]( const std::filesystem::path & p ) -> std::string {
        if( p != target )
        {
            return std::string();
        }
        std::unique_lock<std::mutex> lk( mu );
        const int cur = ++attempts;
        if( cur == 1 )
        {
            v1_in_flight = true;
            cv.notify_all();
            cv.wait( lk, [&]() {
                return v2_enqueued;
            } );
        }
        // Fail all auto-retry attempts of v1 (initial + 2 auto retries = 3 attempts);
        // succeed on v2 (attempt 4).
        if( cur <= 3 )
        {
            return "simulated transient disk error on v1";
        }
        return std::string();
    } );

    REQUIRE( writer->enqueue_file_write(
                 target, std::make_shared<std::string>( "PAYLOAD_V1" ), true ) );
    {
        std::unique_lock<std::mutex> lk( mu );
        cv.wait( lk, [&]() {
            return v1_in_flight;
        } );
    }
    REQUIRE( writer->enqueue_file_write(
                 target, std::make_shared<std::string>( "PAYLOAD_V2" ), true ) );
    {
        std::scoped_lock<std::mutex> lk( mu );
        v2_enqueued = true;
    }
    cv.notify_all();

    REQUIRE( writer->flush() );
    CHECK_FALSE( writer->has_failed_entries() );
    CHECK_FALSE( writer->has_error() );
    CHECK( read_bytes( target ) == "PAYLOAD_V2" );

    // A second flush must not replay stale failed v1 over committed v2.
    REQUIRE( writer->flush() );
    CHECK( read_bytes( target ) == "PAYLOAD_V2" );
}

TEST_CASE( "async_save_inflight_stale_zzip_failure_never_overwrites_newer_entry",
           "[save][async_save][save_integrity][zzip]" )
{
    safety_temp_dir tmp( "stale_zzip_no_rollback" );
    const std::filesystem::path zpath = tmp.path / "region.zzip";
    const std::filesystem::path entry_a = std::filesystem::u8path( "a.map" );
    const std::filesystem::path entry_b = std::filesystem::u8path( "b.map" );
    auto writer = ccb::session::make_async_save_writer();

    std::mutex mu;
    std::condition_variable cv;
    bool v1_in_flight = false;
    bool v2_enqueued = false;
    int attempts = 0;

    ccb::session::set_async_save_failure_injector_for_test(
    *writer, [&]( const std::filesystem::path & p ) -> std::string {
        if( p != zpath )
        {
            return std::string();
        }
        std::unique_lock<std::mutex> lk( mu );
        const int cur = ++attempts;
        if( cur == 1 )
        {
            v1_in_flight = true;
            cv.notify_all();
            cv.wait( lk, [&]() {
                return v2_enqueued;
            } );
        }
        if( cur <= 3 )
        {
            return "simulated transient zzip error on v1";
        }
        return std::string();
    } );

    // Batch 1 updates entry_a (will be superseded) and entry_b (still live, must be retried).
    REQUIRE( writer->enqueue_zzip_batch( zpath, {}, {
        { entry_a, std::make_shared<std::string>( "A_V1" ), false, false },
        { entry_b, std::make_shared<std::string>( "B_V1" ), false, false },
    }, 1.1 ) );
    {
        std::unique_lock<std::mutex> lk( mu );
        cv.wait( lk, [&]() {
            return v1_in_flight;
        } );
    }
    // Batch 2 supersedes ONLY entry_a with A_V2 while Batch 1 is in-flight.
    REQUIRE( writer->enqueue_zzip_batch( zpath, {}, {
        { entry_a, std::make_shared<std::string>( "A_V2" ), false, false },
    }, 1.1 ) );
    {
        std::scoped_lock<std::mutex> lk( mu );
        v2_enqueued = true;
    }
    cv.notify_all();

    // First flush drains batch 1 (fails, parking ONLY entry_b since entry_a was superseded)
    // and batch 2 (entry_a=A_V2 succeeds). entry_b is still failed so first flush returns false.
    REQUIRE_FALSE( writer->flush() );
    REQUIRE( writer->has_failed_entries() );

    // Second flush retries ONLY the still-current failed entry_b without clobbering A_V2 with A_V1.
    REQUIRE( writer->flush() );
    CHECK_FALSE( writer->has_failed_entries() );

    std::optional<zzip> z = zzip::load( zpath );
    REQUIRE( z.has_value() );
    const std::vector<std::byte> a_bytes = z->get_file( entry_a );
    const std::vector<std::byte> b_bytes = z->get_file( entry_b );
    CHECK( std::string( reinterpret_cast<const char *>( a_bytes.data() ), a_bytes.size() ) == "A_V2" );
    CHECK( std::string( reinterpret_cast<const char *>( b_bytes.data() ), b_bytes.size() ) == "B_V1" );
}

TEST_CASE( "async_save_zzip_stack_concurrent_worker_and_reader_isolation",
           "[save][async_save][zzip]" )
{
    safety_temp_dir tmp( "zzip_stack_mt" );
    auto writer = ccb::session::make_async_save_writer();
    const std::filesystem::path stack_dir = tmp.path / "mm1_worker";
    const std::filesystem::path reader_dir = tmp.path / "mm1_reader";

    for( int i = 0; i < 8; ++i ) {
        std::vector<ds::zzip_entry_op> ops;
        ops.push_back( { std::filesystem::u8path( std::to_string( i ) + ".mmr" ),
                         std::make_shared<std::string>( "W" + std::to_string( i ) ), false, false } );
        REQUIRE( writer->enqueue_zzip_stack_batch( stack_dir, {}, std::move( ops ), 3.0 ) );
    }

    // Simultaneously exercise zzip_stack::load on another thread without explicit rw_ctx
    // to verify thread_local ZSTD context cache isolation under TSan.
    bool reader_ok = true;
    std::string reader_error;
    std::thread reader_thread( [&]() {
        std::shared_ptr<zzip_stack> st = zzip_stack::load( reader_dir );
        if( st == nullptr ) {
            reader_ok = false;
            reader_error = "zzip_stack::load returned nullptr";
            return;
        }
        for( int i = 0; i < 8; ++i ) {
            const std::filesystem::path key =
                std::filesystem::u8path( "r" + std::to_string( i ) + ".mmr" );
            const std::string expected = "R" + std::to_string( i );
            if( !st->add_file( key, expected ) ) {
                reader_ok = false;
                reader_error = "add_file failed for " + key.generic_u8string();
                return;
            }
            const std::vector<std::byte> got = st->get_file( key );
            if( std::string( reinterpret_cast<const char *>( got.data() ),
                             got.size() ) != expected ) {
                reader_ok = false;
                reader_error = "payload mismatch for " + key.generic_u8string();
                return;
            }
        }
    } );
    REQUIRE( writer->flush() );
    reader_thread.join();
    INFO( reader_error );
    REQUIRE( reader_ok );

    std::shared_ptr<zzip_stack> check_st = zzip_stack::load( stack_dir );
    REQUIRE( check_st != nullptr );
    for( int i = 0; i < 8; ++i ) {
        const std::vector<std::byte> got =
            check_st->get_file( std::filesystem::u8path( std::to_string( i ) + ".mmr" ) );
        CHECK( std::string( reinterpret_cast<const char *>( got.data() ), got.size() ) ==
               "W" + std::to_string( i ) );
    }
}
