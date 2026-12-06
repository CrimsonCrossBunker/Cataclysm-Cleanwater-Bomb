#include "domains/worldgen/overmap_internal.h"
#include "domains/systems/rng.h"

point_om_omt overmap::get_fallback_road_connection_point() const
{
    if( fallback_road_connection_point ) {
        return *fallback_road_connection_point;
    } else {
        return point_om_omt( ccb::sim::random::range( world(),  OMAPX / 4, ( 3 * OMAPX ) / 4 ),
                             ccb::sim::random::range( world(),  OMAPY / 4, ( 3 * OMAPY ) / 4 ) );
    }
}

void overmap::place_atlas_roads( const std::vector<north_america::road_cell> &network,
                                 const std::vector<north_america::terrain> &coast )
{
    const point_abs_omt origin = project_to<coords::omt>( pos() );
    const overmap_connection_id &connection = settings->overmap_connection.inter_city_road_connection;
    auto &out = connections_out[connection];
    const bool generate_city_streets = settings->city_spec &&
                                       settings->get_settings_city().city_size > 0;
    static const oter_type_str_id road( "road" );
    static const oter_type_str_id bridge( "bridge" );
    const auto can_build_street = [&]( const tripoint_om_omt & p ) {
        return !ter( p )->is_water() && connection->pick_subtype_for( ter( p ) );
    };
    for( int y = 0; y < OMAPY; ++y ) {
        for( int x = 0; x < OMAPX; ++x ) {
            const auto &tile = network[y * OMAPX + x];
            if( !tile.connections ) {
                continue;
            }
            const tripoint_om_omt p( x, y, 0 );
            const oter_id previous = ter( p );
            std::size_t links = settings->place_roads ? tile.mapped_connections : 0;
            if( previous->is_water() && links ) {
                const bool crosses_vertically = om_lines::has_segment( links,
                    om_direction::type::north ) ||
                                                om_lines::has_segment( links, om_direction::type::south );
                ter_set( p, bridge->get_rotated( crosses_vertically ? om_direction::type::north :
                                                 om_direction::type::east ) );
            } else if( can_build_street( p ) ) {
                for( const auto direction : om_direction::all ) {
                    if( !generate_city_streets || !om_lines::has_segment( tile.connections, direction ) ||
                        om_lines::has_segment( links, direction ) ||
                        om_lines::has_segment( tile.mapped_connections, direction ) ) {
                        continue;
                    }
                    const tripoint_om_omt next = p + om_direction::displace( direction );
                    bool land = false;
                    if( inbounds( next ) ) {
                        land = can_build_street( next );
                    } else {
                        const int index = ( next.y() + 1 ) * ( OMAPX + 2 ) + next.x() + 1;
                        land = coast[index] == north_america::terrain::land;
                    }
                    if( land ) {
                        links = om_lines::set_segment( links, direction );
                    }
                }
                if( !links ) {
                    continue;
                }
                ter_set( p, road->get_linear( links ) );
            } else {
                continue;
            }
            for( const auto direction : om_direction::all ) {
                if( om_lines::has_segment( links, direction ) &&
                    !inbounds( p + om_direction::displace( direction ) ) &&
                    std::find( out.begin(), out.end(), p ) == out.end() ) {
                    out.push_back( p );
                }
            }
        }
    }

    if( !generate_city_streets || north_america::urban_districts_in( pos() ).empty() ) {
        return;
    }
    // The road tile keeps its original connections. Reserve extra width on
    // the east or south for stretches with at least two clear shoulder tiles.
    enum class flank_plan { none, north_south, east_west, conflict };
    std::vector<flank_plan> flanks( OMAPX * OMAPY );
    const auto at = [&]( const point_om_omt & p ) -> flank_plan & {
        return flanks[p.y() * OMAPX + p.x()];
    };
    const oter_id road_ns( "road_ns" );
    const oter_id road_ew( "road_ew" );
    for( int y = 1; y < OMAPY - 1; ++y ) {
        for( int x = 1; x < OMAPX - 1; ++x ) {
            const auto &tile = network[y * OMAPX + x];
            if( tile.street != north_america::urban_road::arterial || tile.lanes > 4 ) {
                continue;
            }
            const tripoint_om_omt spine( x, y, 0 );
            const oter_id existing = ter( spine );
            if( existing != road_ns && existing != road_ew ) {
                continue;
            }
            const bool north_south = existing == road_ns;
            const tripoint_om_omt side = spine + ( north_south ? point::east : point::south );
            if( inbounds( side, 1 ) && !network[side.y() * OMAPX + side.x()].connections &&
                can_build_street( side ) && north_america::in_urban_footprint( origin + side.xy().raw() ) ) {
                flank_plan &planned = at( side.xy() );
                // If both orientations want this space, keep the intersection clear.
                planned = planned != flank_plan::none ? flank_plan::conflict :
                          north_south ? flank_plan::north_south : flank_plan::east_west;
            }
        }
    }
    for( int y = 1; y < OMAPY - 1; ++y ) {
        for( int x = 1; x < OMAPX - 1; ++x ) {
            const point_om_omt p( x, y );
            const flank_plan flank = at( p );
            if( flank == flank_plan::none || flank == flank_plan::conflict ) {
                continue;
            }
            const bool north_south = flank == flank_plan::north_south;
            const point step = north_south ? point::south : point::east;
            if( at( p + step ) == flank || at( p - step ) == flank ) {
                ter_set( tripoint_om_omt( p, 0 ), north_america::avenue_flank( north_south ) );
            }
        }
    }
}

