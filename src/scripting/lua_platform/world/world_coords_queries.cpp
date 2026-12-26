#include "scripting/lua_platform/world/world_internal.h"
#include "domains/npc/npc.h"
#include "domains/map/map.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::world_detail
{

static int checked_world_translation_axis(
    const int coordinate, const int map_origin,
    const bool to_absolute, const std::string_view api_name )
{
    const std::int64_t translated = static_cast<std::int64_t>( coordinate ) +
                                    ( to_absolute ? map_origin :
                                      -static_cast<std::int64_t>( map_origin ) );
    if( translated < std::numeric_limits<int>::min() ||
        translated > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " coordinate cannot be represented in the native map-square range" );
    }
    return static_cast<int>( translated );
}

std::size_t require_dense_lua_array(
    const sol::table &values, const std::string &description,
    const std::size_t minimum, const std::size_t maximum )
{
    const std::size_t count = values.size();
    if( count < minimum || count > maximum ) {
        throw std::invalid_argument( description + " has an invalid length" );
    }
    for( std::size_t index = 1; index <= count; ++index ) {
        const sol::object value = values.raw_get<sol::object>( index );
        if( !value.valid() || value.get_type() == sol::type::nil ) {
            throw std::invalid_argument( description + " must be a dense array" );
        }
    }
    return count;
}

void require_id_kind(
    const script_game_id &id, const std::string &kind,
    const std::string &api_name )
{
    if( id.kind() != kind ) {
        throw std::invalid_argument(
            api_name + " requires GameId<" + kind + ">" );
    }
    if( !id.is_valid() ) {
        throw std::invalid_argument(
            api_name + " requires a valid GameId<" + kind + ">" );
    }
}

int require_integer_option(
    const sol::object &value, const std::string &api_name,
    const std::string &key )
{
    if( !value.is<lua_Integer>() ) {
        throw std::invalid_argument(
            api_name + " option '" + key + "' must be an integer" );
    }
    const lua_Integer number = value.as<lua_Integer>();
    if( number < 0 ) {
        throw std::invalid_argument(
            api_name + " option '" + key + "' cannot be negative" );
    }
    return static_cast<int>(
               std::min<lua_Integer>(
                   number, std::numeric_limits<int>::max() ) );
}

int checked_scale_up_axis(
    const int coordinate, const int factor, const int maximum_offset,
    const std::string_view api_name )
{
    const std::int64_t scaled =
        static_cast<std::int64_t>( coordinate ) * factor;
    if( scaled < std::numeric_limits<int>::min() ||
        scaled + maximum_offset > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " position cannot be represented at the native map scale" );
    }
    return static_cast<int>( scaled );
}

std::optional<tripoint_bub_ms> map_bubble_position_if_representable(
    const map &here, const tripoint_abs_ms &absolute )
{
    const tripoint_abs_ms origin =
        here.get_abs( tripoint_bub_ms( 0, 0, 0 ) );
    // Wide coordinate calculations must retain all 64 bits before native conversion.
    // NOLINTNEXTLINE(cata-combine-locals-into-point)
    const std::int64_t x = static_cast<std::int64_t>( absolute.x() ) - origin.x();
    const std::int64_t y = static_cast<std::int64_t>( absolute.y() ) - origin.y();
    if( x < std::numeric_limits<int>::min() ||
        x > std::numeric_limits<int>::max() ||
        y < std::numeric_limits<int>::min() ||
        y > std::numeric_limits<int>::max() ) {
        return std::nullopt;
    }
    return tripoint_bub_ms( static_cast<int>( x ), static_cast<int>( y ), absolute.z() );
}

tripoint_abs_ms require_absolute_ms(
    const script_tripoint_coord &position,
    const std::string &api_name )
{
    if( position.native_origin() != coords::origin::abs ||
        position.native_scale() != coords::scale::map_square ) {
        throw std::invalid_argument(
            api_name + " requires an absolute map-square Tripoint" );
    }
    return tripoint_abs_ms( position.to_native() );
}

tripoint_bub_ms require_loaded_position(
    map &here, const script_tripoint_coord &position,
    const std::string &api_name )
{
    const tripoint_abs_ms absolute =
        require_absolute_ms( position, api_name );
    const std::optional<tripoint_bub_ms> local =
        map_bubble_position_if_representable( here, absolute );
    if( !local || !here.inbounds( *local ) ) {
        throw std::invalid_argument(
            api_name + " position is outside the active map" );
    }
    return *local;
}

