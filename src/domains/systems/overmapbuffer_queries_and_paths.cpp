#include "domains/systems/overmapbuffer.h"

#include "domains/map/map_scale_constants.h"
#include "domains/creatures/monster_uid.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <type_traits>

#include "domains/camp/basecamp.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_id.h"
#include "domains/worldgen/city.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/creatures/horde_map.h"
#include "domains/map/line.h"
#include "domains/map/map.h"
#include "domains/systems/mapgendata.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/creatures/mongroup.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/systems/overmapbuffer_internal.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_connection.h"
#include "domains/worldgen/overmap_types.h"
#include "domains/systems/path_info.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/game/world_ops.h"
#include "domains/map/simple_pathfinding.h"
#include "domains/systems/translations.h"
#include "domains/game/worldfactory.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "domains/npc/npc.h"
#include "domains/vehicles/vehicle.h"

enum class ot_match_type : int;

static const oter_type_str_id oter_type_bridgehead_ground( "bridgehead_ground" );
static const oter_type_str_id oter_type_bridgehead_ramp( "bridgehead_ramp" );

void overmapbuffer:: alert_entity( const tripoint_abs_ms &location,
                                   const tripoint_abs_ms &destination, int intensity )
{
    point_abs_om loc;
    tripoint_om_ms offset;
    std::tie( loc, offset ) = project_remain<coords::om>( location );
    overmap *om = get_existing( loc );
    if( om == nullptr ) {
        return;
    }
    om->alert_entity( offset, destination, intensity );
}

void overmapbuffer::signal_nemesis( const tripoint_abs_sm &p, const character_id who )
{

    for( std::pair<const point_abs_om, std::unique_ptr<overmap>> &omp : overmaps ) {
        omp.second->signal_nemesis( p, who );
    }

}

void overmapbuffer::add_nemesis( const tripoint_abs_omt &p, const int mission_id )
{
    //takes location from kill_nemesis mission and adds a nemesis monstergroup into the overmap

    const tripoint_abs_om loc = project_to<coords::om>( p );
    overmap &om = get( loc.xy() );
    om.place_nemesis( p, mission_id );

}

void overmapbuffer::clear_mongroups()
{
    for( std::pair<const point_abs_om, std::unique_ptr<overmap>> &omp : overmaps ) {
        omp.second->clear_mon_groups();
        omp.second->hordes.clear();
    }
}

void overmapbuffer::process_mongroups()
{
    // arbitrary radius to include nearby overmaps (aside from the current one)
    const int radius = MAPSIZE * 2;
    ccb::sim::WorldRuntime *const wr = world();
    cata_assert( wr != nullptr && wr->primary_character() != nullptr );
    const Character &player_character = wr->player();
    const tripoint_abs_sm center = player_character.pos_abs_sm();
    for( overmap *&om : get_overmaps_near( center, radius ) ) {
        om->process_mongroups();
    }
}

void overmapbuffer::move_hordes()
{
    // arbitrary radius to include nearby overmaps (aside from the current one)
    const int radius = MAPSIZE * 2;
    ccb::sim::WorldRuntime *const wr = world();
    cata_assert( wr != nullptr && wr->primary_character() != nullptr );
    const Character &player_character = wr->player();
    const tripoint_abs_sm center = player_character.pos_abs_sm();
    for( overmap *&om : get_overmaps_near( center, radius ) ) {
        om->move_hordes();
    }
}

void overmapbuffer::move_nemesis()
{
    // Do not advance a group again when it crosses into an overmap visited
    // later in this pass. Relocation can also load new overmaps.
    std::vector<point_abs_om> loaded;
    loaded.reserve( overmaps.size() );
    for( const auto &entry : overmaps ) {
        loaded.push_back( entry.first );
    }
    for( const point_abs_om &position : loaded ) {
        overmaps.at( position )->move_nemesis();
    }
    for( const point_abs_om &position : loaded ) {
        fix_nemesis( *overmaps.at( position ) );
    }
}

