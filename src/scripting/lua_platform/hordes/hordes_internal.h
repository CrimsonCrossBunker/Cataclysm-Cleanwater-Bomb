#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_HORDES_HORDES_INTERNAL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_HORDES_HORDES_INTERNAL_H

#include <array> // IWYU pragma: export
#include <atomic> // IWYU pragma: export
#include <cstddef> // IWYU pragma: export
#include <cstdint> // IWYU pragma: export
#include <memory> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <stdexcept> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <string_view> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "domains/creatures/horde_entity.h" // IWYU pragma: export
#include "domains/creatures/horde_map.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_bindings_coords.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_bindings_values.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_handle.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_sol.h" // IWYU pragma: export
#include "domains/creatures/mongroup.h" // IWYU pragma: export
#include "domains/map/point.h" // IWYU pragma: export
#include "domains/systems/type_id.h" // IWYU pragma: export

enum class holiday : int;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace cata::lua_platform
{
namespace hordes_detail
{
#if CATA_ENABLE_LUA_PLATFORM
constexpr int default_page_limit = 64;

constexpr int maximum_page_limit = 256;

constexpr std::size_t maximum_offset = 1000000;

constexpr int maximum_query_radius = 30;

constexpr int maximum_query_radius_z = 5;

constexpr int maximum_tracking_intensity = 1000000;

constexpr int maximum_signal_power = 10000;

constexpr unsigned int maximum_legacy_population = 1000000;

constexpr std::size_t maximum_conditions = 64;

constexpr std::size_t maximum_legacy_monsters = 64;

constexpr int all_horde_flavors =
    horde_map_flavors::active |
    horde_map_flavors::idle |
    horde_map_flavors::dormant |
    horde_map_flavors::immobile;

extern const std::array<int, 4> individual_horde_flavors;

constexpr std::size_t initial_horde_token_owner_generation = 1;

struct horde_token_owner {
        explicit horde_token_owner( const std::size_t generation ) :
            generation_( generation ) {}

        bool is_active() const noexcept {
            return active_.load( std::memory_order_acquire );
        }

        void retire() noexcept {
            active_.store( false, std::memory_order_release );
        }

        std::size_t generation() const noexcept {
            return generation_;
        }

    private:
        std::atomic<bool> active_ { true };
        std::size_t generation_ = 0;
};

std::shared_ptr<horde_token_owner> &active_horde_token_owner();
bool same_horde_token_owner(
    const std::shared_ptr<const horde_token_owner> &lhs,
    const std::shared_ptr<const horde_token_owner> &rhs ) noexcept;
std::string horde_flavor_name( const int flavor );
int horde_flavor_value( const std::string &name, const std::string &api_name );

class horde_entity_token
{
    public:
        horde_entity_token(
            const tripoint_abs_ms &position,
            const horde_entity &entry,
            const game_handle_runtime &runtime_generation,
            const std::size_t world_generation )
            : position_( position ),
              monster_( entry.get_type()->id.str() ),
              runtime_( runtime_generation ),
              world_generation_( world_generation ),
              owner_( active_horde_token_owner() ),
              owner_generation_( owner_ ? owner_->generation() : 0 ),
              identity_( entry.lua_identity() ) {
        }

        script_tripoint_coord position() const {
            return script_tripoint_coord::from_native(
                       coords::origin::abs,
                       coords::scale::map_square,
                       position_.raw() );
        }

        script_game_id monster() const {
            return script_game_id( "monster", monster_ );
        }

        std::size_t runtime_generation() const noexcept {
            return runtime_.generation();
        }

        std::size_t world_generation() const noexcept {
            return world_generation_;
        }

        std::size_t owner_generation() const noexcept {
            return owner_generation_;
        }

        std::size_t identity_generation() const noexcept {
            return identity_;
        }

        bool owner_is_current() const noexcept {
            const std::shared_ptr<horde_token_owner> &current =
                active_horde_token_owner();
            return owner_ && current &&
                   same_horde_token_owner( owner_, current ) &&
                   owner_generation_ == current->generation() &&
                   current->is_active();
        }

        std::string to_string() const {
            return "HordeEntityToken<" + monster_ + "@" +
                   std::to_string( position_.x() ) + "," +
                   std::to_string( position_.y() ) + "," +
                   std::to_string( position_.z() ) + ":" +
                   std::to_string( runtime_generation() ) + ":" +
                   std::to_string( world_generation_ ) + ":" +
                   std::to_string( owner_generation_ ) + ":" +
                   std::to_string( identity_ ) + ">";
        }

        const tripoint_abs_ms &native_position() const noexcept {
            return position_;
        }

        const std::string &native_monster() const noexcept {
            return monster_;
        }

        std::uint64_t native_identity() const noexcept {
            return identity_;
        }

        bool belongs_to(
            const game_handle_runtime &runtime ) const noexcept {
            return runtime_.is_active_match( runtime );
        }