void overmap::place_roads( const std::vector<const overmap *> &neighbor_overmaps,
                           const std::vector<north_america::road_cell> &atlas_streets )
{
    int op_city_size = settings->get_settings_city().city_size;
    if( op_city_size <= 0 ) {
        return;
    }
    const overmap_connection_id &overmap_connection_inter_city_road =
        settings->overmap_connection.inter_city_road_connection;
    std::vector<tripoint_om_omt> &roads_out = connections_out[overmap_connection_inter_city_road];

    if( north_america::active( world() ) ) {
        const overmap_connection &network = *overmap_connection_inter_city_road;
        std::vector<point_om_omt> roads;
        for( int y = 0; y < OMAPY; ++y ) {
            for( int x = 0; x < OMAPX; ++x ) {
                const oter_id terrain = ter( { x, y, 0 } );
                if( atlas_streets[y * OMAPX + x].connections && network.has( terrain ) && !terrain->is_water() ) {
                    roads.emplace_back( x, y );
                }
            }
        }
        if( !roads.empty() ) {
            const auto nearest_road = [&]( const point_om_omt & p ) {
                return *std::min_element( roads.begin(), roads.end(),
                [&]( const point_om_omt & a, const point_om_omt & b ) {
                    return manhattan_dist( p, a ) < manhattan_dist( p, b );
                } );
            };
            fallback_road_connection_point = nearest_road( point_om_omt( OMAPX / 2, OMAPY / 2 ) );
            for( const city &settlement : cities ) {
                if( north_america::in_urban_footprint( project_to<coords::omt>( pos() ) +
                                                       settlement.pos.raw() ) ) {
                    continue;
                }
                const point_om_omt target = nearest_road( settlement.pos );
                if( target != settlement.pos ) {
                    build_connection( network, lay_out_connection( network, settlement.pos, target, 0,
                            false ), 0 );
                }
            }
            return;
        }
    }

    // At least 3 exit points, to guarantee road continuity across overmaps
    if( !north_america::active( world() ) && roads_out.size() < 3 ) {
        for( const om_direction::type dir : om_direction::all ) {
            // only potentially add a new random connection toward ungenerated overmaps
            if( neighbor_overmaps[static_cast<int>( dir )] == nullptr ) {
                // all the points on an edge except the 10 on each corner
                std::vector<tripoint_om_omt> border = get_border( dir, 0, 10 );
                std::shuffle( border.begin(), border.end(), ccb::sim::random::engine( world() ) );
                for( const tripoint_om_omt &p : border ) {
                    // Make sure these points don't conflict with rivers.
                    if( !( is_river( ter( p ) ) ||
                           // avoid immediately adjacent rivers
                           // east/west of a point on the north/south edge, and vice versa
                           is_river( ter( p + point_rel_omt(
                                              four_adjacent_offsets[static_cast<int>( om_direction::turn_right( dir ) )] ) ) ) ||
                           is_river( ter( p + point_rel_omt(
                                              four_adjacent_offsets[static_cast<int>( om_direction::turn_left( dir ) )] ) ) ) ) ) {
                        roads_out.push_back( p );
                        break;
                    }
                }
                if( roads_out.size() == 3 ) {
                    break;
                }
            }
        }
    }

    std::vector<point_om_omt> road_points; // cities and roads_out together
    // Compile our master list of roads; it's less messy if roads_out is first
    road_points.reserve( roads_out.size() + std::max( 1, static_cast<int>( cities.size() ) ) );
    for( const auto &elem : roads_out ) {
        road_points.emplace_back( elem.xy() );
    }
    if( cities.empty() ) {
        // If there's no cities in the overmap chose a random central point that special's road connections should path to
        fallback_road_connection_point = point_om_omt( ccb::sim::random::range( world(),  OMAPX / 4,
                                         ( 3 * OMAPX ) / 4 ),
                                         ccb::sim::random::range( world(),  OMAPY / 4, ( 3 * OMAPY ) / 4 ) );
        road_points.emplace_back( *fallback_road_connection_point );
    } else {
        for( const city &elem : cities ) {
            road_points.emplace_back( elem.pos );
        }
    }

    // And finally connect them via roads.
    connect_closest_points( road_points, 0, *overmap_connection_inter_city_road );
}

