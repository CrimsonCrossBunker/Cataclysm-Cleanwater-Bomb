#include "domains/camp/camp_internal.h"

#include <cmath>
#include <string>
#include <unordered_set>
#include <vector>

#include "domains/systems/debug.h"
#include "domains/worldgen/mapgen_functions.h"
#include "domains/systems/mdarray.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/messages.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/cata_assert.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"

static const oter_type_str_id oter_type_field( "field" );
static const oter_type_str_id oter_type_forest( "forest" );
static const oter_type_str_id oter_type_forest_thick( "forest_thick" );
static const oter_type_str_id oter_type_forest_trail( "forest_trail" );
static const oter_type_str_id oter_type_forest_water( "forest_water" );
static const oter_type_str_id oter_type_road( "road" );

static const update_mapgen_id
update_mapgen_faction_expansion_salt_water_pipe_N( "faction_expansion_salt_water_pipe_N" );
static const update_mapgen_id
update_mapgen_faction_expansion_salt_water_pipe_NE( "faction_expansion_salt_water_pipe_NE" );
static const update_mapgen_id
update_mapgen_faction_expansion_salt_water_pipe_swamp_N( "faction_expansion_salt_water_pipe_swamp_N" );
static const update_mapgen_id
update_mapgen_faction_expansion_salt_water_pipe_swamp_NE( "faction_expansion_salt_water_pipe_swamp_NE" );

using namespace ccb::internal::camp_split;

static const double diagonal_salt_pipe_cost = std::sqrt( 2.0 );
static const double salt_pipe_legal = 0.0;
static const double salt_pipe_illegal = -0.1;
static const double salt_pipe_swamp = -0.2;
static constexpr size_t path_map_size = 2 * max_salt_water_pipe_distance + 1;
using PathMap = cata::mdarray<double, point, path_map_size, path_map_size>;

//  The logic discourages diagonal connections when there are horizontal ones
//  of the same number of tiles, as the original approach resulted in rather
//  odd paths. At the time of this writing there is no corresponding
//  construction cost difference, though, as that doesn't match with the fixed
//  recipe approach taken.
static point_rel_omt check_salt_pipe_neighbors( PathMap &path_map, point_rel_omt pt )
{
    point_rel_omt found = point_rel_omt::invalid;
    double lowest_found = -10000.0;
    double cost;

    for( int i = -1; i <= 1; i++ ) {
        for( int k = -1; k <= 1; k++ ) {
            if( pt.x() + i > -max_salt_water_pipe_distance &&
                pt.x() + i < max_salt_water_pipe_distance &&
                pt.y() + k > -max_salt_water_pipe_distance &&
                pt.y() + k < max_salt_water_pipe_distance ) {
                if( i != 0 && k != 0 ) {
                    cost = diagonal_salt_pipe_cost;
                } else {
                    cost = 1.0;
                }

                if( path_map[max_salt_water_pipe_distance + pt.x() + i][max_salt_water_pipe_distance + pt.y() + k]
                    ==
                    salt_pipe_legal ||
                    ( path_map[max_salt_water_pipe_distance + pt.x() + i][max_salt_water_pipe_distance + pt.y() + k] >
                      0.0 &&
                      path_map[max_salt_water_pipe_distance + pt.x() + i][max_salt_water_pipe_distance + pt.y() + k] >
                      path_map[max_salt_water_pipe_distance + pt.x()][max_salt_water_pipe_distance + pt.y()] + cost ) ) {
                    path_map[max_salt_water_pipe_distance + pt.x() + i][max_salt_water_pipe_distance + pt.y() + k] =
                        path_map[max_salt_water_pipe_distance + pt.x()][max_salt_water_pipe_distance + pt.y()] + cost;

                } else if( path_map[max_salt_water_pipe_distance + pt.x() + i][max_salt_water_pipe_distance + pt.y()
                        +
                        k] <=
                           salt_pipe_swamp ) {
                    if( path_map[max_salt_water_pipe_distance + pt.x() + i][max_salt_water_pipe_distance + pt.y() + k]
                        ==
                        salt_pipe_swamp ||
                        path_map[max_salt_water_pipe_distance + pt.x() + i][max_salt_water_pipe_distance + pt.y() + k] < -
                        ( path_map[max_salt_water_pipe_distance + pt.x()][max_salt_water_pipe_distance + pt.y()] +
                          cost ) ) {
                        path_map[max_salt_water_pipe_distance + pt.x() + i][max_salt_water_pipe_distance + pt.y() + k] = -
                            ( path_map[max_salt_water_pipe_distance + pt.x()][max_salt_water_pipe_distance + pt.y()] + cost );

                        if( path_map[max_salt_water_pipe_distance + pt.x() + i][max_salt_water_pipe_distance + pt.y() + k] >
                            lowest_found ) {
                            lowest_found = path_map[max_salt_water_pipe_distance + pt.x() + i][max_salt_water_pipe_distance +
                                pt.y()
                                + k];
                            found = pt + point( i, k );
                        }
                    }
                }
            }
        }
    }
    return found;
}


