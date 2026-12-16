#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_RT_SERVICES_IMPL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_RT_SERVICES_IMPL_H

#include "scripting/lua_platform/lua_platform_runtime.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_runtime_internal.h" // IWYU pragma: export

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <cstddef> // IWYU pragma: export
#include <cstdint> // IWYU pragma: export
#include <functional> // IWYU pragma: export
#include <map> // IWYU pragma: export
#include <memory> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <set> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <string_view> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "domains/systems/enums.h" // IWYU pragma: export
#include "domains/systems/type_id.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_bindings_coords.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_bindings_values.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_sol.h" // IWYU pragma: export

class Character;
class bodypart;
class computer;
class item;
class item_location;
class mapgendata;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace cata::lua_platform
{
class script_mapgen_context;
} // namespace cata::lua_platform

namespace cata::lua_platform::rt_services_detail
{

struct service_install_context {
    std::weak_ptr<runtime> weak;
    std::function<game_handle_runtime()> runtime_generation;
    std::function<std::size_t()> world_generation;
    std::function<void()> require_read;
    std::function<void()> require_write;
    std::function<bool()> has_callback;
    std::function<std::size_t( std::size_t )> random_index;
};

void require_translation_text( std::string_view text );
game_message_type parse_platform_message_type( std::string_view name,
        std::string_view api_name );
std::size_t require_dense_array( const sol::table &values,
                                 std::string_view description,
                                 std::size_t minimum,
                                 std::size_t maximum );
std::uint64_t fnv1a( std::string_view value,
                     std::uint64_t state = 1469598103934665603ULL );
void hash_part( std::uint64_t &state, std::string_view value );

std::string expand_use_context_text( std::string text, const item &used_item,
                                     const Character *character,
                                     const item_location &used_item_location,
                                     const ccb::sim::WorldRuntime *world );
game_handle make_use_context_item_handle( item &used_item,
        const item_location &used_item_location,
        const game_handle_runtime &handle_runtime,
        std::size_t world_generation );
void require_computer_value_key( std::string_view key );
sol::object get_computer_value( const computer &terminal, sol::this_state state,
                                const std::string &key );
void set_computer_value( computer &terminal, const std::string &key,
                         const sol::object &value );
bool remove_computer_value( computer &terminal, const std::string &key );

void enter_platform_mapgen_callback_write();
void leave_platform_mapgen_callback_write() noexcept;
std::size_t current_platform_mapgen_callback_write_depth();

class platform_mapgen_callback_write_scope
{
    public:
        platform_mapgen_callback_write_scope() {
            enter_platform_mapgen_callback_write();
        }

        platform_mapgen_callback_write_scope(
            const platform_mapgen_callback_write_scope & ) = delete;
        platform_mapgen_callback_write_scope &operator=(
            const platform_mapgen_callback_write_scope & ) = delete;

