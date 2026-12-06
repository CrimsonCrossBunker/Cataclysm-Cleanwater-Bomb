#include "sim/world/opaque_sync.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <system_error>
#include <thread>
#include <type_traits>
#include <utility>

#include "session/thread_pool.h"

namespace ccb::sim
{

struct OpaqueMutex::Impl {
    std::mutex mutex;
};

struct OpaqueRecursiveMutex::Impl {
    std::recursive_mutex mutex;
};

struct OpaqueSharedMutex::Impl {
    std::shared_mutex mutex;
};

OpaqueMutex::OpaqueMutex() : impl_( std::make_unique<Impl>() ) {}
OpaqueMutex::~OpaqueMutex() noexcept = default;

void OpaqueMutex::lock()
{
    impl_->mutex.lock();
}

bool OpaqueMutex::try_lock()
{
    return impl_->mutex.try_lock();
}

void OpaqueMutex::unlock() noexcept
{
    if( impl_ ) {
        impl_->mutex.unlock();
    }
}

OpaqueRecursiveMutex::OpaqueRecursiveMutex() : impl_( std::make_unique<Impl>() ) {}
OpaqueRecursiveMutex::~OpaqueRecursiveMutex() noexcept = default;

void OpaqueRecursiveMutex::lock()
{
    impl_->mutex.lock();
}

bool OpaqueRecursiveMutex::try_lock()
{
    return impl_->mutex.try_lock();
}

void OpaqueRecursiveMutex::unlock() noexcept
{
    if( impl_ ) {
        impl_->mutex.unlock();
    }
}

OpaqueSharedMutex::OpaqueSharedMutex() : impl_( std::make_unique<Impl>() ) {}
OpaqueSharedMutex::~OpaqueSharedMutex() noexcept = default;

void OpaqueSharedMutex::lock()
{
    impl_->mutex.lock();
}

bool OpaqueSharedMutex::try_lock()
{
    return impl_->mutex.try_lock();
}

void OpaqueSharedMutex::unlock() noexcept
{
    if( impl_ ) {
        impl_->mutex.unlock();
    }
}

void OpaqueSharedMutex::lock_shared()
{
    impl_->mutex.lock_shared();
}

bool OpaqueSharedMutex::try_lock_shared()
{
    return impl_->mutex.try_lock_shared();
}

void OpaqueSharedMutex::unlock_shared() noexcept
{
    if( impl_ ) {
        impl_->mutex.unlock_shared();
    }
}

OpaqueLock::OpaqueLock( OpaqueMutex &mutex )
    : target_( &mutex ), kind_( Kind::mutex )
{
    mutex.lock();
}

OpaqueLock::OpaqueLock( OpaqueRecursiveMutex &mutex )
    : target_( &mutex ), kind_( Kind::recursive_mutex )
{
    mutex.lock();
}

OpaqueLock::OpaqueLock( OpaqueSharedMutex &mutex )
    : target_( &mutex ), kind_( Kind::shared_mutex )
{
    mutex.lock();
}

OpaqueLock::~OpaqueLock() noexcept
{
    if( target_ == nullptr ) {
        return;
    }
    switch( kind_ ) {
        case Kind::mutex:
            static_cast<OpaqueMutex *>( target_ )->unlock();
            break;
        case Kind::recursive_mutex:
            static_cast<OpaqueRecursiveMutex *>( target_ )->unlock();
            break;
        case Kind::shared_mutex:
            static_cast<OpaqueSharedMutex *>( target_ )->unlock();
            break;
    }
}

OpaqueSharedLock::OpaqueSharedLock( OpaqueSharedMutex &mutex )
    : mutex_( &mutex )
{
    lock();
}

OpaqueSharedLock::OpaqueSharedLock( OpaqueSharedMutex &mutex, OpaqueDeferLockTag ) noexcept
    : mutex_( &mutex )
{
}

OpaqueSharedLock::OpaqueSharedLock( OpaqueSharedMutex &mutex, OpaqueTryToLockTag )
    : mutex_( &mutex ), owns_( mutex.try_lock_shared() )
{
}

OpaqueSharedLock::~OpaqueSharedLock() noexcept
{
    if( owns_ && mutex_ != nullptr ) {
        mutex_->unlock_shared();
    }
}

OpaqueSharedLock::OpaqueSharedLock( OpaqueSharedLock &&other ) noexcept
    : mutex_( other.mutex_ ), owns_( other.owns_ )
{
    other.mutex_ = nullptr;
    other.owns_ = false;
}

OpaqueSharedLock &OpaqueSharedLock::operator=( OpaqueSharedLock &&other ) noexcept
{
    if( this == &other ) {
        return *this;
    }
    if( owns_ && mutex_ != nullptr ) {
        mutex_->unlock_shared();
    }
    mutex_ = other.mutex_;
    owns_ = other.owns_;
    other.mutex_ = nullptr;
    other.owns_ = false;
    return *this;
}

void OpaqueSharedLock::lock()
{
    if( mutex_ == nullptr ) {
        throw std::system_error( std::make_error_code( std::errc::operation_not_permitted ) );
    }
    if( owns_ ) {
        throw std::system_error( std::make_error_code( std::errc::resource_deadlock_would_occur ) );
    }
    mutex_->lock_shared();
    owns_ = true;
}

bool OpaqueSharedLock::try_lock()
{
    if( mutex_ == nullptr ) {
        throw std::system_error( std::make_error_code( std::errc::operation_not_permitted ) );
    }
    if( owns_ ) {
        throw std::system_error( std::make_error_code( std::errc::resource_deadlock_would_occur ) );
    }
    owns_ = mutex_->try_lock_shared();
    return owns_;
}

void OpaqueSharedLock::unlock()
{
    if( !owns_ || mutex_ == nullptr ) {
        throw std::system_error( std::make_error_code( std::errc::operation_not_permitted ) );
    }
    mutex_->unlock_shared();
    owns_ = false;
}

void OpaqueSharedLock::swap( OpaqueSharedLock &other ) noexcept
{
    std::swap( mutex_, other.mutex_ );
    std::swap( owns_, other.owns_ );
}

OpaqueUniqueLock::OpaqueUniqueLock( OpaqueMutex &mutex )
    : target_( &mutex ), kind_( Kind::mutex )
{
    lock();
}

OpaqueUniqueLock::OpaqueUniqueLock( OpaqueRecursiveMutex &mutex )
    : target_( &mutex ), kind_( Kind::recursive_mutex )
{
    lock();
}

OpaqueUniqueLock::OpaqueUniqueLock( OpaqueSharedMutex &mutex )
    : target_( &mutex ), kind_( Kind::shared_mutex )
{
    lock();
}

OpaqueUniqueLock::OpaqueUniqueLock( OpaqueMutex &mutex, OpaqueDeferLockTag ) noexcept
    : target_( &mutex ), kind_( Kind::mutex )
{
}

OpaqueUniqueLock::OpaqueUniqueLock( OpaqueRecursiveMutex &mutex, OpaqueDeferLockTag ) noexcept
    : target_( &mutex ), kind_( Kind::recursive_mutex )
{
}

OpaqueUniqueLock::OpaqueUniqueLock( OpaqueSharedMutex &mutex, OpaqueDeferLockTag ) noexcept
    : target_( &mutex ), kind_( Kind::shared_mutex )
{
}

OpaqueUniqueLock::OpaqueUniqueLock( OpaqueMutex &mutex, OpaqueTryToLockTag )
    : target_( &mutex ), kind_( Kind::mutex ), owns_( mutex.try_lock() )
{
}

OpaqueUniqueLock::OpaqueUniqueLock( OpaqueRecursiveMutex &mutex, OpaqueTryToLockTag )
    : target_( &mutex ), kind_( Kind::recursive_mutex ), owns_( mutex.try_lock() )
{
}

OpaqueUniqueLock::OpaqueUniqueLock( OpaqueSharedMutex &mutex, OpaqueTryToLockTag )
    : target_( &mutex ), kind_( Kind::shared_mutex ), owns_( mutex.try_lock() )
{
}

OpaqueUniqueLock::~OpaqueUniqueLock() noexcept
{
    if( owns_ && target_ != nullptr ) {
        unlock_target();
    }
}

OpaqueUniqueLock::OpaqueUniqueLock( OpaqueUniqueLock &&other ) noexcept
    : target_( other.target_ ), kind_( other.kind_ ), owns_( other.owns_ )
{
    other.target_ = nullptr;
    other.kind_ = Kind::none;
    other.owns_ = false;
}

OpaqueUniqueLock &OpaqueUniqueLock::operator=( OpaqueUniqueLock &&other ) noexcept
{
    if( this == &other ) {
        return *this;
    }
    if( owns_ && target_ != nullptr ) {
        unlock_target();
    }
    target_ = other.target_;
    kind_ = other.kind_;
    owns_ = other.owns_;
    other.target_ = nullptr;
    other.kind_ = Kind::none;
    other.owns_ = false;
    return *this;
}

void OpaqueUniqueLock::lock_target()
{
    switch( kind_ ) {
        case Kind::none:
            break;
        case Kind::mutex:
            static_cast<OpaqueMutex *>( target_ )->lock();
            break;
        case Kind::recursive_mutex:
            static_cast<OpaqueRecursiveMutex *>( target_ )->lock();
            break;
        case Kind::shared_mutex:
            static_cast<OpaqueSharedMutex *>( target_ )->lock();
            break;
    }
}

bool OpaqueUniqueLock::try_lock_target()
{
    switch( kind_ ) {
        case Kind::none:
            return false;
        case Kind::mutex:
            return static_cast<OpaqueMutex *>( target_ )->try_lock();
        case Kind::recursive_mutex:
            return static_cast<OpaqueRecursiveMutex *>( target_ )->try_lock();
        case Kind::shared_mutex:
            return static_cast<OpaqueSharedMutex *>( target_ )->try_lock();
    }
    return false;
}

void OpaqueUniqueLock::unlock_target() noexcept
{
    switch( kind_ ) {
        case Kind::none:
            break;
        case Kind::mutex:
            static_cast<OpaqueMutex *>( target_ )->unlock();
            break;
        case Kind::recursive_mutex:
            static_cast<OpaqueRecursiveMutex *>( target_ )->unlock();
            break;
        case Kind::shared_mutex:
            static_cast<OpaqueSharedMutex *>( target_ )->unlock();
            break;
    }
}

void OpaqueUniqueLock::lock()
{
    if( target_ == nullptr || kind_ == Kind::none ) {
        throw std::system_error( std::make_error_code( std::errc::operation_not_permitted ) );
    }
    if( owns_ ) {
        throw std::system_error( std::make_error_code( std::errc::resource_deadlock_would_occur ) );
    }
    lock_target();
    owns_ = true;
}

bool OpaqueUniqueLock::try_lock()
{
    if( target_ == nullptr || kind_ == Kind::none ) {
        throw std::system_error( std::make_error_code( std::errc::operation_not_permitted ) );
    }
    if( owns_ ) {
        throw std::system_error( std::make_error_code( std::errc::resource_deadlock_would_occur ) );
    }
    owns_ = try_lock_target();
    return owns_;
}

void OpaqueUniqueLock::unlock()
{
    if( !owns_ || target_ == nullptr || kind_ == Kind::none ) {
        throw std::system_error( std::make_error_code( std::errc::operation_not_permitted ) );
    }
    unlock_target();
    owns_ = false;
}

void OpaqueUniqueLock::swap( OpaqueUniqueLock &other ) noexcept
{
    std::swap( target_, other.target_ );
    std::swap( kind_, other.kind_ );
    std::swap( owns_, other.owns_ );
}

void parallel_for_indices( const int count, const std::function<void( int )> &fn )
{
    if( count <= 0 || !fn ) {
        return;
    }
    parallel_for( 0, count, fn );
}

void parallel_for_compute_indices( const int count, const std::function<void( int )> &fn )
{
    if( count <= 0 || !fn ) {
        return;
    }
    parallel_for_compute( 0, count, fn );
}

unsigned int hardware_concurrency_hint() noexcept
{
    return std::thread::hardware_concurrency();
}

bool is_worker_thread()
{
    return is_pool_worker_thread();
}

std::uint64_t current_thread_token() noexcept
{
    const std::thread::id id = std::this_thread::get_id();
    static_assert( sizeof( id ) <= sizeof( std::uint64_t ),
                   "std::thread::id exceeds 64-bit opaque thread token" );
    static_assert( std::is_trivially_copyable_v<std::thread::id>,
                   "std::thread::id must be trivially copyable" );
    std::uint64_t token = 0;
    std::memcpy( &token, &id, sizeof( id ) );
    return token;
}

void sleep_for_ms( const int milliseconds )
{
    if( milliseconds > 0 ) {
        std::this_thread::sleep_for( std::chrono::milliseconds( milliseconds ) );
    }
}

} // namespace ccb::sim
