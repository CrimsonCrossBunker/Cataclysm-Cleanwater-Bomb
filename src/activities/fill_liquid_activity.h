#pragma once
#ifndef CATA_SRC_ACTIVITIES_FILL_LIQUID_ACTIVITY_H
#define CATA_SRC_ACTIVITIES_FILL_LIQUID_ACTIVITY_H

#include <memory>
#include <string>

#include "activity_actor.h"
#include "coordinates.h"
#include "enums.h"
#include "item_location.h"
#include "point.h"

class Character;
class JsonOut;
class JsonValue;
class item;
class map;
class player_activity;
class vehicle;
class vpart_reference;

/**
 * Activity actor for ACT_FILL_LIQUID (siphoning/pouring/filling liquid from
 * vehicles, map stacks, finite water bodies, infinite sources, or monsters).
 */
class fill_liquid_activity_actor : public activity_actor
{
    public:
        fill_liquid_activity_actor() = default;

        const activity_id &get_type() const override;
        void start( player_activity &act, Character &who ) override;
        void do_turn( player_activity &act, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override;
        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

        void set_source( const vehicle &veh, int part_num, const item &liquid );
        void set_source( map &here, const tripoint_bub_ms &pos, const item &liquid );
        void set_source( const tripoint_bub_ms &pos, const item &liquid ); // WAVE2-CROSS-SHARD

        void set_target( const vpart_reference &vp );
        void set_target( const item_location &container_item );
        void set_target( const map &here, const tripoint_bub_ms &pos );
        void set_target( const tripoint_bub_ms &pos ); // WAVE2-CROSS-SHARD

        static std::unique_ptr<fill_liquid_activity_actor> from_legacy_activity(
            const player_activity &act );

    private:
        liquid_source_type source_type = liquid_source_type::INFINITE_MAP;
        int source_part_or_index = 0;
        tripoint_abs_ms source_pos;
        std::string liquid_serialized;

        liquid_target_type target_type = liquid_target_type::MAP;
        tripoint_abs_ms target_pos;
        int target_part_index = -1;
        bool has_target_container = false;
        item_location target_container;
        bool valid_legacy_data = true;
};

#endif // CATA_SRC_ACTIVITIES_FILL_LIQUID_ACTIVITY_H
