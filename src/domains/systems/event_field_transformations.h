#pragma once
#ifndef CATA_SRC_EVENT_FIELD_TRANSFORMATIONS_H
#define CATA_SRC_EVENT_FIELD_TRANSFORMATIONS_H

#include <string>
#include <unordered_map>
#include <vector>

#include "domains/systems/cata_variant.h"

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

struct event_field_transformation {
    using function_type = std::vector<cata_variant>( * )( const cata_variant & );
    using world_function_type =
        std::vector<cata_variant>( * )( const cata_variant &, const ccb::sim::WorldRuntime * );
    function_type function = nullptr;
    cata_variant_type return_type;
    std::vector<cata_variant_type> argument_types;
    world_function_type world_function = nullptr;

    std::vector<cata_variant> apply( const cata_variant &v,
                                     const ccb::sim::WorldRuntime *world ) const {
        if( world_function != nullptr ) {
            return world_function( v, world );
        }
        return function != nullptr ? function( v ) : std::vector<cata_variant>{};
    }
};

extern const std::unordered_map<std::string, event_field_transformation>
event_field_transformations;

#endif // CATA_SRC_EVENT_FIELD_TRANSFORMATIONS_H
