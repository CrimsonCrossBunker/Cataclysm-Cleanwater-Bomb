#include "scripting/lua_platform/world_content/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

void world_content_transaction::impl::install_overmap_special_api( sol::table &content )
{
    const std::shared_ptr<token> owner = handle_token;
    content.set_function( "OvermapSpecial", [owner]( const sol::table & options ) {
        if( owner->state != lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto value = std::make_shared<overmap_special_data>();
        value->id = options.get_or( "id", std::string() );
        value->subtype = options.get_or( "subtype", std::string( "fixed" ) );
        value->eoc = options.get_or( "eoc", std::string() );
        value->condition_handler = options.get_or( "condition_handler", std::string() );
        value->placement_handler = options.get_or( "on_place", std::string() );
        value->default_locations = read_string_set(
                                       options.get<sol::optional<sol::table>>( "locations" ),
                                       "overmap special locations" );
        value->flags = read_string_set(
                           options.get<sol::optional<sol::table>>( "flags" ), "overmap special flags" );
        value->city_size = read_interval(
                               options.get<sol::optional<sol::table>>( "city_size" ),
                               value->city_size, "overmap special city size" );
        value->city_distance = read_interval(
                                   options.get<sol::optional<sol::table>>( "city_distance" ),
                                   value->city_distance, "overmap special city distance" );
        value->occurrences = read_interval(
                                 options.get<sol::optional<sol::table>>( "occurrences" ), value->occurrences,
                                 "overmap special occurrences" );
        value->priority = options.get_or( "priority", 0 );
        value->rotate = options.get_or( "rotate", true );
        if( const sol::optional<sol::table> spawns =
                options.get<sol::optional<sol::table>>( "spawns" ) ) {
            special_spawn_data parsed;
            parsed.group = spawns->get_or( "group", std::string() );
            parsed.population = read_interval(
                                    spawns->get<sol::optional<sol::table>>( "population" ), {},
                                    "overmap special spawn population" );
            parsed.radius = read_interval(
                                spawns->get<sol::optional<sol::table>>( "radius" ), {},
                                "overmap special spawn radius" );
            value->spawns = std::move( parsed );
        }
        if( value->subtype == "fixed" ) {
            sol::optional<sol::table> terrains =
                options.get<sol::optional<sol::table>>( "terrains" );
            if( !terrains ) {
                terrains = options.get<sol::optional<sol::table>>( "overmaps" );
            }
            if( terrains ) {
                for( const sol::table &terrain : read_dense_array<sol::table>( *terrains,
                        "overmap special terrains" ) ) {
                    const std::array<int, 3> point = read_point(
                                                         terrain.get<sol::table>( "point" ), "overmap special point" );
                    special_terrain_data parsed;
                    parsed.position.x = point[0];
                    parsed.position.y = point[1];
                    parsed.position.z = point[2];
                    parsed.terrain = terrain.get_or( "terrain", terrain.get_or(
                                                         "overmap", std::string() ) );
                    parsed.locations = read_string_set(
                                           terrain.get<sol::optional<sol::table>>( "locations" ),
                                           "overmap special terrain locations" );
                    parsed.flags = read_string_set(
                                       terrain.get<sol::optional<sol::table>>( "flags" ),
                                       "overmap special terrain flags" );
                    parsed.camp_owner = read_optional<std::string>( terrain, "camp" );
                    parsed.camp_name = read_authored_text( terrain, "camp_name" );
                    value->terrains.push_back( std::move( parsed ) );
                }
            }
            if( const sol::optional<sol::table> connections =
                    options.get<sol::optional<sol::table>>( "connections" ) ) {
                for( const sol::table &connection : read_dense_array<sol::table>( *connections,
                    "overmap special connections" ) ) {
                    const std::array<int, 3> point = read_point(
                                                         connection.get<sol::table>( "point" ), "overmap connection point" );
                    special_connection_data parsed;
                    parsed.position.x = point[0];
                    parsed.position.y = point[1];
                    parsed.position.z = point[2];
                    if( const sol::optional<sol::table> from =
                            connection.get<sol::optional<sol::table>>( "from" ) ) {
                        parsed.from = read_point( *from, "overmap connection from" );
                    }
                    parsed.terrain = connection.get_or( "terrain", std::string() );
                    parsed.connection = connection.get_or( "connection", std::string() );
                    parsed.existing = connection.get_or( "existing", false );
                    value->connections.push_back( std::move( parsed ) );
                }
            }
        } else if( value->subtype == "mutable" ) {
            if( const sol::optional<sol::table> locations =
                    options.get<sol::optional<sol::table>>( "check_for_locations" ) ) {
                for( const sol::table &entry : read_dense_array<sol::table>( *locations,
                    "mutable special checked locations" ) ) {
                    sol::optional<sol::table> point =
                        entry.get<sol::optional<sol::table>>( "point" );
                    sol::optional<sol::table> allowed =
                        entry.get<sol::optional<sol::table>>( "locations" );
                    if( !point ) {
                        point = entry.raw_get<sol::optional<sol::table>>( 1 );
                    }
                    if( !allowed ) {
                        allowed = entry.raw_get<sol::optional<sol::table>>( 2 );
                    }
                    if( !point || !allowed ) {
                        throw std::invalid_argument(
                            "mutable special checked location requires point and locations" );
                    }
                    const std::array<int, 3> coordinates = read_point(
                            *point, "mutable special checked point" );
                    value->check_for_locations.push_back( {
                        tripoint( coordinates[0], coordinates[1], coordinates[2] ),
                        read_string_set( allowed, "mutable special checked location types" )
                    } );
                }
            }
            if( const sol::optional<sol::table> areas =
                    options.get<sol::optional<sol::table>>( "check_for_locations_area" ) ) {
                for( const sol::table &area : read_dense_array<sol::table>( *areas,
                    "mutable special checked location areas" ) ) {
                    const std::array<int, 3> from = read_point(
                                                        area.get<sol::table>( "from" ), "mutable special checked area start" );
                    const std::array<int, 3> to = read_point(
                                                      area.get<sol::table>( "to" ), "mutable special checked area end" );
                    const std::set<std::string> allowed = read_string_set(
                            area.get<sol::optional<sol::table>>( "locations" ) ?
                            area.get<sol::optional<sol::table>>( "locations" ) :
                            area.get<sol::optional<sol::table>>( "type" ),
                            "mutable special checked area location types" );
                    const int min_x = std::min( from[0], to[0] );
                    const int max_x = std::max( from[0], to[0] );
                    const int min_y = std::min( from[1], to[1] );
                    const int max_y = std::max( from[1], to[1] );
                    const int min_z = std::min( from[2], to[2] );
                    const int max_z = std::max( from[2], to[2] );
                    const std::int64_t count =
                        ( static_cast<std::int64_t>( max_x ) - min_x + 1 ) *
                        ( static_cast<std::int64_t>( max_y ) - min_y + 1 ) *
                        ( static_cast<std::int64_t>( max_z ) - min_z + 1 );
                    if( count > 262144 ) {
                        throw std::invalid_argument(
                            "mutable special checked location area is too large" );
                    }
                    for( int x = min_x; x <= max_x; ++x ) {
                        for( int y = min_y; y <= max_y; ++y ) {
                            for( int z = min_z; z <= max_z; ++z ) {
                                value->check_for_locations.push_back( { tripoint( x, y, z ), allowed } );
                            }
                        }
                    }
                }
            }
            if( const sol::optional<sol::table> joins =
                    options.get<sol::optional<sol::table>>( "joins" ) ) {
                for( const sol::object &entry : read_dense_array<sol::object>(
                         *joins, "mutable special joins" ) ) {
                    special_join_data parsed;
                    if( entry.get_type() == sol::type::string ) {
                        parsed.id = entry.as<std::string>();
                    } else if( entry.get_type() == sol::type::table ) {
                        const sol::table descriptor = entry.as<sol::table>();
                        parsed.id = descriptor.get_or( "id", std::string() );
                        parsed.opposite = descriptor.get_or( "opposite", std::string() );
                        parsed.into_locations = read_string_set(
                                                    descriptor.get<sol::optional<sol::table>>( "into_locations" ),
                                                    "mutable special join locations" );
                    } else {
                        throw std::invalid_argument(
                            "mutable special join must be a string or table" );
                    }
                    value->joins.push_back( std::move( parsed ) );
                }
            }
            sol::optional<sol::table> overmaps =
                options.get<sol::optional<sol::table>>( "mutable_overmaps" );
            if( !overmaps ) {
                overmaps = options.get<sol::optional<sol::table>>( "overmaps" );
            }
            if( overmaps ) {
                for( const auto &entry : *overmaps ) {
                    if( entry.first.get_type() != sol::type::string ||
                        entry.second.get_type() != sol::type::table ) {
                        throw std::invalid_argument(
                            "mutable special overmaps must map string ids to tables" );
                    }
                    const std::string key = entry.first.as<std::string>();
                    const sol::table descriptor = entry.second.as<sol::table>();
                    mutable_special_terrain_data parsed;
                    parsed.terrain = descriptor.get_or( "terrain", descriptor.get_or(
                                                            "overmap", std::string() ) );
                    parsed.locations = read_string_set(
                                           descriptor.get<sol::optional<sol::table>>( "locations" ),
                                           "mutable special overmap locations" );
                    parsed.camp_owner = read_optional<std::string>( descriptor, "camp" );
                    parsed.camp_name = read_authored_text( descriptor, "camp_name" );
                    for( const char *direction : {
                             "north", "east", "south", "west", "above", "below"
                         } ) {
                        const sol::object join = descriptor.raw_get<sol::object>( direction );
                        if( !join.valid() || join.get_type() == sol::type::nil ) {
                            continue;
                        }
                        special_terrain_join_data parsed_join;
                        if( join.get_type() == sol::type::string ) {
                            parsed_join.id = join.as<std::string>();
                        } else if( join.get_type() == sol::type::table ) {
                            const sol::table join_descriptor = join.as<sol::table>();
                            parsed_join.id = join_descriptor.get_or( "id", std::string() );
                            parsed_join.type = join_descriptor.get_or(
                                                   "type", std::string( "mandatory" ) );
                            parsed_join.alternatives = read_string_set(
                                                           join_descriptor.get<sol::optional<sol::table>>( "alternatives" ),
                                                           "mutable special alternative joins" );
                        } else {
                            throw std::invalid_argument(
                                "mutable special terrain join must be a string or table" );
                        }
                        parsed.joins[direction] = std::move( parsed_join );
                    }
                    if( const sol::optional<sol::table> connections =
                            descriptor.get<sol::optional<sol::table>>( "connections" ) ) {
                        for( const auto &connection : *connections ) {
                            if( connection.first.get_type() != sol::type::string ) {
                                throw std::invalid_argument(
                                    "mutable special connection direction must be a string" );
                            }
                            const std::string direction = connection.first.as<std::string>();
                            if( connection.second.get_type() == sol::type::string ) {
                                parsed.connections[direction] =
                                    connection.second.as<std::string>();
                            } else if( connection.second.get_type() == sol::type::table ) {
                                parsed.connections[direction] =
                                    connection.second.as<sol::table>().get_or(
                                        "connection", std::string() );
                            } else {
                                throw std::invalid_argument(
                                    "mutable special connection must be a string or table" );
                            }
                        }
                    }
                    value->mutable_terrains[key] = std::move( parsed );
                }
            }
            value->root = options.get_or( "root", std::string() );
            if( const sol::optional<sol::table> phases =
                    options.get<sol::optional<sol::table>>( "phases" ) ) {
                for( const sol::table &phase : read_dense_array<sol::table>(
                         *phases, "mutable special phases" ) ) {
                    std::vector<mutable_special_rule_data> parsed_phase;
                    for( const sol::table &rule : read_dense_array<sol::table>(
                             phase, "mutable special phase rules" ) ) {
                        mutable_special_rule_data parsed_rule;
                        parsed_rule.name = rule.get_or( "name", std::string() );
                        const sol::object maximum = rule.raw_get<sol::object>( "max" );
                        if( maximum.valid() && maximum.get_type() != sol::type::nil ) {
                            parsed_rule.maximum = read_integer_distribution(
                                                      maximum, "mutable special rule maximum" );
                        }
                        parsed_rule.weight = read_optional<int>( rule, "weight" );
                        const std::string single = rule.get_or( "overmap", std::string() );
                        if( !single.empty() ) {
                            parsed_rule.pieces.push_back( { single, tripoint::zero, "north" } );
                        } else if( const sol::optional<sol::table> chunk =
                                       rule.get<sol::optional<sol::table>>( "chunk" ) ) {
                            for( const sol::table &piece : read_dense_array<sol::table>(
                                     *chunk, "mutable special rule pieces" ) ) {
                                std::array<int, 3> point = { 0, 0, 0 };
                                if( const sol::optional<sol::table> position =
                                        piece.get<sol::optional<sol::table>>( "pos" ) ) {
                                    point = read_point( *position,
                                                        "mutable special rule piece position" );
                                }
                                parsed_rule.pieces.push_back( {
                                    piece.get_or( "overmap", std::string() ),
                                    tripoint( point[0], point[1], point[2] ),
                                    piece.get_or( "rotation", piece.get_or(
                                    "rot", std::string( "north" ) ) )
                                } );
                            }
                        }
                        parsed_phase.push_back( std::move( parsed_rule ) );
                    }
                    value->phases.push_back( std::move( parsed_phase ) );
                }
            }
        } else {
            throw std::invalid_argument( "overmap special subtype must be fixed or mutable" );
        }
        return special_handle{ std::move( value ), owner };
    } );
    // The native loader treats city_building as a fixed overmap_special alias.
    // Keep one implementation and registry path while exposing both authoring names.
    content["CityBuilding"] = content["OvermapSpecial"];
    content.set_function( "extend_overmap_special_flags",
    [this, owner]( const std::string & id, const sol::table & flags ) {
        if( owner->state != lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        const std::vector<std::string> additional = read_dense_array<std::string>(
                flags, "overmap special flags" );
        if( id.empty() || additional.empty() ||
        std::any_of( additional.begin(), additional.end(), []( const std::string & flag ) {
        return flag.empty();
        } ) ) {
            throw std::invalid_argument( "extend_overmap_special_flags requires an id and non-empty flags" );
        }
        std::set<std::string> &staged = overmap_special_flag_additions[id];
        staged.insert( additional.begin(), additional.end() );
    } );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
