#pragma once
#ifndef CATA_SRC_ACTIVITIES_REPAIR_ITEM_ACTIVITY_H
#define CATA_SRC_ACTIVITIES_REPAIR_ITEM_ACTIVITY_H

#include <climits>
#include <memory>
#include <optional>
#include <string>

#include "activities/activity_actor.h"
#include "domains/systems/coordinates.h"
#include "domains/items/item_location.h"
#include "domains/map/point.h"
#include "activities/repair_activity.h"

class Character;
class JsonOut;
class JsonValue;
class player_activity;

/**
 * Shared vision/exertion-adjusted progress step for ACT_REPAIR_ITEM actors.
 */
void advance_repair_item_moves( player_activity &act, Character &who );

/**
 * Activity actor for legacy/direct ACT_REPAIR_ITEM workflows and old saves.
 */
class repair_item_activity_actor : public activity_actor
{
    public:
        repair_item_activity_actor() = default;
        repair_item_activity_actor( std::string iuse_name_in, repair_repeat repeat_in,
                                    item_location tool_in, item_location fix_in,
                                    bool no_menu_in = false );

        const activity_id &get_type() const override;
        void start( player_activity &act, Character &who ) override;
        void do_turn( player_activity &act, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override;
        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

        static std::unique_ptr<repair_item_activity_actor> from_legacy_activity(
            const player_activity &act );

        void set_no_menu( bool value ) {
            no_menu = value;
        }

    private:
        std::string iuse_name = "repair_item";
        repair_repeat repeat = repair_repeat::INIT;
        int legacy_tool_index = INT_MIN;
        std::optional<tripoint_abs_ms> rig_pos;
        std::string rig_tool_id;
        bool has_tool_loc = false;
        item_location tool_loc;
        item_location fix_loc;
        bool no_menu = false;
};

#endif // CATA_SRC_ACTIVITIES_REPAIR_ITEM_ACTIVITY_H