void overmapbuffer::remove_nemesis( const character_id who )
{
    for( auto &entry : overmaps ) {
        entry.second->remove_nemesis( who );
    }
}

std::vector<mongroup *> overmapbuffer::monsters_at( const tripoint_abs_omt &p )
{
    // (x,y) are overmap terrain coordinates, they spawn 2x2 submaps,
    // but monster groups are defined with submap coordinates.
    tripoint_abs_sm p_sm = project_to<coords::sm>( p );
    std::vector<mongroup *> result;
    for( const point &offset : std::array<point, 4> { { { point::zero }, { point::south }, { point::east }, { point::south_east } } } ) {
        std::vector<mongroup *> tmp = groups_at( p_sm + offset );
        result.insert( result.end(), tmp.begin(), tmp.end() );
    }
    return result;
}

std::vector<mongroup *> overmapbuffer::groups_at( const tripoint_abs_sm &p )
{
    std::vector<mongroup *> result;
    point_om_sm sm_within_om;
    point_abs_om omp;
    std::tie( omp, sm_within_om ) = project_remain<coords::om>( p.xy() );
    if( !has( omp ) ) {
        return result;
    }
    overmap &om = get( omp );
    auto groups_range = om.zg.equal_range( tripoint_om_sm( sm_within_om, p.z() ) );
    for( auto it = groups_range.first; it != groups_range.second; ++it ) {
        mongroup &mg = it->second;
        if( mg.empty() ) {
            continue;
        }
        result.push_back( &mg );
    }
    if( !result.empty() ) {
        om.mark_mongroups_dirty();
    }
    return result;
}

mongroup *overmapbuffer::add_mongroup_existing( const mongroup &group )
{
    point_abs_om overmap_position;
    tripoint_om_sm local_position;
    std::tie( overmap_position, local_position ) =
        project_remain<coords::om>( group.abs_pos );
    overmap *existing = get_existing( overmap_position );
    if( existing == nullptr ) {
        return nullptr;
    }
    const auto inserted = existing->zg.emplace( local_position, group );
    existing->mark_mongroups_dirty();
    return &inserted->second;
}

bool overmapbuffer::remove_mongroup_existing( const tripoint_abs_sm &p,
        const mongroup *expected )
{
    if( expected == nullptr ) {
        return false;
    }
    point_abs_om overmap_position;
    tripoint_om_sm local_position;
    std::tie( overmap_position, local_position ) =
        project_remain<coords::om>( p );
    overmap *existing = get_existing( overmap_position );
    if( existing == nullptr ) {
        return false;
    }
    const auto range = existing->zg.equal_range( local_position );
    for( auto entry = range.first; entry != range.second; ++entry ) {
        if( &entry->second == expected ) {
            existing->zg.erase( entry );
            existing->mark_mongroups_dirty();
            return true;
        }
    }
    return false;
}

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-noreturn"
std::array<std::array<scent_trace, 3>, 3> overmapbuffer::scents_near( const tripoint_abs_omt
        &origin )
{
    std::array<std::array<scent_trace, 3>, 3> found_traces;

    for( int x = -1; x <= 1 ; ++x ) {
        for( int y = -1; y <= 1; ++y ) {
            tripoint_abs_omt iter = origin + point( x, y );
            found_traces[x + 1][y + 1] = scent_at( iter );
        }
    }

    return found_traces;
}
#pragma GCC diagnostic pop

scent_trace overmapbuffer::scent_at( const tripoint_abs_omt &p )
{
    if( const overmap_with_local_coords om_loc = get_existing_om_global( p ) ) {
        return om_loc.om->scent_at( p );
    }
    return scent_trace();
}

void overmapbuffer::set_scent( const tripoint_abs_omt &loc, int strength )
{
    const overmap_with_local_coords om_loc = get_om_global( loc );
    scent_trace new_scent( calendar::now( world() ), strength );
    om_loc.om->set_scent( loc, new_scent );
}

