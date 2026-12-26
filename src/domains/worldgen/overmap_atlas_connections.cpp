#include "domains/worldgen/overmap_connections_internal.h"
#include "domains/worldgen/overmap_internal.h"

#include <algorithm>
#include <cstddef>
#include <map>
#include <utility>
#include <vector>

#include "domains/map/map_iterator.h"
#include "domains/systems/rng.h"

static const overmap_connection_id overmap_connection_local_road( "local_road" );
static const oter_type_str_id oter_type_road( "road" );
static const oter_type_str_id oter_type_road_nesw_manhole( "road_nesw_manhole" );

using ccb::internal::overmap_connections::atlas_road_cost_grid;

namespace
{

struct component_union_find {
    std::vector<int> comp;
    std::vector<int> sizes;
    std::vector<int> parent;

    explicit component_union_find( const overmap &om, const overmap_connection &network,
                                   const atlas_road_cost_grid &cost_grid )
        : comp( OMAPX * OMAPY, -1 ) {
        const auto is_road = [&]( point_om_omt p ) {
            if( !overmap::inbounds( p ) ) {
                return false;
            }
            const oter_id id = om.ter( tripoint_om_omt( p, 0 ) );
            return network.has( id ) && !id->is_water() && !cost_grid.is_freeway( p );
        };
        std::vector<point_om_omt> queue;
        for( int y = 0; y < OMAPY; ++y ) {
            for( int x = 0; x < OMAPX; ++x ) {
                const point_om_omt seed( x, y );
                const int sidx = y * OMAPX + x;
                if( comp[sidx] >= 0 || !is_road( seed ) ) {
                    continue;
                }
                const int id = static_cast<int>( sizes.size() );
                comp[sidx] = id;
                queue.assign( 1, seed );
                for( std::size_t q = 0; q < queue.size(); ++q ) {
                    const point_om_omt cur = queue[q];
                    for( const om_direction::type dir : om_direction::all ) {
                        const point_om_omt next = cur + om_direction::displace( dir ).raw();
                        if( !overmap::inbounds( next ) ) {
                            continue;
                        }
                        const int nidx = next.y() * OMAPX + next.x();
                        if( comp[nidx] < 0 && is_road( next ) ) {
                            comp[nidx] = id;
                            queue.push_back( next );
                        }
                    }
                }
                sizes.push_back( static_cast<int>( queue.size() ) );
            }
        }
        parent.resize( sizes.size() );
        for( std::size_t i = 0; i < parent.size(); ++i ) {
            parent[i] = static_cast<int>( i );
        }
    }

    int find( int c ) {
        if( c < 0 ) {
            return -1;
        }
        while( parent[c] != c ) {
            parent[c] = parent[parent[c]];
            c = parent[c];
        }
        return c;
    }

    int comp_of( point_om_omt p ) {
        return overmap::inbounds( p ) ? find( comp[p.y() * OMAPX + p.x()] ) : -1;
    }

