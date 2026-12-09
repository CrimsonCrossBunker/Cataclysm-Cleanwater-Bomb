#pragma once
#ifndef CATA_SRC_SIM_SCRIPTING_DOMAIN_SCRIPT_PORT_HDR_TYPES_H
#define CATA_SRC_SIM_SCRIPTING_DOMAIN_SCRIPT_PORT_HDR_TYPES_H

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "sim/scripting/domain_script_types.h"

class Character;
class Creature;
class item;
class vehicle;

namespace ccb::sim::scripting
{

struct DomainCallbackPoint {
    std::string coordinate_space;
    int x = 0;
    int y = 0;
    int z = 0;

    DomainCallbackPoint() = default;
    DomainCallbackPoint( std::string space, const int px, const int py, const int pz ) :
        coordinate_space( std::move( space ) ), x( px ), y( py ), z( pz ) {}

    template<typename Pt,
             std::enable_if_t<std::is_integral_v<decltype( std::declval<const Pt &>().x() )>, int> = 0>
    DomainCallbackPoint( std::string space, const Pt &p ) :
        coordinate_space( std::move( space ) ),
        x( static_cast<int>( p.x() ) ),
        y( static_cast<int>( p.y() ) ),
        z( static_cast<int>( p.z() ) ) {}
};

struct DomainCallbackId {
    std::string kind;
    std::string value;
};

class DomainCallbackValue final
{
    public:
        using storage_type = std::variant <
                             std::monostate,
                             bool,
                             std::int64_t,
                             double,
                             std::string,
                             const Character *,
                             const Creature *,
                             const item *,
                             const vehicle *,
                             DomainCallbackPoint,
                             DomainCallbackId,
                             DomainCallbackMission,
                             std::vector<std::string> >;

        DomainCallbackValue() = default;
        // NOLINTBEGIN(google-explicit-constructor)
        DomainCallbackValue( std::nullptr_t ) : value_( std::monostate{} ) {}
        DomainCallbackValue( bool v ) : value_( v ) {}
        template < typename T,
                   std::enable_if_t < std::is_integral_v<T> &&
                                      !std::is_same_v<std::remove_cv_t<T>, bool>, int > = 0 >
        DomainCallbackValue( T v ) : value_( static_cast<std::int64_t>( v ) ) {}
        DomainCallbackValue( double v ) : value_( v ) {}
        DomainCallbackValue( float v ) : value_( static_cast<double>( v ) ) {}
        DomainCallbackValue( std::string v ) : value_( std::move( v ) ) {}
        DomainCallbackValue( std::string_view v ) : value_( std::string( v ) ) {}
        DomainCallbackValue( const char *v ) : value_( v != nullptr ? std::string( v ) : std::string() ) {}
        DomainCallbackValue( const Character *v ) : value_( v ) {}
        DomainCallbackValue( const Creature *v ) : value_( v ) {}
        DomainCallbackValue( const item *v ) : value_( v ) {}
        DomainCallbackValue( const vehicle *v ) : value_( v ) {}
        DomainCallbackValue( DomainCallbackPoint v ) : value_( std::move( v ) ) {}
        DomainCallbackValue( DomainCallbackId v ) : value_( std::move( v ) ) {}
        DomainCallbackValue( DomainCallbackMission v ) : value_( v ) {}
        DomainCallbackValue( std::vector<std::string> v ) : value_( std::move( v ) ) {}
        // NOLINTEND(google-explicit-constructor)

        const storage_type &storage() const noexcept {
            return value_;
        }

    private:
        storage_type value_;
};

struct DomainCallbackArg {
    std::string name;
    DomainCallbackValue value;
};

using DomainCallbackArgs = std::vector<DomainCallbackArg>;

struct DomainHookResult {
    bool allowed = true;
    bool handled = false;
    std::string text;
    std::optional<std::string> result;
    std::vector<std::string> results;
};

struct GrapplePlan {
    bool allowed = false;
    int stamina_cost = 0;
    int move_cost = 0;
    int duration_turns = 0;
    float damage = 0.0f;
};

struct TechniquePositionPlan {
    bool allowed = false;
    int stamina_cost = 0;
    int move_cost = 0;
    int bash_power = 0;
};

struct WidgetCustomHandlerResult {
    int value = 0;
    int minimum = std::numeric_limits<int>::min();
    int normal_minimum = std::numeric_limits<int>::min();
    int normal_maximum = std::numeric_limits<int>::max();
    int maximum = std::numeric_limits<int>::max();
};

} // namespace ccb::sim::scripting

#endif // CATA_SRC_SIM_SCRIPTING_DOMAIN_SCRIPT_PORT_HDR_TYPES_H