void overmapbuffer::move_vehicle( vehicle *veh, const point_abs_ms &old_msp )
{
    const point_abs_ms new_msp = veh->pos_abs().xy();
    const point_abs_omt old_omt = project_to<coords::omt>( old_msp );
    const point_abs_omt new_omt = project_to<coords::omt>( new_msp );
    const overmap_with_local_coords old_om_loc = get_om_global( old_omt );
    const overmap_with_local_coords new_om_loc = get_om_global( new_omt );
    if( old_om_loc.om == new_om_loc.om ) {
        new_om_loc.om->vehicles[veh->om_id].p = new_om_loc.local;
    } else {
        old_om_loc.om->vehicles.erase( veh->om_id );
        add_vehicle( veh );
    }
}

void overmapbuffer::remove_camp( const point_abs_omt &p )
{
    const overmap_with_local_coords om_loc = get_existing_om_global( p );
    if( !!om_loc.om ) {
        om_loc.om->remove_camp( p );
    }
}

void overmapbuffer::remove_vehicle( const vehicle *veh )
{
    const tripoint_abs_omt omt = veh->pos_abs_omt();
    const overmap_with_local_coords om_loc = get_existing_om_global( omt );
    if( !om_loc.om ) {
        debugmsg( "Can't find overmap for vehicle at %s", omt.to_string_writable() );
        return;
    }
    om_loc.om->vehicles.erase( veh->om_id );
}

void overmapbuffer::add_vehicle( vehicle *veh )
{
    const tripoint_abs_omt omt = veh->pos_abs_omt();
    const overmap_with_local_coords om_loc = get_existing_om_global( omt );
    if( !om_loc.om ) {
        debugmsg( "Can't find overmap for vehicle at %s", omt.to_string_writable() );
        return;
    }
    int id = om_loc.om->vehicles.size() + 1;
    // this *should* be unique but just in case
    while( om_loc.om->vehicles.count( id ) > 0 ) {
        id++;
    }
    om_vehicle &tracked_veh = om_loc.om->vehicles[id];
    tracked_veh.p = om_loc.local;
    tracked_veh.name = veh->name;
    veh->om_id = id;
}

void overmapbuffer::add_camp( const basecamp &camp )
{
    const point_abs_omt omt = camp.camp_omt_pos().xy();
    const overmap_with_local_coords om_loc = get_om_global( omt );
    basecamp bound_camp( camp );
    ccb::sim::WorldRuntime *const rt = world() != nullptr ? world() : om_loc.om->world();
    if( bound_camp.world() == nullptr && rt != nullptr ) {
        bound_camp.bind_world( rt );
    }
    om_loc.om->add_camp( omt, bound_camp );
    if( std::optional<basecamp *> stored = om_loc.om->find_camp( omt );
        stored && ( *stored )->world() == nullptr && rt != nullptr ) {
        ( *stored )->bind_world( rt );
    }
}

om_vision_level overmapbuffer::seen( const tripoint_abs_omt &p )
{
    if( atlas_outlying_terrain( p.z() ) != nullptr ) {
        ccb::sim::WorldRuntime *const wr = world();
        if( wr != nullptr && wr->primary_map() != nullptr && wr->primary_map()->inbounds( p ) ) {
            return om_vision_level::full;
        }
        return seen( tripoint_abs_omt( p.xy(), 0 ) );
    }
    if( const overmap_with_local_coords om_loc = get_existing_om_global( p ) ) {
        return om_loc.om->seen( om_loc.local );
    }
    return om_vision_level::unseen;
}

void overmapbuffer::set_seen( const tripoint_abs_omt &p, om_vision_level seen )
{
    if( atlas_outlying_terrain( p.z() ) != nullptr ) {
        return;
    }
    const overmap_with_local_coords om_loc = get_om_global( p );
    om_loc.om->set_seen( om_loc.local, seen );
}

bool overmapbuffer::seen_more_than( const tripoint_abs_omt &p, om_vision_level test )
{
    if( const overmap_with_local_coords om_loc = get_existing_om_global( p ) ) {
        return om_loc.om->seen( om_loc.local ) > test;
    }
    return false;
}

