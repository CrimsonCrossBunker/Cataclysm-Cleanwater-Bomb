#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_activities.h"

#include "activities/activity_actor.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_id.h"
#include "domains/systems/clone_ptr.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/items/game_inventory.h"
#include "domains/items/item_uid.h"
#include "domains/map/map_selector.h"
#include "domains/systems/memory_fast.h"
#include "domains/creatures/monster_uid.h"
#include "domains/items/pickup.h"
#include "domains/map/point.h"
#include "domains/systems/translation.h"
#include "domains/items/visitable.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "activities/activity_type.h"
#include "domains/items/item_location.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "domains/creatures/monster.h"
#include "domains/npc/npctalk.h"
#include "activities/player_activity.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"

#include "scripting/lua_platform/activities/activities_internal.h"
#include "domains/character/character.h"

namespace cata::lua_platform::activities_detail
{
namespace
{
} // namespace

activity_snapshot_data capture_activity_snapshot(
    const player_activity &current )
{
    activity_snapshot_data result;
    const bool active = static_cast<bool>( current );
    result.active = active;
    if( active ) {
        result.id = current.id().str();
        result.verb = current.get_verb().translated();
    }
    result.moves_total = current.moves_total;
    result.moves_left = current.moves_left;
    result.interruptible = current.is_interruptible();
    result.interruptible_with_keyboard = current.is_interruptible_with_kb();
    result.auto_resume = current.auto_resume;
    result.rooted = active && current.rooted();
    result.resumable = active && current.can_resume();
    if( active && current.moves_total > 0 && current.moves_left >= 0 ) {
        result.progress = std::clamp(
                              static_cast<double>(
                                  current.moves_total - current.moves_left ) /
                              current.moves_total, 0.0, 1.0 );
    }
    return result;
}

character_activity_snapshot_data capture_character_activity_snapshot(
    const Character &character )
{
    character_activity_snapshot_data result;
    result.activity = capture_activity_snapshot( character.mind().activity );
    result.backlog_size = character.mind().backlog.size();
    result.backlog.reserve( std::min( result.backlog_size,
                                      maximum_backlog_snapshot ) );
    for( const player_activity &entry : character.mind().backlog ) {
        if( result.backlog.size() >= maximum_backlog_snapshot ) {
            break;
        }
        result.backlog.push_back( capture_activity_snapshot( entry ) );
    }
    return result;
}


void require_active_callback(
    const std::function<bool()> &has_active_callback,
    const std::string_view api_name )
{
    if( !has_active_callback() ) {
        throw std::runtime_error(
            std::string( api_name ) + " is only available from an active callback" );
    }
}

pickup_at_options read_pickup_at_options(
    const sol::optional<sol::table> &requested )
{
    pickup_at_options result;
    if( !requested ) {
        return result;
    }
    for( const auto &entry : *requested ) {
        if( entry.first.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "services.activities.pickup_at option names must be strings" );
        }
        const std::string key = entry.first.as<std::string>();
        if( entry.second.get_type() != sol::type::number ) {
            throw std::invalid_argument(
                "services.activities.pickup_at options must be numeric" );
        }
        const double requested_value = entry.second.as<double>();
        if( !std::isfinite( requested_value ) ) {
            throw std::invalid_argument(
                "services.activities.pickup_at options must be finite" );
        }
        if( key == "extra_moves_per_item" ) {
            if( std::trunc( requested_value ) != requested_value ||
                requested_value < std::numeric_limits<int>::lowest() ||
                requested_value > std::numeric_limits<int>::max() ) {
                throw std::invalid_argument(
                    "services.activities.pickup_at extra_moves_per_item must be a native int" );
            }
            result.extra_moves_per_item = static_cast<int>( requested_value );
        } else if( key == "max_volume_ml" ) {
            const double native_value = std::trunc( requested_value );
            const double native_upper_bound =
                static_cast<double>( std::numeric_limits<int>::max() ) + 1.0;
            if( native_value < std::numeric_limits<int>::lowest() ||
                native_value >= native_upper_bound ) {
                throw std::invalid_argument(
                    "services.activities.pickup_at max_volume_ml must truncate to a native volume" );
            }
            result.max_volume = units::from_milliliter(
                                    static_cast<int>( native_value ) );
        } else if( key == "max_mass_g" ) {
            const double milligrams = requested_value * 1000.0;
            const double native_value = std::trunc( milligrams );
            const double native_upper_bound =
                -static_cast<double>( std::numeric_limits<std::int64_t>::lowest() );
            if( !std::isfinite( milligrams ) ||
                native_value < std::numeric_limits<std::int64_t>::lowest() ||
                native_value >= native_upper_bound ) {
                throw std::invalid_argument(
                    "services.activities.pickup_at max_mass_g must convert to a native mass" );
            }
            result.max_mass = units::from_milligram(
                                  static_cast<std::int64_t>( native_value ) );
        } else {
            throw std::invalid_argument(
                "services.activities.pickup_at received unknown option '" + key + "'" );
        }
    }
    return result;
}

