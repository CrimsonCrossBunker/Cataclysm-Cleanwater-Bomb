#include "domains/items/item_reload.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
#include "scripting/lua_platform/lua_platform_snapshots.h"

#include "domains/systems/coordinates.h"
#include "domains/items/item_uid.h"
#include "domains/character/pimpl.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/bionics.h"
#include "domains/systems/calendar.h"
#include "domains/character/character.h"
#include "domains/creatures/creature.h"
#include "domains/character/effect.h"
#include "domains/map/field.h"
#include "domains/items/item_category.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "domains/missions/mission.h"
#include "domains/movement/move_mode.h"
#include "domains/character/mutation.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/character/skill.h"
#include "domains/map/trap.h"
#include "domains/systems/units.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"

#include "scripting/lua_platform/snapshots/snapshots_internal.h"
#include "sim/world/world_runtime.h"

namespace cata::lua_platform::snapshots_detail
{
namespace
{
constexpr int default_inventory_snapshot_limit = 128;
constexpr int maximum_inventory_snapshot_limit = 512;
constexpr int default_effect_snapshot_limit = 64;
constexpr int default_skill_snapshot_limit = 128;
constexpr int default_equipment_snapshot_limit = 64;
constexpr int default_contents_snapshot_limit = 128;
constexpr int default_field_snapshot_limit = 32;
constexpr int default_mutation_snapshot_limit = 128;
constexpr int default_bionic_snapshot_limit = 128;
constexpr int default_mission_snapshot_limit = 128;
constexpr int default_activity_snapshot_limit = 64;
constexpr int default_creature_snapshot_limit = 64;
constexpr int default_creature_snapshot_radius = 20;
constexpr int maximum_snapshot_limit = 512;
constexpr int maximum_creature_snapshot_limit = 256;
constexpr int maximum_creature_snapshot_radius = 60;
constexpr std::size_t maximum_snapshot_offset = 1000000;

std::string season_id( season_type season )
{
    static constexpr std::array<const char *, NUM_SEASONS> ids = {
        "spring", "summer", "autumn", "winter"
    };
    const std::size_t index = static_cast<std::size_t>( season );
    return index < ids.size() ? ids[index] : "unknown";
}

sol::table snapshot_item( sol::state_view &state, const Character &player, const item &entry )
{
    const item_category &category = ccb::domains::items::get_category_shallow( entry );
    sol::table snapshot = state.create_table();
    snapshot["uid"] = entry.uid().get_value();
    snapshot["id"] = entry.typeId().str();
    snapshot["name"] = entry.display_name();
    snapshot["category_id"] = category.get_id().str();
    snapshot["category_name"] = category.name_header();
    snapshot["charges"] = entry.charges;
    snapshot["count_by_charges"] = entry.count_by_charges();
    snapshot["weight_grams"] = units::to_gram( entry.weight() );
    snapshot["volume_ml"] = units::to_milliliter( entry.volume() );
    snapshot["contents_count"] = ccb::domains::items::num_item_stacks( entry );
    snapshot["worn"] = player.is_worn( entry );
    snapshot["wielded"] = player.is_wielding( entry );
    return snapshot;
}

} // namespace

int bounded_limit( const sol::optional<int> &requested, int fallback, int maximum,
                   const std::string &api_name )
{
    const int raw_limit = requested.value_or( fallback );
    if( raw_limit < 0 ) {
        throw std::invalid_argument( api_name + " limit cannot be negative" );
    }
    return std::min( raw_limit, maximum );
}

sol::table character_snapshot( sol::this_state lua, const Character &player )
{
    const tripoint_abs_ms position = player.pos_abs();
    sol::state_view state( lua );
    sol::table result = state.create_table();
    result["name"] = player.get_name();
    result["moves"] = player.get_moves();
    result["stamina"] = player.get_stamina();
    result["stamina_max"] = player.get_stamina_max();
    result["pain"] = player.get_pain();
    result["focus"] = player.get_focus();
    result["speed"] = player.get_speed();
    result["hunger"] = player.get_hunger();
    result["thirst"] = player.get_thirst();
    result["sleepiness"] = player.get_sleepiness();
    result["morale"] = player.get_morale_level();
    result["stored_kcal"] = player.get_stored_kcal();
    result["healthy_kcal"] = player.get_healthy_kcal();
    result["kcal_percent"] = player.get_kcal_percent();
    result["radiation"] = player.get_rad();
    result["bionic_power_kj"] = units::to_kilojoule( player.get_power_level() );
    result["bionic_power_max_kj"] = units::to_kilojoule( player.get_max_power_level() );
    const move_mode_id current_mode = player.current_movement_mode();
    const move_mode_id desired_mode = player.get_desired_move_mode();
    result["movement_mode_id"] = current_mode.str();
    result["movement_mode_name"] = current_mode.is_valid() ? current_mode->name() : current_mode.str();
    result["desired_movement_mode_id"] = desired_mode.str();
    result["desired_movement_mode_name"] = desired_mode.is_valid() ? desired_mode->name() :
                                           desired_mode.str();
    result["movement_mode_pending"] = current_mode != desired_mode;
    result["x"] = position.x();
    result["y"] = position.y();
    result["z"] = position.z();
    return result;
}

sol::table movement_modes_snapshot( sol::this_state lua, const Character &player )
{
    const move_mode_id current_mode = player.current_movement_mode();
    const move_mode_id desired_mode = player.get_desired_move_mode();
    const std::vector<move_mode_id> &modes = move_modes_by_speed();
    sol::state_view state( lua );
    sol::table items = state.create_table();
    for( std::size_t index = 0; index < modes.size(); ++index ) {
        const move_mode_id &mode = modes[index];
        const int switch_moves = player.move_mode_switch_cost( current_mode, mode );
        sol::table item = state.create_table();
        item["id"] = mode.str();
        item["name"] = mode->name();
        item["available"] = player.can_switch_to( mode );
        item["current"] = mode == current_mode;
        item["desired"] = mode == desired_mode;
        item["switch_moves"] = switch_moves;
        item["switch_seconds"] = static_cast<double>( switch_moves ) /
                                 std::max( 1, player.get_speed() );
        items[index + 1] = std::move( item );
    }
    sol::table result = state.create_table();
    result["items"] = std::move( items );
    result["count"] = modes.size();
    result["current_id"] = current_mode.str();
    result["desired_id"] = desired_mode.str();
    return result;
}

sol::table time_snapshot( sol::this_state lua, const ccb::sim::WorldRuntime *const world,
                          const ::time_point &now )
{
    const season_type season = season_of_year( world, now );
    sol::state_view state( lua );
    sol::table result = state.create_table();
    result["turn"] = to_turn<std::int64_t>( now );
    result["year"] = calendar::years_since_cataclysm( world, now ) + 1;
    result["season_id"] = season_id( season );
    result["season_name"] = calendar::name_season( season );
    result["day"] = day_of_season<int>( world, now ) + 1;
    result["hour"] = hour_of_day<int>( now );
    result["minute"] = minute_of_hour<int>( now );
    result["display"] = to_string( world, now );
    return result;
}

sol::table weather_snapshot( sol::this_state lua, const ccb::sim::WorldRuntime *world )
{
    if( world == nullptr || world->weather() == nullptr ) {
        throw std::runtime_error( "services.weather_snapshot requires an active world runtime" );
    }
    const weather_manager &weather = *world->weather();
    sol::state_view state( lua );
    sol::table result = state.create_table();
    result["id"] = weather.weather_id.str();
    result["temperature_c"] = units::to_celsius( weather.temperature );
    result["temperature_display"] = print_temperature( weather.temperature );
    result["wind_speed"] = weather.windspeed;
    result["wind_direction"] = weather.winddirection;

    if( weather.weather_id.is_valid() ) {
        const weather_type &type = weather.weather_id.obj();
        result["name"] = type.name.translated();
        result["dangerous"] = type.dangerous;
        result["raining"] = type.rains;
        result["sight_penalty"] = type.sight_penalty;
    } else {
        result["name"] = weather.weather_id.str();
        result["dangerous"] = false;
        result["raining"] = false;
        result["sight_penalty"] = 0.0;
    }
    return result;
}

sol::table inventory_snapshot( sol::this_state lua, const Character &player,
                               sol::optional<int> requested_limit )
{
    const int limit = bounded_limit( requested_limit, default_inventory_snapshot_limit,
                                     maximum_inventory_snapshot_limit, "services.inventory_snapshot" );
    const std::vector<const item *> inventory = player.inv_dump();
    const std::size_t returned = std::min( inventory.size(), static_cast<std::size_t>( limit ) );

    sol::state_view state( lua );
    sol::table items = state.create_table();
    for( std::size_t index = 0; index < returned; ++index ) {
        items[index + 1] = snapshot_item( state, player, *inventory[index] );
    }

    sol::table result = state.create_table();
    result["items"] = std::move( items );
    result["total"] = inventory.size();
    result["returned"] = returned;
    result["limit"] = limit;
    result["truncated"] = returned < inventory.size();
    return result;
}

sol::table effects_snapshot( sol::this_state lua, const Character &player,
                             sol::optional<int> requested_limit )
{
    const int limit = bounded_limit( requested_limit, default_effect_snapshot_limit,
                                     maximum_snapshot_limit, "services.effects_snapshot" );
    const std::vector<std::reference_wrapper<const effect>> effects = player.get_effects();
    const std::size_t returned = std::min( effects.size(), static_cast<std::size_t>( limit ) );
    sol::state_view state( lua );
    sol::table items = state.create_table();
    for( std::size_t index = 0; index < returned; ++index ) {
        const effect &entry = effects[index].get();
        sol::table snapshot = state.create_table();
        snapshot["id"] = entry.get_id().str();
        snapshot["name"] = entry.disp_name();
        snapshot["description"] = entry.disp_short_desc();
        snapshot["body_part_id"] = entry.get_bp().id().str();
        snapshot["duration_turns"] = to_turns<std::int64_t>( entry.get_duration() );
        snapshot["intensity"] = entry.get_intensity();
        snapshot["permanent"] = entry.is_permanent();
        items[index + 1] = std::move( snapshot );
    }

    sol::table result = state.create_table();
    result["items"] = std::move( items );
    result["total"] = effects.size();
    result["returned"] = returned;
    result["limit"] = limit;
    result["truncated"] = returned < effects.size();
    return result;
}

sol::table skills_snapshot( sol::this_state lua, const Character &player,
                            sol::optional<int> requested_limit )
{
    const int limit = bounded_limit( requested_limit, default_skill_snapshot_limit,
                                     maximum_snapshot_limit, "services.skills_snapshot" );
    std::vector<const Skill *> skills;
    skills.reserve( Skill::skills.size() );
    for( const Skill &skill : Skill::skills ) {
        if( !skill.obsolete() && !skill.is_contextual_skill() ) {
            skills.push_back( &skill );
        }
    }
    const std::size_t returned = std::min( skills.size(), static_cast<std::size_t>( limit ) );
    sol::state_view state( lua );
    sol::table items = state.create_table();
    for( std::size_t index = 0; index < returned; ++index ) {
        const Skill &skill = *skills[index];
        const SkillLevel &level = player.get_skill_level_object( skill.ident() );
        sol::table snapshot = state.create_table();
        snapshot["id"] = skill.ident().str();
        snapshot["name"] = skill.name();
        snapshot["description"] = skill.description();
        snapshot["level"] = player.get_skill_level( skill.ident() );
        snapshot["exercise_percent"] = level.exercise();
        snapshot["knowledge_level"] = player.get_knowledge_level( skill.ident() );
        snapshot["knowledge_percent"] = level.knowledgeExperience();
        snapshot["rusty"] = level.isRusty();
        snapshot["training"] = level.isTraining();
        snapshot["combat"] = skill.is_combat_skill();
        items[index + 1] = std::move( snapshot );
    }

    sol::table result = state.create_table();
    result["items"] = std::move( items );
    result["total"] = skills.size();
    result["returned"] = returned;
    result["limit"] = limit;
    result["truncated"] = returned < skills.size();
    return result;
}

sol::table equipment_snapshot( sol::this_state lua, const Character &player,
                               sol::optional<int> requested_limit )
{
    const int limit = bounded_limit( requested_limit, default_equipment_snapshot_limit,
                                     maximum_snapshot_limit, "services.equipment_snapshot" );
    const std::vector<const item *> inventory = player.inv_dump();
    const item *weapon = nullptr;
    std::vector<const item *> worn;
    for( const item *entry : inventory ) {
        if( player.is_wielding( *entry ) ) {
            weapon = entry;
        } else if( player.is_worn( *entry ) ) {
            worn.push_back( entry );
        }
    }
    const std::size_t total = worn.size() + ( weapon == nullptr ? 0U : 1U );
    std::size_t returned = 0;
    sol::state_view state( lua );
    sol::table result = state.create_table();
    if( weapon != nullptr && returned < static_cast<std::size_t>( limit ) ) {
        result["weapon"] = snapshot_item( state, player, *weapon );
        ++returned;
    }
    result["has_weapon"] = weapon != nullptr;

    sol::table worn_items = state.create_table();
    std::size_t worn_returned = 0;
    while( worn_returned < worn.size() && returned < static_cast<std::size_t>( limit ) ) {
        worn_items[worn_returned + 1] = snapshot_item( state, player, *worn[worn_returned] );
        ++worn_returned;
        ++returned;
    }
    result["worn"] = std::move( worn_items );
    result["total"] = total;
    result["returned"] = returned;
    result["limit"] = limit;
    result["truncated"] = returned < total;
    return result;
}

sol::table item_contents_snapshot( sol::this_state lua, const Character &player,
                                   const game_handle &item_handle,
                                   const game_handle_runtime &runtime_generation,
                                   const std::size_t world_generation,
                                   std::optional<int> requested_offset,
                                   sol::optional<int> requested_limit )
{
    const int limit = bounded_limit( requested_limit, default_contents_snapshot_limit,
                                     maximum_snapshot_limit, "services.item_contents_snapshot" );
    if( limit <= 0 ) {
        throw std::invalid_argument(
            "services.item_contents_snapshot limit must be positive" );
    }
    const std::int64_t raw_offset = requested_offset.value_or( 0 );
    if( raw_offset < 0 ||
        static_cast<std::uint64_t>( raw_offset ) > maximum_snapshot_offset ) {
        throw std::invalid_argument(
            "services.item_contents_snapshot offset is outside its limit" );
    }
    const std::size_t offset = static_cast<std::size_t>( raw_offset );

    sol::state_view state( lua );
    const native_handle_result<item> resolved = item_handle.resolve_item(
            runtime_generation, world_generation );
    if( !resolved ) {
        return make_game_error_result( state, *resolved.error );
    }
    const item *target = resolved.value;
    if( !player.has_item( *target ) ) {
        return make_game_error_result( state, {
            "not_owned",
            "The requested Character does not own the item handle"
        } );
    }
    sol::table result = state.create_table();
    sol::table items = state.create_table();
    const std::list<const item *> contents = target->all_items_top();
    const std::size_t total = contents.size();
    const std::size_t start = std::min( offset, total );
    const std::size_t returned = std::min(
                                     total - start,
                                     static_cast<std::size_t>( limit ) );
    std::size_t index = 0;
    std::size_t output_index = 0;
    for( const item *entry : contents ) {
        if( entry == nullptr || entry->is_null() ) {
            return make_game_error_result( state, {
                "traversal_invalid",
                "Item contents snapshot encountered an invalid child"
            } );
        }
        if( index++ < start ) {
            continue;
        }
        if( output_index >= returned ) {
            continue;
        }
        items[++output_index] = snapshot_item( state, player, *entry );
    }
    result["found"] = true;
    result["item"] = snapshot_item( state, player, *target );
    result["items"] = std::move( items );
    result["total"] = total;
    result["offset"] = offset;
    result["returned"] = returned;
    result["limit"] = limit;
    result["has_more"] = start + returned < total;
    result["total_exact"] = true;
    result["recursive"] = false;
    result["node_truncated"] = false;
    result["depth_truncated"] = false;
    sol::table continuation = state.create_table();
    continuation["offset"] = start + returned;
    continuation["limit"] = limit;
    continuation["recursive"] = false;
    continuation["same_world_only"] = true;
    continuation["same_item_only"] = true;
    continuation["reason"] = "page";
    result["continuation"] = std::move( continuation );
    return make_game_value_result(
               state, sol::make_object( state, std::move( result ) ) );
}


} // namespace cata::lua_platform::snapshots_detail
#endif