    int comp_size_of( point_om_omt p ) {
        const int c = comp_of( p );
        return c >= 0 ? sizes[c] : 0;
    }
};

bool connect_to_nearest_road(
    overmap &om, const overmap_connection &network, const atlas_road_cost_grid &cost_grid,
    component_union_find &uf, point_om_omt source, const std::vector<point_om_omt> &candidates,
    int max_manhattan, std::vector<point_om_omt> &connect_targets )
{
    constexpr int cell_stride = ( OMAPX + 3 ) / 4;
    std::vector<unsigned char> sampled_cells( cell_stride * ( ( OMAPY + 3 ) / 4 ), 0 );
    const int src_comp = uf.comp_of( source );
    std::vector<std::pair<float, point_om_omt>> ranked;
    for( const point_om_omt &cand : candidates ) {
        if( cand == source ) {
            continue;
        }
        const int dist = manhattan_dist( source, cand );
        if( max_manhattan > 0 && dist > max_manhattan ) {
            continue;
        }
        const int dst_comp = uf.comp_of( cand );
        if( src_comp >= 0 && dst_comp == src_comp ) {
            continue;
        }
        if( dist > 24 && dst_comp >= 0 && uf.sizes[dst_comp] >= 16 ) {
            const int cell = ( cand.y() >> 2 ) * cell_stride + ( cand.x() >> 2 );
            if( sampled_cells[cell] != 0 ) {
                continue;
            }
            sampled_cells[cell] = 1;
        }
        ranked.emplace_back( cost_grid.weight( source, cand ), cand );
    }
    const std::size_t max_scan = std::min<std::size_t>( ranked.size(), 48 );
    if( max_scan == 0 ) {
        return false;
    }
    std::partial_sort( ranked.begin(), ranked.begin() + max_scan, ranked.end(),
    []( const auto & a, const auto & b ) {
        return a.first < b.first;
    } );
    std::vector<point_om_omt> failed_dsts;
    std::size_t attempts = 0;
    for( std::size_t i = 0; i < max_scan && attempts < 8; ++i ) {
        const point_om_omt dst = ranked[i].second;
        if( std::any_of( failed_dsts.begin(), failed_dsts.end(), [&]( const point_om_omt & prev ) {
        return manhattan_dist( prev, dst ) < 6;
        } ) ) {
            continue;
        }
        ++attempts;
        const pf::directed_path<point_om_omt> path =
            om.lay_out_connection( network, source, dst, 0, false );
        if( path.nodes.empty() ) {
            failed_dsts.push_back( dst );
            continue;
        }
        om.build_connection( network, path, 0 );
        int merged = -1;
        for( const pf::directed_node<point_om_omt> &node : path.nodes ) {
            const point_om_omt p = node.pos;
            const oter_id id = om.ter( tripoint_om_omt( p, 0 ) );
            if( !network.has( id ) || id->is_water() || cost_grid.is_freeway( p ) ) {
                continue;
            }
            const int idx = p.y() * OMAPX + p.x();
            const int existing = uf.find( uf.comp[idx] );
            if( existing >= 0 ) {
                if( merged < 0 ) {
                    merged = existing;
                } else if( merged != existing ) {
                    uf.parent[existing] = merged;
                    uf.sizes[merged] += uf.sizes[existing];
                    uf.sizes[existing] = 0;
                }
            } else {
                if( merged < 0 ) {
                    merged = static_cast<int>( uf.sizes.size() );
                    uf.sizes.push_back( 0 );
                    uf.parent.push_back( merged );
                }
                uf.comp[idx] = merged;
                uf.sizes[merged]++;
                connect_targets.push_back( p );
            }
            for( const om_direction::type dir : om_direction::all ) {
                const int ncomp = uf.comp_of( p + om_direction::displace( dir ).raw() );
                if( ncomp >= 0 && ncomp != merged ) {
                    uf.parent[ncomp] = merged;
                    uf.sizes[merged] += uf.sizes[ncomp];
                    uf.sizes[ncomp] = 0;
                }
            }
        }
        return true;
    }
    return false;
}

void add_rural_entrance_shortcuts(
    overmap &om, const overmap_connection &connection, const tripoint_om_omt &entrance,
    const std::vector<point_om_omt> &roads, bool protect_highway, bool city_streets,
    const point_abs_omt &origin, bool must_be_unexplored, cube_direction initial_dir )
{
    std::vector<int> distance( OMAPX * OMAPY, -1 );
    std::vector<point_om_omt> pending{ entrance.xy() };
    distance[entrance.y() * OMAPX + entrance.x()] = 0;
    for( std::size_t cursor = 0; cursor < pending.size(); ++cursor ) {
        const point_om_omt p = pending[cursor];
        const int traveled = distance[p.y() * OMAPX + p.x()];
        const oter_id id = om.ter( tripoint_om_omt( p, 0 ) );
        if( traveled >= 96 || !id->is_linear() ) {
            continue;
        }
        for( const om_direction::type dir : om_direction::all ) {
            const point_om_omt next = p + om_direction::displace( dir ).raw();
            if( !overmap::inbounds( next ) || !om_lines::has_segment( id->get_line(), dir ) ) {
                continue;
            }
            const oter_id neighbor = om.ter( tripoint_om_omt( next, 0 ) );
            int &steps = distance[next.y() * OMAPX + next.x()];
            if( steps < 0 && connection.has( neighbor ) && neighbor->is_linear() &&
                om_lines::has_segment( neighbor->get_line(), om_direction::opposite( dir ) ) ) {
                steps = traveled + 1;
                pending.push_back( next );
            }
        }
    }
    std::vector<point_om_omt> failed_shortcuts;
    for( const point_om_omt &candidate : roads ) {
        const int direct = manhattan_dist( entrance.xy(), candidate );
        const int detour = distance[candidate.y() * OMAPX + candidate.x()];
        if( direct < 4 || direct > 16 || detour < 3 * direct ) {
            continue;
        }
        if( protect_highway &&
            om.cached_controlled_highway( origin + candidate.raw(), city_streets ) ) {
            continue;
        }
        if( std::any_of( failed_shortcuts.begin(), failed_shortcuts.end(),
        [&]( const point_om_omt & prev ) {
        return manhattan_dist( prev, candidate ) < 4;
        } ) ) {
            continue;
        }
        const pf::directed_path<point_om_omt> shortcut =
            om.lay_out_connection( connection, candidate, entrance.xy(), 0, must_be_unexplored );
        if( !shortcut.nodes.empty() && shortcut.nodes.size() < static_cast<std::size_t>( detour / 2 ) ) {
            om.build_connection( connection, shortcut, 0, initial_dir );
            break;
        }
        failed_shortcuts.push_back( candidate );
        if( failed_shortcuts.size() >= 4 ) {
            break;
        }
    }
}

} // namespace