        ~platform_mapgen_callback_write_scope() {
            leave_platform_mapgen_callback_write();
        }
};

void validate_platform_mapgen_descriptor_keys(
    const sol::table &descriptor, const std::set<std::string> &allowed,
    std::string_view operation );
std::vector<std::string> platform_mapgen_string_array(
    const sol::object &source, std::string_view label,
    std::size_t maximum, bool allow_string = false,
    bool sort_values = true );

std::uint64_t register_platform_mapgen_palette(
    runtime &owner, const sol::table &descriptor );
std::uint64_t register_platform_declarative_mapgen(
    runtime &owner, const sol::table &descriptor );
std::string register_platform_tileset( runtime &owner,
                                       const sol::table &descriptor );

int set_platform_furniture( ccb::sim::WorldRuntime *world,
                            const tripoint_abs_ms &absolute,
                            const std::string &furniture_id,
                            double requested_radius, bool square,
                            bool avoid_creatures );
int set_platform_terrain( ccb::sim::WorldRuntime *world,
                          const tripoint_abs_ms &absolute,
                          const std::string &terrain_id,
                          double requested_radius, bool square,
                          bool avoid_creatures );
int set_platform_trap_area( ccb::sim::WorldRuntime *world,
                            const tripoint_abs_ms &absolute,
                            const std::string &trap_text,
                            double requested_radius, bool square );
int add_platform_field_area( ccb::sim::WorldRuntime *world,
                             const tripoint_abs_ms &absolute,
                             const std::string &field_id,
                             const sol::optional<sol::table> &requested_options );

bool platform_declarative_mapgen_matches(
    const runtime::declarative_mapgen_definition &definition,
    const mapgendata &data, bool primary );
std::uint64_t platform_mapgen_seed(
    const runtime &owner, const mapgendata &data,
    std::string_view salt );
void merge_platform_mapgen_palette(
    const runtime &owner, const std::string &id,
    std::map<std::string, sol::object> &symbols,
    std::set<std::string> &active );
void invoke_platform_mapgen_callback(
    runtime &owner, sol::protected_function callback,
    const std::shared_ptr<script_mapgen_context> &context,
    std::optional<int> x = std::nullopt,
    std::optional<int> y = std::nullopt,
    const std::string &glyph = {} );
sol::object platform_mapgen_field(
    const sol::table &descriptor, std::string_view name );
std::string platform_mapgen_string(
    const sol::table &descriptor, std::string_view name,
    const std::string &fallback = {} );
std::int64_t platform_mapgen_integer(
    const sol::table &descriptor, std::string_view name,
    std::int64_t fallback, std::int64_t minimum,
    std::int64_t maximum );
double platform_mapgen_number(
    const sol::table &descriptor, std::string_view name,
    double fallback, double minimum, double maximum );
bool platform_mapgen_boolean(
    const sol::table &descriptor, std::string_view name,
    bool fallback );
sol::table platform_mapgen_table(
    const sol::object &source, std::string_view label );
sol::object select_platform_mapgen_value(
    const std::shared_ptr<script_mapgen_context> &context,
    const sol::object &source, std::string_view label );
void apply_platform_mapgen_computer(
    runtime &owner,
    const std::shared_ptr<script_mapgen_context> &context,
    const sol::object &source, int x, int y );
void apply_platform_mapgen_sealed_item(
    const std::shared_ptr<script_mapgen_context> &context,
    const sol::object &source, int x, int y );
[[noreturn]] void apply_platform_mapgen_zone(
    const std::shared_ptr<script_mapgen_context> &context,
    const sol::object &source, int x, int y );
void apply_platform_mapgen_symbol(
    runtime &owner,
    const std::shared_ptr<script_mapgen_context> &context,
    const sol::object &source, int x, int y,
    const std::string &glyph, std::size_t depth = 0 );
void apply_platform_declarative_mapgen(
    const std::shared_ptr<runtime> &owner,
    const runtime::declarative_mapgen_definition &definition,
    mapgendata &data );
bool dispatch_platform_mapgen_phase( mapgendata &data, bool primary );

void install_services_core( sol::state &lua, sol::table &services,
                            const service_install_context &ctx );
void install_services_character_extras( sol::state &lua, sol::table &services,
                                        const service_install_context &ctx );
void install_services_world_extras( sol::table &services,
                                    const service_install_context &ctx );
void install_services_sound_extras( sol::table &services,
                                    const service_install_context &ctx );
void install_services_text_random( sol::state &lua, sol::table &services,
                                   const service_install_context &ctx );
void install_services_gameplay_events( sol::state &lua, sol::table &services,
                                       const service_install_context &ctx );

sol::table make_wound_snapshot( sol::state_view lua_state, const bodypart &part );
sol::table add_thermal_wound_result( sol::state_view lua_state, Character &character,
                                     const bodypart &contact, const wound_type_id &wound_id );
sol::table wound_count_service( sol::this_state state, const game_handle &handle,
                                const script_game_id &wound_id,
                                const sol::optional<script_game_id> &body_part_id,
                                const service_install_context &ctx );
sol::table wound_remove_all_parts_service( sol::this_state state, const game_handle &handle,
        const script_game_id &wound_id,
        const sol::optional<script_game_id> &body_part_id,
        const service_install_context &ctx );
sol::table wound_save_thermal_snapshot_service( sol::this_state state, const game_handle &handle,
        const std::string &slot, const sol::optional<bool> &include_hp,
        const service_install_context &ctx );
sol::table wound_restore_thermal_snapshot_service( sol::this_state state, const game_handle &handle,
        const std::string &slot, const sol::optional<sol::table> &options,
        const service_install_context &ctx );
sol::table wound_record_last_damage_service( sol::this_state state, const game_handle &handle,
        const script_game_id &body_part_id, int amount, const sol::optional<int> &pain,
        const service_install_context &ctx );
sol::table wound_revert_last_damage_service( sol::this_state state, const game_handle &handle,
        bool revert, const service_install_context &ctx );

} // namespace cata::lua_platform::rt_services_detail

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_RT_SERVICES_IMPL_H
