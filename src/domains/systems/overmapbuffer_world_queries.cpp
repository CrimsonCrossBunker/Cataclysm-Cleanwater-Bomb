#include "domains/systems/overmapbuffer.h"

#include "domains/map/map_scale_constants.h"
#include "domains/creatures/monster_uid.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <map>
#include <optional>
#include <string>

#include "domains/camp/basecamp.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_id.h"
#include "domains/worldgen/city.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/map/line.h"
#include "domains/systems/mapgendata.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/systems/mod_manager.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/mtype.h"
#include "domains/npc/npc_lifetime.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_connection.h"
#include "domains/systems/path_info.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/game/world_ops.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/text.h"
#include "domains/systems/translations.h"
#include "domains/game/worldfactory.h"
#include "sim/prompts/vehicle_map_prompt_port.h"

enum class ot_match_type : int;
#include "domains/systems/overmapbuffer_internal.h"
#include "domains/npc/npc.h"

using ccb::internal::overmapbuffer_split::omt_to_sm_copy;

std::vector<shared_ptr_fast<npc>> overmapbuffer::get_npcs_near_player( int radius )
{
    ccb::sim::WorldRuntime *const wr = world();
    cata_assert( wr != nullptr && wr->primary_character() != nullptr );
    const Character &player_character = wr->player();
    return get_npcs_near( player_character.pos_abs_sm(), radius );
}

std::vector<overmap *> overmapbuffer::get_overmaps_near( const tripoint_abs_sm &location,
        const int radius )
{
    return get_overmaps_near( location.xy(), radius );
}

std::vector<overmap *> overmapbuffer::get_overmaps_near( const point_abs_sm &p,
        const int radius )
{
    // Grab the corners of a square around the target location at distance radius.
    // Convert to overmap coordinates and iterate from the minimum to the maximum.
    const point_abs_om start = project_to<coords::om>( p + point( -radius, -radius ) );
    const point_abs_om end = project_to<coords::om>( p + point( radius, radius ) );
    const point_rel_om offset = end - start;
    const size_t total_candidates =
        static_cast<size_t>( offset.x() + 1 ) * static_cast<size_t>( offset.y() + 1 );

    std::vector<point_abs_om> candidates;
    candidates.reserve( total_candidates );
    for( int x = start.x(); x <= end.x(); ++x ) {
        for( int y = start.y(); y <= end.y(); ++y ) {
            candidates.emplace_back( x, y );
        }
    }
    if( candidates.size() >= 2U ) {
        preload_existing_overmaps_batch( candidates );
    }
    on_out_of_scope clear_preloaded( [this]() {
        clear_preloaded_overmaps();
    } );

    std::vector<overmap *> result;
    result.reserve( total_candidates );
    for( const point_abs_om &om_pos : candidates ) {
        if( overmap *existing_om = get_existing( om_pos ) ) {
            result.emplace_back( existing_om );
        }
    }

    // Sort the resulting overmaps so that the closest ones are first.
    const point_abs_om center = project_to<coords::om>( p );
    std::sort( result.begin(), result.end(), [&center]( const overmap * lhs,
    const overmap * rhs ) {
        return trig_dist( center, lhs->pos() ) < trig_dist( center, rhs->pos() );
    } );

    return result;
}

std::vector<shared_ptr_fast<npc>> overmapbuffer::get_companion_mission_npcs( int range )
{
    std::vector<shared_ptr_fast<npc>> available;
    // TODO: this is an arbitrary radius, replace with something sane.
    for( const auto &guy : get_npcs_near_player( range ) ) {
        if( guy->has_companion_mission() ) {
            available.push_back( guy );
        }
    }
    return available;
}