void overmap::place_atlas_intercity_roads( const std::vector<north_america::road_cell>
        &atlas_streets )
{
    const overmap_connection &network = *settings->overmap_connection.inter_city_road_connection;
    const point_abs_omt origin = project_to<coords::omt>( pos() );
    const bool city_streets = settings->city_spec && settings->get_settings_city().city_size > 0;
    const bool protect_highway = settings->place_roads || settings->overmap_highway.has_value();
    const bool use_elevation = north_america::elevation_active( world() );
    const atlas_road_cost_grid cost_grid( *this, origin, 0, protect_highway, city_streets,
                                          use_elevation );
    const auto is_surface_road = [&]( point_om_omt p ) {
        if( !inbounds( p ) ) {
            return false;
        }
        const oter_id id = ter( tripoint_om_omt( p, 0 ) );
        return network.has( id ) && !id->is_water() && !cost_grid.is_freeway( p );
    };
    std::vector<point_om_omt> roads;
    std::vector<point_om_omt> ramp_tiles;
    for( int y = 0; y < OMAPY; ++y ) {
        for( int x = 0; x < OMAPX; ++x ) {
            const point_om_omt p( x, y );
            const north_america::road_cell &cell = atlas_streets[y * OMAPX + x];
            if( cell.connections && !cell.mapped_wide_connections && is_surface_road( p ) ) {
                roads.emplace_back( x, y );
            }
        }
    }
    for( const north_america::highway_ramp_outlet &outlet :
         north_america::highway_ramp_outlets( world(), origin, OMAPX, OMAPY, city_streets ) ) {
        const point local = outlet.tile.raw() - origin.raw();
        const point_om_omt p( local );
        const tripoint_om_omt tp( p, 0 );
        if( !inbounds( tp, 1 ) || ter( tp )->is_water() ||
            overmap_special_placements.count( tp ) || cost_grid.is_freeway( p ) ||
            !north_america::dry_road_site( world(), outlet.tile ) ) {
            continue;
        }
        ramp_tiles.push_back( p );
    }
    component_union_find uf( *this, network, cost_grid );
    std::vector<point_om_omt> connect_targets = roads;
    connect_targets.insert( connect_targets.end(), ramp_tiles.begin(), ramp_tiles.end() );
    if( !connect_targets.empty() ) {
        fallback_road_connection_point = *std::min_element(
                                             connect_targets.begin(), connect_targets.end(),
        []( const point_om_omt & a, const point_om_omt & b ) {
            const point_om_omt mid( OMAPX / 2, OMAPY / 2 );
            return manhattan_dist( mid, a ) < manhattan_dist( mid, b );
        } );
    }
    std::vector<point_om_omt> isolated_rural;
    for( const city &settlement : cities ) {
        if( north_america::in_urban_footprint( origin + settlement.pos.raw() ) ) {
            continue;
        }
        if( !connect_targets.empty() ) {
            if( !connect_to_nearest_road( *this, network, cost_grid, uf, settlement.pos,
                                          connect_targets, 0, connect_targets ) &&
                uf.comp_size_of( settlement.pos ) < 16 ) {
                isolated_rural.push_back( settlement.pos );
            }
        } else {
            isolated_rural.push_back( settlement.pos );
        }
    }
    if( !ramp_tiles.empty() ) {
        std::vector<point_om_omt> anchors;
        for( int y = 0; y < OMAPY; ++y ) {
            for( int x = 0; x < OMAPX; ++x ) {
                const point_om_omt p( x, y );
                if( is_surface_road( p ) && uf.comp_size_of( p ) >= 4 ) {
                    anchors.push_back( p );
                }
            }
        }
        for( const city &settlement : cities ) {
            if( !north_america::in_urban_footprint( origin + settlement.pos.raw() ) ) {
                anchors.push_back( settlement.pos );
            }
        }
        for( const point_om_omt &outlet : ramp_tiles ) {
            if( !north_america::in_urban_footprint( origin + outlet.raw() ) &&
                uf.comp_size_of( outlet ) < 4 &&
                connect_to_nearest_road( *this, network, cost_grid, uf, outlet, anchors, 88, anchors ) ) {
                anchors.push_back( outlet );
            }
        }
    }
    if( !roads.empty() ) {
        if( isolated_rural.size() >= 2 ) {
            connect_closest_points( isolated_rural, 0, network );
        }
        return;
    }
    if( isolated_rural.size() < 2 ) {
        if( !fallback_road_connection_point && !isolated_rural.empty() ) {
            fallback_road_connection_point = isolated_rural.front();
        }
        return;
    }
    connect_closest_points( isolated_rural, 0, network );
    if( !fallback_road_connection_point ) {
        fallback_road_connection_point = isolated_rural.front();
    }
}

