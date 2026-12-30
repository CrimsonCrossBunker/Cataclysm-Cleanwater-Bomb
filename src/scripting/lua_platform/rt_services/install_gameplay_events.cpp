#include "scripting/lua_platform/rt_services/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/map/field.h"
#include "domains/creatures/fungal_effects.h"
#include "scripting/lua_platform/lua_platform_values.h"
#include "domains/map/map.h"
#include "domains/systems/mod_id_compat.h"
#include "domains/systems/options.h"
#include "domains/systems/path_info.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_sim_ops.h"
#include "domains/systems/type_id.h"
// Supplies enum_traits<cardinal_direction> for string_to_enum_optional.
#include "domains/systems/widget.h" // IWYU pragma: keep
#include "domains/game/worldfactory.h"

namespace cata::lua_platform::rt_services_detail
{

using detail::find_active_runtime;

namespace
{

void require_option_id( std::string_view id )
{
    if( id.empty() || id.size() > 256 ||
        !std::all_of(
            id.begin(), id.end(),
    []( const unsigned char ch ) {
    return ch >= 0x20U && ch != 0x7fU;
} ) ) {
        throw std::invalid_argument(
            "services.gameplay.options requires a 1..256 byte "
            "non-control option id" );
    }
}

sol::table option_snapshot( sol::state_view state, const std::string &id,
                            options_manager *opts )
{
    if( opts == nullptr ) {
        throw std::runtime_error( "services.gameplay.options requires an active game" );
    }
    options_manager::cOpt &entry = opts->get_option( id );
    sol::table value = state.create_table();
    value["id"] = id;
    value["type"] = entry.getType();
    value["value"] = entry.getValue();
    value["display_value"] = entry.getValueName();
    value["default_value"] = entry.getDefaultText( false );
    value["name"] = entry.getMenuText();
    value["description"] = entry.getTooltip();
    value["page"] = entry.getPage();
    value["hidden"] = entry.is_hidden();
    value["prerequisite_satisfied"] = entry.checkPrerequisite();
    return value;
}

tripoint_abs_ms require_environment_absolute_position(
    const cata::lua_platform::script_tripoint_coord &position,
    const std::string &api_name )
{
    if( position.native_origin() != coords::origin::abs ||
        position.native_scale() != coords::scale::map_square ) {
        throw std::invalid_argument(
            api_name + " requires an absolute map-square Tripoint" );
    }
    return tripoint_abs_ms( position.to_native() );
}

map &resolve_environment_map( const std::weak_ptr<runtime> &weak )
{
    const std::shared_ptr<runtime> owner = weak.lock();
    if( owner && owner->world_runtime != nullptr &&
        owner->world_runtime->active_map_context() != nullptr ) {
        return owner->world_runtime->current_map();
    }
    throw std::runtime_error( "services.gameplay.environment requires an active map context" );
}

void install_gameplay_strings( sol::state &lua, sol::table &gameplay )
{
    sol::table strings = lua.create_table();
    strings.set_function( "any_equal", []( const sol::table & values ) {
        const std::size_t count = require_dense_array(
                                      values, "services.gameplay.strings.any_equal values", 2, 1024 );
        std::unordered_set<std::string> seen;
        for( std::size_t index = 1; index <= count; ++index ) {
            const sol::object value = values[index];
            if( !value.is<std::string>() ) {
                throw std::invalid_argument(
                    "services.gameplay.strings.any_equal accepts only strings" );
            }
            if( !seen.insert( value.as<std::string>() ).second ) {
                return true;
            }
        }
        return false;
    } );
    strings.set_function( "all_equal", []( const sol::table & values ) {
        const std::size_t count = require_dense_array(
                                      values, "services.gameplay.strings.all_equal values", 1, 1024 );
        const sol::object first = values[1];
        if( !first.is<std::string>() ) {
            throw std::invalid_argument(
                "services.gameplay.strings.all_equal accepts only strings" );
        }
        const std::string expected = first.as<std::string>();
        for( std::size_t index = 2; index <= count; ++index ) {
            const sol::object value = values[index];
            if( !value.is<std::string>() ) {
                throw std::invalid_argument(
                    "services.gameplay.strings.all_equal accepts only strings" );
            }
            if( value.as<std::string>() != expected ) {
                return false;
            }
        }
        return true;
    } );
    gameplay["strings"] = std::move( strings );
}

void install_gameplay_mods( sol::state &lua, sol::table &gameplay,
                            const service_install_context &ctx )
{
    const auto &require_read = ctx.require_read;
    const std::weak_ptr<runtime> weak = ctx.weak;
    const auto resolve_current_world = [weak]() -> const WORLD * {
        const std::shared_ptr<runtime> owner = weak.lock();
        ccb::sim::WorldRuntime *rt = owner ? owner->world_runtime : nullptr;
        if( rt == nullptr )
        {
            return nullptr;
        }
        if( rt->current_world() != nullptr )
        {
            return rt->current_world();
        }
        return rt->worlds() != nullptr ? rt->worlds()->current_world : nullptr;
    };
    sol::table mods = lua.create_table();
    mods.set_function( "is_loaded", [require_read, resolve_current_world]( const std::string & id ) {
        require_read();
        if( id.empty() || id.size() > 256 || id.find( '\0' ) != std::string::npos ) {
            throw std::invalid_argument(
                "services.gameplay.mods.is_loaded requires a bounded non-empty Mod id" );
        }
        if( find_active_runtime( id ) ) {
            return true;
        }
        const WORLD *cur_world = resolve_current_world();
        if( cur_world == nullptr ) {
            return false;
        }
        const mod_id requested = canonical_mod_id( mod_id( id ) );
        const std::vector<mod_id> &order = cur_world->active_mod_order;
        return std::find( order.begin(), order.end(), requested ) != order.end();
    } );
    mods.set_function( "is_active_in_world", [require_read,
    resolve_current_world]( const std::string & id ) {
        require_read();
        if( id.empty() || id.size() > 256 || id.find( '\0' ) != std::string::npos ) {
            throw std::invalid_argument(
                "services.gameplay.mods.is_active_in_world requires a bounded non-empty "
                "Mod id" );
        }
        const WORLD *cur_world = resolve_current_world();
        if( cur_world == nullptr ) {
            return false;
        }
        return mod_id_is_in_active_order(
                   mod_id( id ), cur_world->active_mod_order );
    } );
    mods.set_function( "load_order", [require_read, resolve_current_world]( const std::string & id ) {
        require_read();
        if( id.empty() || id.size() > 256 || id.find( '\0' ) != std::string::npos ) {
            throw std::invalid_argument(
                "services.gameplay.mods.load_order requires a bounded non-empty Mod id" );
        }
        const WORLD *cur_world = resolve_current_world();
        if( cur_world == nullptr ) {
            return -1;
        }
        const mod_id requested = canonical_mod_id( mod_id( id ) );
        const std::vector<mod_id> &order = cur_world->active_mod_order;
        const auto found = std::find(
                               order.begin(), order.end(), requested );
        return found == order.end() ? -1 :
               static_cast<int>( std::distance( order.begin(), found ) );
    } );
    gameplay["mods"] = std::move( mods );
}

void install_gameplay_options( sol::state &lua, sol::table &gameplay,
                               const service_install_context &ctx )
{
    const std::weak_ptr<runtime> weak = ctx.weak;
    const auto &require_read = ctx.require_read;
    const auto runtime_options = [weak]() -> options_manager * {
        const std::shared_ptr<runtime> owner = weak.lock();
        return ( owner && owner->world_runtime != nullptr ) ?
        owner->world_runtime->options() : nullptr;
    };
    sol::table gameplay_options = lua.create_table();
    gameplay_options.set_function(
    "has", [require_read, runtime_options]( const std::string & id ) {
        require_read();
        require_option_id( id );
        return options_manager::has_option( runtime_options(), id );
    } );
    gameplay_options.set_function(
    "get_string", [require_read, runtime_options]( const std::string & id ) {
        require_read();
        options_manager *opts = runtime_options();
        if( opts == nullptr ) {
            throw std::runtime_error( "services.gameplay.options requires an active game" );
        }
        return opts->get_option<std::string>( id );
    } );
    gameplay_options.set_function(
    "get_number", [require_read, runtime_options]( const std::string & id ) {
        require_read();
        options_manager *opts = runtime_options();
        if( opts == nullptr ) {
            throw std::runtime_error( "services.gameplay.options requires an active game" );
        }
        return opts->get_option<float>( id, true );
    } );
    gameplay_options.set_function(
    "get", [require_read, runtime_options]( sol::this_state lua_state, const std::string & id ) {
        require_read();
        require_option_id( id );
        sol::state_view state( lua_state );
        options_manager *opts = runtime_options();
        if( !options_manager::has_option( opts, id ) ) {
            return sol::make_object( state, sol::lua_nil );
        }
        return sol::make_object(
                   state, option_snapshot( state, id, opts ) );
    } );
    gameplay_options.set_function(
    "value", [require_read, runtime_options]( sol::this_state lua_state, const std::string & id ) {
        require_read();
        require_option_id( id );
        sol::state_view state( lua_state );
        options_manager *opts = runtime_options();
        if( !options_manager::has_option( opts, id ) ) {
            return sol::make_object( state, sol::lua_nil );
        }
        if( opts == nullptr ) {
            throw std::runtime_error( "services.gameplay.options requires an active game" );
        }
        return sol::make_object(
                   state, opts->get_option( id ).getValue() );
    } );
    gameplay["options"] = std::move( gameplay_options );
}

void install_environment_dimensions( sol::table &environment,
                                     const service_install_context &ctx )
{
    const std::weak_ptr<runtime> weak = ctx.weak;
    const auto &require_read = ctx.require_read;
    const auto &require_write = ctx.require_write;
    environment.set_function( "dimension", [weak, require_read]() {
        require_read();
        const std::shared_ptr<runtime> owner = weak.lock();
        ccb::sim::WorldRuntime *rt = owner ? owner->world_runtime : nullptr;
        if( rt == nullptr || rt->sim_ops() == nullptr ) {
            throw std::runtime_error(
                "services.gameplay.environment.dimension requires an active game" );
        }
        return rt->sim_ops()->dimension_prefix_str();
    } );
    environment.set_function(
        "clear_saved_dimension",
        [weak, require_write]( sol::this_state lua_state,
    const std::string & dimension ) {
        require_write();
        const std::shared_ptr<runtime> owner = weak.lock();
        ccb::sim::WorldRuntime *rt = owner ? owner->world_runtime : nullptr;
        if( rt == nullptr || rt->sim_ops() == nullptr ) {
            throw std::runtime_error(
                "services.gameplay.environment.clear_saved_dimension requires an active game" );
        }
        if( dimension.empty() || dimension.size() > 128 ||
            !std::all_of(
                dimension.begin(), dimension.end(),
        []( const unsigned char ch ) {
        return std::isalnum( ch ) || ch == '_' || ch == '-';
        } ) ) {
            throw std::invalid_argument(
                "services.gameplay.environment.clear_saved_dimension requires a safe 1..128 byte dimension id" );
        }
        if( dimension == rt->sim_ops()->dimension_prefix_str() ) {
            throw std::invalid_argument(
                "services.gameplay.environment.clear_saved_dimension cannot clear the active dimension" );
        }
        const cata_path target =
            PATH_INFO::dimensions_save_path( rt ) / dimension;
        const std::filesystem::path native_target =
            target.get_unrelative_path();
        const bool existed =
            std::filesystem::is_directory( native_target );
        std::uintmax_t removed = 0;
        if( existed ) {
            rt->sim_ops()->ensure_dimension_rollback_snapshot();
            removed = std::filesystem::remove_all(
                          native_target );
        }
        sol::state_view state( lua_state );
        sol::table value = state.create_table();
        value["dimension"] = dimension;
        value["existed"] = existed;
        value["removed_entries"] = removed;
        value["removed"] = removed > 0;
        return cata::lua_platform::make_game_value_result(
                   state, sol::make_object(
                       state, std::move( value ) ) );
    } );
    environment.set_function( "is_night", [weak = ctx.weak, require_read]() {
        require_read();
        const std::shared_ptr<runtime> owner = weak.lock();
        const ccb::sim::WorldRuntime *const wr = owner ? owner->world_runtime : nullptr;
        return ::is_night( wr, calendar::now( wr ) );
    } );
}

void install_environment_spatial( sol::table &environment,
                                  const service_install_context &ctx )
{
    const std::weak_ptr<runtime> weak = ctx.weak;
    const auto &require_read = ctx.require_read;
    const auto &require_write = ctx.require_write;
    environment.set_function( "is_outside", [weak, require_read](
    const cata::lua_platform::script_tripoint_coord & position ) {
        require_read();
        map &here = resolve_environment_map( weak );
        const tripoint_abs_ms absolute = require_environment_absolute_position(
                                             position, "services.gameplay.environment.is_outside" );
        if( !here.inbounds( absolute ) ) {
            return true;
        }
        return here.is_outside( here.get_bub( absolute ) );
    } );
    environment.set_function( "is_passable", [weak, require_read](
    const cata::lua_platform::script_tripoint_coord & position ) {
        require_read();
        map &here = resolve_environment_map( weak );
        const tripoint_abs_ms absolute = require_environment_absolute_position(
                                             position, "services.gameplay.environment.is_passable" );
        return !here.impassable( here.get_bub( absolute ) );
    } );
    environment.set_function( "marlossify", [weak, require_write](
    const cata::lua_platform::script_tripoint_coord & position ) {
        require_write();
        map &here = resolve_environment_map( weak );
        const tripoint_abs_ms absolute = require_environment_absolute_position(
                                             position, "services.gameplay.environment.marlossify" );
        fungal_effects().marlossify( here, here.get_bub( absolute ) );
    } );
    environment.set_function( "line_of_sight",
                              [weak, require_read](
                                  const cata::lua_platform::script_tripoint_coord & from,
                                  const cata::lua_platform::script_tripoint_coord & to,
                                  const double range,
    const sol::optional<bool> &with_fields ) {
        require_read();
        if( !std::isfinite( range ) ) {
            throw std::invalid_argument(
                "services.gameplay.environment.line_of_sight range must be finite" );
        }
        const double native_range = std::trunc( range );
        if( native_range < static_cast<double>( std::numeric_limits<int>::lowest() ) ||
            native_range > static_cast<double>( std::numeric_limits<int>::max() ) ) {
            throw std::invalid_argument(
                "services.gameplay.environment.line_of_sight range must truncate to a native int" );
        }
        map &here = resolve_environment_map( weak );
        const tripoint_bub_ms first = here.get_bub( require_environment_absolute_position(
                                          from, "services.gameplay.environment.line_of_sight" ) );
        const tripoint_bub_ms second = here.get_bub( require_environment_absolute_position(
                                           to, "services.gameplay.environment.line_of_sight" ) );
        return here.sees( first, second, static_cast<int>( native_range ),
                          with_fields.value_or( true ) );
    } );
}

void install_environment_tile_mutations( sol::table &environment,
        const service_install_context &ctx )
{
    const std::weak_ptr<runtime> weak = ctx.weak;
    const auto &require_read = ctx.require_read;
    const auto &require_write = ctx.require_write;
    environment.set_function( "furniture_has_flag", [weak, require_read](
    const cata::lua_platform::script_tripoint_coord & position, const std::string & flag ) {
        require_read();
        if( flag.empty() || flag.size() > 256 || flag.find( '\0' ) != std::string::npos ) {
            throw std::invalid_argument(
                "services.gameplay.environment.furniture_has_flag requires a bounded non-empty furniture flag" );
        }
        if( position.native_origin() != coords::origin::abs ||
            position.native_scale() != coords::scale::map_square ) {
            throw std::invalid_argument(
                "services.gameplay.environment.furniture_has_flag requires an absolute map-square Tripoint" );
        }
        map &here = resolve_environment_map( weak );
        const tripoint_abs_ms absolute( position.to_native() );
        if( !here.inbounds( absolute ) ) {
            return false;
        }
        return here.furn( here.get_bub( absolute ) )->has_flag( flag );
    } );
    environment.set_function( "terrain_id", [weak, require_read](
    const cata::lua_platform::script_tripoint_coord & position ) {
        require_read();
        if( position.native_origin() != coords::origin::abs ||
            position.native_scale() != coords::scale::map_square ) {
            throw std::invalid_argument(
                "services.gameplay.environment.terrain_id requires an absolute map-square Tripoint" );
        }
        map &here = resolve_environment_map( weak );
        const tripoint_abs_ms absolute( position.to_native() );
        return here.ter( here.get_bub( absolute ) ).id().str();
    } );
    environment.set_function( "furniture_id", [weak, require_read](
    const cata::lua_platform::script_tripoint_coord & position ) {
        require_read();
        if( position.native_origin() != coords::origin::abs ||
            position.native_scale() != coords::scale::map_square ) {
            throw std::invalid_argument(
                "services.gameplay.environment.furniture_id requires an absolute map-square Tripoint" );
        }
        map &here = resolve_environment_map( weak );
        const tripoint_abs_ms absolute( position.to_native() );
        return here.furn( here.get_bub( absolute ) ).id().str();
    } );
    environment.set_function( "set_furniture", [weak, require_write](
                                  const cata::lua_platform::script_tripoint_coord & position,
                                  const std::string & furniture_id,
                                  const sol::optional<double> &requested_radius,
                                  const sol::optional<bool> &requested_square,
    const sol::optional<bool> &requested_avoid_creatures ) {
        require_write();
        const std::shared_ptr<runtime> owner = weak.lock();
        const tripoint_abs_ms absolute = require_environment_absolute_position(
                                             position, "services.gameplay.environment.set_furniture" );
        return set_platform_furniture( owner ? owner->world_runtime : nullptr,
                                       absolute, furniture_id,
                                       requested_radius.value_or( 1.0 ),
                                       requested_square.value_or( false ),
                                       requested_avoid_creatures.value_or( false ) );
    } );
    environment.set_function( "set_terrain", [weak, require_write](
                                  const cata::lua_platform::script_tripoint_coord & position,
                                  const std::string & terrain_id,
                                  const sol::optional<double> &requested_radius,
                                  const sol::optional<bool> &requested_square,
    const sol::optional<bool> &requested_avoid_creatures ) {
        require_write();
        const std::shared_ptr<runtime> owner = weak.lock();
        const tripoint_abs_ms absolute = require_environment_absolute_position(
                                             position, "services.gameplay.environment.set_terrain" );
        return set_platform_terrain( owner ? owner->world_runtime : nullptr,
                                     absolute, terrain_id,
                                     requested_radius.value_or( 1.0 ),
                                     requested_square.value_or( false ),
                                     requested_avoid_creatures.value_or( false ) );
    } );
    environment.set_function( "set_trap_area", [weak, require_write](
                                  const cata::lua_platform::script_tripoint_coord & position,
                                  const std::string & trap_id,
                                  const sol::optional<double> &requested_radius,
    const sol::optional<bool> &requested_square ) {
        require_write();
        const std::shared_ptr<runtime> owner = weak.lock();
        const tripoint_abs_ms absolute = require_environment_absolute_position(
                                             position, "services.gameplay.environment.set_trap_area" );
        return set_platform_trap_area( owner ? owner->world_runtime : nullptr,
                                       absolute, trap_id,
                                       requested_radius.value_or( 1.0 ),
                                       requested_square.value_or( false ) );
    } );
    environment.set_function( "add_field_area", [weak, require_write](
                                  const cata::lua_platform::script_tripoint_coord & position,
    const std::string & field_id, const sol::optional<sol::table> &options ) {
        require_write();
        const std::shared_ptr<runtime> owner = weak.lock();
        const tripoint_abs_ms absolute = require_environment_absolute_position(
                                             position, "services.gameplay.environment.add_field_area" );
        return add_platform_field_area( owner ? owner->world_runtime : nullptr,
                                        absolute, field_id, options );
    } );
}

void install_environment_tile_queries( sol::table &environment,
                                       const service_install_context &ctx )
{
    const std::weak_ptr<runtime> weak = ctx.weak;
    const auto &require_read = ctx.require_read;
    environment.set_function( "field_exists", [weak, require_read](
                                  const cata::lua_platform::script_tripoint_coord & position, const std::string & field_id,
    const sol::optional<bool> &alive_only ) {
        require_read();
        if( field_id.empty() || field_id.size() > 256 || field_id.find( '\0' ) != std::string::npos ) {
            throw std::invalid_argument(
                "services.gameplay.environment.field_exists requires a bounded non-empty field id" );
        }
        if( position.native_origin() != coords::origin::abs ||
            position.native_scale() != coords::scale::map_square ) {
            throw std::invalid_argument(
                "services.gameplay.environment.field_exists requires an absolute map-square Tripoint" );
        }
        map &here = resolve_environment_map( weak );
        const tripoint_abs_ms absolute( position.to_native() );
        return here.field_at( here.get_bub( absolute ) ).find_field(
                   field_type_id( field_id ), alive_only.value_or( true ) ) != nullptr;
    } );
    environment.set_function( "terrain_has_flag", [weak, require_read](
    const cata::lua_platform::script_tripoint_coord & position, const std::string & flag ) {
        require_read();
        if( flag.empty() || flag.size() > 256 || flag.find( '\0' ) != std::string::npos ) {
            throw std::invalid_argument(
                "services.gameplay.environment.terrain_has_flag requires a bounded non-empty terrain flag" );
        }
        if( position.native_origin() != coords::origin::abs ||
            position.native_scale() != coords::scale::map_square ) {
            throw std::invalid_argument(
                "services.gameplay.environment.terrain_has_flag requires an absolute map-square Tripoint" );
        }
        map &here = resolve_environment_map( weak );
        const tripoint_abs_ms absolute( position.to_native() );
        return here.ter( here.get_bub( absolute ) )->has_flag( flag );
    } );
    environment.set_function( "is_divable", [weak, require_read](
    const cata::lua_platform::script_tripoint_coord & position ) {
        require_read();
        if( position.native_origin() != coords::origin::abs ||
            position.native_scale() != coords::scale::map_square ) {
            throw std::invalid_argument(
                "services.gameplay.environment.is_divable requires an absolute map-square Tripoint" );
        }
        map &here = resolve_environment_map( weak );
        return here.is_divable( here.get_bub( tripoint_abs_ms( position.to_native() ) ) );
    } );
    environment.set_function( "is_indoor_tile", [weak, require_read](
    const cata::lua_platform::script_tripoint_coord & position ) {
        require_read();
        if( position.native_origin() != coords::origin::abs ||
            position.native_scale() != coords::scale::map_square ) {
            throw std::invalid_argument(
                "services.gameplay.environment.is_indoor_tile requires an absolute map-square Tripoint" );
        }
        map &here = resolve_environment_map( weak );
        const tripoint_bub_ms bub = here.get_bub(
                                        tripoint_abs_ms( position.to_native() ) );
        if( !here.inbounds( bub ) ) {
            return false;
        }
        return !here.is_outside( bub );
    } );
    environment.set_function( "safe_mode_dangerous", [weak, require_read](
    const std::string & direction ) {
        require_read();
        const std::optional<cardinal_direction> dir =
            io::string_to_enum_optional<cardinal_direction>( direction );
        if( !dir ) {
            throw std::invalid_argument(
                "services.gameplay.environment.safe_mode_dangerous requires a valid cardinal direction" );
        }
        const std::shared_ptr<runtime> owner = weak.lock();
        if( !owner || owner->world_runtime == nullptr ||
            owner->world_runtime->primary_avatar() == nullptr ||
            owner->world_runtime->sim_ops() == nullptr ) {
            throw std::runtime_error(
                "services.gameplay.environment.safe_mode_dangerous requires an active game" );
        }
        return owner->world_runtime->sim_ops()->monster_visible_dangerous(
                   static_cast<int>( *dir ) );
    } );
}

void install_native_events( sol::state &lua, sol::table &services,
                            const service_install_context &ctx )
{
    const std::weak_ptr<runtime> weak = ctx.weak;
    const auto &require_write = ctx.require_write;
    sol::table native_events = lua.create_table();
    native_events.set_function(
        "emit",
        [weak, require_write]( const std::string & type_name,
    const sol::optional<sol::table> &requested_args ) {
        require_write();
        if( type_name.empty() || type_name.size() > 128 ) {
            throw std::invalid_argument(
                "services.native_events.emit type must contain 1..128 bytes" );
        }
        const std::optional<event_type> type =
            io::string_to_enum_optional<event_type>( type_name );
        if( !type ) {
            throw std::invalid_argument(
                "services.native_events.emit received an unknown event type" );
        }
        std::map<std::size_t, std::string> indexed_args;
        if( requested_args ) {
            for( const auto &entry : *requested_args ) {
                if( !entry.first.is<lua_Integer>() ) {
                    throw std::invalid_argument(
                        "services.native_events.emit args must be a dense array" );
                }
                const lua_Integer raw_index =
                    entry.first.as<lua_Integer>();
                if( raw_index <= 0 || raw_index > 64 ) {
                    throw std::invalid_argument(
                        "services.native_events.emit arg index must be within 1..64" );
                }
                const sol::object value = entry.second;
                // Legacy trigger_event serializes each diag_value with its
                // native to_string() implementation.  Keep direct strings
                // byte-exact (including long strings and NUL); route other
                // supported Lua values through the shared diag_value bridge.
                std::string serialized;
                if( value.get_type() == sol::type::string ) {
                    serialized = value.as<std::string>();
                } else {
                    serialized = script_diag_value_from_lua(
                                     value, "services.native_events.emit argument" ).to_string();
                }
                indexed_args.emplace(
                    static_cast<std::size_t>( raw_index ),
                    std::move( serialized ) );
            }
        }
        if( !indexed_args.empty() &&
            indexed_args.rbegin()->first != indexed_args.size() ) {
            throw std::invalid_argument(
                "services.native_events.emit args must not contain holes" );
        }
        std::vector<std::string> args;
        args.reserve( indexed_args.size() );
        for( auto &[index, value] : indexed_args ) {
            static_cast<void>( index );
            args.push_back( std::move( value ) );
        }
        // make_dyn() logs and returns a null event on an arity mismatch.
        // Check the native event spec first so callers can observe the same
        // no-dispatch outcome without sending a malformed event to the bus.
        if( cata::event::get_fields( *type ).size() != args.size() ) {
            return false;
        }
        const std::shared_ptr<runtime> owner = weak.lock();
        if( !owner || owner->world_runtime == nullptr ||
            owner->world_runtime->events() == nullptr ) {
            throw std::runtime_error( "services.native_events.emit requires an active game" );
        }
        ccb::sim::WorldRuntime &rt = *owner->world_runtime;
        cata::event event = cata::event::make_dyn( *type, args, calendar::now( rt ) );
        if( event.type() == event_type::num_event_types ) {
            return false;
        }
        ( *rt.events() ).send( event );
        return true;
    } );
    services["native_events"] = std::move( native_events );
}

} // namespace

void install_services_gameplay_events( sol::state &lua, sol::table &services,
                                       const service_install_context &ctx )
{
    sol::table gameplay = lua.create_table();
    install_gameplay_strings( lua, gameplay );
    install_gameplay_mods( lua, gameplay, ctx );
    install_gameplay_options( lua, gameplay, ctx );

    sol::table environment = lua.create_table();
    install_environment_dimensions( environment, ctx );
    install_environment_spatial( environment, ctx );
    install_environment_tile_mutations( environment, ctx );
    install_environment_tile_queries( environment, ctx );
    gameplay["environment"] = std::move( environment );
    services["gameplay"] = std::move( gameplay );

    install_native_events( lua, services, ctx );
}

} // namespace cata::lua_platform::rt_services_detail

#endif // CATA_ENABLE_LUA_PLATFORM
