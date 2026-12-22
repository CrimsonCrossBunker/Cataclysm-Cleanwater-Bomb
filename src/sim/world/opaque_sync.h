#pragma once
#ifndef CATA_SRC_SIM_WORLD_OPAQUE_SYNC_H
#define CATA_SRC_SIM_WORLD_OPAQUE_SYNC_H

#include <cstdint>
#include <functional>
#include <memory>

namespace ccb::sim
{

/** Tag requesting deferred lock acquisition on OpaqueSharedLock / OpaqueUniqueLock. */
struct OpaqueDeferLockTag {
    explicit OpaqueDeferLockTag() = default;
};

/** Tag requesting non-blocking try-lock acquisition on OpaqueSharedLock / OpaqueUniqueLock. */
struct OpaqueTryToLockTag {
    explicit OpaqueTryToLockTag() = default;
};

inline constexpr OpaqueDeferLockTag opaque_defer_lock{};
inline constexpr OpaqueTryToLockTag opaque_try_to_lock{};

/**
 * Opaque non-recursive mutual-exclusion primitive for L0/L1 code.
 * Backed by platform synchronization inside src/session/opaque_sync.cpp so L1
 * headers and translation units remain free of threading headers and types.
 */
class OpaqueMutex
{
    public:
        OpaqueMutex();
        ~OpaqueMutex() noexcept;

        OpaqueMutex( const OpaqueMutex & ) = delete;
        OpaqueMutex &operator=( const OpaqueMutex & ) = delete;
        OpaqueMutex( OpaqueMutex && ) = delete;
        OpaqueMutex &operator=( OpaqueMutex && ) = delete;

        void lock();
        bool try_lock();
        void unlock() noexcept;

    private:
        struct Impl;
        std::unique_ptr<Impl> impl_;
};

/**
 * Opaque recursive mutual-exclusion primitive for reentrant L1 owners (e.g. mapbuffer).
 */
class OpaqueRecursiveMutex
{
    public:
        OpaqueRecursiveMutex();
        ~OpaqueRecursiveMutex() noexcept;

        OpaqueRecursiveMutex( const OpaqueRecursiveMutex & ) = delete;
        OpaqueRecursiveMutex &operator=( const OpaqueRecursiveMutex & ) = delete;
        OpaqueRecursiveMutex( OpaqueRecursiveMutex && ) = delete;
        OpaqueRecursiveMutex &operator=( OpaqueRecursiveMutex && ) = delete;

        void lock();
        bool try_lock();
        void unlock() noexcept;

    private:
        struct Impl;
        std::unique_ptr<Impl> impl_;
};

/**
 * Opaque reader/writer shared mutual-exclusion primitive for L0/L1 code.
 */
class OpaqueSharedMutex
{
    public:
        OpaqueSharedMutex();
        ~OpaqueSharedMutex() noexcept;

        OpaqueSharedMutex( const OpaqueSharedMutex & ) = delete;
        OpaqueSharedMutex &operator=( const OpaqueSharedMutex & ) = delete;
        OpaqueSharedMutex( OpaqueSharedMutex && ) = delete;
        OpaqueSharedMutex &operator=( OpaqueSharedMutex && ) = delete;

        void lock();
        bool try_lock();
        void unlock() noexcept;

        void lock_shared();
        bool try_lock_shared();
        void unlock_shared() noexcept;

    private:
        struct Impl;
        std::unique_ptr<Impl> impl_;
};

/**
 * Non-copyable, non-movable scoped exclusive lock guard for OpaqueMutex,
 * OpaqueRecursiveMutex, and OpaqueSharedMutex. Allocates no heap memory.
 */
class OpaqueLock
{
    public:
        explicit OpaqueLock( OpaqueMutex &mutex );
        explicit OpaqueLock( OpaqueRecursiveMutex &mutex );
        explicit OpaqueLock( OpaqueSharedMutex &mutex );
        ~OpaqueLock() noexcept;

        OpaqueLock( const OpaqueLock & ) = delete;
        OpaqueLock &operator=( const OpaqueLock & ) = delete;
        OpaqueLock( OpaqueLock && ) = delete;
        OpaqueLock &operator=( OpaqueLock && ) = delete;

    private:
        enum class Kind : unsigned char {
            mutex = 0,
            recursive_mutex,
            shared_mutex
        };
        void *target_ = nullptr;
        Kind kind_ = Kind::mutex;
};

using OpaqueRecursiveLock = OpaqueLock;

/**
 * Movable, non-copyable RAII shared (reader) lock guard for OpaqueSharedMutex.
 * Allocates no heap memory.
 */
class OpaqueSharedLock
{
    public:
        OpaqueSharedLock() noexcept = default;
        explicit OpaqueSharedLock( OpaqueSharedMutex &mutex );
        OpaqueSharedLock( OpaqueSharedMutex &mutex, OpaqueDeferLockTag ) noexcept;
        OpaqueSharedLock( OpaqueSharedMutex &mutex, OpaqueTryToLockTag );
        ~OpaqueSharedLock() noexcept;