std::vector<shared_ptr_fast<npc>> overmapbuffer::get_npcs_near( const tripoint_abs_sm &p,
                               int radius )
{
    std::vector<shared_ptr_fast<npc>> result;
    for( overmap *&it : get_overmaps_near( p.xy(), radius ) ) {
        auto temp = it->get_npcs( [&]( const npc & guy ) {
            // Global position of NPC, in submap coordinates
            const tripoint_abs_sm pos = guy.pos_abs_sm();
            return square_dist( p.xy(), pos.xy() ) <= radius;
        } );
        result.insert( result.end(), temp.begin(), temp.end() );
    }
    return result;
}

std::vector<shared_ptr_fast<npc>> overmapbuffer::get_npcs_near_omt( const tripoint_abs_omt &p,
                               int radius )
{
    std::vector<shared_ptr_fast<npc>> result;
    for( overmap *&it : get_overmaps_near( project_to<coords::sm>( p.xy() ), radius ) ) {
        auto temp = it->get_npcs( [&]( const npc & guy ) {
            // Global position of NPC, in submap coordinates
            tripoint_abs_omt pos = guy.pos_abs_omt();
            return square_dist( p.xy(), pos.xy() ) <= radius;
        } );
        result.insert( result.end(), temp.begin(), temp.end() );
    }
    return result;
}

static radio_tower_reference create_radio_tower_reference( const overmap &om, radio_tower &t,
        const tripoint_abs_sm &center )
{
    // global submap coordinates, same as center is
    const point_abs_sm pos = project_combine( om.pos(), t.pos );
    const int strength = t.strength - rl_dist( tripoint_abs_sm( pos, 0 ), center );
    return radio_tower_reference{ &t, pos, strength };
}

radio_tower_reference overmapbuffer::find_radio_station( const int frequency )
{
    ccb::sim::WorldRuntime *const wr = world();
    cata_assert( wr != nullptr && wr->primary_character() != nullptr );
    const Character &player_character = wr->player();
    const tripoint_abs_sm center = player_character.pos_abs_sm();
    for( overmap *&om : get_overmaps_near( center, RADIO_MAX_STRENGTH ) ) {
        for( radio_tower &tower : om->radios ) {
            const radio_tower_reference rref = create_radio_tower_reference( *om, tower, center );
            if( rref.signal_strength > 0 && tower.frequency == frequency ) {
                return rref;
            }
        }
    }
    return radio_tower_reference{ nullptr, point_abs_sm(), 0 };
}

std::vector<radio_tower_reference> overmapbuffer::find_all_radio_stations()
{
    std::vector<radio_tower_reference> result;
    ccb::sim::WorldRuntime *const wr = world();
    cata_assert( wr != nullptr && wr->primary_character() != nullptr );
    const Character &player_character = wr->player();
    const tripoint_abs_sm center = player_character.pos_abs_sm();
    // perceived signal strength is distance (in submaps) - signal strength, so towers
    // further than RADIO_MAX_STRENGTH submaps away can never be received at all.
    const int radius = RADIO_MAX_STRENGTH;
    for( overmap *&om : get_overmaps_near( center, radius ) ) {
        for( radio_tower &tower : om->radios ) {
            const radio_tower_reference rref = create_radio_tower_reference( *om, tower, center );
            if( rref.signal_strength > 0 ) {
                result.push_back( rref );
            }
        }
    }
    return result;
}

std::vector<camp_reference> overmapbuffer::get_camps_near( const tripoint_abs_sm &location,
        int radius )
{
    std::vector<camp_reference> result;
    for( overmap *om : get_overmaps_near( location, radius ) ) {
        for( const std::pair<const point_abs_omt, basecamp> &camp : om->get_camps() ) {
            const tripoint_abs_omt camp_pt = camp.second.camp_omt_pos();
            const tripoint_abs_sm camp_sm = project_to<coords::sm>( camp_pt );
            const int distance = rl_dist( camp_sm, location );
            if( distance <= radius ) {
                //This is very ugly but camp.second is const and camps should be private and the overmap can't pass back a camp_reference as it would be a circular include
                result.push_back( camp_reference{ om->find_camp( camp_pt.xy() ).value(), camp_sm, distance } );
            }
        }
    }
    std::sort( result.begin(), result.end(), []( const camp_reference & lhs,
    const camp_reference & rhs ) {
        return lhs.get_distance_from_bounds() < rhs.get_distance_from_bounds();
    } );
    return result;
}