tripoint_abs_omt require_absolute_omt(
    const script_tripoint_coord &position,
    const std::string_view api_name )
{
    if( position.native_origin() != coords::origin::abs ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires an absolute Tripoint" );
    }
    if( position.native_scale() ==
        coords::scale::overmap_terrain ) {
        return tripoint_abs_omt( position.to_native() );
    }
    if( position.native_scale() ==
        coords::scale::map_square ) {
        return project_to<coords::omt>(
                   tripoint_abs_ms( position.to_native() ) );
    }
    throw std::invalid_argument(
        std::string( api_name ) +
        " requires an absolute map-square or overmap-terrain Tripoint" );
}

script_tripoint_coord world_to_absolute(
    ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &position )
{
    if( position.native_origin() !=
        coords::origin::reality_bubble ) {
        throw std::invalid_argument(
            "services.world.to_absolute requires a reality-bubble Tripoint" );
    }

    constexpr std::string_view api_name = "services.world.to_absolute";
    if( world == nullptr ) {
        throw std::runtime_error( std::string( api_name ) + " requires an active game" );
    }
    map &here = world->current_map();
    const tripoint_abs_ms map_origin = here.get_abs( tripoint_bub_ms( 0, 0, 0 ) );
    if( position.native_scale() == coords::scale::map_square ) {
        const tripoint_bub_ms local( position.to_native() );
        checked_world_translation_axis( local.x(), map_origin.x(), true, api_name );
        checked_world_translation_axis( local.y(), map_origin.y(), true, api_name );
        const tripoint_abs_ms absolute = here.get_abs(
                                             local );
        return script_tripoint_coord::from_native(
                   coords::origin::abs, coords::scale::map_square,
                   absolute.raw() );
    }
    if( position.native_scale() == coords::scale::submap ) {
        const tripoint local_submap( position.to_native() );
        const int factor = coords::map_squares_per( coords::scale::submap ) /
                           coords::map_squares_per( coords::scale::map_square );
        const point local_ms_axes(
            checked_scale_up_axis( local_submap.x, factor, 0, api_name ),
            checked_scale_up_axis( local_submap.y, factor, 0, api_name ) );
        checked_world_translation_axis( local_ms_axes.x, map_origin.x(), true, api_name );
        checked_world_translation_axis( local_ms_axes.y, map_origin.y(), true, api_name );
        const tripoint_bub_ms local_ms =
            coords::project_to<coords::ms>(
                tripoint_bub_sm( local_submap ) );
        const tripoint_abs_sm absolute =
            coords::project_to<coords::sm>(
                here.get_abs( local_ms ) );
        return script_tripoint_coord::from_native(
                   coords::origin::abs, coords::scale::submap,
                   absolute.raw() );
    }
    throw std::invalid_argument(
        "services.world.to_absolute supports map-square and submap Tripoints" );
}

script_tripoint_coord world_to_bubble(
    ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &position )
{
    if( position.native_origin() != coords::origin::abs ) {
        throw std::invalid_argument(
            "services.world.to_bubble requires an absolute Tripoint" );
    }

    constexpr std::string_view api_name = "services.world.to_bubble";
    if( world == nullptr ) {
        throw std::runtime_error( std::string( api_name ) + " requires an active game" );
    }
    map &here = world->current_map();
    const tripoint_abs_ms map_origin = here.get_abs( tripoint_bub_ms( 0, 0, 0 ) );
    if( position.native_scale() == coords::scale::map_square ) {
        const tripoint_abs_ms absolute( position.to_native() );
        checked_world_translation_axis( absolute.x(), map_origin.x(), false, api_name );
        checked_world_translation_axis( absolute.y(), map_origin.y(), false, api_name );
        const tripoint_bub_ms local = here.get_bub(
                                          absolute );
        return script_tripoint_coord::from_native(
                   coords::origin::reality_bubble,
                   coords::scale::map_square, local.raw() );
    }
    if( position.native_scale() == coords::scale::submap ) {
        const tripoint_abs_sm absolute_submap( position.to_native() );
        const int factor = coords::map_squares_per( coords::scale::submap ) /
                           coords::map_squares_per( coords::scale::map_square );
        const point absolute_ms_axes(
            checked_scale_up_axis( absolute_submap.x(), factor, 0, api_name ),
            checked_scale_up_axis( absolute_submap.y(), factor, 0, api_name ) );
        checked_world_translation_axis( absolute_ms_axes.x, map_origin.x(), false, api_name );
        checked_world_translation_axis( absolute_ms_axes.y, map_origin.y(), false, api_name );
        const tripoint_abs_ms absolute_ms =
            coords::project_to<coords::ms>(
                absolute_submap );
        const tripoint_bub_sm local =
            coords::project_to<coords::sm>(
                here.get_bub( absolute_ms ) );
        return script_tripoint_coord::from_native(
                   coords::origin::reality_bubble,
                   coords::scale::submap, local.raw() );
    }
    throw std::invalid_argument(
        "services.world.to_bubble supports map-square and submap Tripoints" );
}