        OpaqueSharedLock( const OpaqueSharedLock & ) = delete;
        OpaqueSharedLock &operator=( const OpaqueSharedLock & ) = delete;
        OpaqueSharedLock( OpaqueSharedLock &&other ) noexcept;
        OpaqueSharedLock &operator=( OpaqueSharedLock &&other ) noexcept;

        void lock();
        bool try_lock();
        void unlock();

        bool owns_lock() const noexcept {
            return owns_;
        }
        explicit operator bool() const noexcept {
            return owns_;
        }
        void swap( OpaqueSharedLock &other ) noexcept;

    private:
        OpaqueSharedMutex *mutex_ = nullptr;
        bool owns_ = false;
};

/**
 * Movable, non-copyable RAII exclusive lock guard for OpaqueMutex,
 * OpaqueRecursiveMutex, or OpaqueSharedMutex. Allocates no heap memory.
 */
class OpaqueUniqueLock
{
    public:
        OpaqueUniqueLock() noexcept = default;
        explicit OpaqueUniqueLock( OpaqueMutex &mutex );
        explicit OpaqueUniqueLock( OpaqueRecursiveMutex &mutex );
        explicit OpaqueUniqueLock( OpaqueSharedMutex &mutex );
        OpaqueUniqueLock( OpaqueMutex &mutex, OpaqueDeferLockTag ) noexcept;
        OpaqueUniqueLock( OpaqueRecursiveMutex &mutex, OpaqueDeferLockTag ) noexcept;
        OpaqueUniqueLock( OpaqueSharedMutex &mutex, OpaqueDeferLockTag ) noexcept;
        OpaqueUniqueLock( OpaqueMutex &mutex, OpaqueTryToLockTag );
        OpaqueUniqueLock( OpaqueRecursiveMutex &mutex, OpaqueTryToLockTag );
        OpaqueUniqueLock( OpaqueSharedMutex &mutex, OpaqueTryToLockTag );
        ~OpaqueUniqueLock() noexcept;

        OpaqueUniqueLock( const OpaqueUniqueLock & ) = delete;
        OpaqueUniqueLock &operator=( const OpaqueUniqueLock & ) = delete;
        OpaqueUniqueLock( OpaqueUniqueLock &&other ) noexcept;
        OpaqueUniqueLock &operator=( OpaqueUniqueLock &&other ) noexcept;

        void lock();
        bool try_lock();
        void unlock();

        bool owns_lock() const noexcept {
            return owns_;
        }
        explicit operator bool() const noexcept {
            return owns_;
        }
        void swap( OpaqueUniqueLock &other ) noexcept;

    private:
        enum class Kind : unsigned char {
            none = 0,
            mutex,
            recursive_mutex,
            shared_mutex
        };

        void lock_target();
        bool try_lock_target();
        void unlock_target() noexcept;

        void *target_ = nullptr;
        Kind kind_ = Kind::none;
        bool owns_ = false;
};

/**
 * Execute fn(i) for i in [0, count) across the legacy shared worker pool when
 * multithreading is enabled, falling back to serial execution on single-worker,
 * trivial, or nested worker calls.
 */
void parallel_for_indices( int count, const std::function<void( int )> &fn );

/**
 * Execute fn(i) for i in [0, count) across the bounded compute pool and calling
 * thread (independent of legacy MULTITHREADING_ENABLED).
 */
void parallel_for_compute_indices( int count, const std::function<void( int )> &fn );

/**
 * Execute fn(i) for i in [0, count) across the bounded compute pool and calling
 * thread using atomic dynamic work-stealing for non-uniform per-item cost.
 */
void parallel_for_compute_dynamic( int count, const std::function<void( int )> &fn );

/**
 * Enqueue a read-only background task onto the bounded compute pool when worker
 * threads are available; returns false without running if serial or nested.
 */
bool submit_background_compute_task( std::function<void()> task );

/** Best-effort hardware concurrency hint (0 if unknown). */
unsigned int hardware_concurrency_hint() noexcept;

/** True when called from a pool worker thread rather than the owner/main thread. */
bool is_worker_thread();

/** Unique, non-zero opaque token identifying the calling OS thread. */
std::uint64_t current_thread_token() noexcept;

/** Sleep the calling thread for at least `milliseconds` (no-op if <= 0). */
void sleep_for_ms( int milliseconds );

} // namespace ccb::sim

#endif // CATA_SRC_SIM_WORLD_OPAQUE_SYNC_H
