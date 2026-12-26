#include "sim/session/save_writer_port.h"

#include <atomic>
#include <memory>
#include <string>
#include <unordered_map>

#include "sim/prompts/prompt_port_registry.h"
#include "sim/world/world_runtime.h"

namespace ccb::domains::savegame
{
namespace
{

std::unordered_map<const ccb::sim::WorldRuntime *, save_generation_state> &
generation_state_map()
{
    static std::unordered_map<const ccb::sim::WorldRuntime *, save_generation_state> states;
    return states;
}

} // namespace

std::string normalize_save_path_key( const std::filesystem::path &path )
{
    return path.lexically_normal().generic_u8string();
}

void register_save_writer_backend( ISaveWriterBackend *const backend ) noexcept
{
    ccb::sim::prompts::save_writer_backend_slot().store( backend, std::memory_order_release );
}

ISaveWriterBackend *save_writer_backend() noexcept
{
    return static_cast<ISaveWriterBackend *>(
               ccb::sim::prompts::save_writer_backend_slot().load( std::memory_order_acquire ) );
}

ISaveWriterPort *get_save_writer_or_null( ccb::sim::WorldRuntime &wr )
{
    ISaveWriterBackend *const backend = save_writer_backend();
    if( backend == nullptr ) {
        return find_save_writer( &wr );
    }
    const std::shared_ptr<void> slot = wr.get_or_init_cache_slot(
                                           ccb::sim::WorldDomainSlot::async_save_writer,
    [backend]() -> std::shared_ptr<void> {
        return backend->create_writer( kDefaultMaxPendingSaveBytes );
    } );
    return static_cast<ISaveWriterPort *>( slot.get() );
}

ISaveWriterPort *find_save_writer( ccb::sim::WorldRuntime *const wr )
{
    if( wr == nullptr ) {
        return nullptr;
    }
    return static_cast<ISaveWriterPort *>(
               wr->domain_slot( ccb::sim::WorldDomainSlot::async_save_writer ).get() );
}

bool flush_async_saves( ccb::sim::WorldRuntime *const wr )
{
    ISaveWriterPort *const writer = find_save_writer( wr );
    return writer == nullptr ? true : writer->flush();
}

void flush_all_async_saves_on_terminate( const std::chrono::milliseconds timeout ) noexcept
{
    ISaveWriterBackend *const backend = save_writer_backend();
    if( backend != nullptr ) {
        backend->flush_all_for_terminate( timeout );
    }
}

ISaveWriterPort *active_async_file_sink() noexcept
{
    ISaveWriterBackend *const backend = save_writer_backend();
    return backend != nullptr ? backend->active_file_sink() : nullptr;
}

scoped_async_file_sink::scoped_async_file_sink( ISaveWriterPort *const writer ) noexcept
{
    ISaveWriterBackend *const backend = save_writer_backend();
    previous_ = backend != nullptr ? backend->swap_active_file_sink( writer ) : nullptr;
}

scoped_async_file_sink::~scoped_async_file_sink() noexcept
{
    ISaveWriterBackend *const backend = save_writer_backend();
    if( backend != nullptr ) {
        ( void )backend->swap_active_file_sink( previous_ );
    }
}

save_generation_state &get_save_generation_state( const ccb::sim::WorldRuntime *const wr )
{
    return generation_state_map()[wr];
}

void reset_save_generation_state( const ccb::sim::WorldRuntime *const wr )
{
    generation_state_map().erase( wr );
    if( ISaveWriterPort *const writer = find_save_writer( const_cast<ccb::sim::WorldRuntime *>
                                        ( wr ) ) ) {
        writer->reset_committed_generation();
    }
}

bool has_pending_async_save_path( const ccb::sim::WorldRuntime *const wr,
                                  const std::filesystem::path &path )
{
    ISaveWriterPort *const sink = active_async_file_sink();
    if( sink != nullptr && sink->has_pending_path( path ) ) {
        return true;
    }
    ISaveWriterPort *const writer = find_save_writer( const_cast<ccb::sim::WorldRuntime *>( wr ) );
    return writer != nullptr && writer->has_pending_path( path );
}

} // namespace ccb::domains::savegame