void overmap::place_railroads( const std::vector<const overmap *> &neighbor_overmaps )
{
    // no railroads if there are no cities
    int op_city_size = settings->get_settings_city().city_size;
    if( op_city_size <= 0 ) {
        return;
    }
    const overmap_connection_id &overmap_connection_local_railroad =
        settings->overmap_connection.rail_connection;
    std::vector<tripoint_om_omt> &railroads_out = connections_out[overmap_connection_local_railroad];

    // At least 3 exit points, to guarantee railroad continuity across overmaps
    if( railroads_out.size() < 3 ) {

        // x and y coordinates for a point on the edge in each direction
        // -1 represents a variable one dimensional coordinate along that edge
        // east == point( OMAPX - 1, n ); north == point( n, 0 );
        static constexpr std::array<int, 4> edge_coords_x = {OMAPX - 1, -1, 0, -1};
        static constexpr std::array<int, 4> edge_coords_y = {-1, OMAPY - 1, -1, 0};

        // all the points on an edge except the 10 on each end
        std::array < int, OMAPX - 20 > omap_num;
        for( int i = 0; i < OMAPX - 20; i++ ) {
            omap_num[i] = i + 10;
        }

        std::array < size_t, 4 > dirs = {0, 1, 2, 3};
        std::shuffle( dirs.begin(), dirs.end(), ccb::sim::random::engine( world() ) );

        for( size_t dir : dirs ) {
            // only potentially add a new random connection toward ungenerated overmaps
            if( neighbor_overmaps[dir] == nullptr ) {
                std::shuffle( omap_num.begin(), omap_num.end(), ccb::sim::random::engine( world() ) );
                for( const int &i : omap_num ) {
                    tripoint_om_omt tmp = tripoint_om_omt(
                                              edge_coords_x[dir] >= 0 ? edge_coords_x[dir] : i,
                                              edge_coords_y[dir] >= 0 ? edge_coords_y[dir] : i,
                                              0 );
                    // Make sure these points don't conflict with rivers.
                    if( !( is_river( ter( tmp ) ) ||
                           // avoid adjacent rivers
                           // east/west of a point on the north/south edge, and vice versa
                           is_river( ter( tmp + point_rel_omt( four_adjacent_offsets[( dir + 1 ) % 4] ) ) ) ||
                           is_river( ter( tmp + point_rel_omt( four_adjacent_offsets[( dir + 3 ) % 4] ) ) ) ) ) {
                        railroads_out.push_back( tmp );
                        break;
                    }
                }
                if( railroads_out.size() == 3 ) {
                    break;
                }
            }
        }
    }

    std::vector<point_om_omt> railroad_points; // cities and railroads_out together
    // Compile our master list of railroads; it's less messy if railroads_out is first
    railroad_points.reserve( railroads_out.size() + cities.size() );
    for( const auto &elem : railroads_out ) {
        railroad_points.emplace_back( elem.xy() );
    }
    for( const city &elem : cities ) {
        // place railroads in random point around the center of the city
        railroad_points.emplace_back( random_entry( world(),
                                      points_in_radius( tripoint_om_omt( elem.pos, 0 ), elem.size * 4 ) ).xy()
                                    );
    }

    // City buildings are placed before the regional network.  Include one
    // point from each existing component so their rail entrances are not isolated.
    std::unordered_set<point_om_omt> visited;
    const auto is_railroad = [&]( const point_om_omt & p ) {
        return inbounds( p ) && overmap_connection_local_railroad->has( ter( tripoint_om_omt( p, 0 ) ) );
    };
    for( int x = 0; x < OMAPX; ++x ) {
        for( int y = 0; y < OMAPY; ++y ) {
            const point_om_omt p( x, y );
            if( visited.count( p ) || !is_railroad( p ) ) {
                continue;
            }
            const auto component = ff::point_flood_fill_4_connected<std::vector>( p, visited,
                is_railroad );
            if( !component.empty() ) {
                railroad_points.push_back( p );
            }
        }
    }

    // And finally connect them via railroads.
    connect_closest_points( railroad_points, 0, *overmap_connection_local_railroad );
}