const oter_id &overmapbuffer::ter( const tripoint_abs_omt &p )
{
    if( atlas_outlying_terrain( p.z() ) != nullptr ) {
        return ter_existing( p );
    }
    const overmap_with_local_coords om_loc = get_om_global( p );
    if( const std::optional<oter_id> tower = atlas_tower_terrain( om_loc, p ) ) {
        return cache_atlas_terrain( *tower );
    }
    return om_loc.om->ter( om_loc.local );
}

const oter_id &overmapbuffer::ter_existing( const tripoint_abs_omt &p )
{
    const oter_id *const outside = atlas_outlying_terrain( p.z() );
    if( outside != nullptr && p.z() < 0 ) {
        if( const std::optional<oter_id> water = north_america::underwater_terrain( world(), p ) ) {
            return cache_atlas_terrain( *water );
        }
    }
    if( outside != nullptr && ( p.z() < 2 || p.z() > 66 ) ) {
        return *outside;
    }
    const overmap_with_local_coords om_loc = get_existing_om_global( p );
    if( const std::optional<oter_id> tower = atlas_tower_terrain( om_loc, p ) ) {
        return cache_atlas_terrain( *tower );
    }
    if( outside != nullptr ) {
        return *outside;
    }
    static const oter_id ot_null;
    return om_loc.om ? om_loc.om->ter( om_loc.local ) : ot_null;
}

void overmapbuffer::ter_set( const tripoint_abs_omt &p, const oter_id &id )
{
    const overmap_with_local_coords om_loc = get_om_global( p );
    om_loc.om->ter_set( om_loc.local, id );
}

std::optional<mapgen_arguments> *overmapbuffer::mapgen_args( const tripoint_abs_omt &p )
{
    const overmap_with_local_coords om_loc = get_om_global( p );
    return om_loc.om->mapgen_args( om_loc.local );
}

std::vector<pp_resolved_generator> *overmapbuffer::pp_decisions( const tripoint_abs_omt &p )
{
    const overmap_with_local_coords om_loc = get_om_global( p );
    return om_loc.om->pp_decisions( om_loc.local );
}

bool overmapbuffer::has_riot_damage( const tripoint_abs_omt &p )
{
    const overmap_with_local_coords om_loc = get_om_global( p );
    return om_loc.om->has_riot_damage( om_loc.local );
}

void overmapbuffer::set_riot_damage( const tripoint_abs_omt &p )
{
    const overmap_with_local_coords om_loc = get_om_global( p );
    om_loc.om->set_riot_damage( om_loc.local );
}

std::string *overmapbuffer::join_used_at( const std::pair<tripoint_abs_omt, cube_direction> &p )
{
    const overmap_with_local_coords om_loc = get_om_global( p.first );
    return om_loc.om->join_used_at( { om_loc.local, p.second } );
}

std::vector<oter_id> overmapbuffer::predecessors( const tripoint_abs_omt &p )
{
    const overmap_with_local_coords om_loc = get_om_global( p );
    return om_loc.om->predecessors( om_loc.local );
}

int overmapbuffer::highest_omt_point( tripoint_abs_omt loc )
{
    if( north_america::elevation_active( world() ) ) {
        const overmap_with_local_coords where = get_existing_om_global( loc );
        for( int z = 66; z > OVERMAP_HEIGHT; --z ) {
            const std::optional<oter_id> terrain =
                atlas_tower_terrain( where, tripoint_abs_omt( loc.xy(), z ) );
            if( terrain && !( *terrain )->can_see_down_through() ) {
                return z;
            }
        }
    }
    for( int i = OVERMAP_HEIGHT; i >= OVERMAP_DEPTH * -1; i-- ) {
        loc.z() = i;
        if( !ter( loc )->can_see_down_through() ) {
            return i;
        }
    }

    return 0;
}

bool overmapbuffer::reveal( const point_abs_omt &center, int radius, int z )
{
    return reveal( tripoint_abs_omt( center, z ), radius );
}

