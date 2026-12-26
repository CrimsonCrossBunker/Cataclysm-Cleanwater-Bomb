#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "sim/session/save_writer_port.h"
#include "sim/world/world_runtime.h"

namespace
{

int checks = 0;

void check( const bool ok, const char *const message )
{
    ++checks;
    if( !ok ) {
        std::cerr << "FAIL: " << message << '\n';
        std::quick_exit( 1 );
    }
}

namespace sp = ccb::domains::savegame;

class mock_save_writer final : public sp::ISaveWriterPort
{
    public:
        bool flush_result = true;
        int flush_calls = 0;
        int terminate_calls = 0;
        bool has_err = false;
        bool has_failed = false;
        std::uint64_t committed_gen = 0;
        std::string last_err;

        bool enqueue_file_write( const std::filesystem::path &,
                                 std::shared_ptr<const std::string>, bool,
                                 std::function<void()> on_drained ) override {
            if( on_drained ) {
                on_drained();
            }
            return true;
        }
        bool enqueue_file_delete( const std::filesystem::path &,
                                  std::function<void()> on_drained ) override {
            if( on_drained ) {
                on_drained();
            }
            return true;
        }
        bool enqueue_zzip_batch( const std::filesystem::path &,
                                 const std::filesystem::path &,
                                 std::vector<sp::zzip_entry_op>, double,
                                 std::function<void()> on_drained ) override {
            if( on_drained ) {
                on_drained();
            }
            return true;
        }
        bool enqueue_zzip_stack_batch( const std::filesystem::path &,
                                       const std::filesystem::path &,
                                       std::vector<sp::zzip_entry_op>, double,
                                       std::function<void()> on_drained ) override {
            if( on_drained ) {
                on_drained();
            }
            return true;
        }
        sp::pending_lookup_status lookup_pending(
            const std::filesystem::path &, const std::filesystem::path &,
            std::shared_ptr<const std::string> &out_payload ) const override {
            out_payload.reset();
            return sp::pending_lookup_status::not_pending;
        }
        bool has_pending_path( const std::filesystem::path & ) const override {
            return false;
        }
        bool flush_path( const std::filesystem::path & ) override {
            return flush_result;
        }
        bool flush() override {
            ++flush_calls;
            return flush_result;
        }
        bool flush_for_terminate( std::chrono::milliseconds ) noexcept override {
            ++terminate_calls;
            return true;
        }
        void note_generation_committed( const std::uint64_t gen ) noexcept override {
            if( gen > committed_gen ) {
                committed_gen = gen;
            }
        }
        std::uint64_t committed_generation() const noexcept override {
            return committed_gen;
        }
        bool has_error() const override {
            return has_err;
        }
        bool has_failed_entries() const override {
            return has_failed;
        }
        void retry_failed() override {
            has_failed = false;
        }
        std::string take_last_error() override {
            has_err = false;
            return std::exchange( last_err, std::string() );
        }
        sp::save_writer_status inspect() const override {
            return {};
        }
};

class mock_save_writer_backend final : public sp::ISaveWriterBackend
{
    public:
        int create_calls = 0;
        int terminate_calls = 0;
        bool throw_on_terminate = false;
        std::vector<std::shared_ptr<mock_save_writer>> created;

        std::shared_ptr<sp::ISaveWriterPort> create_writer( std::size_t ) override {
            ++create_calls;
            auto w = std::make_shared<mock_save_writer>();
            created.push_back( w );
            return w;
        }

        void flush_all_for_terminate( std::chrono::milliseconds ) noexcept override {
            ++terminate_calls;
            for( const auto &w : created ) {
                w->flush_for_terminate( std::chrono::milliseconds( 50 ) );
            }
        }
};

void test_null_backend_and_path_normalization()
{
    sp::register_save_writer_backend( nullptr );
    check( sp::save_writer_backend() == nullptr, "backend starts null" );

    ccb::sim::WorldRuntime wr( ccb::sim::WorldRuntimeServices{} );
    check( sp::get_save_writer_or_null( wr ) == nullptr,
           "get_save_writer_or_null returns nullptr when no backend registered" );
    check( sp::find_save_writer( &wr ) == nullptr,
           "find_save_writer returns nullptr when slot empty" );
    check( sp::find_save_writer( nullptr ) == nullptr,
           "find_save_writer(nullptr) returns nullptr" );
    check( sp::flush_async_saves( &wr ),
           "flush_async_saves succeeds as no-op when no writer exists" );
    check( sp::flush_async_saves( nullptr ),
           "flush_async_saves(nullptr) succeeds as no-op" );
    sp::flush_all_async_saves_on_terminate( std::chrono::milliseconds( 50 ) );

    const std::string k1 = sp::normalize_save_path_key(
                               std::filesystem::path( "save/world/./maps/../maps/0.0.0.zzip" ) );
    const std::string k2 = sp::normalize_save_path_key(
                               std::filesystem::path( "save/world/maps/0.0.0.zzip" ) );
    check( k1 == k2, "normalize_save_path_key canonicalizes relative dot segments" );
}

void test_backend_registration_and_world_slot_isolation()
{
    mock_save_writer_backend backend;
    sp::register_save_writer_backend( &backend );
    check( sp::save_writer_backend() == &backend, "backend registered" );

    ccb::sim::WorldRuntime wr1( ccb::sim::WorldRuntimeServices{} );
    ccb::sim::WorldRuntime wr2( ccb::sim::WorldRuntimeServices{} );

    sp::ISaveWriterPort *w1 = sp::get_save_writer_or_null( wr1 );
    check( w1 != nullptr, "wr1 creates writer via backend" );
    check( sp::get_save_writer_or_null( wr1 ) == w1, "wr1 caches same writer in domain slot" );
    check( sp::find_save_writer( &wr1 ) == w1, "find_save_writer locates cached writer" );
    check( backend.create_calls == 1, "only one writer created for wr1" );

    sp::ISaveWriterPort *w2 = sp::get_save_writer_or_null( wr2 );
    check( w2 != nullptr && w2 != w1, "wr2 gets isolated writer instance" );
    check( backend.create_calls == 2, "two writers created across two WorldRuntimes" );

    auto *m1 = static_cast<mock_save_writer *>( w1 );
    auto *m2 = static_cast<mock_save_writer *>( w2 );
    m1->flush_result = true;
    m2->flush_result = false;
    check( sp::flush_async_saves( &wr1 ), "flush_async_saves propagates true" );
    check( !sp::flush_async_saves( &wr2 ), "flush_async_saves propagates false" );
    check( m1->flush_calls == 1 && m2->flush_calls == 1, "flush dispatched to exact writer" );

    sp::flush_all_async_saves_on_terminate( std::chrono::milliseconds( 100 ) );
    check( backend.terminate_calls == 1, "terminate flush delegated to backend" );
    check( m1->terminate_calls == 1 && m2->terminate_calls == 1,
           "terminate flush reached all live writers" );

    sp::register_save_writer_backend( nullptr );
}

} // namespace

int main()
{
    test_null_backend_and_path_normalization();
    test_backend_registration_and_world_slot_isolation();
    std::cout << "async_save_writer_test: " << checks << " checks passed.\n";
    return 0;
}
