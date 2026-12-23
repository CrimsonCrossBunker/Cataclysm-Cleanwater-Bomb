#pragma once
#ifndef CATA_SRC_DOMAINS_MOVEMENT_MOVEMENT_WALK_FEEDBACK_H
#define CATA_SRC_DOMAINS_MOVEMENT_MOVEMENT_WALK_FEEDBACK_H
#include <chrono>
#include <cstdlib>
#include "domains/systems/debug.h"
#include "domains/systems/coordinates.h"
class Character;
class map;
namespace ccb::sim
{
class WorldRuntime;
}
namespace ccb::domains::movement
{
inline double slow_turn_threshold_ms()
{
    static const double threshold = []() {
        const char *const raw = std::getenv( "CCB_SLOW_TURN_MS" );
        char *end = nullptr;
        const double val = ( raw != nullptr && raw[0] != '\0' ) ? std::strtod( raw, &end ) : 0.0;
        return ( end != raw && val > 0.0 ) ? val : 0.0;
    }
    ();
    return threshold;
}

struct WalkStepProfiler {
    double slow_ms = slow_turn_threshold_ms();
    std::chrono::steady_clock::time_point started;
    std::chrono::steady_clock::time_point stage_start;
    double checks_ms = 0.0;
    double hooks_ms = 0.0;
    double cost_noise_ms = 0.0;
    double place_ms = 0.0;
    double move_event_ms = 0.0;
    double misc_ms = 0.0;
    double on_move_ms = 0.0;

    WalkStepProfiler() {
        if( slow_ms > 0.0 ) {
            started = std::chrono::steady_clock::now();
            stage_start = started;
        }
    }
    void mark( double &slot ) {
        if( slow_ms > 0.0 ) {
            const auto now = std::chrono::steady_clock::now();
            slot += std::chrono::duration<double, std::milli>( now - stage_start ).count();
            stage_start = now;
        }
    }
    ~WalkStepProfiler() {
        if( slow_ms <= 0.0 ) {
            return;
        }
        const double total_ms = std::chrono::duration<double, std::milli>(
                                    std::chrono::steady_clock::now() - started ).count();
        if( total_ms < slow_ms ) {
            return;
        }
        if( checks_ms == 0.0 && hooks_ms == 0.0 && cost_noise_ms == 0.0 &&
            place_ms == 0.0 && move_event_ms == 0.0 && on_move_ms == 0.0 ) {
            checks_ms = total_ms;
        }
        DebugLog( D_WARNING, D_MAIN )
                << "slow walk_detail: total_ms=" << total_ms
                << " checks_ms=" << checks_ms
                << " hooks_ms=" << hooks_ms
                << " cost_noise_ms=" << cost_noise_ms
                << " place_ms=" << place_ms
                << " move_event_ms=" << move_event_ms
                << " misc_ms=" << misc_ms
                << " on_move_ms=" << on_move_ms;
    }
};

void report_slow_walk( Character &who, map &here, const tripoint_bub_ms &pos,
                       const tripoint_bub_ms &dest_loc, const int mcost_from );
void draw_sprint_trail( const ccb::sim::WorldRuntime *world, const tripoint_bub_ms &pos,
                        const tripoint_bub_ms &oldpos );
}
#endif