        friend bool operator==(
            const horde_entity_token &lhs,
            const horde_entity_token &rhs ) {
            return lhs.position_ == rhs.position_ &&
                   lhs.monster_ == rhs.monster_ &&
                   lhs.runtime_.same_identity( rhs.runtime_ ) &&
                   lhs.world_generation_ == rhs.world_generation_ &&
                   lhs.owner_generation_ == rhs.owner_generation_ &&
                   same_horde_token_owner( lhs.owner_, rhs.owner_ ) &&
                   lhs.identity_ == rhs.identity_;
        }

    private:
        tripoint_abs_ms position_;
        std::string monster_;
        game_handle_runtime runtime_;
        std::size_t world_generation_ = 0;
        std::shared_ptr<const horde_token_owner> owner_;
        std::size_t owner_generation_ = 0;
        std::uint64_t identity_ = 0;
};

class legacy_horde_token
{
    public:
        legacy_horde_token(
            const mongroup &group,
            const game_handle_runtime &runtime_generation,
            const std::size_t world_generation )
            : position_( group.abs_pos ),
              group_( group.type.str() ),
              runtime_( runtime_generation ),
              world_generation_( world_generation ),
              owner_( active_horde_token_owner() ),
              owner_generation_( owner_ ? owner_->generation() : 0 ),
              identity_( group.lua_identity() ) {
        }

        script_tripoint_coord position() const {
            return script_tripoint_coord::from_native(
                       coords::origin::abs,
                       coords::scale::submap,
                       position_.raw() );
        }

        script_game_id group() const {
            return script_game_id( "monster_group", group_ );
        }

        std::size_t runtime_generation() const noexcept {
            return runtime_.generation();
        }

        std::size_t world_generation() const noexcept {
            return world_generation_;
        }

        std::size_t owner_generation() const noexcept {
            return owner_generation_;
        }

        std::size_t identity_generation() const noexcept {
            return identity_;
        }

        bool owner_is_current() const noexcept {
            const std::shared_ptr<horde_token_owner> &current =
                active_horde_token_owner();
            return owner_ && current &&
                   same_horde_token_owner( owner_, current ) &&
                   owner_generation_ == current->generation() &&
                   current->is_active();
        }

        std::string to_string() const {
            return "LegacyHordeToken<" + group_ + "@" +
                   std::to_string( position_.x() ) + "," +
                   std::to_string( position_.y() ) + "," +
                   std::to_string( position_.z() ) + ":" +
                   std::to_string( runtime_generation() ) + ":" +
                   std::to_string( world_generation_ ) + ":" +
                   std::to_string( owner_generation_ ) + ":" +
                   std::to_string( identity_ ) + ">";
        }

        const tripoint_abs_sm &native_position() const noexcept {
            return position_;
        }

        const std::string &native_group() const noexcept {
            return group_;
        }

        std::uint64_t native_identity() const noexcept {
            return identity_;
        }

        bool belongs_to(
            const game_handle_runtime &runtime ) const noexcept {
            return runtime_.is_active_match( runtime );
        }

        friend bool operator==(
            const legacy_horde_token &lhs,
            const legacy_horde_token &rhs ) {
            return lhs.position_ == rhs.position_ &&
                   lhs.group_ == rhs.group_ &&
                   lhs.runtime_.same_identity( rhs.runtime_ ) &&
                   lhs.world_generation_ == rhs.world_generation_ &&
                   lhs.owner_generation_ == rhs.owner_generation_ &&
                   same_horde_token_owner( lhs.owner_, rhs.owner_ ) &&
                   lhs.identity_ == rhs.identity_;
        }