//  Defines the direction of a tile adjacent to an expansion to which the expansion should make a connection.
//  Support operation for the salt water pipe functionality, but might be used if some other functionality
//  has a use for it.
//  The operation (ab)uses the conditional rotation/mirror flags of a recipe that uses a blueprint that isn't
//  actually going to be used as a blueprint for something constructed in the expansion itself to determine
//  the direction of the tile to connect to.
static point_rel_omt connection_direction_of(
    const ccb::sim::WorldRuntime *const world, const point_rel_omt &dir, const recipe &making );

point_rel_omt connection_direction_of(
    const ccb::sim::WorldRuntime *const world, const point_rel_omt &dir, const recipe &making )
{
    point_rel_omt connection_dir = point_rel_omt::north;
    const std::string suffix = base_camps::all_directions.at( dir ).id.substr( 1,
        base_camps::all_directions.at( dir ).id.length() - 2 );
    int count = 0;

    if( making.has_flag( "MAP_ROTATE_90_IF_" + suffix ) ) {
        connection_dir = point_rel_omt::east;
        count++;
    }
    if( making.has_flag( "MAP_ROTATE_180_IF_" + suffix ) ) {
        connection_dir = point_rel_omt::south;
        count++;
    }
    if( making.has_flag( "MAP_ROTATE_270_IF_" + suffix ) ) {
        connection_dir = point_rel_omt::west;
        count++;
    }
    if( count > 1 ) {
        ccb::sim::messages::push(
            world, m_info, "%s",
            _( "Bug, Incorrect recipe: More than one rotation per orientation isn't valid" ) );
        return point_rel_omt::invalid;
    }

    if( making.has_flag( "MAP_MIRROR_HORIZONTAL_IF_" + suffix ) ) {
        connection_dir.x() = -connection_dir.x();
    }
    if( making.has_flag( "MAP_MIRROR_VERTICALL_IF_" + suffix ) ) {
        connection_dir.y() = -connection_dir.y();
    }

    return connection_dir;
}


