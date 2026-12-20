#include "sim/session/save_writer_port.h"

#include <memory>
#include <string>

#include "sim/world/world_runtime.h"

namespace ccb::domains::savegame
{
namespace
{

ISaveWriterBackend *&backend_storage() noexcept
{
    static ISaveWriterBackend *backend = nullptr;
    return backend;
}

} // namespace

std::string normalize_save_path_key( const std::filesystem::path &path )
{
    return path.lexically_normal().generic_u8string();
}

void register_save_writer_backend( ISaveWriterBackend *const backend ) noexcept
{
    backend_storage() = backend;
}

ISaveWriterBackend *save_writer_backend() noexcept
{
    return backend_storage();
}

ISaveWriterPort *get_save_writer_or_null( ccb::sim::WorldRuntime &wr )
{
    ISaveWriterBackend *const backend = backend_storage();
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
    ISaveWriterBackend *const backend = backend_storage();
    if( backend != nullptr ) {
        backend->flush_all_for_terminate( timeout );
    }
}

} // namespace ccb::domains::savegame
