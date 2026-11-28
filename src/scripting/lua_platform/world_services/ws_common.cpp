#include "scripting/lua_platform/world_services/world_services_internal.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::world_services_detail
{

void require_active_callback(
    const std::function<bool()> &has_active_callback,
    const std::string_view api_name )
{
    if( !has_active_callback() ) {
        throw std::runtime_error(
            std::string( api_name ) +
            " is only available from an active callback" );
    }
}

void require_game_id(
    const script_game_id &id, const std::string_view kind,
    const std::string_view api_name )
{
    if( id.kind() != kind ) {
        throw std::invalid_argument(
            std::string( api_name ) + " requires GameId<" +
            std::string( kind ) + ">" );
    }
    if( !id.is_valid() ) {
        throw std::invalid_argument(
            std::string( api_name ) + " requires a valid GameId<" +
            std::string( kind ) + ">" );
    }
}

map &require_active_map( const std::string_view api_name )
{
    if( g == nullptr ) {
        throw std::runtime_error(
            std::string( api_name ) +
            " requires an active game" );
    }
    return get_map();
}

tripoint_abs_ms require_absolute_ms(
    const script_tripoint_coord &position,
    const std::string_view api_name )
{
    if( position.native_origin() != coords::origin::abs ||
        position.native_scale() != coords::scale::map_square ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires an absolute map-square Tripoint" );
    }
    return tripoint_abs_ms( position.to_native() );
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

tripoint_rel_ms checked_world_coordinate_offset(
    const tripoint_abs_ms &destination, const tripoint_abs_ms &source,
    const std::string_view api_name )
{
    // Wide coordinate calculations must retain all 64 bits before native conversion.
    // NOLINTNEXTLINE(cata-combine-locals-into-point)
    const std::int64_t x = static_cast<std::int64_t>( destination.x() ) - source.x();
    const std::int64_t y = static_cast<std::int64_t>( destination.y() ) - source.y();
    const std::int64_t z = static_cast<std::int64_t>( destination.z() ) - source.z();
    if( x < std::numeric_limits<int>::min() || x > std::numeric_limits<int>::max() ||
        y < std::numeric_limits<int>::min() || y > std::numeric_limits<int>::max() ||
        z < std::numeric_limits<int>::min() || z > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " source and destination exceed the native coordinate delta range" );
    }
    return tripoint_rel_ms( static_cast<int>( x ), static_cast<int>( y ),
                            static_cast<int>( z ) );
}

static void require_native_map_axis_range(
    const std::int64_t map_square_origin, const int maximum_offset,
    const std::string_view api_name )
{
    const std::int64_t map_square_end = map_square_origin + maximum_offset;
    if( map_square_origin < std::numeric_limits<int>::min() ||
        map_square_end > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " destination cannot be represented across the native map footprint" );
    }
}

void require_native_omt_map_load_range(
    const tripoint_abs_omt &destination, const int map_size_submaps,
    const std::string_view api_name )
{
    const int omt_to_sm = coords::map_squares_per( coords::scale::overmap_terrain ) /
                          coords::map_squares_per( coords::scale::submap );
    const int sm_to_ms = coords::map_squares_per( coords::scale::submap );
    const std::int64_t submap_max_offset = map_size_submaps - 1;
    const auto require_axis = [ = ]( const int coordinate ) {
        const std::int64_t submap_origin =
            static_cast<std::int64_t>( coordinate ) * omt_to_sm;
        if( submap_origin < std::numeric_limits<int>::min() ||
            submap_origin + submap_max_offset > std::numeric_limits<int>::max() ) {
            throw std::invalid_argument(
                std::string( api_name ) +
                " destination cannot be represented across the native submap footprint" );
        }
        const std::int64_t map_square_origin = submap_origin * sm_to_ms;
        const std::int64_t map_square_max_offset =
            static_cast<std::int64_t>( map_size_submaps ) * sm_to_ms - 1;
        require_native_map_axis_range(
            map_square_origin, static_cast<int>( map_square_max_offset ), api_name );
    };
    require_axis( destination.x() );
    require_axis( destination.y() );
}

void require_avatar_overmap_load_range(
    const tripoint_abs_ms &destination, const std::string_view api_name )
{
    const tripoint_abs_omt center = project_to<coords::omt>( destination );
    const int omt_to_sm = coords::map_squares_per( coords::scale::overmap_terrain ) /
                          coords::map_squares_per( coords::scale::submap );
    const int sm_to_ms = coords::map_squares_per( coords::scale::submap );
    // Wide coordinate calculations must retain all 64 bits before native conversion.
    // NOLINTNEXTLINE(cata-combine-locals-into-point)
    const std::int64_t projected_x = static_cast<std::int64_t>( center.x() ) * omt_to_sm;
    const std::int64_t projected_y = static_cast<std::int64_t>( center.y() ) * omt_to_sm;
    if( projected_x < std::numeric_limits<int>::min() ||
        projected_x > std::numeric_limits<int>::max() ||
        projected_y < std::numeric_limits<int>::min() ||
        projected_y > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " destination cannot be represented in native submap coordinates" );
    }
    const std::int64_t base_x = projected_x - HALF_MAPSIZE;
    const std::int64_t base_y = projected_y - HALF_MAPSIZE;
    if( base_x < std::numeric_limits<int>::min() ||
        base_x + MAPSIZE - 1 > std::numeric_limits<int>::max() ||
        base_y < std::numeric_limits<int>::min() ||
        base_y + MAPSIZE - 1 > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " destination cannot be represented across the native submap footprint" );
    }
    require_native_map_axis_range(
        base_x * sm_to_ms, MAPSIZE_X - 1, api_name );
    require_native_map_axis_range(
        base_y * sm_to_ms, MAPSIZE_Y - 1, api_name );
}

tripoint_bub_ms require_loaded_position(
    map &here, const script_tripoint_coord &position,
    const std::string_view api_name )
{
    const tripoint_abs_ms absolute =
        require_absolute_ms( position, api_name );
    const std::optional<tripoint_bub_ms> local =
        map_bubble_position_if_representable( here, absolute );
    if( !local || !here.inbounds( *local ) ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " position is outside the active map" );
    }
    return *local;
}

std::string creature_scope( const Creature &creature )
{
    if( creature.capabilities().requires_prompts ) {
        return "avatar";
    }
    if( creature.is_npc() ) {
        return "npc";
    }
    if( creature.is_monster() ) {
        return "monster";
    }
    return "creature";
}

game_handle make_creature_handle(
    Creature &creature,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const tripoint_abs_ms position = creature.pos_abs();
    game_handle_locator locator;
    locator.scope = creature_scope( creature );
    locator.x = position.x();
    locator.y = position.y();
    locator.z = position.z();
    if( Character *character = creature.as_character() ) {
        locator.stable_id = character->getID().get_value();
    } else if( monster *mon = creature.as_monster() ) {
        locator.stable_id = mon->uid().get_value();
    }
    return game_handle::from_creature(
               creature, std::move( locator ),
               runtime_generation, world_generation );
}

script_tripoint_coord absolute_position( const Creature &creature )
{
    return script_tripoint_coord::from_native(
               coords::origin::abs, coords::scale::map_square,
               creature.pos_abs().raw() );
}

} // namespace cata::lua_platform::world_services_detail

#endif // CATA_ENABLE_LUA_PLATFORM