bool overmap::build_atlas_rural_special_connection(
    const tripoint_om_omt &entrance, const overmap_connection &connection,
    bool must_be_unexplored, cube_direction initial_dir )
{
    if( !north_america::active( world() ) || entrance.z() != 0 ||
        connection.id != overmap_connection_local_road ||
        !inbounds( entrance ) ) {
        return false;
    }
    const bool protect_highway = settings->place_roads || settings->overmap_highway.has_value();
    const bool city_streets = settings->city_spec && settings->get_settings_city().city_size > 0;
    const point_abs_omt origin = project_to<coords::omt>( pos() );
    const point_abs_omt absolute = origin + entrance.xy().raw();
    if( north_america::in_urban_footprint( absolute ) ) {
        return false;
    }
    const std::vector<north_america::road_cell> mapped =
        north_america::road_network( world(), origin, OMAPX, OMAPY, false );
    std::vector<point_om_omt> roads;
    for( int y = 0; y < OMAPY; ++y ) {
        for( int x = 0; x < OMAPX; ++x ) {
            const point_om_omt p( x, y );
            const oter_id id = ter( tripoint_om_omt( p, 0 ) );
            if( p != entrance.xy() && connection.has( id ) && id->is_linear() &&
                !id->has_flag( oter_flags::bridge ) && !mapped[y * OMAPX + x].mapped_wide_connections ) {
                roads.push_back( p );
            }
        }
    }
    std::sort( roads.begin(), roads.end(), [&]( const point_om_omt & a, const point_om_omt & b ) {
        const int da = square_dist( entrance.xy(), a );
        const int db = square_dist( entrance.xy(), b );
        if( da != db ) {
            return da < db;
        }
        return a.y() != b.y() ? a.y() < b.y() : a.x() < b.x();
    } );
    std::vector<point_om_omt> failed_roads;
    std::size_t tries = 0;
    for( const point_om_omt &cand : roads ) {
        if( protect_highway &&
            cached_controlled_highway( origin + cand.raw(), city_streets ) ) {
            continue;
        }
        if( std::any_of( failed_roads.begin(), failed_roads.end(), [&]( const point_om_omt & prev ) {
        return manhattan_dist( prev, cand ) < 6;
        } ) ) {
            continue;
        }
        ++tries;
        const pf::directed_path<point_om_omt> access =
            lay_out_connection( connection, cand, entrance.xy(), 0, must_be_unexplored );
        if( access.nodes.empty() ) {
            failed_roads.push_back( cand );
            if( tries >= 6 ) {
                break;
            }
            continue;
        }
        build_connection( connection, access, 0, initial_dir );
        add_rural_entrance_shortcuts( *this, connection, entrance, roads, protect_highway,
                                      city_streets, origin, must_be_unexplored, initial_dir );
        return true;
    }
    return false;
}

