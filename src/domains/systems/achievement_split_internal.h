#pragma once
#ifndef CATA_SRC_ACHIEVEMENT_SPLIT_INTERNAL_H
#define CATA_SRC_ACHIEVEMENT_SPLIT_INTERNAL_H

#include <optional> // IWYU pragma: export

#include "domains/systems/achievement.h" // IWYU pragma: export
#include "domains/systems/cata_variant.h" // IWYU pragma: export
#include "domains/systems/color.h" // IWYU pragma: export
#include "domains/systems/debug.h" // IWYU pragma: export
#include "domains/systems/enum_conversions.h" // IWYU pragma: export
#include "domains/systems/event_statistics.h" // IWYU pragma: export
#include "domains/systems/flexbuffer_json.h" // IWYU pragma: export
#include "domains/systems/translation.h" // IWYU pragma: export
#include "domains/systems/type_id.h" // IWYU pragma: export

enum class requirement_visibility : int {
    always,
    when_requirement_completed,
    when_achievement_completed,
    never,
    last
};

template<>
struct enum_traits<requirement_visibility> {
    static constexpr requirement_visibility last = requirement_visibility::last;
};


struct achievement_requirement {
    string_id<event_statistic> statistic;
    achievement_comparison comparison;
    cata_variant target;
    requirement_visibility visibility = requirement_visibility::always;
    std::optional<translation> description;

    bool becomes_false = false; // NOLINT(cata-serialize)

    void deserialize( const JsonObject &jo ) {
        if( !( jo.read( "event_statistic", statistic ) &&
               jo.read( "is", comparison ) &&
               ( comparison == achievement_comparison::anything ||
                 jo.read( "target", target ) ) ) ) {
            jo.throw_error( "Mandatory field missing for achievement requirement" );
        }

        jo.read( "visible", visibility, false );
        jo.read( "description", description, false );
    }

    void finalize() {
        switch( comparison ) {
            case achievement_comparison::equal:
                becomes_false = statistic->monotonicity() == monotonically::constant;
                return;
            case achievement_comparison::less_equal:
                becomes_false = is_increasing( statistic->monotonicity() );
                return;
            case achievement_comparison::greater_equal:
                becomes_false = is_decreasing( statistic->monotonicity() );
                return;
            case achievement_comparison::anything:
                becomes_false = true;
                return;
            case achievement_comparison::last:
                break;
        }
        cata_fatal( "Invalid achievement_comparison" );
    }

    void check( const achievement_id &id ) const {
        if( !statistic.is_valid() ) {
            debugmsg( "Achievement %s refers to invalid statistic %s", id.str(), statistic.str() );
        }

        if( target.type() != cata_variant_type::int_ && !description &&
            visibility != requirement_visibility::never &&
            comparison != achievement_comparison::anything ) {
            debugmsg( "Achievement %s has a non-integer requirement which is sometimes visible.  "
                      "Such requirements must have a description, but this one does not.",
                      id.str() );
        }

        if( !target.is_valid() ) {
            debugmsg( "Achievement %s has a requirement target %s of type %s, but that is not "
                      "a valid value of that type.",
                      id.str(), target.get_string(), io::enum_to_string( target.type() ) );
        }

        if( comparison != achievement_comparison::anything &&
            target.type() != statistic->type() ) {
            debugmsg( "Achievement %s has a requirement comparing a value of type %s to a value "
                      "of type %s.  Comparisons should be between values of the same type.",
                      id.str(), io::enum_to_string( target.type() ),
                      io::enum_to_string( statistic->type() ) );
        }
    }

    bool satisfied_by( const cata_variant &v ) const {
        switch( comparison ) {
            case achievement_comparison::equal:
                return v == target;
            case achievement_comparison::less_equal:
                return v.get<int>() <= target.get<int>();
            case achievement_comparison::greater_equal:
                return v.get<int>() >= target.get<int>();
            case achievement_comparison::anything:
                return true;
            case achievement_comparison::last:
                break;
        }
        cata_fatal( "Invalid achievement_requirement comparison value" );
    }

    bool is_visible( achievement_completion ach_completed, bool req_completed ) const {
        switch( visibility ) {
            case requirement_visibility::always:
                return true;
            case requirement_visibility::when_requirement_completed:
                return req_completed;
            case requirement_visibility::when_achievement_completed:
                return ach_completed == achievement_completion::completed;
            case requirement_visibility::never:
                return false;
            case requirement_visibility::last:
                break;
        }
        cata_fatal( "Invalid requirement_visibility value" );
    }
};

nc_color achievement_color_from_completion( bool is_conduct, achievement_completion comp, bool is_title );

#endif // CATA_SRC_ACHIEVEMENT_SPLIT_INTERNAL_H