pf::directed_path<point_om_omt> overmap::lay_out_connection(
    const overmap_connection &connection, const point_om_omt &source, const point_om_omt &dest,
    int z, const bool must_be_unexplored ) const
{
    const pf::two_node_scoring_fn<point_om_omt> estimate =
    [&]( pf::directed_node<point_om_omt> cur, std::optional<pf::directed_node<point_om_omt >> prev ) {
        const oter_id id = ter( tripoint_om_omt( cur.pos, z ) );

        const overmap_connection::subtype *subtype = connection.pick_subtype_for( id );

        if( !subtype ) {
            return pf::node_score::rejected;  // No option for this terrain.
        }

        const bool existing_connection = connection.has( id );

        // Only do this check if it needs to be unexplored and there isn't already a connection.
        if( must_be_unexplored && !existing_connection ) {
            // If this must be unexplored, check if we've already got a submap generated.
            const bool existing_submap = is_omt_generated( tripoint_om_omt( cur.pos, z ) );

            // If there is an existing submap, this area has already been explored and this
            // isn't a valid placement.
            if( existing_submap ) {
                return pf::node_score::rejected;
            }
        }

        //forces perpendicular crossing
        if( subtype->is_perpendicular_crossing() && id->is_rotatable() &&
            om_direction::are_parallel( cur.dir, id->get_dir() ) ) {
            return pf::node_score::rejected;
        }

        if( existing_connection && id->is_rotatable() && cur.dir != om_direction::type::invalid &&
            !om_direction::are_parallel( id->get_dir(), cur.dir ) ) {
            return pf::node_score::rejected; // Can't intersect.
        }

        if( prev && prev->dir != om_direction::type::invalid && prev->dir != cur.dir ) {
            // Direction has changed.
            const oter_id &prev_id = ter( tripoint_om_omt( prev->pos, z ) );
            const overmap_connection::subtype *prev_subtype = connection.pick_subtype_for( prev_id );

            if( !prev_subtype || !prev_subtype->allows_turns() ) {
                return pf::node_score::rejected;
            }
        }

        const int dist = subtype->is_orthogonal() ?
                         manhattan_dist( dest, cur.pos ) :
                         trig_dist( dest, cur.pos );
        const int existency_mult = existing_connection ? 1 : 5; // Prefer existing connections.

        return pf::node_score( subtype->basic_cost, existency_mult * dist );
    };

    return pf::greedy_path( source, dest, point_om_omt( OMAPX, OMAPY ), estimate );
}