    private:
        tripoint_abs_sm position_;
        std::string group_;
        game_handle_runtime runtime_;
        std::size_t world_generation_ = 0;
        std::shared_ptr<const horde_token_owner> owner_;
        std::size_t owner_generation_ = 0;
        std::uint64_t identity_ = 0;
};

struct page_options {
    bool native_order = false;
    std::size_t offset = 0;
    int limit = default_page_limit;
};

struct horde_query_options : page_options {
    int radius = 0;
    int radius_z = 0;
    int flavors = all_horde_flavors;
    std::optional<std::string> monster;
    bool horde_only = false;
};

struct overmap_scan_bounds {
    point_abs_om minimum;
    point_abs_om maximum;
};

struct entity_match {
    tripoint_abs_ms position;
    horde_entity *entry = nullptr;
    overmap *owner = nullptr;
    int flavor = 0;
    horde_map::iterator native_iterator;
};

struct entity_scan {
    std::vector<entity_match> matches;
    std::size_t existing_overmaps = 0;
};

struct legacy_match {
    mongroup *group = nullptr;
};

struct legacy_scan {
    std::vector<legacy_match> matches;
    std::size_t existing_overmaps = 0;
};

struct legacy_settings {
    std::optional<unsigned int> population;
    std::optional<int> interest;
    std::optional<bool> dying;
    std::optional<bool> horde;
    std::optional<mongroup::horde_behaviour> behavior;
    std::optional<tripoint_abs_sm> target;
    std::optional<tripoint_abs_sm> nemesis_target;
};


lua_Integer require_integer(
    const sol::object &requested,
    const std::string &api_name,
    const std::string &option_name );
bool require_boolean(
    const sol::object &requested,
    const std::string &api_name,
    const std::string &option_name );
page_options read_page_options(
    const sol::optional<sol::table> &requested,
    const std::string &api_name, const bool allow_native_order = false );
int read_flavors(
    const sol::object &requested,
    const std::string &api_name );
horde_query_options read_query_options(
    const sol::optional<sol::table> &requested,
    const std::string &api_name,
    const bool legacy );
tripoint_abs_omt require_absolute_omt(
    const script_tripoint_coord &position,
    const std::string &api_name );
tripoint_abs_ms require_absolute_ms(
    const script_tripoint_coord &position,
    const std::string &api_name );
tripoint_abs_sm require_absolute_sm(
    const script_tripoint_coord &position,
    const std::string &api_name );
int checked_axis_offset(
    const int value, const int offset,
    const std::string &api_name );
overmap_scan_bounds query_overmap_bounds(
    const tripoint_abs_omt &center,
    const int radius,
    const std::string &api_name );
bool within_query(
    const tripoint_abs_omt &position,
    const tripoint_abs_omt &center,
    const horde_query_options &options );
entity_scan scan_entities(
    const ccb::sim::WorldRuntime *world,
    const tripoint_abs_omt &center,
    const horde_query_options &options,
    const std::string &api_name );
legacy_scan scan_legacy_groups(
    const ccb::sim::WorldRuntime *world,
    const tripoint_abs_omt &center,
    const horde_query_options &options,
    const std::string &api_name );
std::string legacy_behavior_name(
    const mongroup::horde_behaviour behavior );
mongroup::horde_behaviour require_legacy_behavior(
    const std::string &requested,
    const std::string &api_name );
std::string holiday_name( const holiday event );
sol::table string_page(
    sol::state_view lua,
    const std::vector<std::string> &values,
    const std::size_t limit );
sol::table snapshot_group_entry(
    sol::state_view lua,
    const MonsterGroupEntry &entry );
sol::table snapshot_group_definition(
    sol::state_view lua,
    const MonsterGroup &definition,
    const page_options &options );
sol::table list_group_definitions(
    sol::this_state lua,
    const sol::optional<sol::table> &requested );
sol::table get_group_definition(
    sol::this_state lua,
    const script_game_id &requested_id,
    const sol::optional<sol::table> &requested );
sol::table group_monsters(
    sol::this_state lua,
    const script_game_id &requested_group,
    const bool recursive,
    const sol::optional<sol::table> &requested );
bool group_contains(
    const script_game_id &requested_group,
    const script_game_id &requested_monster );
sol::table snapshot_entity(
    sol::state_view lua,
    const entity_match &match,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table snapshot_legacy_group(
    sol::state_view lua,
    const mongroup &group,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
std::optional<entity_match> resolve_entity_token(
    const horde_entity_token &token,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    std::optional<game_handle_error> &error );
mongroup *resolve_legacy_token(
    const legacy_horde_token &token,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    std::optional<game_handle_error> &error );
sol::table list_entities(
    sol::this_state lua,
    const script_tripoint_coord &center,
    const sol::optional<sol::table> &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table list_legacy_groups(
    sol::this_state lua,
    const script_tripoint_coord &center,
    const sol::optional<sol::table> &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table get_entity(
    sol::this_state lua,
    const horde_entity_token &token,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table get_legacy_group(
    sol::this_state lua,
    const legacy_horde_token &token,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table spawn_entity(
    sol::this_state lua,
    const script_tripoint_coord &position,
    const script_game_id &requested_monster,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table alert_entity(
    sol::this_state lua,
    const horde_entity_token &token,
    const script_tripoint_coord &destination,
    const int intensity,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table broadcast_signal(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &center,
    const sol::object &requested_power );
sol::table remove_entity(
    sol::this_state lua,
    const horde_entity_token &token,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
void read_legacy_setting(
    legacy_settings &settings,
    const std::string &key,
    const sol::object &value,
    const std::string &api_name );
legacy_settings read_legacy_settings(
    const sol::table &requested,
    const std::string &api_name );
void apply_legacy_settings(
    mongroup &group,
    const legacy_settings &settings,
    const std::string &api_name );
sol::table spawn_legacy_group(
    sol::this_state lua,
    const sol::table &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table update_legacy_group(
    sol::this_state lua,
    const legacy_horde_token &token,
    const sol::table &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table remove_legacy_group(
    sol::this_state lua,
    const legacy_horde_token &token,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table horde_summary(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &position );
sol::table horde_limits( sol::this_state lua );
#endif
} // namespace hordes_detail
} // namespace cata::lua_platform

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_HORDES_HORDES_INTERNAL_H