bool overmapbuffer::reveal( const tripoint_abs_omt &center, int radius )
{
    return reveal( center, radius, []( const oter_id & ) {
        return true;
    } );
}

bool overmapbuffer::reveal( const tripoint_abs_omt &center, int radius,
                            const std::function<bool( const oter_id & )> &filter, bool existing_only )
{
    int radius_squared = radius * radius;
    bool result = false;
    for( int i = -radius; i <= radius; i++ ) {
        for( int j = -radius; j <= radius; j++ ) {
            const tripoint_abs_omt p = center + point( i, j );
            if( trigdist && i * i + j * j > radius_squared ) {
                continue;
            }
            const overmap_with_local_coords loc = existing_only ? get_existing_om_global( p ) :
                                                  get_om_global( p );
            if( !loc || loc.om->seen( loc.local ) == om_vision_level::full ||
                !filter( loc.om->ter( loc.local ) ) ) {
                continue;
            }
            result = true;
            loc.om->set_seen( loc.local, om_vision_level::full );
        }
    }
    return result;
}

overmap_path_params overmap_path_params::for_player()
{
    overmap_path_params ret;
    // 24 tiles = 24 seconds walking
    ret.set_cost( oter_travel_cost_type::highway, 24 );
    ret.set_cost( oter_travel_cost_type::road, 24 );
    ret.set_cost( oter_travel_cost_type::dirt_road, 24 );
    ret.set_cost( oter_travel_cost_type::field, 36 );
    ret.set_cost( oter_travel_cost_type::crop_field, 54 );
    ret.set_cost( oter_travel_cost_type::trail, 43 );
    ret.set_cost( oter_travel_cost_type::shore, 48 );
    ret.set_cost( oter_travel_cost_type::forest, 72 );
    ret.set_cost( oter_travel_cost_type::swamp, 240 );
    ret.set_cost( oter_travel_cost_type::other, 72 );
    ret.set_cost( oter_travel_cost_type::structure, 60 );
    ret.set_cost( oter_travel_cost_type::roof, 36 );
    ret.set_cost( oter_travel_cost_type::basement, 60 );
    ret.set_cost( oter_travel_cost_type::tunnel, 30 );
    ret.allow_diagonal = true;
    return ret;
}

overmap_path_params overmap_path_params::for_npc()
{
    overmap_path_params ret = overmap_path_params::for_player();
    ret.only_known_by_player = false;
    ret.avoid_danger = false;
    return ret;
}

overmap_path_params overmap_path_params::for_land_vehicle( float offroad_coeff, bool tiny,
        bool amphibious )
{
    const bool can_offroad = offroad_coeff >= 0.05;
    overmap_path_params ret;
    ret.set_cost( oter_travel_cost_type::highway, 3 );
    ret.set_cost( oter_travel_cost_type::road, 8 ); // limited by vehicle autodrive speed
    const int field_cost = can_offroad ? std::lround( 12 / std::min( 1.0f, offroad_coeff ) ) : -1;
    ret.set_cost( oter_travel_cost_type::field, field_cost );
    ret.set_cost( oter_travel_cost_type::crop_field,
                  can_offroad ? std::lround( 36 / std::min( 1.0f, offroad_coeff ) ) : -1 );
    ret.set_cost( oter_travel_cost_type::dirt_road, field_cost );
    ret.set_cost( oter_travel_cost_type::trail,
                  ( can_offroad && tiny ) ? field_cost + 8 : -1 );
    if( amphibious ) {
        const overmap_path_params boat_params = overmap_path_params::for_watercraft();
        ret.set_cost( oter_travel_cost_type::water, boat_params.get_cost( oter_travel_cost_type::water ) );
        ret.set_cost( oter_travel_cost_type::shore, boat_params.get_cost( oter_travel_cost_type::shore ) );
    }
    ret.allow_diagonal = false;
    return ret;
}