bool world_has_line_of_sight(
    ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &first,
    const script_tripoint_coord &second,
    const sol::optional<int> &requested_range,
    const sol::optional<bool> &requested_with_fields )
{
    constexpr std::string_view api_name =
        "services.world.has_line_of_sight";
    const int range = requested_range.value_or(
                          MAX_VIEW_DISTANCE );
    if( range < 0 || range > MAX_VIEW_DISTANCE ) {
        throw std::invalid_argument(
            std::string( api_name ) + " range must be within 0.." +
            std::to_string( MAX_VIEW_DISTANCE ) );
    }
    if( world == nullptr ) {
        throw std::runtime_error( std::string( api_name ) + " requires an active game" );
    }
    map &here = world->current_map();
    const tripoint_bub_ms first_local =
        require_loaded_position( here, first, std::string( api_name ) );
    const tripoint_bub_ms second_local =
        require_loaded_position( here, second, std::string( api_name ) );
    return here.sees(
               first_local, second_local, range,
               requested_with_fields.value_or( true ) );
}

bool world_tile_has_flag(
    ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &position,
    const std::string &layer, const std::string &flag )
{
    constexpr std::string_view api_name =
        "services.world.tile_has_flag";
    if( layer != "terrain" && layer != "furniture" ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " layer must be terrain or furniture" );
    }
    if( flag.empty() || flag.size() > 256 ||
        std::any_of( flag.begin(), flag.end(),
    []( const unsigned char ch ) {
    return ch < 0x20U || ch == 0x7fU;
} ) ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " flag must contain 1 to 256 non-control bytes" );
    }
    if( world == nullptr ) {
        throw std::runtime_error( std::string( api_name ) + " requires an active game" );
    }
    map &here = world->current_map();
    const tripoint_bub_ms local = require_loaded_position(
                                      here, position,
                                      std::string( api_name ) );
    return layer == "terrain" ?
           here.ter( local )->has_flag( flag ) :
           here.furn( local )->has_flag( flag );
}

int world_light_level(
    ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &position )
{
    constexpr std::string_view api_name =
        "services.world.light_level";
    if( world == nullptr ) {
        throw std::runtime_error( std::string( api_name ) + " requires an active game" );
    }
    map &here = world->current_map();
    const tripoint_bub_ms local = require_loaded_position(
                                      here, position,
                                      std::string( api_name ) );
    return static_cast<int>( here.light_at( local ) );
}

int world_field_strength(
    ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &position,
    const script_game_id &requested_field )
{
    constexpr std::string_view api_name =
        "services.world.field_strength";
    if( requested_field.kind() != "field" ||
        !requested_field.is_valid() ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires a valid GameId<field>" );
    }
    if( world == nullptr ) {
        throw std::runtime_error( std::string( api_name ) + " requires an active game" );
    }
    map &here = world->current_map();
    const tripoint_bub_ms local = require_loaded_position(
                                      here, position,
                                      std::string( api_name ) );
    const field_entry *entry = here.field_at( local ).find_field(
                                   field_type_id( requested_field.value() ) );
    return entry == nullptr ? 0 : entry->get_field_intensity();
}

sol::table world_bounds(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world )
{
    if( world == nullptr ) {
        throw std::runtime_error( "services.world.bounds requires an active game" );
    }
    map &here = world->current_map();
    const int size = here.getmapsize() * SEEX;
    const int z = ( here.world() != nullptr ? here.world()->u() : world->u() ).pos_bub().z();
    const tripoint_abs_ms minimum =
        here.get_abs( tripoint_bub_ms( 0, 0, z ) );
    const tripoint_abs_ms maximum =
        here.get_abs(
            tripoint_bub_ms(
                size - 1, size - 1, z ) );
    sol::state_view state( lua );
    sol::table result = state.create_table();
    result["minimum"] =
        script_tripoint_coord::from_native(
            coords::origin::abs,
            coords::scale::map_square,
            minimum.raw() );
    result["maximum"] =
        script_tripoint_coord::from_native(
            coords::origin::abs,
            coords::scale::map_square,
            maximum.raw() );
    result["map_squares"] = size;
    result["submaps"] = here.getmapsize();
    result["z"] = z;
    return result;
}

} // namespace cata::lua_platform::world_detail

#endif // CATA_ENABLE_LUA_PLATFORM