bool basecamp::common_salt_water_pipe_construction(
    const mission_id &miss_id, expansion_salt_water_pipe *pipe, int segment_number )
{
    const recipe &making = recipe_id(
                               miss_id.parameters ).obj(); //  Actually a template recipe that we'll rotate and mirror as required.
    int remaining_segments = pipe->segments.size() - 1;

    if( segment_number == 0 ) {
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    world(),
                    ccb::protocol::ChoiceSpec::confirm(
                        "basecamp::common_salt_water_pipe_construction",
                        string_format( _( "Number of additional sessions required: %i" ),
                                       remaining_segments ) ) );
        if( ans == nullptr || ans->cancelled || !ans->confirmed ) {
            return false;
        }
    }

    mapgen_arguments arg;  //  Created with a default value.
    basecamp_action_components components( making, arg, 1, *this );
    if( !components.choose_components() ) {
        return false;
    }

    comp_list comp;

    if( segment_number == 0 ) {
        comp = start_multi_mission( miss_id, true,
                                    _( "Start constructing salt water pipes…" ),
                                    making.required_skills );
        if( comp.empty() ) {
            return false;
        }

        point_rel_omt connection_dir = pipe->connection_direction;
        const int segment_number = 0;

        point_rel_omt next_construction_direction;

        if( segment_number == pipe->segments.size() - 1 ) {
            next_construction_direction = { -connection_dir.x(), -connection_dir.y()};
        } else {
            next_construction_direction = { pipe->segments[segment_number + 1].point.x() - pipe->segments[segment_number].point.x(),
                                            pipe->segments[segment_number + 1].point.y() - pipe->segments[segment_number].point.y()
                                          };
        }

        bool orthogonal = true;
        bool mirror_horizontal = false;
        bool mirror_vertical = false;
        int rotation = 0;

        salt_water_pipe_orientation_adjustment( next_construction_direction, orthogonal, mirror_vertical,
                                                mirror_horizontal, rotation );

        if( orthogonal ) {
            apply_construction_marker( world(), update_mapgen_faction_expansion_salt_water_pipe_swamp_N,
                                       pipe->segments[segment_number].point,
                                       miss_id.mapgen_args, mirror_horizontal,
                                       mirror_vertical, rotation, true );
        } else {
            apply_construction_marker( world(), update_mapgen_faction_expansion_salt_water_pipe_swamp_NE,
                                       pipe->segments[segment_number].point,
                                       miss_id.mapgen_args, mirror_horizontal,
                                       mirror_vertical, rotation, true );
        }

    } else {
        comp = start_multi_mission( miss_id, true,
                                    _( "Continue constructing salt water pipes…" ),
                                    making.required_skills );
        if( comp.empty() ) {
            return false;
        }

        point_rel_omt connection_dir = pipe->connection_direction;

        const point_rel_omt previous_construction_direction = { pipe->segments[segment_number - 1].point.x() - pipe->segments[segment_number].point.x(),
                                                                pipe->segments[segment_number - 1].point.y() - pipe->segments[segment_number].point.y()
                                                              };

        point_rel_omt next_construction_direction;

        if( segment_number == static_cast<int>( pipe->segments.size() - 1 ) ) {
            next_construction_direction = { -connection_dir.x(), -connection_dir.y()};
        } else {
            next_construction_direction = { pipe->segments[segment_number + 1].point.x() - pipe->segments[segment_number].point.x(),
                                            pipe->segments[segment_number + 1].point.y() - pipe->segments[segment_number].point.y()
                                          };
        }

        bool orthogonal = true;
        bool mirror_horizontal = false;
        bool mirror_vertical = false;
        int rotation = 0;

        salt_water_pipe_orientation_adjustment( previous_construction_direction, orthogonal,
                                                mirror_vertical, mirror_horizontal, rotation );

        if( orthogonal ) {
            apply_construction_marker(
                world(), update_mapgen_faction_expansion_salt_water_pipe_N,
                pipe->segments[segment_number].point,
                miss_id.mapgen_args, mirror_horizontal,
                mirror_vertical, rotation, true );
        } else {
            apply_construction_marker(
                world(), update_mapgen_faction_expansion_salt_water_pipe_NE,
                pipe->segments[segment_number].point,
                miss_id.mapgen_args, mirror_horizontal,
                mirror_vertical, rotation, true );
        }

        salt_water_pipe_orientation_adjustment( next_construction_direction, orthogonal, mirror_vertical,
                                                mirror_horizontal, rotation );

        if( orthogonal ) {
            apply_construction_marker(
                world(), update_mapgen_faction_expansion_salt_water_pipe_N,
                pipe->segments[segment_number].point,
                miss_id.mapgen_args, mirror_horizontal,
                mirror_vertical, rotation, true );
        } else {
            apply_construction_marker(
                world(), update_mapgen_faction_expansion_salt_water_pipe_NE,
                pipe->segments[segment_number].point,
                miss_id.mapgen_args, mirror_horizontal,
                mirror_vertical, rotation, true );
        }
    }

    if( !comp.empty() ) {
        components.consume_components();
        update_in_progress( miss_id.parameters, miss_id.dir.value() );  // Dir will always have a value
        pipe->segments[segment_number].started = true;
    }

    return !comp.empty();
}