std::vector<shared_ptr_fast<npc>> overmapbuffer::get_overmap_npcs()
{
    std::vector<shared_ptr_fast<npc>> result;
    for( auto &om : overmaps ) {
        const overmap &overmap = *om.second;
        for( const auto &guy : overmap.npcs ) {
            result.push_back( guy );
        }
    }
    return result;
}

std::vector<city_reference> overmapbuffer::get_cities_near( const tripoint_abs_sm &location,
        int radius )
{
    std::vector<city_reference> result;

    for( overmap *om : get_overmaps_near( location, radius ) ) {
        result.reserve( result.size() + om->cities.size() );
        std::transform( om->cities.begin(), om->cities.end(), std::back_inserter( result ),
        [&]( city & element ) {
            const auto rel_pos_city = project_to<coords::sm>( element.pos );
            const tripoint_abs_sm abs_pos_city =
                tripoint_abs_sm( project_combine( om->pos(), rel_pos_city ), 0 );
            const int distance = rl_dist( abs_pos_city, location );

            return city_reference{ &element, abs_pos_city, distance };
        } );
    }

    std::sort( result.begin(), result.end(), []( const city_reference & lhs,
    const city_reference & rhs ) {
        return lhs.get_distance_from_bounds() < rhs.get_distance_from_bounds();
    } );

    return result;
}

city_reference overmapbuffer::closest_city( const tripoint_abs_sm &center )
{
    const auto cities = get_cities_near( center, omt_to_sm_copy( OMAPX ) );

    if( !cities.empty() ) {
        return cities.front();
    }

    return city_reference::invalid;
}

city_reference overmapbuffer::closest_known_city( const tripoint_abs_sm &center )
{
    const auto cities = get_cities_near( center, omt_to_sm_copy( OMAPX ) );
    const auto it = std::find_if( cities.begin(), cities.end(),
    [this]( const city_reference & elem ) {
        const tripoint_abs_omt p = project_to<coords::omt>( elem.abs_sm_pos );
        return seen_more_than( p, om_vision_level::outlines );
    } );

    if( it != cities.end() ) {
        return *it;
    }

    return city_reference::invalid;
}

void overmap_feature_grid::clear()
{
    grid_origin = point_abs_om::invalid;
    feature_grid.clear();
}

void overmap_feature_grid::set_grid_origin( const point_abs_om &p )
{
    grid_origin = p;
}

point_abs_om overmap_feature_grid::get_grid_origin() const
{
    return grid_origin;
}

std::vector<overmap_feature_grid_node>
overmap_feature_grid::find_grid_adjacent_features( const point_abs_om &generated_om_pos )
{
    const int c_separation = column_separation;
    const int r_separation = row_separation;

    //generate adjacent intersection points
    std::vector<overmap_feature_grid_node> adjacent_features;
    for( const point &cardinal : four_adjacent_offsets ) {
        const point_abs_om p( generated_om_pos.x() + cardinal.x * c_separation,
                              generated_om_pos.y() + cardinal.y * r_separation );
        if( !feature_point_exists( p ) ) {
            generate_feature_point( p );
        }
        adjacent_features.emplace_back( get_feature_point( p ) );
    }

    //store adjacencies in calling intersection point
    overmap_feature_grid_node this_feature = get_feature_point( generated_om_pos );
    const int adjacencies = four_adjacent_offsets.size();
    for( int i = 0; i < adjacencies; i++ ) {
        if( this_feature.get_adjacent_pos( i ).is_invalid() ) {
            this_feature.set_adjacent_pos( adjacent_features[i].get_grid_pos(), i );
        }
    }
    set_feature_point( generated_om_pos, this_feature );

    return adjacent_features;
}

