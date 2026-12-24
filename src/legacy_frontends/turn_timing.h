#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_TURN_TIMING_H
#define CATA_SRC_LEGACY_FRONTENDS_TURN_TIMING_H

#include <cstdlib>
#include <utility>

#include "sim/world/world_runtime.h"

#if defined(TILES)
    #include "legacy_frontends/sdl/frame_profiler.h"
#endif

namespace ccb::legacy_frontends
{

inline double slow_turn_threshold_ms() noexcept
{
    static const double threshold = []() {
        const char *const raw = std::getenv( "CCB_SLOW_TURN_MS" );
        if( raw == nullptr || raw[0] == '\0' ) {
            return 0.0;
        }
        char *end = nullptr;
        const double val = std::strtod( raw, &end );
        return ( end != raw && val > 0.0 ) ? val : 0.0;
    }
    ();
    return threshold;
}

#if defined(TILES)
struct scoped_sim_turn_phase {
    explicit scoped_sim_turn_phase( ccb::sim::WorldRuntime &rt ) noexcept
        : rt_( rt )
        , prof_( ccb::frame_profiler::frame_phase::sim_turn ) {}
    ~scoped_sim_turn_phase() {
        auto &ts = rt_.transient_state();
        if( ccb::frame_profiler::profiler().enabled() ) {
            if( ts.turn_save_io_ms > 0.0 ) {
                ccb::frame_profiler::profiler().add_phase_ms(
                    ccb::frame_profiler::frame_phase::save_io,
                    std::exchange( ts.turn_save_io_ms, 0.0 ) );
            }
            if( ts.turn_map_shift_gen_ms > 0.0 ) {
                ccb::frame_profiler::profiler().add_phase_ms(
                    ccb::frame_profiler::frame_phase::map_shift_gen,
                    std::exchange( ts.turn_map_shift_gen_ms, 0.0 ) );
            }
        } else {
            ts.turn_save_io_ms = 0.0;
            ts.turn_map_shift_gen_ms = 0.0;
        }
    }
    ccb::sim::WorldRuntime &rt_;
    ccb::frame_profiler::scoped_phase prof_;
};
#else
struct scoped_sim_turn_phase {
    explicit scoped_sim_turn_phase( ccb::sim::WorldRuntime & ) noexcept {}
};
#endif

} // namespace ccb::legacy_frontends

#endif // CATA_SRC_LEGACY_FRONTENDS_TURN_TIMING_H