overmap_path_params overmap_path_params::for_watercraft()
{
    overmap_path_params ret;
    ret.set_cost( oter_travel_cost_type::water, 8 ); // limited by vehicle autodrive speed
    ret.set_cost( oter_travel_cost_type::shore, 16 );
    ret.allow_diagonal = true;
    return ret;
}

overmap_path_params overmap_path_params::for_aircraft()
{
    overmap_path_params ret;
    ret.set_cost( oter_travel_cost_type::air, 8 ); // limited by vehicle autodrive speed
    ret.allow_diagonal = false;
    return ret;
}

// For the for-loop in the below function.
using enum_traits_int = std::underlying_type_t<oter_travel_cost_type>;
static constexpr enum_traits_int max = static_cast<enum_traits_int>
                                       ( enum_traits<oter_travel_cost_type>::last );
overmap_path_params overmap_path_params::flatten_pathfinding_costs( overmap_path_params orig )
{
    overmap_path_params ret = std::move( orig );

    for( enum_traits_int i = 0; i < max; ++i ) {
        // In order to make a more direct path we take the logarithm (base 2) of the existing travel cost.
        // This allows the pathfinding to consider most passable terrains as 'close enough', while still
        // avoiding any really bad routes, and never pathing into impassable terrains.

        oter_travel_cost_type checked = static_cast<oter_travel_cost_type>( i );

        if( ret.travel_cost_per_type.find( checked ) == ret.travel_cost_per_type.end() ) {
            continue; // Value doesn't already exist in the map, skip.
        }
        if( ret.travel_cost_per_type[checked] < 1 ) {
            continue; // Impassable, skip.
        }
        ret.travel_cost_per_type[checked] = log2( ret.travel_cost_per_type[checked] );
    }

    return ret;
}

static int get_terrain_cost( overmapbuffer &omb, const tripoint_abs_omt &omt_pos,
                             const overmap_path_params &params )
{
    if( params.only_known_by_player &&
        !omb.seen_more_than( omt_pos, om_vision_level::vague ) ) {
        return -1;
    }
    if( params.avoid_danger && omb.is_marked_dangerous( omt_pos ) ) {
        return -1;
    }
    const oter_id &oter = omb.ter_existing( omt_pos );
    return params.get_cost( oter->get_travel_cost_type() );
}

static const oter_str_id oter_atlas_avenue_flank_ew( "atlas_avenue_flank_ew" );
static const oter_str_id oter_atlas_avenue_flank_ns( "atlas_avenue_flank_ns" );
static const oter_str_id oter_atlas_highway_east_west( "atlas_highway_east_west" );
static const oter_str_id oter_atlas_highway_north_south( "atlas_highway_north_south" );
static const oter_type_str_id oter_type_atlas_raised_bridge_deck( "atlas_raised_bridge_deck" );
static const oter_type_str_id oter_type_atlas_road_bridge( "atlas_road_bridge" );
static const oter_type_str_id oter_type_atlas_service_lane( "atlas_service_lane" );
static const oter_type_str_id oter_type_bridge_road( "bridge_road" );
static const oter_type_str_id oter_type_rail_bh_ground( "railroad_bridgehead_ground" );
static const oter_type_str_id oter_type_rail_bh_ramp( "railroad_bridgehead_ramp" );
static const oter_type_str_id oter_type_rail_level_crossing( "railroad_level_crossing" );
static const oter_type_str_id oter_type_road_path( "road" );

static bool is_routable_surface_road( const oter_type_str_id &tid )
{
    return tid == oter_type_road_path || tid == oter_type_atlas_service_lane ||
           tid == oter_type_atlas_road_bridge || tid == oter_type_bridge_road ||
           tid == oter_type_bridgehead_ground || tid == oter_type_bridgehead_ramp ||
           tid == oter_type_rail_level_crossing;
}

