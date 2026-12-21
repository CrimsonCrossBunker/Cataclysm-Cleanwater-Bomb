#include "session/async_save_internal.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_set>

#if defined(_WIN32)
    #include <io.h>
    #include <windows.h>
#else
    #include <fcntl.h>
    #include <unistd.h>
#endif

#include "domains/systems/filesystem.h"
#include "domains/systems/std_hash_fs_path.h"
#include "domains/systems/zzip.h"
#include "domains/systems/zzip_stack.h"

namespace ccb::session::async_save_detail
{
namespace
{

bool fsync_file_path( const std::filesystem::path &path, std::string &error_out )
{
#if defined(_WIN32)
    HANDLE h = CreateFileW( path.c_str(), GENERIC_READ | GENERIC_WRITE,
                            FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr );
    if( h == INVALID_HANDLE_VALUE ) {
        return true; // Best-effort if file cannot be reopened for flush.
    }
    const BOOL ok = FlushFileBuffers( h );
    CloseHandle( h );
    if( !ok ) {
        error_out = "FlushFileBuffers failed for \"" + path.generic_u8string() + "\"";
        return false;
    }
    return true;
#else
    const int fd = ::open( path.c_str(), O_RDWR );
    if( fd < 0 ) {
        const int rfd = ::open( path.c_str(), O_RDONLY );
        if( rfd < 0 ) {
            return true;
        }
        const int rc = ::fsync( rfd );
        ::close( rfd );
        if( rc != 0 ) {
            error_out = "fsync failed for \"" + path.generic_u8string() + "\"";
            return false;
        }
        return true;
    }
    const int rc = ::fsync( fd );
    ::close( fd );
    if( rc != 0 ) {
        error_out = "fsync failed for \"" + path.generic_u8string() + "\"";
        return false;
    }
    return true;
#endif
}

std::filesystem::path make_compact_tmp_path( const std::filesystem::path &target )
{
    return std::filesystem::u8path( target.generic_u8string() + ".compact.tmp" );
}

bool check_injected_failure( const io_test_hooks &hooks,
                             const std::filesystem::path &target,
                             std::string &error_out )
{
    if( hooks.inject_failure ) {
        std::string injected = hooks.inject_failure( target );
        if( !injected.empty() ) {
            error_out = std::move( injected );
            return true;
        }
    }
    return false;
}

} // namespace

std::string normalize_entry_key( const std::filesystem::path &entry_name )
{
    if( entry_name.empty() ) {
        return std::string();
    }
    return entry_name.lexically_normal().generic_u8string();
}

std::filesystem::path make_tmp_path( const std::filesystem::path &target )
{
    return std::filesystem::u8path( target.generic_u8string() + ".tmp" );
}

bool write_raw_file_atomic( const std::filesystem::path &target,
                            const std::string &bytes,
                            const bool atomic,
                            const io_test_hooks &hooks,
                            std::string &error_out )
{
    if( check_injected_failure( hooks, target, error_out ) ) {
        return false;
    }
    const std::filesystem::path parent = target.parent_path();
    if( !parent.empty() && !assure_dir_exist( parent ) ) {
        error_out = "Failed creating directory for \"" + target.generic_u8string() + "\"";
        return false;
    }
    const std::filesystem::path dest = atomic ? make_tmp_path( target ) : target;
    {
        std::ofstream fout( dest, std::ios::binary | std::ios::trunc );
        if( !fout.is_open() ) {
            error_out = "Failed opening \"" + dest.generic_u8string() + "\" for write";
            return false;
        }
        if( !bytes.empty() ) {
            fout.write( bytes.data(), static_cast<std::streamsize>( bytes.size() ) );
        }
        fout.flush();
        if( !fout.good() ) {
            fout.close();
            if( atomic ) {
                remove_file( dest );
            }
            error_out = "Failed writing bytes to \"" + dest.generic_u8string() + "\"";
            return false;
        }
        fout.close();
        if( !fout.good() ) {
            if( atomic ) {
                remove_file( dest );
            }
            error_out = "Failed closing \"" + dest.generic_u8string() + "\"";
            return false;
        }
    }
    if( atomic ) {
        if( !fsync_file_path( dest, error_out ) ) {
            remove_file( dest );
            return false;
        }
        if( hooks.before_rename ) {
            hooks.before_rename( dest, target );
        }
        if( !rename_file( dest, target ) ) {
            remove_file( dest );
            error_out = "Failed renaming \"" + dest.generic_u8string() + "\" to \"" +
                        target.generic_u8string() + "\"";
            return false;
        }
    }
    return true;
}

bool delete_raw_file( const std::filesystem::path &target,
                      const io_test_hooks &hooks,
                      std::string &error_out )
{
    if( check_injected_failure( hooks, target, error_out ) ) {
        return false;
    }
    if( !file_exist( target ) ) {
        return true;
    }
    if( !remove_file( target ) && file_exist( target ) ) {
        error_out = "Failed removing \"" + target.generic_u8string() + "\"";
        return false;
    }
    return true;
}

bool execute_zzip_batch_atomic( const queued_task &work,
                                zzip_rw_context &rw_ctx,
                                const io_test_hooks &hooks,
                                std::string &error_out )
{
    if( check_injected_failure( hooks, work.target_path, error_out ) ) {
        return false;
    }
    bool all_if_exists_removes = !work.zzip_ops.empty();
    for( const zzip_queued_entry &op : work.zzip_ops ) {
        if( !op.remove || !op.remove_only_if_exists ) {
            all_if_exists_removes = false;
            break;
        }
    }
    if( work.zzip_ops.empty() || ( all_if_exists_removes && !file_exist( work.target_path ) ) ) {
        return true;
    }

    const std::filesystem::path parent = work.target_path.parent_path();
    if( !parent.empty() && !assure_dir_exist( parent ) ) {
        error_out = "Failed creating archive directory for \"" + work.target_path.generic_u8string() + "\"";
        return false;
    }

    // Mutate a staged `.tmp` copy of the archive so crashes/SIGKILL never corrupt the live file.
    const std::filesystem::path stage_path = make_tmp_path( work.target_path );
    const std::filesystem::path compact_path = make_compact_tmp_path( work.target_path );
    std::error_code ec;
    std::filesystem::remove( stage_path, ec );
    ec.clear();
    std::filesystem::remove( compact_path, ec );
    ec.clear();

    if( file_exist( work.target_path ) ) {
        if( !std::filesystem::copy_file(
                work.target_path, stage_path,
                std::filesystem::copy_options::overwrite_existing, ec ) || ec ) {
            std::filesystem::remove( stage_path, ec );
            error_out = "Failed staging archive copy \"" + stage_path.generic_u8string() + "\"";
            return false;
        }
    }

    auto cleanup_temps = [&]() {
        std::error_code rm_ec;
        std::filesystem::remove( stage_path, rm_ec );
        rm_ec.clear();
        std::filesystem::remove( compact_path, rm_ec );
    };

    std::filesystem::path publish_path = stage_path;
    {
        std::optional<zzip> zip = zzip::load_with_context( stage_path, work.dict_path, rw_ctx );
        if( !zip ) {
            cleanup_temps();
            error_out = "Failed opening staged compressed archive \"" + stage_path.generic_u8string() + "\"";
            return false;
        }

        std::unordered_set<std::filesystem::path, std_fs_path_hash> to_delete;
        for( const zzip_queued_entry &op : work.zzip_ops ) {
            if( op.remove ) {
                if( !op.remove_only_if_exists || zip->has_file( op.entry_name ) ) {
                    to_delete.insert( op.entry_name );
                }
                continue;
            }
            const std::string_view content =
                op.payload ? std::string_view( *op.payload ) : std::string_view();
            if( !zip->add_file( op.entry_name, content ) ) {
                zip.reset();
                cleanup_temps();
                error_out = "Failed writing entry \"" + op.entry_name.generic_u8string() +
                            "\" to archive \"" + work.target_path.generic_u8string() + "\"";
                return false;
            }
        }

        if( !to_delete.empty() && !zip->delete_files( to_delete ) ) {
            zip.reset();
            cleanup_temps();
            error_out = "Failed deleting entries from archive \"" + work.target_path.generic_u8string() + "\"";
            return false;
        }

        if( work.compact_bloat_factor >= 0.0 ) {
            const zzip::compact_status cst =
                zip->compact_to_with_context_status( compact_path, work.compact_bloat_factor, rw_ctx );
            if( cst == zzip::compact_status::failed ) {
                zip.reset();
                cleanup_temps();
                error_out = "Failed compacting archive \"" + work.target_path.generic_u8string() + "\"";
                return false;
            }
            if( cst == zzip::compact_status::compacted ) {
                publish_path = compact_path;
            }
        }
    }

    if( !fsync_file_path( publish_path, error_out ) ) {
        cleanup_temps();
        return false;
    }
    if( hooks.before_rename ) {
        hooks.before_rename( publish_path, work.target_path );
    }
    if( !rename_file( publish_path, work.target_path ) ) {
        cleanup_temps();
        error_out = "Failed atomically replacing archive \"" + work.target_path.generic_u8string() + "\"";
        return false;
    }
    if( publish_path != stage_path ) {
        std::error_code rm_ec;
        std::filesystem::remove( stage_path, rm_ec );
    }
    return true;
}

bool execute_zzip_stack_batch( const queued_task &work,
                               zzip_rw_context &rw_ctx,
                               const io_test_hooks &hooks,
                               std::string &error_out )
{
    if( hooks.inject_failure ) {
        const std::string injected = hooks.inject_failure( work.target_path );
        if( !injected.empty() ) {
            error_out = injected;
            return false;
        }
    }
    if( !assure_dir_exist( work.target_path ) ) {
        error_out = "Failed creating zzip_stack directory \"" +
                    work.target_path.generic_u8string() + "\"";
        return false;
    }
    std::shared_ptr<zzip_stack> stack =
        zzip_stack::load_with_context( work.target_path, work.dict_path, rw_ctx );
    if( !stack ) {
        error_out = "Failed opening zzip_stack \"" + work.target_path.generic_u8string() + "\"";
        return false;
    }
    std::unordered_set<std::filesystem::path, std_fs_path_hash> to_delete;
    for( const zzip_queued_entry &op : work.zzip_ops ) {
        if( op.remove ) {
            if( !op.remove_only_if_exists || stack->has_file( op.entry_name ) ) {
                to_delete.insert( op.entry_name );
            }
            continue;
        }
        const std::string_view content =
            op.payload ? std::string_view( *op.payload ) : std::string_view();
        if( !stack->add_file( op.entry_name, content ) ) {
            error_out = "Failed writing entry \"" + op.entry_name.generic_u8string() +
                        "\" to zzip_stack \"" + work.target_path.generic_u8string() + "\"";
            return false;
        }
    }
    if( !to_delete.empty() && !stack->delete_files( to_delete ) ) {
        error_out = "Failed deleting entries from zzip_stack \"" +
                    work.target_path.generic_u8string() + "\"";
        return false;
    }
    if( work.compact_bloat_factor >= 0.0 ) {
        if( !stack->compact( work.compact_bloat_factor ) ) {
            error_out = "Failed compacting zzip_stack \"" +
                        work.target_path.generic_u8string() + "\"";
            return false;
        }
    }
    return true;
}

} // namespace ccb::session::async_save_detail
