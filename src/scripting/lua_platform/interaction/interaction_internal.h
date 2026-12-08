#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_INTERACTION_INTERACTION_INTERNAL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_INTERACTION_INTERACTION_INTERNAL_H

#include <array> // IWYU pragma: export
#include <cstddef> // IWYU pragma: export
#include <functional> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <string_view> // IWYU pragma: export
#include <utility> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_sol.h" // IWYU pragma: export
#include "domains/systems/sounds.h" // IWYU pragma: export
#include "scripting/lua_platform/interaction/interaction_specs.h" // IWYU pragma: export

class map;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace cata::lua_platform
{
class script_tripoint_coord;
#if CATA_ENABLE_LUA_PLATFORM
prepared_text_input_spec parse_interaction_text_input_spec(
    const sol::object &title, const sol::optional<sol::table> &requested_options );
prepared_interaction_menu_spec parse_interaction_menu_spec(
    const sol::table &entries, const sol::optional<sol::table> &requested_options );
#endif
namespace interaction_detail
{
#if CATA_ENABLE_LUA_PLATFORM
constexpr std::size_t maximum_sound_id_bytes = 128;
constexpr std::size_t maximum_target_prompt_bytes = 1024;
constexpr int maximum_sound_volume = 128;
constexpr int maximum_gameplay_sound_volume = 1000;
constexpr int maximum_sound_fade_ms = 60000;
constexpr int maximum_sound_loops = 100;
constexpr std::size_t maximum_adjacent_candidates = 27;
constexpr std::size_t maximum_sound_description_bytes = 4096;
constexpr int maximum_targeting_range = 1000;

struct text_input_options {
    sol::object description;
    std::string default_text;
    sol::object identifier;
    std::string width_text;
    int width = 40;
};

struct interaction_choice_options {
    std::string title = "Select an option.";
    bool allow_cancel = true;
    bool highlight_disabled = false;
    std::optional<bool> show_descriptions;
};


extern const std::array<std::pair<std::string_view, sfx::channel>, 31>
ambient_channel_names;

void require_active_callback(
    const std::function<bool()> &has_active_callback,
    const std::string_view api_name );
double finite_number(
    const sol::object &value, const std::string_view api_name,
    const std::string_view field );
int integer_option(
    const sol::object &value, const std::string_view api_name,
    const std::string_view field );
void play_variant_sound(
    ccb::sim::WorldRuntime *world,
    std::string_view id, std::string_view variant,
    int volume, const sol::optional<sol::table> &requested );
void play_ambient_sound(
    ccb::sim::WorldRuntime *world,
    std::string_view id, std::string_view variant,
    int volume, const sol::optional<sol::table> &requested );
void require_target_prompt(
    const std::string_view value, const std::string_view field,
    const std::string_view api_name );
map &require_active_map(
    ccb::sim::WorldRuntime *world,
    const std::string_view api_name );
tripoint_bub_ms require_loaded_position(
    map &here, const script_tripoint_coord &position,
    const std::string_view api_name );
void emit_gameplay_sound(
    ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &position, const int volume,
    const std::string &category, const std::string &description,
    const sol::optional<bool> &ambient,
    const sol::optional<std::string> &id,
    const sol::optional<std::string> &variant );
sol::object absolute_selection(
    const sol::state_view &state, map &here,
    const std::optional<tripoint_bub_ms> &selected );
sol::object relative_selection(
    const sol::state_view &state,
    const std::optional<tripoint_rel_ms> &selected );
std::vector<tripoint_bub_ms> read_adjacent_candidates(
    map &here, const sol::table &requested,
    const tripoint_bub_ms &origin,
    const std::string &api_name );
sol::object read_interaction_text_provider( const sol::object &value, const std::string &field );
std::string evaluate_interaction_text( const sol::object &value, const std::string &field );
text_input_options read_text_input_options(
    const sol::optional<sol::table> &requested );
std::vector<prepared_interaction_choice> read_interaction_choices(
    const sol::table &requested );
interaction_choice_options read_interaction_choice_options(
    const sol::optional<sol::table> &requested );
#endif
} // namespace interaction_detail
} // namespace cata::lua_platform

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_INTERACTION_INTERACTION_INTERNAL_H