static int city_avoid_penalty( overmapbuffer &omb, const tripoint_abs_omt &src,
                               const tripoint_abs_omt &dest, const tripoint_abs_omt &pos )
{
    // Leave immediate departure/arrival zones unpenalized so players can enter or exit towns.
    if( std::max( std::abs( pos.x() - src.x() ), std::abs( pos.y() - src.y() ) ) <= 3 ||
        std::max( std::abs( pos.x() - dest.x() ), std::abs( pos.y() - dest.y() ) ) <= 3 ) {
        return 0;
    }
    const overmap_with_local_coords loc = omb.get_existing_om_global( pos );
    if( !loc ) {
        return 0;
    }
    const oter_id oter = loc.om->ter( loc.local );
    const bool in_city = loc.om->is_in_city( loc.local );
    if( oter == oter_atlas_highway_north_south || oter == oter_atlas_highway_east_west ||
        oter->get_type_id() == oter_type_atlas_raised_bridge_deck ) {
        return in_city ? 8 : 0;
    }
    if( in_city ) {
        return 56;
    }
    if( oter->has_flag( oter_flags::has_sidewalk ) ||
        oter->get_travel_cost_type() == oter_travel_cost_type::structure ) {
        return 40;
    }
    return 0;
}

static bool is_ramp( overmapbuffer &omb, const tripoint_abs_omt &omt_pos )
{
    const oter_type_str_id tid = omb.ter_existing( omt_pos )->get_type_id();
    return tid == oter_type_bridgehead_ground || tid == oter_type_bridgehead_ramp ||
           tid == oter_type_rail_bh_ground || tid == oter_type_rail_bh_ramp;
}

static bool is_divided_road_flank( const oter_id &oter, bool &is_ns )
{
    if( oter == oter_atlas_highway_north_south || oter == oter_atlas_avenue_flank_ns ) {
        is_ns = true;
        return true;
    }
    if( oter == oter_atlas_highway_east_west || oter == oter_atlas_avenue_flank_ew ) {
        is_ns = false;
        return true;
    }
    return false;
}

static om_direction::type cardinal_step_direction( const point &step )
{
    if( step.x == 0 && step.y == -1 ) {
        return om_direction::type::north;
    }
    if( step.x == 1 && step.y == 0 ) {
        return om_direction::type::east;
    }
    if( step.x == 0 && step.y == 1 ) {
        return om_direction::type::south;
    }
    if( step.x == -1 && step.y == 0 ) {
        return om_direction::type::west;
    }
    return om_direction::type::invalid;
}

static int land_vehicle_edge_penalty( overmapbuffer &omb, const tripoint_abs_omt &from,
                                      const tripoint_abs_omt &to )
{
    const om_direction::type dir = cardinal_step_direction( ( to - from ).xy().raw() );
    if( dir == om_direction::type::invalid ) {
        return 0;
    }
    const bool moving_ns = dir == om_direction::type::north || dir == om_direction::type::south;
    const oter_id from_ter = omb.ter_existing( from );
    const oter_id to_ter = omb.ter_existing( to );
    const bool from_road = is_routable_surface_road( from_ter->get_type_id() );
    const bool to_road = is_routable_surface_road( to_ter->get_type_id() );
    bool from_ns = false;
    bool to_ns = false;
    const bool from_flank = is_divided_road_flank( from_ter, from_ns );
    const bool to_flank = is_divided_road_flank( to_ter, to_ns );

    // Discourage hopping sideways across divided-highway medians into oncoming carriageways.
    if( ( from_flank && ( to_flank || to_road ) && from_ns != moving_ns ) ||
        ( to_flank && ( from_flank || from_road ) && to_ns != moving_ns ) ) {
        return 48;
    }
    // Discourage jumping laterally between adjacent road tiles that do not actually connect.
    if( from_road && to_road && from_ter->is_linear() && to_ter->is_linear() ) {
        if( !om_lines::has_segment( from_ter->get_line(), dir ) ||
            !om_lines::has_segment( to_ter->get_line(), om_direction::opposite( dir ) ) ) {
            return 32;
        }
    }
    return 0;
}

