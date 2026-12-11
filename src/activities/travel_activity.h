#pragma once
#ifndef CATA_SRC_ACTIVITIES_TRAVEL_ACTIVITY_H
#define CATA_SRC_ACTIVITIES_TRAVEL_ACTIVITY_H

#include <memory>

#include "activities/activity_actor.h"

class Character;
class JsonOut;
class JsonValue;
class player_activity;

/**
 * Activity actor for ACT_TRAVELLING (overmap walking auto-travel waypoints).
 */
class travel_activity_actor : public activity_actor
{
    public:
        travel_activity_actor() = default;

        const activity_id &get_type() const override;
        void start( player_activity &act, Character &who ) override;
        void do_turn( player_activity &act, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override;
        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
};

#endif // CATA_SRC_ACTIVITIES_TRAVEL_ACTIVITY_H