void overmap_feature_grid::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "overmap_highway_offset", grid_origin );
    out.member( "overmap_highway_intersections", feature_grid );
    out.end_object();
}
void overmap_feature_grid::deserialize( const JsonObject &obj )
{
    if( world_.get() != nullptr ) {
        obj.bind_world( world_.get() );
    }
    obj.read( "overmap_highway_offset", grid_origin );
    obj.read( "overmap_highway_intersections", feature_grid );
}

int overmapbuffer::get_unique_special_count( const overmap_special_id &id )
{
    return global_state.unique_special_count[id];
}

int overmapbuffer::get_overmap_count() const
{
    return global_state.overmap_count;
}

int overmapbuffer::get_major_river_count() const
{
    return global_state.major_river_count;
}

void overmapbuffer::inc_major_river_count()
{
    global_state.major_river_count++;
    worldgen_state_gen_++;
}

unique_special_deck_state &overmapbuffer::get_deck_state(
    const overmap_special_id &id, int successes, int deck_size )
{
    worldgen_state_gen_++;
    auto [it, inserted] = global_state.unique_special_decks.try_emplace( id );
    unique_special_deck_state &deck = it->second;
    // Reset if: new entry, constraints changed (mod update), or saved
    // state has invalid invariants (corrupt save, manual edit, etc.).
    if( inserted || deck.successes != successes || deck.deck_size != deck_size ||
        deck.cards_remain <= 0 || deck.successes_remain > deck.cards_remain ||
        deck.successes_remain > successes || deck.to_place < 0 ) {
        deck.successes = successes;
        deck.deck_size = deck_size;
        deck.successes_remain = successes;
        deck.cards_remain = deck_size;
        if( inserted ) {
            deck.to_place = 0;
        }
        // On constraint change, keep to_place -- those draws already happened.
    }
    return deck;
}

void overmapbuffer::consume_deck_placement( const overmap_special_id &id )
{
    worldgen_state_gen_++;
    auto it = global_state.unique_special_decks.find( id );
    if( it != global_state.unique_special_decks.end() && it->second.to_place > 0 ) {
        it->second.to_place--;
    }
}

bool overmap_feature_grid::feature_point_exists( const point_abs_om &intersection_om ) const
{
    return feature_grid.find( intersection_om.to_string_writable() ) !=
           feature_grid.end();
}

void overmap_feature_grid::generate_feature_point( const point_abs_om &generated_om_pos )
{
    if( !feature_point_exists( generated_om_pos ) ) {
        overmap_feature_grid_node new_intersection( generated_om_pos );
        generate_offset( new_intersection, world_.get() );
        add_msg_debug( debugmode::DF_HIGHWAY, "Generated intersection at overmap %s.",
                       new_intersection.get_offset_pos().to_string_writable() );
        feature_grid.insert( { generated_om_pos.to_string_writable(), new_intersection } );
    }
}

std::vector<point_abs_om> overmap_feature_grid::find_feature_point_bounds( const point_abs_om
        & generated_om_pos )
{
    const int c_separation = column_separation;
    const int r_separation = row_separation;

    const point_abs_om center = grid_origin;
    const point_rel_om diff = generated_om_pos - center;

    const double col_diff = diff.x() / static_cast<double>( c_separation );
    const double row_diff = diff.y() / static_cast<double>( r_separation );
    const int colsign = std::copysign( 1.0, col_diff );
    const int rowsign = std::copysign( 1.0, row_diff );
    const bool col_aligned = diff.x() % c_separation == 0;
    const bool row_aligned = diff.y() % r_separation == 0;
    const int col = static_cast<int>( col_diff ) + ( colsign == -1 && !col_aligned ? -1 : 0 );
    const int row = static_cast<int>( row_diff ) + ( rowsign == -1 && !row_aligned ? -1 : 0 );

    point_abs_om top_left( center.x() + col * c_separation, center.y() + row * r_separation );
    std::vector<point_abs_om> bounds = { top_left + point_rel_om( c_separation, r_separation ),
                                         top_left + point_rel_om( 0, r_separation ),
                                         top_left + point_rel_om( c_separation, 0 ),
                                         top_left
                                       };
    for( const point_abs_om &p : bounds ) {
        if( !feature_point_exists( p ) ) {
            generate_feature_point( p );
        }
    }
    return bounds;
}


