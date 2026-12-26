#pragma once
#ifndef CATA_SRC_ACTIVITIES_REPAIR_ACTIVITY_INTERNAL_H
#define CATA_SRC_ACTIVITIES_REPAIR_ACTIVITY_INTERNAL_H


class Character;
class Creature;
class map;
class vehicle;
struct vehicle_part;
struct repair_tool_source;

namespace repair_activity_detail
{
map &target_map( const Creature &who );
bool supplies( const vehicle &target, const vehicle_part &part,
               const repair_tool_source &source );
bool has_valid_prepared_tool( Character &who, const repair_tool_source &source );
} // namespace repair_activity_detail

#endif // CATA_SRC_ACTIVITIES_REPAIR_ACTIVITY_INTERNAL_H