void overmap::build_connection(
    const overmap_connection &connection, const pf::directed_path<point_om_omt> &path, int z,
    const cube_direction initial_dir )
{
    if( path.nodes.empty() ) {
        return;
    }

    om_direction::type prev_dir =
        om_direction::from_cube( initial_dir, "Up and down connections not yet supported" );

    const pf::directed_node<point_om_omt> start = path.nodes.front();
    const pf::directed_node<point_om_omt> end = path.nodes.back();

    for( const auto &node : path.nodes ) {
        const tripoint_om_omt pos( node.pos, z );
        const oter_id &ter_id = ter( pos );
        const om_direction::type new_dir = node.dir;
        const overmap_connection::subtype *subtype = connection.pick_subtype_for( ter_id );

        if( !subtype ) {
            debugmsg( "No suitable subtype of connection \"%s\" found for \"%s\".", connection.id.c_str(),
                      ter_id.id().c_str() );
            return;
        }

        if( subtype->terrain->is_linear() ) {
            size_t new_line = connection.has( ter_id ) ? ter_id->get_line() : 0;

            if( new_dir != om_direction::type::invalid ) {
                new_line = om_lines::set_segment( new_line, new_dir );
            }

            if( prev_dir != om_direction::type::invalid ) {
                new_line = om_lines::set_segment( new_line, om_direction::opposite( prev_dir ) );
            }

            for( const om_direction::type dir : om_direction::all ) {
                const tripoint_om_omt np( pos + om_direction::displace( dir ) );

                if( inbounds( np ) ) {
                    const oter_id &near_id = ter( np );

                    if( connection.has( near_id ) ) {
                        if( near_id->is_linear() ) {
                            const size_t near_line = near_id->get_line();

                            if( om_lines::is_straight( near_line ) || om_lines::has_segment( near_line, new_dir ) ) {
                                // Mutual connection.
                                const size_t new_near_line = om_lines::set_segment( near_line, om_direction::opposite( dir ) );
                                ter_set( np, near_id->get_type_id()->get_linear( new_near_line ) );
                                new_line = om_lines::set_segment( new_line, dir );
                            }
                        } else if( near_id->is_rotatable() && om_direction::are_parallel( dir, near_id->get_dir() ) ) {
                            new_line = om_lines::set_segment( new_line, dir );
                        }
                    }
                } else if( pos.xy() == start.pos || pos.xy() == end.pos ) {
                    // Only automatically connect to out of bounds locations if we're the start or end of this path.
                    new_line = om_lines::set_segment( new_line, dir );

                    // Add this connection point to our connections out.
                    std::vector<tripoint_om_omt> &outs = connections_out[connection.id];
                    const auto existing_out = std::find_if( outs.begin(),
                    outs.end(), [pos]( const tripoint_om_omt & c ) {
                        return c == pos;
                    } );
                    if( existing_out == outs.end() ) {
                        outs.emplace_back( pos );
                    }
                }
            }

            if( new_line == om_lines::invalid ) {
                debugmsg( "Invalid path for connection \"%s\".", connection.id.c_str() );
                return;
            }

            ter_set( pos, subtype->terrain->get_linear( new_line ) );
        } else if( new_dir != om_direction::type::invalid ) {
            ter_set( pos, subtype->terrain->get_rotated( new_dir ) );
        }

        prev_dir = new_dir;
    }
}

void overmap::build_connection(
    const point_om_omt &source, const point_om_omt &dest, int z,
    const overmap_connection &connection, const bool must_be_unexplored,
    const cube_direction initial_dir )
{
    build_connection(
        connection, lay_out_connection( connection, source, dest, z, must_be_unexplored ),
        z, initial_dir );
}

