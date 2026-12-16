#include "scripting/lua_platform/world_content/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

namespace
{

vehicle_part_placement_data read_vehicle_part_placement( const sol::table &part )
{
    static const std::set<std::string> placement_fields = {
        "x", "y", "part", "variant", "direction", "with_ammo", "ammo_types",
        "ammo_quantity", "fuel", "tools"
    };
    require_known_table_keys( part, placement_fields, "vehicle part placement" );
    vehicle_part_placement_data parsed;
    parsed.position.x = part.get_or( "x", 0 );
    parsed.position.y = part.get_or( "y", 0 );
    parsed.part = part.get_or( "part", std::string() );
    parsed.variant = part.get_or( "variant", std::string() );
    parsed.direction = part.get_or( "direction", 0.0 );
    if( !std::isfinite( parsed.direction ) || parsed.direction < 0 || parsed.direction >= 360 ) {
        throw std::invalid_argument( "part direction must be finite and in [0, 360)" );
    }
    parsed.with_ammo = part.get_or( "with_ammo", 0 );
    parsed.ammo_types = read_string_set(
                            part.get<sol::optional<sol::table>>( "ammo_types" ),
                            "vehicle part ammo types" );
    if( const sol::optional<sol::table> quantity =
            part.get<sol::optional<sol::table>>( "ammo_quantity" ) ) {
        const std::vector<int> range = read_dense_array<int>(
                                           *quantity, "vehicle part ammo quantity" );
        if( range.size() != 2 ) {
            throw std::invalid_argument( "vehicle part ammo quantity needs two integers" );
        }
        parsed.ammo_quantity = { range[0], range[1] };
    }
    parsed.fuel = part.get_or( "fuel", std::string() );
    parsed.tools = read_string_vector(
                       part.get<sol::optional<sol::table>>( "tools" ),
                       "vehicle part tools" );
    return parsed;
}

void read_vehicle_powertrain_options( const sol::table &options, vehicle_powertrain_data &target )
{
    target.grid_scale = read_optional<int>( options, "grid_scale" );
    target.curb_mass_grams = read_optional<std::int64_t>( options, "curb_mass_grams" );
    target.drive_layout = read_optional<std::string>( options, "drive_layout" );
    target.engine_orientation = read_optional<std::string>( options, "engine_orientation" );
    target.gear_selector = read_optional<std::string>( options, "gear_selector" );
    target.front_tire = read_optional<std::string>( options, "front_tire" );
    target.rear_tire = read_optional<std::string>( options, "rear_tire" );
    if( target.grid_scale && ( *target.grid_scale < 1 || *target.grid_scale > 8 ) ) {
        throw std::invalid_argument( "grid_scale must be between 1 and 8" );
    }
    if( target.curb_mass_grams && *target.curb_mass_grams < 0 ) {
        throw std::invalid_argument( "curb_mass_grams must be non-negative" );
    }
    if( target.drive_layout && !target.drive_layout->empty() && *target.drive_layout != "FWD" &&
        *target.drive_layout != "RWD" && *target.drive_layout != "AWD" ) {
        throw std::invalid_argument( "drive_layout must be FWD, RWD or AWD" );
    }
    if( target.engine_orientation && !target.engine_orientation->empty() &&
        *target.engine_orientation != "longitudinal" &&
        *target.engine_orientation != "transverse" ) {
        throw std::invalid_argument(
            "engine_orientation must be longitudinal or transverse" );
    }
    if( target.gear_selector && !target.gear_selector->empty() &&
        *target.gear_selector != "floor" && *target.gear_selector != "column" ) {
        throw std::invalid_argument( "gear_selector must be floor or column" );
    }
}

std::vector<std::pair<std::string, std::string>> read_vehicle_spawn_entries(
    const sol::optional<sol::table> &spawned )
{
    std::vector<std::pair<std::string, std::string>> entries;
    if( !spawned ) {
        return entries;
    }
    for( const sol::object &spawn : read_dense_array<sol::object>(
             *spawned, "vehicle spawn items" ) ) {
        if( spawn.get_type() == sol::type::string ) {
            entries.emplace_back( spawn.as<std::string>(), std::string() );
        } else if( spawn.get_type() == sol::type::table ) {
            const sol::table descriptor = spawn.as<sol::table>();
            entries.emplace_back(
                descriptor.get_or( "id", std::string() ),
                descriptor.get_or( "variant", std::string() ) );
        } else {
            throw std::invalid_argument( "vehicle spawn item must be a string or table" );
        }
    }
    return entries;
}

void read_vehicle_items_and_zones( const sol::table &options, vehicle_data &value )
{
    if( const sol::optional<sol::table> items =
            options.get<sol::optional<sol::table>>( "items" ) ) {
        value.items_set = true;
        for( const sol::table &item : read_dense_array<sol::table>( *items,
                "vehicle item spawns" ) ) {
            vehicle_item_data parsed;
            parsed.position.x = item.get_or( "x", 0 );
            parsed.position.y = item.get_or( "y", 0 );
            parsed.chance = item.get_or( "chance", 0 );
            parsed.with_ammo = item.get_or( "with_ammo", 0 );
            parsed.with_magazine = item.get_or( "with_magazine", 0 );
            parsed.items = read_vehicle_spawn_entries(
                               item.get<sol::optional<sol::table>>( "items" ) );
            parsed.groups = read_string_vector(
                                item.get<sol::optional<sol::table>>( "groups" ),
                                "vehicle spawn groups" );
            value.items.push_back( std::move( parsed ) );
        }
    }
    if( const sol::optional<sol::table> zones =
            options.get<sol::optional<sol::table>>( "zones" ) ) {
        value.zones_set = true;
        for( const sol::table &zone : read_dense_array<sol::table>( *zones,
                "vehicle zones" ) ) {
            value.zones.push_back( {
                point( zone.get_or( "x", 0 ), zone.get_or( "y", 0 ) ),
                zone.get_or( "type", std::string() ),
                zone.get_or( "name", std::string() ),
                zone.get_or( "filter", std::string() )
            } );
        }
    }
}

} // namespace