pf::simple_path<tripoint_abs_omt> overmapbuffer::get_travel_path(
    const tripoint_abs_omt &src, const tripoint_abs_omt &dest, const overmap_path_params &params )
{
    if( src.is_invalid() || dest.is_invalid() ) {
        return {};
    }

    const pf::omt_scoring_fn estimate = [&]( tripoint_abs_omt pos ) {
        int cur_cost = get_terrain_cost( *this, pos, params );
        if( cur_cost < 0 ) {
            if( pos == src ) {
                cur_cost = 0;
            } else {
                return pf::omt_score::rejected;
            }
        } else if( params.avoid_cities ) {
            cur_cost += city_avoid_penalty( *this, src, dest, pos );
        }
        return pf::omt_score( cur_cost, is_ramp( *this, pos ) );
    };

    const bool is_land_vehicle = !params.allow_diagonal &&
                                 params.get_cost( oter_travel_cost_type::road ) > 0 &&
                                 params.get_cost( oter_travel_cost_type::air ) < 0;
    const pf::omt_edge_cost_fn edge_cost = is_land_vehicle ?
    pf::omt_edge_cost_fn( [this]( const tripoint_abs_omt & from, const tripoint_abs_omt & to ) {
        return land_vehicle_edge_penalty( *this, from, to );
    } ) : nullptr;

    constexpr int radius = 4 * OMAPX; // radius of search in OMTs = 4 overmaps
    const pf::simple_path<tripoint_abs_omt> &path = pf::find_overmap_path( src, dest, radius, estimate,
            ccb::domains::game::display_om_pathfinding_progress, std::nullopt,
            params.allow_diagonal, edge_cost, is_land_vehicle );
    return path;
}

bool overmapbuffer::reveal_route( const tripoint_abs_omt &source, const tripoint_abs_omt &dest,
                                  int radius, bool road_only, bool existing_only )
{
    static const int RADIUS = 4;            // Maximal radius of search (in overmaps)
    static const point_rel_omt O( RADIUS * OMAPX,
                                  RADIUS * OMAPY );   // half-height of the area to search in

    if( source.is_invalid() || dest.is_invalid() ) {
        return false;
    }

    // Local source - center of the local area
    const point_rel_omt start( O );
    // To convert local coordinates to global ones
    const tripoint_abs_omt base = source - start;
    // Local destination - relative to base
    const point_rel_omt finish = ( dest - base ).xy();

    const auto get_ter_at = [&]( const point_rel_omt & p ) -> oter_id {
        const tripoint_abs_omt at = base + p;
        if( !existing_only )
        {
            return ter( at );
        }
        const overmap_with_local_coords loc = get_existing_om_global( at );
        return loc ? loc.om->ter( loc.local ) : oter_id{};
    };
    if( existing_only && !get_existing_om_global( dest ) ) {
        return false;
    }

    const oter_id oter = get_ter_at( start );
    if( !oter ) {
        return false;
    }
    const auto connection = overmap_connections::guess_for( oter );

    if( !connection ) {
        return false;
    }

    const pf::two_node_scoring_fn<point_rel_omt> estimate =
        [&]( pf::directed_node<point_rel_omt> cur,
    const std::optional<pf::directed_node<point_rel_omt>> & ) {
        int cost = 0;
        const oter_id oter = get_ter_at( cur.pos );
        if( !oter ) {
            return pf::node_score::rejected;
        }
        if( !connection->has( oter ) ) {
            if( road_only ) {
                return pf::node_score::rejected;
            }
            if( is_river( oter ) ) {
                return pf::node_score::rejected; // Can't walk on water
            }
            // Allow going slightly off-road to overcome small obstacles (e.g. craters),
            // but heavily penalize that to make roads preferable
            cost = 250;
        }
        return pf::node_score( cost, manhattan_dist( finish, cur.pos ) );
    };

    // TODO: use overmapbuffer::get_travel_path() with appropriate params instead
    const auto path = pf::greedy_path( start, finish, 2 * O, estimate );

    for( const auto &node : path.nodes ) {
        reveal( base + node.pos, radius, []( const oter_id & ) {
            return true;
        }, existing_only );
    }
    return !path.nodes.empty();
}