void overmap::build_special_connection( const point_om_omt &target,
                                        const tripoint_om_omt &entrance,
                                        const overmap_connection &connection,
                                        const bool must_be_unexplored,
                                        const cube_direction initial_dir )
{
    if( connection.id != settings->overmap_connection.rail_connection ) {
        build_connection( target, entrance.xy(), entrance.z(), connection, must_be_unexplored,
                          initial_dir );
        return;
    }

    if( !inbounds( entrance ) || ( must_be_unexplored &&
                                   !connection.has( ter( entrance ) ) && is_omt_generated( entrance ) ) ) {
        return;
    }

    // Only actual rails are targets, not any terrain on which rails could be built.
    std::vector<point_om_omt> candidates;
    for( int x = 0; x < OMAPX; ++x ) {
        for( int y = 0; y < OMAPY; ++y ) {
            const point_om_omt p( x, y );
            if( p != entrance.xy() && connection.has( ter( tripoint_om_omt( p, entrance.z() ) ) ) ) {
                candidates.push_back( p );
            }
        }
    }
    std::stable_sort( candidates.begin(), candidates.end(), [&]( const point_om_omt & a,
    const point_om_omt & b ) {
        return square_dist( entrance.xy(), a ) < square_dist( entrance.xy(), b );
    } );
    for( const point_om_omt &candidate : candidates ) {
        const auto path = lay_out_connection( connection, candidate, entrance.xy(), entrance.z(),
                                              must_be_unexplored );
        if( !path.nodes.empty() ) {
            build_connection( connection, path, entrance.z(), initial_dir );
            return;
        }
    }

    // No network yet (city generation), or no reachable track: retain the
    // entrance facing the station.  place_railroads includes it when building the network.
    const auto *subtype = connection.pick_subtype_for( ter( entrance ) );
    if( subtype && subtype->terrain->is_linear() && initial_dir != cube_direction::last ) {
        const om_direction::type direction = om_direction::from_cube( initial_dir,
            "Up and down connections not yet supported" );
        const size_t existing_line = connection.has( ter( entrance ) ) ? ter( entrance )->get_line() : 0;
        const size_t line = om_lines::set_segment( existing_line, om_direction::opposite( direction ) );
        ter_set( entrance, subtype->terrain->get_linear( line ) );
    }
}

// connect the points to each other using a minimum spanning tree
// plus rare extra connections to make loops
void overmap::connect_closest_points( const std::vector<point_om_omt> &points, int z,
                                      const overmap_connection &connection )
{
    // { weight, {i, j} }
    using edge = std::pair<float, std::pair<size_t, size_t>>;

    if( points.size() < 2 ) {
        return;
    }

    std::vector<edge> edges;

    // enumerate every possible connection between the points
    edges.reserve( points.size() * ( points.size() - 1 ) / 2 );
    for( size_t i = 0; i < points.size() - 1; ++i ) {
        for( size_t j = i + 1; j < points.size(); j++ ) {
            const float distance = trig_dist( points[i], points[j] );
            edges.push_back( {distance, {i, j}} );
        }
    }

    // sort from shortest to longest
    sort( edges.begin(), edges.end() );

    // track which subgraph each point belongs to
    std::vector<int> subgraphs( points.size(), -1 );

    for( const edge &candidate : edges ) {
        const size_t i = candidate.second.first;
        const size_t j = candidate.second.second;
        bool connect = false;
        if( subgraphs[i] < 0 && subgraphs[j] < 0 ) {
            // neither point of this connection has been connected yet
            // identify them each as the root of a new subgraph
            subgraphs[i] = i;
            subgraphs[j] = j;
            // and connect them
            connect = true;
        } else if( subgraphs[i] < 0 ) {
            // j is already connected to something
            // add i to j's subgraph
            subgraphs[i] = subgraphs[j];
            // and connect them
            connect = true;
        } else if( subgraphs[j] < 0 ) {
            // i is already connected to something
            // add j to i's subgraph
            subgraphs[j] = subgraphs[i];
            // and connect them
            connect = true;
        } else if( subgraphs[i] != subgraphs[j] ) {
            // i and j are both connected to different subgraphs
            // join the subgraphs
            int dead_subtree = subgraphs[j];
            for( size_t k = 0; k < points.size(); k++ ) {
                if( subgraphs[k] == dead_subtree ) {
                    subgraphs[k] = subgraphs[i];
                }
            }
            // and connect them
            connect = true;
        } else if( ccb::sim::random::chance( world(),  10 ) ) {
            // the remaining case is that i and j are already in the same subgraph
            // making this connection creates a loop
            connect = true;
        }

        if( connect ) {
            build_connection( points[i], points[j], z, connection, false );
        }
    }
}