void world_content_transaction::impl::install_vehicle_api( sol::table &content ) const
{
    const std::shared_ptr<token> owner = handle_token;
    content.set_function( "Vehicle", [owner]( const sol::table & options ) {
        if( owner->state != lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto value = std::make_shared<vehicle_data>();
        value->id = options.get_or( "id", std::string() );
        value->copy_from = options.get_or( "copy_from", std::string() );
        read_vehicle_powertrain_options( options, value->powertrain );
        value->name = read_optional_authored_text( options, "name" );
        if( const std::optional<std::string> palette = read_optional<std::string>(
                options, "color_palette" ) ) {
            value->color_palette = *palette;
            value->color_palette_set = true;
        }
        if( const sol::optional<sol::table> parts =
                options.get<sol::optional<sol::table>>( "parts" ) ) {
            for( const sol::table &part : read_dense_array<sol::table>( *parts,
                "vehicle parts" ) ) {
                value->parts.push_back( read_vehicle_part_placement( part ) );
            }
        }
        if( const sol::optional<sol::table> patch =
                options.get<sol::optional<sol::table>>( "patch" ) ) {
            static const std::set<std::string> patch_fields = {
                "extend_parts", "delete_parts"
            };
            require_known_table_keys( *patch, patch_fields, "vehicle patch" );
            if( const sol::optional<sol::table> extend =
                    patch->get<sol::optional<sol::table>>( "extend_parts" ) ) {
                value->extend_parts.emplace();
                for( const sol::table &part : read_dense_array<sol::table>(
                         *extend, "vehicle patch.extend_parts" ) ) {
                    value->extend_parts->push_back( read_vehicle_part_placement( part ) );
                }
            }
            if( const sol::optional<sol::table> remove =
                    patch->get<sol::optional<sol::table>>( "delete_parts" ) ) {
                value->delete_parts.emplace();
                for( const sol::table &part : read_dense_array<sol::table>(
                         *remove, "vehicle patch.delete_parts" ) ) {
                    value->delete_parts->push_back( read_vehicle_part_placement( part ) );
                }
            }
        }
        read_vehicle_items_and_zones( options, *value );
        return vehicle_handle{ std::move( value ), owner };
    } );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
