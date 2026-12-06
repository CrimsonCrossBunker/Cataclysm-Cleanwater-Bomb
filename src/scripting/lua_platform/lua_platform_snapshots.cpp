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
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/character/effect.h"
#include "domains/map/field.h"
#include "domains/items/item_category.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "domains/map/map.h"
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

#include "sim/world/world_runtime.h"
#include "scripting/lua_platform/snapshots/snapshots_internal.h"
#include "domains/character/character.h"
#include "domains/character/player_control.h"

namespace cata::lua_platform
{
using namespace snapshots_detail;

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

template<typename Snapshot>
sol::table character_value_result(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation, Snapshot &&snapshot )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    sol::table value = snapshot( lua, *character );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table current_tile_snapshot( sol::this_state lua, const Character &player,
                                  sol::optional<int> requested_field_limit )
{
    const int field_limit = bounded_limit( requested_field_limit, default_field_snapshot_limit,
                                           maximum_snapshot_limit, "services.current_tile_snapshot" );
    if( player.world() == nullptr || player.world()->active_map_context() == nullptr ) {
        throw std::runtime_error( "services.current_tile_snapshot requires an active map context" );
    }
    map &here = player.world()->current_map();
    const tripoint_bub_ms position = player.pos_bub();
    const tripoint_abs_ms absolute = here.get_abs( position );
    const field &fields_at_position = here.field_at( position );
    const std::size_t field_total = fields_at_position.field_count();
    const trap &trap_at_position = here.tr_at( position );
    const bool trap_visible = !trap_at_position.is_null() && here.can_see_trap_at( position, player );

    sol::state_view state( lua );
    sol::table fields = state.create_table();
    std::size_t field_returned = 0;
    for( const auto &field_entry_pair : fields_at_position ) {
        if( field_returned >= static_cast<std::size_t>( field_limit ) ) {
            break;
        }
        const field_entry &entry = field_entry_pair.second;
        sol::table snapshot = state.create_table();
        snapshot["id"] = entry.get_field_type().id().str();
        snapshot["name"] = entry.name();
        snapshot["intensity"] = entry.get_field_intensity();
        snapshot["age_turns"] = to_turns<std::int64_t>( entry.get_field_age() );
        snapshot["dangerous"] = entry.is_dangerous();
        fields[field_returned + 1] = std::move( snapshot );
        ++field_returned;
    }

    sol::table result = state.create_table();
    result["x"] = absolute.x();
    result["y"] = absolute.y();
    result["z"] = absolute.z();
    result["terrain_id"] = here.ter( position ).id().str();
    result["terrain_name"] = here.tername( position );
    result["furniture_id"] = here.furn( position ).id().str();
    result["furniture_name"] = here.furnname( position );
    result["outside"] = here.is_outside( position );
    result["passable"] = here.passable( position );
    result["move_cost"] = here.move_cost( position );
    result["ambient_light"] = here.ambient_light_at( position );
    result["dangerous_field"] = here.dangerous_field_at( position );
    result["item_count"] = here.i_at( position ).size();
    result["trap_visible"] = trap_visible;
    result["trap_id"] = trap_visible ? trap_at_position.id.str() : std::string();
    result["trap_name"] = trap_visible ? trap_at_position.name() : std::string();
    result["trap_dangerous"] = trap_visible && !trap_at_position.is_benign();
    result["fields"] = std::move( fields );
    result["field_total"] = field_total;
    result["field_returned"] = field_returned;
    result["field_limit"] = field_limit;
    result["fields_truncated"] = field_returned < field_total;
    return result;
}

sol::table mutations_snapshot( sol::this_state lua, const Character &player,
                               sol::optional<int> requested_limit )
{
    const int limit = bounded_limit( requested_limit, default_mutation_snapshot_limit,
                                     maximum_snapshot_limit, "services.mutations_snapshot" );
    const std::vector<trait_id> mutations = player.get_mutations( false );
    const std::size_t returned = std::min( mutations.size(), static_cast<std::size_t>( limit ) );
    sol::state_view state( lua );
    sol::table items = state.create_table();
    for( std::size_t index = 0; index < returned; ++index ) {
        const trait_id &id = mutations[index];
        const mutation_branch &definition = id.obj();
        sol::table snapshot = state.create_table();
        snapshot["id"] = id.str();
        snapshot["name"] = player.mutation_name( id );
        snapshot["description"] = player.mutation_desc( id );
        snapshot["active"] = player.has_active_mutation( id );
        snapshot["activatable"] = definition.activated;
        snapshot["base_trait"] = player.has_base_trait( id );
        snapshot["purifiable"] = definition.purifiable;
        snapshot["threshold"] = definition.threshold;
        snapshot["points"] = definition.points;
        items[index + 1] = std::move( snapshot );
    }

    sol::table result = state.create_table();
    result["items"] = std::move( items );
    result["total"] = mutations.size();
    result["returned"] = returned;
    result["limit"] = limit;
    result["truncated"] = returned < mutations.size();
    return result;
}

sol::table bionics_snapshot( sol::this_state lua, const Character &player,
                             sol::optional<int> requested_limit )
{
    const int limit = bounded_limit( requested_limit, default_bionic_snapshot_limit,
                                     maximum_snapshot_limit, "services.bionics_snapshot" );
    const bionic_collection &bionics = *player.body_state().my_bionics;
    const std::size_t returned = std::min( bionics.size(), static_cast<std::size_t>( limit ) );
    sol::state_view state( lua );
    sol::table items = state.create_table();
    for( std::size_t index = 0; index < returned; ++index ) {
        const bionic &installed = bionics[index];
        const bionic_data &definition = installed.info();
        sol::table snapshot = state.create_table();
        snapshot["uid"] = installed.get_uid();
        snapshot["id"] = installed.id.str();
        snapshot["name"] = definition.name.translated();
        snapshot["description"] = definition.description.translated();
        snapshot["powered"] = installed.powered;
        snapshot["activatable"] = definition.activated;
        snapshot["included"] = installed.is_included();
        snapshot["incapacitated_turns"] = to_turns<std::int64_t>( installed.incapacitated_time );
        snapshot["charge_timer_turns"] = to_turns<std::int64_t>( installed.charge_timer );
        snapshot["activation_cost_kj"] = units::to_kilojoule( definition.power_activate );
        snapshot["deactivation_cost_kj"] = units::to_kilojoule( definition.power_deactivate );
        items[index + 1] = std::move( snapshot );
    }

    sol::table result = state.create_table();
    result["items"] = std::move( items );
    result["total"] = bionics.size();
    result["returned"] = returned;
    result["limit"] = limit;
    result["truncated"] = returned < bionics.size();
    return result;
}

sol::table snapshot_mission( sol::state_view &state, const mission &entry, const mission *selected,
                             const std::string &status )
{
    sol::table snapshot = state.create_table();
    snapshot["uid"] = entry.get_id();
    snapshot["id"] = entry.mission_id().str();
    snapshot["name"] = entry.name();
    snapshot["description"] = entry.get_description();
    snapshot["status"] = status;
    snapshot["selected"] = &entry == selected;
    snapshot["has_deadline"] = entry.has_deadline();
    snapshot["deadline_turn"] = entry.has_deadline() ?
                                to_turn<std::int64_t>( entry.get_deadline() ) : 0;
    snapshot["has_target"] = entry.has_target();
    if( entry.has_target() ) {
        const tripoint_abs_omt &target = entry.get_target();
        snapshot["target_x"] = target.x();
        snapshot["target_y"] = target.y();
        snapshot["target_z"] = target.z();
    }
    return snapshot;
}

sol::table missions_snapshot( sol::this_state lua, const Character &player,
                              sol::optional<int> requested_limit )
{
    const int limit = bounded_limit( requested_limit, default_mission_snapshot_limit,
                                     maximum_snapshot_limit, "services.missions_snapshot" );
    const bool track_missions = ( player.world() != nullptr &&
                                  player.world()->controls() != nullptr ? player.world()->controls()->controlled( player ) :
                                  ( player.script_actor_kind() == "avatar" || player.has_native_player_control() ) );
    const std::vector<mission *> active = track_missions ?
                                          player.get_active_missions() :
                                          std::vector<mission *>();
    const std::vector<mission *> completed = track_missions ?
        player.get_completed_missions() :
        std::vector<mission *>();
    const std::vector<mission *> failed = track_missions ?
                                          player.get_failed_missions() :
                                          std::vector<mission *>();
    const std::size_t total = active.size() + completed.size() + failed.size();
    const mission *selected = track_missions ?
                              player.get_active_mission() : nullptr;
    sol::state_view state( lua );
    sol::table items = state.create_table();
    std::size_t returned = 0;
    const auto append = [&]( const std::vector<mission *> &entries, const std::string & status ) {
        for( const mission *entry : entries ) {
            if( entry == nullptr || returned >= static_cast<std::size_t>( limit ) ) {
                break;
            }
            items[returned + 1] = snapshot_mission( state, *entry, selected, status );
            ++returned;
        }
    };
    append( active, "active" );
    append( completed, "completed" );
    append( failed, "failed" );

    sol::table result = state.create_table();
    result["items"] = std::move( items );
    result["total"] = total;
    result["returned"] = returned;
    result["limit"] = limit;
    result["truncated"] = returned < total;
    return result;
}

sol::table snapshot_activity( sol::state_view &state, const Character &player,
                              const player_activity &activity )
{
    sol::table snapshot = state.create_table();
    snapshot["id"] = activity.id().str();
    snapshot["active"] = static_cast<bool>( activity );
    snapshot["verb"] = activity ? activity.get_verb().translated() : std::string();
    snapshot["moves_total"] = activity.moves_total;
    snapshot["moves_left"] = activity.moves_left;
    snapshot["interruptible"] = activity.is_interruptible();
    snapshot["interruptible_with_keyboard"] = activity.is_interruptible_with_kb();
    snapshot["auto_resume"] = activity.auto_resume;
    const std::optional<std::string> progress = ( player.world() != nullptr &&
        player.world()->controls() != nullptr ? player.world()->controls()->controlled( player ) :
        ( player.script_actor_kind() == "avatar" || player.has_native_player_control() ) ) ?
        activity.get_progress_message( player ) : std::nullopt;
    snapshot["progress_message"] = progress.value_or( std::string() );
    if( activity.moves_total > 0 && activity.moves_left >= 0 ) {
        snapshot["progress"] = std::clamp(
                                   static_cast<double>( activity.moves_total - activity.moves_left ) /
                                   activity.moves_total, 0.0, 1.0 );
    } else {
        snapshot["progress"] = 0.0;
    }
    return snapshot;
}

sol::table activity_snapshot( sol::this_state lua, const Character &player,
                              sol::optional<int> requested_backlog_limit )
{
    const int limit = bounded_limit( requested_backlog_limit, default_activity_snapshot_limit,
                                     maximum_snapshot_limit, "services.activity_snapshot" );
    sol::state_view state( lua );
    sol::table result = state.create_table();
    result["current"] = snapshot_activity( state, player, player.mind().activity );
    result["active"] = static_cast<bool>( player.mind().activity );

    sol::table backlog = state.create_table();
    std::size_t returned = 0;
    for( const player_activity &entry : player.mind().backlog ) {
        if( returned >= static_cast<std::size_t>( limit ) ) {
            break;
        }
        backlog[returned + 1] = snapshot_activity( state, player, entry );
        ++returned;
    }
    result["backlog"] = std::move( backlog );
    result["backlog_total"] = player.mind().backlog.size();
    result["backlog_returned"] = returned;
    result["backlog_limit"] = limit;
    result["backlog_truncated"] = returned < player.mind().backlog.size();
    return result;
}

sol::table nearby_creatures_snapshot( sol::this_state lua, const Character &player,
                                      sol::optional<int> requested_radius,
                                      sol::optional<int> requested_limit )
{
    const int raw_radius = requested_radius.value_or( default_creature_snapshot_radius );
    if( raw_radius < 0 ) {
        throw std::invalid_argument( "services.nearby_creatures_snapshot radius cannot be negative" );
    }
    const int radius = std::min( raw_radius, maximum_creature_snapshot_radius );
    const int limit = bounded_limit( requested_limit, default_creature_snapshot_limit,
                                     maximum_creature_snapshot_limit,
                                     "services.nearby_creatures_snapshot" );
    const ccb::sim::WorldRuntime *const world = player.world();
    if( world == nullptr || world->active_map_context() == nullptr ) {
        throw std::runtime_error(
            "services.nearby_creatures_snapshot requires an active map context" );
    }
    map &here = world->current_map();
    std::vector<Creature *> creatures;
    if( world->creatures() != nullptr ) {
        creatures = world->creatures()->get_creatures_if( [&]( const Creature & candidate ) {
            return &candidate != &player &&
                   rl_dist( player.pos_bub(), candidate.pos_bub( here ) ) <= radius &&
                   player.sees( here, candidate );
        } );
    }
    std::sort( creatures.begin(), creatures.end(), [&]( const Creature * left,
    const Creature * right ) {
        return rl_dist( player.pos_bub(), left->pos_bub( here ) ) <
               rl_dist( player.pos_bub(), right->pos_bub( here ) );
    } );
    const std::size_t returned = std::min( creatures.size(), static_cast<std::size_t>( limit ) );
    sol::state_view state( lua );
    sol::table items = state.create_table();
    for( std::size_t index = 0; index < returned; ++index ) {
        const Creature &entry = *creatures[index];
        const tripoint_abs_ms position = entry.pos_abs();
        const Creature::Attitude attitude = entry.attitude_to( player );
        sol::table snapshot = state.create_table();
        snapshot["name"] = entry.get_name();
        snapshot["kind"] = entry.monster_type_id().has_value() ? "monster" :
                           ( entry.has_multi_part_anatomy() && entry.script_actor_kind() != "avatar" ) ? "npc" : "creature";
        snapshot["attitude"] = Creature::attitude_raw_string( attitude );
        snapshot["distance"] = rl_dist( player.pos_bub(), entry.pos_bub( here ) );
        snapshot["x"] = position.x();
        snapshot["y"] = position.y();
        snapshot["z"] = position.z();
        snapshot["hp"] = entry.get_hp();
        snapshot["hp_max"] = entry.get_hp_max();
        items[index + 1] = std::move( snapshot );
    }

    sol::table result = state.create_table();
    result["items"] = std::move( items );
    result["total"] = creatures.size();
    result["returned"] = returned;
    result["radius"] = radius;
    result["limit"] = limit;
    result["truncated"] = returned < creatures.size();
    return result;
}

void install_core_snapshots(
    sol::table &services,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<::time_point()> &current_time )
{
    services.set_function( "character_snapshot", [
                               current_runtime_generation, current_world_generation, require_read
    ]( sol::this_state lua, const game_handle & handle ) {
        require_read();
        return character_value_result(
                   lua, handle, current_runtime_generation(),
                   current_world_generation(), character_snapshot );
    } );
    services.set_function( "movement_modes_snapshot", [
                               current_runtime_generation, current_world_generation, require_read
    ]( sol::this_state lua, const game_handle & handle ) {
        require_read();
        return character_value_result(
                   lua, handle, current_runtime_generation(),
                   current_world_generation(), movement_modes_snapshot );
    } );
    services.set_function( "time_snapshot", [
                               require_read, current_time, current_runtime_generation
    ]( sol::this_state lua ) {
        require_read();
        return time_snapshot( lua, current_runtime_generation().world_runtime(),
                              current_time ? current_time() : ::time_point{} );
    } );
    services.set_function( "weather_snapshot", [
                               current_runtime_generation, require_read
    ]( sol::this_state lua ) {
        require_read();
        return weather_snapshot( lua, current_runtime_generation().world_runtime() );
    } );
    services.set_function( "inventory_snapshot", [
                               current_runtime_generation, current_world_generation, require_read
    ]( sol::this_state lua, const game_handle & handle, sol::optional<int> limit ) {
        require_read();
        return character_value_result(
                   lua, handle, current_runtime_generation(),
                   current_world_generation(), [limit]( sol::this_state state,
        const Character & character ) {
            return inventory_snapshot( state, character, limit );
        } );
    } );
    services.set_function( "effects_snapshot", [
                               current_runtime_generation, current_world_generation, require_read
    ]( sol::this_state lua, const game_handle & handle, sol::optional<int> limit ) {
        require_read();
        return character_value_result(
                   lua, handle, current_runtime_generation(),
                   current_world_generation(), [limit]( sol::this_state state,
        const Character & character ) {
            return effects_snapshot( state, character, limit );
        } );
    } );
    services.set_function( "skills_snapshot", [
                               current_runtime_generation, current_world_generation, require_read
    ]( sol::this_state lua, const game_handle & handle, sol::optional<int> limit ) {
        require_read();
        return character_value_result(
                   lua, handle, current_runtime_generation(),
                   current_world_generation(), [limit]( sol::this_state state,
        const Character & character ) {
            return skills_snapshot( state, character, limit );
        } );
    } );
    services.set_function( "equipment_snapshot", [
                               current_runtime_generation, current_world_generation, require_read
    ]( sol::this_state lua, const game_handle & handle, sol::optional<int> limit ) {
        require_read();
        return character_value_result(
                   lua, handle, current_runtime_generation(),
                   current_world_generation(), [limit]( sol::this_state state,
        const Character & character ) {
            return equipment_snapshot( state, character, limit );
        } );
    } );
    services.set_function( "item_contents_snapshot", [
                               current_runtime_generation, current_world_generation, require_read
                           ]( sol::this_state lua, const game_handle & character_handle,
                              const game_handle & item_handle, std::optional<int> offset,
    sol::optional<int> limit ) {
        require_read();
        sol::state_view state( lua );
        std::optional<game_handle_error> error;
        Character *character = resolve_exact_character(
                                   character_handle,
                                   current_runtime_generation(),
                                   current_world_generation(), error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        return item_contents_snapshot(
                   lua, *character, item_handle,
                   current_runtime_generation(),
                   current_world_generation(), offset, limit );
    } );
}

void install_world_and_progression_snapshots(
    sol::table &services,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read )
{
    services.set_function( "current_tile_snapshot", [
                               current_runtime_generation, current_world_generation, require_read
    ]( sol::this_state lua, const game_handle & handle, sol::optional<int> limit ) {
        require_read();
        return character_value_result(
                   lua, handle, current_runtime_generation(),
                   current_world_generation(), [limit]( sol::this_state state,
        const Character & character ) {
            return current_tile_snapshot( state, character, limit );
        } );
    } );
    services.set_function( "mutations_snapshot", [
                               current_runtime_generation, current_world_generation, require_read
    ]( sol::this_state lua, const game_handle & handle, sol::optional<int> limit ) {
        require_read();
        return character_value_result(
                   lua, handle, current_runtime_generation(),
                   current_world_generation(), [limit]( sol::this_state state,
        const Character & character ) {
            return mutations_snapshot( state, character, limit );
        } );
    } );
    services.set_function( "bionics_snapshot", [
                               current_runtime_generation, current_world_generation, require_read
    ]( sol::this_state lua, const game_handle & handle, sol::optional<int> limit ) {
        require_read();
        return character_value_result(
                   lua, handle, current_runtime_generation(),
                   current_world_generation(), [limit]( sol::this_state state,
        const Character & character ) {
            return bionics_snapshot( state, character, limit );
        } );
    } );
    services.set_function( "missions_snapshot", [
                               current_runtime_generation, current_world_generation, require_read
    ]( sol::this_state lua, const game_handle & handle, sol::optional<int> limit ) {
        require_read();
        return character_value_result(
                   lua, handle, current_runtime_generation(),
                   current_world_generation(), [limit]( sol::this_state state,
        const Character & character ) {
            return missions_snapshot( state, character, limit );
        } );
    } );
    services.set_function( "activity_snapshot", [
                               current_runtime_generation, current_world_generation, require_read
    ]( sol::this_state lua, const game_handle & handle, sol::optional<int> limit ) {
        require_read();
        return character_value_result(
                   lua, handle, current_runtime_generation(),
                   current_world_generation(), [limit]( sol::this_state state,
        const Character & character ) {
            return activity_snapshot( state, character, limit );
        } );
    } );
    services.set_function( "nearby_creatures_snapshot", [
                               current_runtime_generation, current_world_generation, require_read
                           ]( sol::this_state lua, const game_handle & handle,
    sol::optional<int> radius, sol::optional<int> limit ) {
        require_read();
        return character_value_result(
                   lua, handle, current_runtime_generation(),
                   current_world_generation(), [radius, limit]( sol::this_state state,
        const Character & character ) {
            return nearby_creatures_snapshot( state, character, radius, limit );
        } );
    } );
}

} // namespace

void install_snapshot_api(
    sol::table &services,
    std::function<game_handle_runtime()> current_runtime_generation,
    std::function<std::size_t()> current_world_generation,
    std::function<void()> require_read,
    std::function<::time_point()> current_time )
{
    install_core_snapshots(
        services, current_runtime_generation, current_world_generation, require_read,
        current_time );
    install_world_and_progression_snapshots(
        services, current_runtime_generation, current_world_generation, require_read );
}

} // namespace cata::lua_platform