std::string overmapbuffer::get_description_at( const tripoint_abs_sm &where, bool draw_origin )
{
    const oter_id oter = ter( project_to<coords::omt>( where ) );
    om_vision_level vision = seen( project_to<coords::omt>( where ) );
    nc_color ter_color = oter->get_color( vision );
    std::string ter_name = colorize( oter->get_name( vision ), ter_color );
    if( oter->blends_adjacent( vision ) ) {
        const oter_vision::blended_omt info =
            oter_vision::get_blended_omt_info( *this, project_to<coords::omt>( where ), vision );
        ter_name = colorize( info.name, info.color );
    }

    if( vision >= om_vision_level::details && has_riot_damage( project_to<coords::omt>( where ) ) ) {
        ter_name = string_format( _( "%s (riot damaged)" ), ter_name );
    }

    const mod_manager *const mman =
        ( world() != nullptr && world()->worlds() != nullptr ) ?
        &world()->worlds()->get_mod_manager() : nullptr;
    const std::string origin = draw_origin ? get_origin( oter->get_type_id()->src,
                               mman ) : std::string();

    if( where.z() != 0 ) {
        return !origin.empty() ? ter_name + "\n" + origin : ter_name;
    }

    const city_reference closest_cref = closest_known_city( where );

    if( !closest_cref ) {
        if( !origin.empty() ) {
            return ter_name + "\n" + origin;
        } else {
            return ter_name;
        }
    }

    const struct city &closest_city = *closest_cref.city;
    const std::string closest_city_name = colorize( closest_city.name, c_yellow );
    const direction dir = direction_from( closest_cref.abs_sm_pos, where );
    const std::string dir_name = colorize( direction_name( dir ), c_light_gray );

    const int sm_size = omt_to_sm_copy( closest_cref.city->size );
    const int sm_dist = closest_cref.distance;

    //~ First parameter is a terrain name, second parameter is a direction, and third parameter is a city name.
    std::string format_string = pgettext( "terrain description", "%1$s %2$s from %3$s" );
    if( sm_dist <= 3 * sm_size / 4 ) {
        if( sm_size >= 16 ) {
            // The city is big enough to be split in districts.
            if( sm_dist <= sm_size / 4 ) {
                //~ First parameter is a terrain name, second parameter is a direction, and third parameter is a city name.
                format_string = pgettext( "terrain description", "%1$s in central %3$s" );
            } else {
                //~ First parameter is a terrain name, second parameter is a direction, and third parameter is a city name.
                format_string = pgettext( "terrain description", "%1$s in %2$s %3$s" );
            }
        } else {
            //~ First parameter is a terrain name, second parameter is a direction, and third parameter is a city name.
            format_string = pgettext( "terrain description", "%1$s in %3$s" );
        }
    } else if( sm_dist <= sm_size ) {
        if( sm_size >= 8 ) {
            // The city is big enough to have outskirts.
            //~ First parameter is a terrain name, second parameter is a direction, and third parameter is a city name.
            format_string = pgettext( "terrain description", "%1$s on the %2$s outskirts of %3$s" );
        } else {
            //~ First parameter is a terrain name, second parameter is a direction, and third parameter is a city name.
            format_string = pgettext( "terrain description", "%1$s in %3$s" );
        }
    }

    if( !origin.empty() ) {
        format_string += "\n" + origin;
    }
    return string_format( format_string, ter_name, dir_name, closest_city_name );
}
