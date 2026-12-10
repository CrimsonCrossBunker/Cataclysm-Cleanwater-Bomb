#pragma once
#ifndef CATA_TESTS_RANGED_BALANCE_TARGETING_HELPERS_H
#define CATA_TESTS_RANGED_BALANCE_TARGETING_HELPERS_H

#include <map>
#include <optional>
#include <utility>

#include "domains/character/anatomy.h"
#include "domains/combat/ballistics.h"
#include "domains/systems/rng.h"
#include "legacy_frontends/legacy_world_globals.h"

constexpr float ranged_targeting_fudge_factor = 0.025f;

template<typename T, typename W>
inline std::map<T, float> ranged_hit_distribution( const targeting_graph<T, W> &graph,
        std::optional<float> guess = std::nullopt, int iters = 100000 )
{
    std::map<T, float> hits;
    for( int i = 0; i < iters; ++i ) {
        typename std::map<T, float>::iterator it;
        if( guess ) {
            it = hits.emplace( graph.select( 0.0, 1.0, *guess ), 0.f ).first;
        } else {
            it = hits.emplace( graph.select( 0.0, 1.0, rng_float( 0.0, 1.0 ) ), 0.f ).first;
        }
        ++it->second;
    }

    for( std::pair<const T, float> &hit : hits ) {
        hit.second /= iters;
    }

    return hits;
}

#endif // CATA_TESTS_RANGED_BALANCE_TARGETING_HELPERS_H