namespace
{

void populate_salt_pipe_path_map(
    PathMap &path_map, const tripoint_abs_omt &omt_pos,
    const point_rel_omt &dir, const point_rel_omt &connection_dir,
    const ccb::sim::WorldRuntime *const world )
{
    const oter_type_str_id &allowed_start_location = oter_type_forest_water;
    const std::unordered_set<oter_type_str_id> allowed_locations = {
        oter_type_forest, oter_type_forest_thick, oter_type_forest_trail,
        oter_type_field, oter_type_road
    };
    cata_assert( world != nullptr && world->overmaps() != nullptr );
    overmapbuffer &omb = *world->overmaps();
    for( int i = -max_salt_water_pipe_distance; i <= max_salt_water_pipe_distance; i++ ) {
        for( int k = -max_salt_water_pipe_distance; k <= max_salt_water_pipe_distance; k++ ) {
            tripoint_abs_omt tile = tripoint_abs_omt( omt_pos.x() + dir.x() + connection_dir.x() + i,
                omt_pos.y() + dir.y() + connection_dir.y() + k, omt_pos.z() );
            const oter_type_str_id &omt_ref = omb.ter( tile )->get_type_id();
            if( allowed_locations.find( omt_ref ) != allowed_locations.end() ) {
                path_map[max_salt_water_pipe_distance + i][max_salt_water_pipe_distance + k] = salt_pipe_legal;
            } else if( omt_ref == allowed_start_location ) {
                path_map[max_salt_water_pipe_distance + i][max_salt_water_pipe_distance + k] = salt_pipe_swamp;
            } else {
                path_map[max_salt_water_pipe_distance + i][max_salt_water_pipe_distance + k] = salt_pipe_illegal;
            }
            // if this is an expansion tile, forbid it. Only allocated ones have their type changed.
            if( i >= -dir.x() - connection_dir.x() - 1 && i <= -dir.x() - connection_dir.x() + 1 &&
                k >= -dir.y() - connection_dir.y() - 1 && k <= -dir.y() - connection_dir.y() + 1 ) {
                path_map[max_salt_water_pipe_distance + i][max_salt_water_pipe_distance + k] = salt_pipe_illegal;
            }
        }
    }
}

bool find_salt_pipe_destination( PathMap &path_map, point_rel_omt &destination )
{
    double destination_cost = -10000.0;
    bool path_found = false;
    if( path_map[max_salt_water_pipe_distance][max_salt_water_pipe_distance] ==
        salt_pipe_swamp ) { // The connection_dir tile is a swamp tile
        destination = point_rel_omt::zero;
        return true;
    }
    path_map[max_salt_water_pipe_distance][max_salt_water_pipe_distance] =
        1.0; // Always an orthogonal connection to the connection tile.
    for( int distance = 1; distance <= max_salt_water_pipe_length; distance++ ) {
        int dist = distance > max_salt_water_pipe_distance ? max_salt_water_pipe_distance : distance;
        for( int i = -dist; i <= dist; i++ ) { // No path that can be extended can reach further than dist.
            for( int k = -dist; k <= dist; k++ ) {
                if( path_map[max_salt_water_pipe_distance + i][max_salt_water_pipe_distance + k] > 0.0 ) {
                    point_rel_omt temp = check_salt_pipe_neighbors( path_map, { i, k } );
                    if( !temp.is_invalid() ) {
                        const double cand_cost =
                            path_map[max_salt_water_pipe_distance + temp.x()][max_salt_water_pipe_distance + temp.y()];
                        if( cand_cost > destination_cost ) {
                            destination_cost = cand_cost;
                            destination = temp;
                            path_found = true;
                        }
                    }
                }
            }
        }
    }
    return path_found;
}

void trace_salt_pipe_segments(
    PathMap &path_map, const tripoint_abs_omt &omt_pos, const point_rel_omt &dir,
    const point_rel_omt &connection_dir, point_rel_omt destination,
    expansion_salt_water_pipe &pipe )
{
    point_rel_omt candidate;
    // Flip the sign of the starting swamp tile to fit the logic expecting positive values
    // rather than check that it isn't the first one every time.
    path_map[max_salt_water_pipe_distance + destination.x()][max_salt_water_pipe_distance +
            destination.y()] =
                -path_map[max_salt_water_pipe_distance + destination.x()][max_salt_water_pipe_distance +
                        destination.y()];

    while( destination != point_rel_omt::zero ) {
        pipe.segments.push_back( {
            tripoint_abs_omt( omt_pos.x() + dir.x() + connection_dir.x() + destination.x(),
                              omt_pos.y() + dir.y() + connection_dir.y() + destination.y(),
                              omt_pos.z() ),
            false, false
        } );
        bool step_found = false;
        for( int i = -1; i <= 1; i++ ) {
            for( int k = -1; k <= 1; k++ ) {
                if( destination.x() + i > -max_salt_water_pipe_distance &&
                    destination.x() + i < max_salt_water_pipe_distance &&
                    destination.y() + k > -max_salt_water_pipe_distance &&
                    destination.y() + k < max_salt_water_pipe_distance ) {
                    const double neighbor_val =
                        path_map[max_salt_water_pipe_distance + destination.x() + i][max_salt_water_pipe_distance +
                                destination.y() + k];
                    const double dest_val =
                        path_map[max_salt_water_pipe_distance + destination.x()][max_salt_water_pipe_distance +
                                destination.y()];
                    if( neighbor_val > 0.0 && neighbor_val < dest_val ) {
                        if( step_found ) {
                            if( path_map[max_salt_water_pipe_distance + candidate.x()][max_salt_water_pipe_distance +
                                    candidate.y()] > neighbor_val ) {
                                candidate = destination + point( i, k );
                            }
                        } else {
                            candidate = destination + point( i, k );
                            step_found = true;
                        }
                    }
                }
            }
        }
        destination = candidate;
    }

    pipe.segments.push_back( {
        tripoint_abs_omt( omt_pos.x() + dir.x() + connection_dir.x(),
                          omt_pos.y() + dir.y() + connection_dir.y(), omt_pos.z() ),
        false, false
    } );
}

} // namespace