void overmap::connect_atlas_closest_points( const std::vector<point_om_omt> &points, int z,
        const overmap_connection &connection )
{
    using edge = std::pair<float, std::pair<size_t, size_t>>;
    const bool use_elevation = north_america::elevation_active( world() );
    const bool city_streets = settings->city_spec && settings->get_settings_city().city_size > 0;
    const bool protect_highway = settings->place_roads || settings->overmap_highway.has_value();
    const point_abs_omt origin = project_to<coords::omt>( pos() );
    const atlas_road_cost_grid cost_grid( *this, origin, z, protect_highway, city_streets,
                                          use_elevation );
    std::vector<edge> edges;
    edges.reserve( points.size() * ( points.size() - 1 ) / 2 );
    for( size_t i = 0; i < points.size() - 1; ++i ) {
        for( size_t j = i + 1; j < points.size(); j++ ) {
            edges.push_back( { cost_grid.weight( points[i], points[j] ), { i, j } } );
        }
    }
    std::sort( edges.begin(), edges.end() );
    std::vector<int> subgraphs( points.size(), -1 );
    std::map<std::pair<int, int>, int> pair_failures;
    const auto group_id = [&]( size_t idx ) {
        return subgraphs[idx] >= 0 ? subgraphs[idx] : -static_cast<int>( idx ) - 1;
    };
    for( const edge &candidate : edges ) {
        const size_t i = candidate.second.first;
        const size_t j = candidate.second.second;
        const bool same_subgraph = subgraphs[i] >= 0 && subgraphs[i] == subgraphs[j];
        if( same_subgraph && !ccb::sim::random::chance( world(), 10 ) ) {
            continue;
        }
        const int ga = group_id( i );
        const int gb = group_id( j );
        const std::pair<int, int> pair_key = std::minmax( ga, gb );
        if( ga != gb ) {
            const auto fail_it = pair_failures.find( pair_key );
            if( fail_it != pair_failures.end() && fail_it->second >= 3 ) {
                continue;
            }
        }
        const pf::directed_path<point_om_omt> path =
            lay_out_connection( connection, points[i], points[j], z, false );
        if( path.nodes.empty() ) {
            if( ga != gb ) {
                pair_failures[pair_key]++;
            }
            continue;
        }
        build_connection( connection, path, z );
        if( subgraphs[i] < 0 && subgraphs[j] < 0 ) {
            subgraphs[i] = i;
            subgraphs[j] = i;
        } else if( subgraphs[i] < 0 ) {
            subgraphs[i] = subgraphs[j];
        } else if( subgraphs[j] < 0 ) {
            subgraphs[j] = subgraphs[i];
        } else if( subgraphs[i] != subgraphs[j] ) {
            const int dead_subtree = subgraphs[j];
            for( size_t k = 0; k < points.size(); k++ ) {
                if( subgraphs[k] == dead_subtree ) {
                    subgraphs[k] = subgraphs[i];
                }
            }
        }
    }
}

void overmap::reconcile_road_links( const std::vector<north_america::road_cell>
                                    *precomputed_streets )
{
    const bool atlas = north_america::active( world() );
    const bool mapped = settings->place_roads || settings->overmap_highway.has_value();
    const point_abs_omt origin = project_to<coords::omt>( pos() );
    std::vector<north_america::road_cell> owned_network;
    if( atlas && precomputed_streets == nullptr ) {
        owned_network = north_america::road_network( world(), origin, OMAPX, OMAPY );
    }
    const std::vector<north_america::road_cell> &network =
        precomputed_streets != nullptr ? *precomputed_streets : owned_network;
    const std::vector<unsigned char> freeways =
        atlas && mapped ?
        north_america::wide_highway_footprint( world(), origin, OMAPX, OMAPY, true, false ) :
        std::vector<unsigned char> {};
    const auto is_reconcilable_road = [&]( const tripoint_om_omt & pt, const oter_id & id ) {
        if( overmap_special_placements.count( pt ) || id->has_flag( oter_flags::bridge ) ) {
            return false;
        }
        if( !freeways.empty() && !network.empty() ) {
            const std::size_t idx = pt.y() * OMAPX + pt.x();
            if( freeways[idx] != 0 &&
                ( network[idx].lanes >= 4 || network[idx].mapped_wide_connections != 0 ) ) {
                return false;
            }
        }
        const oter_type_str_id type = id->get_type_id();
        return type == oter_type_road || type == oter_type_road_nesw_manhole;
    };
    for( int y = 0; y < OMAPY; ++y ) {
        for( int x = 0; x < OMAPX; ++x ) {
            const tripoint_om_omt p( x, y, 0 );
            const oter_id &id = ter( p );
            if( !is_reconcilable_road( p, id ) ) {
                continue;
            }
            const std::size_t links = id->get_type_id() == oter_type_road_nesw_manhole ?
                                      15 : id->get_line();
            for( const om_direction::type dir : om_direction::all ) {
                if( !om_lines::has_segment( links, dir ) ) {
                    continue;
                }
                const tripoint_om_omt np = p + om_direction::displace( dir );
                if( !inbounds( np ) ) {
                    continue;
                }
                const oter_id &nid = ter( np );
                if( nid->get_type_id() != oter_type_road || !is_reconcilable_road( np, nid ) ) {
                    continue;
                }
                const om_direction::type opp = om_direction::opposite( dir );
                const std::size_t nlinks = nid->get_line();
                if( !om_lines::has_segment( nlinks, opp ) ) {
                    ter_set( np, oter_type_road->get_linear( om_lines::set_segment( nlinks, opp ) ) );
                }
            }
        }
    }
}

