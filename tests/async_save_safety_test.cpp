#include <atomic>
#include <chrono>
#include <csignal>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#if !defined(_WIN32)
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
    CHECK( writer->lookup_pending( plain_a, {}, looked_up ) == ds::pending_lookup_status::payload_ready );
    REQUIRE( looked_up != nullptr );
    CHECK( *looked_up == "v2" );

    REQUIRE( writer->enqueue_file_delete( plain_a ) );
    CHECK( writer->lookup_pending( plain_a, {}, looked_up ) == ds::pending_lookup_status::pending_delete );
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
    CHECK( writer->lookup_pending( zpath, e3, looked_up ) == ds::pending_lookup_status::pending_delete );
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
        if( fail_bad.load() && target == bad_file ) {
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
    CHECK( writer->lookup_pending( bad_file, {}, retained ) == ds::pending_lookup_status::payload_ready );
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

#if !defined(_WIN32)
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
    CHECK( std::string( reinterpret_cast<const char *>( bytes.data() ), bytes.size() ) == "VALID:k0:0\n" );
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