void basecamp::start_salt_water_pipe( const mission_id &miss_id )
{
    const point_rel_omt dir = miss_id.dir.value(); // Will always have a value
    const recipe &making = recipe_id( miss_id.parameters ).obj();
    point_rel_omt connection_dir = connection_direction_of( world(), dir, making );

    if( connection_dir.is_invalid() ) {
        return;
    }

    for( expansion_salt_water_pipe *element : salt_water_pipes ) {
        if( element->expansion == dir ) {
            if( element->segments[0].finished ) {
                debugmsg( "Trying to start construction of a salt water pipe that's already been constructed" );
            }
            // Assume we've started the construction but it has been cancelled.
            return;
        }
    }

    PathMap path_map;
    populate_salt_pipe_path_map( path_map, omt_pos, dir, connection_dir, world() );

    if( path_map[max_salt_water_pipe_distance][max_salt_water_pipe_distance] == salt_pipe_illegal ) {
        auto e = expansions.find( dir );
        basecamp::update_provides( miss_id.parameters, e->second );

        ccb::sim::messages::push(
            world(), m_info, "%s",
            _( "This functionality cannot be constructed as the tile directly adjacent to "
               "this expansion is not of a type a pipe can be constructed through.  Supported "
               "terrain is forest, field, road, and swamp.  This recipe will now be "
               "removed from the set of available recipes and won't show up again." ) );
        return;
    }

    point_rel_omt destination;
    if( !find_salt_pipe_destination( path_map, destination ) ) {
        auto e = expansions.find( dir );
        basecamp::update_provides( miss_id.parameters, e->second );

        ccb::sim::messages::push(
            world(), m_info, "%s",
            _( "This functionality cannot be constructed as no valid path to a swamp has "
               "been found with a maximum length (20 tiles) at a maximum range of 10 tiles.  "
               "Supported terrain is forest, field, and road.  This recipe will now be "
               "removed from the set of available recipes and won't show up again." ) );
        return;
    }

    expansion_salt_water_pipe *pipe = new expansion_salt_water_pipe;
    pipe->expansion = dir;
    pipe->connection_direction = connection_dir;
    trace_salt_pipe_segments( path_map, omt_pos, dir, connection_dir, destination, *pipe );

    if( common_salt_water_pipe_construction( miss_id, pipe, 0 ) ) {
        pipe->segments[0].started = true;
        salt_water_pipes.push_back( pipe );

        // Provide "salt_water_pipe_*_scheduled" for all the segments needed.
        auto e = expansions.find( dir );
        for( size_t i = 1; i < pipe->segments.size(); i++ ) {
            std::string token = salt_water_pipe_string_base;
            token += std::to_string( i );
            token += salt_water_pipe_string_suffix;
            if( e->second.provides.find( token ) == e->second.provides.end() ) {
                e->second.provides[token] = 0;
            }
            e->second.provides[token]++;
        }
    } else {
        delete pipe;
    }
}

void basecamp::continue_salt_water_pipe( const mission_id &miss_id )
{
    const point_rel_omt dir = miss_id.dir.value();  //  Dir will always have a value
    const recipe &making = recipe_id( miss_id.parameters ).obj();

    expansion_salt_water_pipe *pipe = nullptr;

    bool pipe_is_new = true;
    for( expansion_salt_water_pipe *element : salt_water_pipes ) {
        if( element->expansion == dir ) {
            pipe = element;
            pipe_is_new = false;
            break;
        }
    }

    if( pipe_is_new ) {
        debugmsg( "Trying to continue construction of a salt water pipe that isn't in progress" );
        return;
    }

    const int segment_number = salt_water_pipe_segment_of( making );

    if( segment_number == -1 ) {
        return;
    }

    if( pipe->segments[segment_number].finished ) {
        debugmsg( "Trying to construct a segment that's already constructed" );
        return;
    }

    common_salt_water_pipe_construction( miss_id, pipe, segment_number );
}