namespace
{

bool entrance_already_on_road_network(
    const overmap &om, const overmap_connection &connection, const tripoint_om_omt &entrance )
{
    const oter_id start_id = om.ter( entrance );
    if( !connection.has( start_id ) || !start_id->is_linear() ) {
        return false;
    }
    constexpr int min_component_tiles = 6;
    std::vector<point_om_omt> queue{ entrance.xy() };
    std::vector<unsigned char> visited( OMAPX * OMAPY, 0 );
    visited[entrance.y() * OMAPX + entrance.x()] = 1;
    for( std::size_t head = 0; head < queue.size(); ++head ) {
        if( queue.size() >= min_component_tiles ) {
            return true;
        }
        const point_om_omt p = queue[head];
        const oter_id id = om.ter( tripoint_om_omt( p, 0 ) );
        if( !id->is_linear() ) {
            continue;
        }
        for( const om_direction::type dir : om_direction::all ) {
            if( !om_lines::has_segment( id->get_line(), dir ) ) {
                continue;
            }
            const point_om_omt next = p + om_direction::displace( dir ).raw();
            if( !overmap::inbounds( next ) ) {
                continue;
            }
            const int idx = next.y() * OMAPX + next.x();
            if( visited[idx] ) {
                continue;
            }
            const oter_id nid = om.ter( tripoint_om_omt( next, 0 ) );
            if( connection.has( nid ) && nid->is_linear() &&
                om_lines::has_segment( nid->get_line(), om_direction::opposite( dir ) ) ) {
                visited[idx] = 1;
                queue.push_back( next );
            }
        }
    }
    return false;
}

} // namespace

bool ccb::internal::overmap_connections::connect_atlas_urban_special(
    overmap &om, const tripoint_om_omt &entrance, const overmap_connection &connection,
    bool must_be_unexplored, cube_direction initial_dir )
{
    if( !north_america::active( om.world() ) || entrance.z() != 0 ||
        connection.id != overmap_connection_local_road || !overmap::inbounds( entrance ) ) {
        return false;
    }
    const point_abs_omt origin = project_to<coords::omt>( om.pos() );
    if( !north_america::in_urban_footprint( origin + entrance.xy().raw() ) ) {
        return false;
    }
    if( entrance_already_on_road_network( om, connection, entrance ) ) {
        return true;
    }
    const region_settings &settings = om.get_settings();
    const bool protect_highway = settings.place_roads || settings.overmap_highway.has_value();
    const bool city_streets = settings.city_spec && settings.get_settings_city().city_size > 0;
    std::vector<point_om_omt> failed_roads;
    std::size_t tries = 0;
    for( const point_om_omt &cand : closest_points_first( entrance.xy(), 24 ) ) {
        if( cand == entrance.xy() || !overmap::inbounds( cand ) ) {
            continue;
        }
        const oter_id id = om.ter( tripoint_om_omt( cand, 0 ) );
        if( !connection.has( id ) || !id->is_linear() || id->has_flag( oter_flags::bridge ) ) {
            continue;
        }
        if( protect_highway &&
            north_america::controlled_highway_at( om.world(), origin + cand.raw(), city_streets ) ) {
            continue;
        }
        if( north_america::road_network( om.world(), origin + cand.raw(), 1, 1, false )
            .front().mapped_wide_connections != 0 ) {
            continue;
        }
        if( std::any_of( failed_roads.begin(), failed_roads.end(), [&]( const point_om_omt & prev ) {
        return manhattan_dist( prev, cand ) < 4;
        } ) ) {
            continue;
        }
        ++tries;
        const pf::directed_path<point_om_omt> access =
            om.lay_out_connection( connection, cand, entrance.xy(), 0, must_be_unexplored );
        if( !access.nodes.empty() ) {
            om.build_connection( connection, access, 0, initial_dir );
            return true;
        }
        failed_roads.push_back( cand );
        if( tries >= 6 ) {
            break;
        }
    }
    return false;
}
