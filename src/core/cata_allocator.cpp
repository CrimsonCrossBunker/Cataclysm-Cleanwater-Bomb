#include "core/cata_allocator.h"

#ifndef __has_feature
    #define __has_feature(x) 0
#endif

// snmalloc isn't compatible with any sanitizers, standalone link probes without
// third-party/snmalloc, or MinGW builds where TLS teardown runs before static
// destructors and DLLs mix CRT/libstdc++ allocators.
#if !defined(CCB_DISABLE_SNMALLOC) && !defined(__MINGW32__) && !defined(__SANITIZE_ADDRESS__) && \
    !__has_feature(address_sanitizer) && !defined(__SANITIZE_THREAD__) && \
    !__has_feature(thread_sanitizer) && !__has_feature(memory_sanitizer)
    #define CATA_USE_SNMALLOC
#endif

#ifdef CATA_USE_SNMALLOC
    // Disable asserts and slower debug code in the allocator.
    #ifndef NDEBUG
        #define NDEBUG
    #endif
    #define SNMALLOC_USE_WAIT_ON_ADDRESS 1
    #ifdef __ANDROID__
        #define MALLOC_USABLE_SIZE_QUALIFIER const
    #endif
    #if defined(__clang__) || defined(__GNUC__)
        #define SNMALLOC_EXPORT __attribute__((visibility("default")))
    #endif
    #include <snmalloc/override/new.cc> // NOLINT(bugprone-suspicious-include)
#endif

alloc_funcs cata::snmalloc_alloc_funcs()
{
#ifdef CATA_USE_SNMALLOC
    return alloc_funcs {
        snmalloc::libc::malloc,
        snmalloc::libc::calloc,
        snmalloc::libc::realloc,
        snmalloc::libc::free
    };
#else
    return alloc_funcs { nullptr, nullptr, nullptr, nullptr };
#endif
}

void cata::init_allocator()
{
}
