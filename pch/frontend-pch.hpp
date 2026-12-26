#pragma once

#include "main-pch.hpp"

#if defined(TILES)
    #if defined(__has_include)
        #if __has_include(<SDL3/SDL.h>)
            #include <SDL3/SDL.h>
        #endif
        #if __has_include(<SDL3/SDL_gpu.h>)
            #include <SDL3/SDL_gpu.h>
        #endif
    #endif
#endif
