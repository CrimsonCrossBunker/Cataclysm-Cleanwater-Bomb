#pragma once
#ifndef CATA_SRC_ACTIVITIES_P2_SHATTER_FROZEN_H
#define CATA_SRC_ACTIVITIES_P2_SHATTER_FROZEN_H

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "activities/activity_actor.h"
#include "domains/systems/type_id.h"

class Character;
class JsonOut;
class JsonValue;
class map;
class monster;
class player_activity;

class shatter_frozen_activity_actor : public activity_actor
{
    public:
        explicit shatter_frozen_activity_actor( std::int64_t target_uid ) : target_uid( target_uid ) {}
        const activity_id &get_type() const override;
        static bool has_tool( const Character &who );
        static int estimated_moves( const Character &who, const monster &target );
        void start( player_activity &act, Character &who ) override;
        void do_turn( player_activity &act, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;
        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<shatter_frozen_activity_actor>( *this );
        }
        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
    private:
        static int strike_damage( const Character &who );
        static int damage_per_strike( const Character &who, const monster &target );
        static int strike_moves( const Character &who, const monster &target );
        std::int64_t target_uid;
        int strike_progress = 0;
};

namespace ccb::activities::shatter_frozen
{
std::vector<std::pair<std::int64_t, std::string>> collect_targets( const Character &who, const map &here );
void report_tool_failure( const Character &who );
void prompt_and_start( Character &who, const std::vector<std::pair<std::int64_t, std::string>> &targets );
} // namespace ccb::activities::shatter_frozen

#endif // CATA_SRC_ACTIVITIES_P2_SHATTER_FROZEN_H
