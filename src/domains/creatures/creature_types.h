#pragma once
#ifndef CATA_SRC_CREATURE_TYPES_H
#define CATA_SRC_CREATURE_TYPES_H

#include <array>
#include <climits>
#include <cstdint>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <queue>
#include <set>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_lazy.h"
#include "domains/character/character_id.h"
#include "domains/systems/compatibility.h"
#include "domains/systems/coordinates.h"
#include "core/world_services_fwd.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/systems/global_vars.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/character/pimpl.h"
#include "domains/systems/safe_reference.h"
#include "sim/actors/actor_capabilities.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units_fwd.h"
#include "domains/game/viewer.h"
#include "domains/combat/weakpoint.h"

class Character;
class Creature;
class JsonObject;
class JsonOut;
class body_part_set;
class character_action_guard;
class const_talker;
class creature_tracker;
class damage_event_participants;
class effect;
class effect_type;
class effects_map;
class enchant_cache;
class event_bus;
class field;
class field_entry;
class item;
class map;
class monster;
class nc_color;
class npc;
class overmapbuffer;
class player_control_registry;
class spell;
class talker;
class vehicle;
class weather_manager;
class zone_manager;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

enum class event_type : int;

namespace enchant_vals
{
enum class mod : int;
}  // namespace enchant_vals

struct creature_render_view;
struct creature_ui;
struct dealt_projectile_attack;
struct field_immunity_data;
struct pathfinding_settings;
struct projectile;
struct projectile_attack_results;
struct ter_t;
struct trap;
template <typename T> struct enum_traits;

enum class creature_size : int {
    // Keep it starting at 1 - damage done to monsters depends on it
    // Squirrel, cat, human toddler
    tiny = 1,
    // Labrador, human child
    small,
    // Human adult
    medium,
    // Bear, tiger
    large,
    // Cow, moose, shoggoth
    huge,
    // must always be at the end, is actually number + 1 since we start counting at 1
    num_sizes
};

using I = std::underlying_type_t<creature_size>;
constexpr I operator+( const creature_size lhs, const creature_size rhs )
{
    return static_cast<I>( lhs ) + static_cast<I>( rhs );
}

constexpr I operator+( const creature_size lhs, const I rhs )
{
    return static_cast<I>( lhs ) + rhs;
}

constexpr I operator+( const I lhs, const creature_size rhs )
{
    return lhs + static_cast<I>( rhs );
}

constexpr I operator-( const creature_size lhs, const creature_size rhs )
{
    return static_cast<I>( lhs ) - static_cast<I>( rhs );
}

constexpr I operator-( const creature_size lhs, const I rhs )
{
    return static_cast<I>( lhs ) - rhs;
}

constexpr I operator-( const I lhs, const creature_size rhs )
{
    return lhs - static_cast<I>( rhs );
}

constexpr I operator*( const creature_size lhs, const creature_size rhs )
{
    return static_cast<I>( lhs ) * static_cast<I>( rhs );
}

constexpr I operator*( const creature_size lhs, const I rhs )
{
    return static_cast<I>( lhs ) * rhs;
}

constexpr I operator*( const I lhs, const creature_size rhs )
{
    return lhs * static_cast<I>( rhs );
}

constexpr I operator/( const creature_size lhs, const creature_size rhs )
{
    return static_cast<I>( lhs ) / static_cast<I>( rhs );
}

constexpr I operator/( const creature_size lhs, const I rhs )
{
    return static_cast<I>( lhs ) / rhs;
}

constexpr bool operator<=( const creature_size lhs, const creature_size rhs )
{
    return static_cast<I>( lhs ) <= static_cast<I>( rhs );
}

constexpr bool operator<=( const creature_size lhs, const I rhs )
{
    return static_cast<I>( lhs ) <= rhs;
}

constexpr bool operator<=( const I lhs, const creature_size rhs )
{
    return lhs <= static_cast<I>( rhs );
}

constexpr bool operator<( const creature_size lhs, const creature_size rhs )
{
    return static_cast<I>( lhs ) < static_cast<I>( rhs );
}

