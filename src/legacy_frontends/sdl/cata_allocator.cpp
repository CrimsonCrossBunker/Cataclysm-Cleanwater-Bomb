#include "sdl/sdl_allocator.h"

#include "core/cata_allocator.h"

#if defined(TILES) || defined(SDL_SOUND)
    #define SDL_SET_MEMORY_FUNCTIONS
    #include <SDL3/SDL_stdinc.h>
#endif

void cata::init_sdl_allocator()
{
#ifdef SDL_SET_MEMORY_FUNCTIONS
    const alloc_funcs funcs = cata::snmalloc_alloc_funcs();
    if( funcs.mallocp != nullptr && funcs.callocp != nullptr &&
        funcs.reallocp != nullptr && funcs.freep != nullptr ) {
        SDL_SetMemoryFunctions( funcs.mallocp, funcs.callocp, funcs.reallocp, funcs.freep );
    }
#endif
}