sol::table activity_snapshot(
    sol::state_view lua, const activity_snapshot_data &data )
{
    sol::table result = lua.create_table();
    result["active"] = data.active;
    if( data.id ) {
        result["id"] = script_game_id( "activity", *data.id );
    } else {
        result["id"] = sol::nil;
    }
    result["verb"] = data.verb;
    result["moves_total"] = data.moves_total;
    result["moves_left"] = data.moves_left;
    result["interruptible"] = data.interruptible;
    result["interruptible_with_keyboard"] = data.interruptible_with_keyboard;
    result["auto_resume"] = data.auto_resume;
    result["rooted"] = data.rooted;
    result["resumable"] = data.resumable;
    result["progress"] = data.progress;
    return result;
}

sol::table character_activity_snapshot(
    sol::state_view lua, const character_activity_snapshot_data &data )
{
    sol::table result = activity_snapshot( lua, data.activity );
    result["backlog_size"] = data.backlog_size;
    sol::table backlog = lua.create_table();
    std::size_t index = 0;
    for( const activity_snapshot_data &entry : data.backlog ) {
        backlog[++index] = activity_snapshot( lua, entry );
    }
    result["backlog"] = std::move( backlog );
    result["backlog_truncated"] = data.backlog_size > data.backlog.size();
    return result;
}

time_duration checked_activity_duration(
    const script_time_duration &duration,
    const std::string &api_name )
{
    const std::int64_t turns = duration.turns();
    if( turns <= 0 || turns > maximum_activity_turns ) {
        throw std::invalid_argument(
            api_name + " duration must resolve to 1.." +
            std::to_string( maximum_activity_turns ) + " turns" );
    }
    return duration.to_native();
}

std::optional<item_location> owned_item_location(
    Character &character, item *target )
{
    if( target == nullptr || target->is_null() ) {
        return std::nullopt;
    }
    std::optional<item_location> result;
    character.visit_items( [&character, target, &result]( item * candidate, item * ) {
        if( candidate == target ) {
            result.emplace( character, target );
            return VisitResponse::ABORT;
        }
        return VisitResponse::NEXT;
    } );
    return result;
}

std::optional<item_location> resolve_owned_item_location(
    Character &character, const game_handle &character_handle,
    const game_handle &item_handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    std::optional<game_handle_error> &error )
{
    Character *resolved_character = nullptr;
    item *resolved_item = nullptr;
    if( !resolve_exact_item_for_character(
            character_handle, item_handle,
            runtime_generation, world_generation,
            resolved_character, resolved_item, error ) ) {
        return std::nullopt;
    }
    if( resolved_character != &character ) {
        error = game_handle_error{
            "not_owned",
            "The activity character does not own the referenced item"
        };
        return std::nullopt;
    }
    std::optional<item_location> location =
        owned_item_location( character, resolved_item );
    if( !location ) {
        error = game_handle_error{
            "not_owned",
            "The activity character does not own the referenced item"
        };
    }
    return location;
}

talk_function::teach_domain checked_teach_domain(
    const script_game_id &subject )
{
    if( !subject.is_valid() ) {
        throw std::invalid_argument(
            "services.activities.start_training requires a valid subject ID" );
    }
    talk_function::teach_domain result;
    if( subject.kind() == "skill" ) {
        result.skill = skill_id( subject.value() );
    } else if( subject.kind() == "martial_art" ) {
        result.style = matype_id( subject.value() );
    } else if( subject.kind() == "spell" ) {
        result.spell = spell_id( subject.value() );
    } else if( subject.kind() == "proficiency" ) {
        result.prof = proficiency_id( subject.value() );
    } else {
        throw std::invalid_argument(
            "services.activities.start_training subject must be a skill, martial_art, spell, or proficiency ID" );
    }
    return result;
}


} // namespace cata::lua_platform::activities_detail

#endif // CATA_ENABLE_LUA_PLATFORM