constexpr bool operator<( const creature_size lhs, const I rhs )
{
    return static_cast<I>( lhs ) < rhs;
}

constexpr bool operator<( const I lhs, const creature_size rhs )
{
    return lhs < static_cast<I>( rhs );
}

constexpr bool operator>=( const creature_size lhs, const creature_size rhs )
{
    return static_cast<I>( lhs ) >= static_cast<I>( rhs );
}

constexpr bool operator>=( const creature_size lhs, const I rhs )
{
    return static_cast<I>( lhs ) >= rhs;
}

constexpr bool operator>=( const I lhs, const creature_size rhs )
{
    return lhs >= static_cast<I>( rhs );
}

constexpr bool operator>( const creature_size lhs, const creature_size rhs )
{
    return static_cast<I>( lhs ) > static_cast<I>( rhs );
}

constexpr bool operator>( const creature_size lhs, const I rhs )
{
    return static_cast<I>( lhs ) > rhs;
}

constexpr bool operator>( const I lhs, const creature_size rhs )
{
    return lhs > static_cast<I>( rhs );
}

constexpr bool operator==( const creature_size lhs, const I rhs )
{
    return static_cast<I>( lhs ) == rhs;
}

constexpr bool operator==( const I lhs, const creature_size rhs )
{
    return lhs == static_cast<I>( rhs );
}

enum class FacingDirection : int {
    NONE = 0,
    LEFT = 1,
    RIGHT = 2
};

enum class get_body_part_flags : int {
    none = 0,
    only_main = 1 << 0,
    sorted = 1 << 1,
    primary_type = 1 << 2,
    only_minor = 1 << 3
};

template<>
struct enum_traits<get_body_part_flags> {
    static constexpr bool is_flag_enum = true;
};

enum class body_part_filter : int {
    strict = 0,
    equivalent = 1,
    next_best = 2
};

using scheduled_effect = struct scheduled_effect_t {
    efftype_id eff_id;
    time_duration dur;
    bodypart_id bp;
    bool permanent = false;
    int intensity = 0;
    bool force = false;
    bool deferred = false;
};

using terminating_effect = struct terminating_effect_t {
    efftype_id eff_id;
    bodypart_id bp;
};

// Per-creature stack heads for reentrant effect/pain scopes.
// Held via shared_ptr so stack guards pop safely even if callbacks destroy the Creature.
struct creature_effect_scope_heads {
    const void *pain_reaction = nullptr;
    const void *fire_removal = nullptr;
    void *limb_watch = nullptr;
    void *write_watch = nullptr;
};

struct effect_scope_heads_slot {
    mutable std::shared_ptr<creature_effect_scope_heads> ptr;
    effect_scope_heads_slot() = default;
    effect_scope_heads_slot( const effect_scope_heads_slot & ) noexcept {}
    effect_scope_heads_slot &operator=( const effect_scope_heads_slot &other ) noexcept {
        if( this != &other ) {
            ptr.reset();
        }
        return *this;
    }
    effect_scope_heads_slot( effect_scope_heads_slot && ) noexcept = default;
    effect_scope_heads_slot &operator=( effect_scope_heads_slot && ) noexcept = default;
};

struct effect_record_key {
    int part;
    std::uint64_t generation;
};

struct character_damage_context {
    damage_event_participants &participants;
    std::optional<bool> wound_roll;
};

// Observe the HP loss before break callbacks can replace the struck limb.
class onfire_limb_watch
{
    public:
        onfire_limb_watch( const Creature &creature, bodypart_id contact );
        ~onfire_limb_watch();
        onfire_limb_watch( const onfire_limb_watch & ) = delete;
        onfire_limb_watch &operator=( const onfire_limb_watch & ) = delete;
        bool extinguished() const;
        static onfire_limb_watch *for_creature( const Creature &creature );
        void record_break( bodypart_id part );

    private:
        std::shared_ptr<creature_effect_scope_heads> heads;
        const Creature &creature;
        onfire_limb_watch *parent = nullptr;
        bodypart_id limb;
        std::optional<std::uint64_t> limb_identity;
        bool broken = false;
};

#endif // CATA_SRC_CREATURE_TYPES_H
