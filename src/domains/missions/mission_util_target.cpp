#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/creatures/creature_tracker.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/dialogue/talker.h"
#include "domains/map/line.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/missions/mission.h"
#include "domains/npc/npc.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/messages.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/overmapbuffer_internal.h"
#include "domains/systems/rng.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "sim/world/world_runtime.h"

namespace
{
constexpr int local_mission_range = 20000 / ( 2 * SEEX );

const ccb::sim::WorldRuntime *resolve_target_world(
    const mission_target_params &params, dialogue &d )
{
    if( d.world() != nullptr ) {
        return d.world();
    }
    if( params.mission_pointer != nullptr && params.mission_pointer->world() != nullptr ) {
        return params.mission_pointer->world();
    }
    return params.guy != nullptr ? params.guy->world() : nullptr;
}

tripoint_abs_omt find_mission_omt_target(
    overmapbuffer &omb, const tripoint_abs_omt &origin_pos, const omt_find_params &find_params,
    const bool random )
{
    return random ? omb.find_random( origin_pos, find_params ) :
           omb.find_closest( origin_pos, find_params );
}

tripoint_abs_omt find_placed_special_target(
    overmapbuffer &omb, const tripoint_abs_omt &origin_pos, const omt_find_params &find_params,
    const bool random )
{
    if( find_params.om_special && omb.contains_unique_special( *find_params.om_special ) ) {
        return omb.find_existing_globally_unique( origin_pos, find_params );
    }
    return find_mission_omt_target( omb, origin_pos, find_params, random );
}

tripoint_abs_omt find_existing_urban_hospital_fallback(
    overmapbuffer &omb, const tripoint_abs_omt &origin_pos, const mission_target_params &params,
    const omt_find_params &find_params )
{
    if( !find_params.om_special || find_params.om_special->str() != "hospital" ||
        find_params.types.size() != 1 || find_params.types.front().first != "hospital_2" ) {
        return tripoint_abs_omt::invalid;
    }
    if( params.mission_pointer != nullptr &&
        params.mission_pointer->get_type().goal == mission_goal::MGOAL_GO_TO_TYPE ) {
        return tripoint_abs_omt::invalid;
    }
    omt_find_params alt_params = find_params;
    alt_params.om_special = overmap_special_id( "urban_35_hospital" );
    alt_params.types = { { "urban_35_8", ot_match_type::type } };
    alt_params.existing_only = true;
    alt_params.min_z = 0;
    alt_params.max_z = 0;
    return find_mission_omt_target( omb, origin_pos, alt_params, params.random );
}

tripoint_abs_omt find_atlas_cropland_field_fallback(
    const ccb::sim::WorldRuntime *const wr, overmapbuffer &omb,
    const tripoint_abs_omt &search_origin, const mission_target_params &params,
    const omt_find_params &find_params, const int search_max )
{
    if( !north_america::active( wr ) || search_max < find_params.min_distance ) {
        return tripoint_abs_omt::invalid;
    }
    omt_find_params farm_params = find_params;
    farm_params.types = { { "farmland_straight", ot_match_type::type } };
    farm_params.min_z = search_origin.z();
    farm_params.max_z = search_origin.z();
    std::vector<tripoint_abs_omt> matches;
    for( const tripoint_abs_omt &loc :
         closest_points_first( search_origin, find_params.min_distance, search_max ) ) {
        if( !omb.is_findable_location( loc, farm_params ) ||
            omb.overmap_special_at( loc ).has_value() ) {
            continue;
        }
        if( !params.random ) {
            return loc;
        }
        matches.push_back( loc );
    }
    return random_entry( wr, matches, tripoint_abs_omt::invalid );
}

tripoint_abs_omt clear_forest_field_fallback(
    const ccb::sim::WorldRuntime *const wr, overmapbuffer &omb,
    const tripoint_abs_omt &search_origin, const mission_target_params &params,
    const omt_find_params &find_params, const int search_max )
{
    if( search_max < find_params.min_distance ) {
        return tripoint_abs_omt::invalid;
    }
    omt_find_params forest_params = find_params;
    forest_params.types = {
        { "forest", ot_match_type::type },
        { "forest_thick", ot_match_type::type },
    };
    if( north_america::active( wr ) ) {
        forest_params.types.emplace_back( "special_forest_thick", ot_match_type::type );
    }
    forest_params.min_z = search_origin.z();
    forest_params.max_z = search_origin.z();
    std::vector<tripoint_abs_omt> matches;
    for( const tripoint_abs_omt &loc :
         closest_points_first( search_origin, find_params.min_distance, search_max ) ) {
        if( !omb.is_findable_location( loc, forest_params ) || omb.is_omt_generated( loc ) ||
            omb.overmap_special_at( loc ).has_value() || omb.is_in_city( loc ) ) {
            continue;
        }
        if( !params.random ) {
            omb.ter_set( loc, oter_id( "field" ) );
            return loc;
        }
        matches.push_back( loc );
    }
    const tripoint_abs_omt chosen = random_entry( wr, matches, tripoint_abs_omt::invalid );
    if( !chosen.is_invalid() ) {
        omb.ter_set( chosen, oter_id( "field" ) );
    }
    return chosen;
}

tripoint_abs_omt find_or_create_field_fallback(
    const ccb::sim::WorldRuntime *const wr, overmapbuffer &omb,
    const tripoint_abs_omt &origin_pos, const mission_target_params &params,
    const omt_find_params &find_params, const bool can_create )
{
    if( find_params.om_special || find_params.types.size() != 1 ||
        find_params.types.front().first != "field" ) {
        return tripoint_abs_omt::invalid;
    }
    const tripoint_abs_omt search_origin( origin_pos.xy(), params.z ? origin_pos.z() : 0 );
    const int search_max = find_params.search_range ? find_params.search_range : OMAPX;
    tripoint_abs_omt target_pos = find_atlas_cropland_field_fallback(
                                      wr, omb, search_origin, params, find_params, search_max );
    if( target_pos.is_invalid() && can_create ) {
        target_pos = clear_forest_field_fallback(
                         wr, omb, search_origin, params, find_params, search_max );
    }
    return target_pos;
}

std::optional<tripoint_abs_omt> find_or_place_atlas_salvage(
    const ccb::sim::WorldRuntime *const wr, overmapbuffer &omb,
    const tripoint_abs_omt &origin_pos, const mission_target_params &params,
    const omt_find_params &find_params, const bool can_create )
{
    tripoint_abs_omt target_pos =
        find_mission_omt_target( omb, origin_pos, find_params, params.random );
    // Atlas overmaps are expensive to generate. Do not generate surrounding regions
    // synchronously just to discover that none contains a sufficiently deep lake.
    if( target_pos.is_invalid() && can_create &&
        omb.place_special( *find_params.om_special, origin_pos, find_params.search_range ) ) {
        target_pos = find_mission_omt_target( omb, origin_pos, find_params, params.random );
    }
    if( target_pos.is_invalid() ) {
        if( params.mission_pointer ) {
            params.mission_pointer->fail();
        }
        ccb::sim::messages::push(
            wr, m_info,
            _( "No suitable deep-water wreck site could be located in the charted region.  Explore a large lake and ask the representative again." ) );
        return std::nullopt;
    }
    return target_pos;
}

tripoint_abs_omt search_nearby_overmaps_for_special(
    overmapbuffer &omb, const tripoint_abs_omt &origin_pos, const omt_find_params &find_params,
    const bool random, const bool can_create )
{
    const point_abs_om origin_om = project_to<coords::om>( origin_pos.xy() );
    const int range = find_params.search_range > 0 ? find_params.search_range : OMAPX;
    const point_abs_om low = project_to<coords::om>( origin_pos.xy() - point( range, range ) );
    const point_abs_om high = project_to<coords::om>( origin_pos.xy() + point( range, range ) );
    tripoint_abs_omt target_pos = tripoint_abs_omt::invalid;
    for( const point_abs_om &p : closest_points_first( origin_om, 0, 1 ) ) {
        if( p.x() < low.x() || p.x() > high.x() || p.y() < low.y() || p.y() > high.y() ||
            omb.has( p ) ) {
            continue;
        }
        omb.get( p );
        target_pos = find_mission_omt_target( omb, origin_pos, find_params, random );
        if( !target_pos.is_invalid() ) {
            break;
        }
    }
    if( target_pos.is_invalid() && can_create &&
        ccb::internal::overmapbuffer_split::place_mission_special(
            omb, *find_params.om_special, origin_pos, range, find_params.min_distance ) ) {
        target_pos = find_placed_special_target( omb, origin_pos, find_params, random );
    }
    return target_pos;
}

omt_find_params build_mission_find_params(
    const tripoint_abs_omt &origin_pos, const mission_target_params &params, dialogue &d )
{
    omt_find_params find_params;
    find_params.types.emplace_back(
        params.overmap_terrain.evaluate( d ), params.overmap_terrain_match_type );
    find_params.search_range = params.search_range.evaluate( d );
    find_params.min_distance = params.min_distance.evaluate( d );
    find_params.must_see = params.must_see;
    find_params.cant_see = params.cant_see;
    find_params.existing_only = true;
    if( params.z ) {
        find_params.min_z = find_params.max_z = origin_pos.z();
    }
    return find_params;
}

tripoint_abs_omt search_or_create_standard_target(
    const ccb::sim::WorldRuntime *const wr, overmapbuffer &omb,
    const tripoint_abs_omt &origin_pos, const mission_target_params &params,
    omt_find_params &find_params, dialogue &d, const bool can_create )
{
    tripoint_abs_omt target_pos =
        find_mission_omt_target( omb, origin_pos, find_params, params.random );
    if( target_pos.is_invalid() ) {
        target_pos = find_existing_urban_hospital_fallback( omb, origin_pos, params, find_params );
    }
    if( target_pos.is_invalid() && find_params.om_special && can_create &&
        ccb::internal::overmapbuffer_split::place_mission_special(
            omb, *find_params.om_special, origin_pos, find_params.search_range,
            find_params.min_distance ) ) {
        target_pos = find_placed_special_target( omb, origin_pos, find_params, params.random );
    }
    if( target_pos.is_invalid() && find_params.om_special && !params.must_see ) {
        target_pos = search_nearby_overmaps_for_special(
                         omb, origin_pos, find_params, params.random, can_create );
    } else if( target_pos.is_invalid() && !params.must_see ) {
        find_params.existing_only = false;
        target_pos = find_mission_omt_target( omb, origin_pos, find_params, params.random );
    }
    if( target_pos.is_invalid() && !find_params.om_special && can_create &&
        params.replaceable_overmap_terrain ) {
        omt_find_params replace_params = find_params;
        replace_params.types.front().first = params.replaceable_overmap_terrain->evaluate( d );
        target_pos = omb.find_random( origin_pos, replace_params );
        if( !target_pos.is_invalid() ) {
            omb.ter_set( target_pos, oter_id( params.overmap_terrain.evaluate( d ) ) );
        }
    }
    if( target_pos.is_invalid() ) {
        target_pos = find_or_create_field_fallback(
                         wr, omb, origin_pos, params, find_params, can_create );
    }
    return target_pos;
}

std::optional<tripoint_abs_omt> find_or_create_om_terrain(
    const tripoint_abs_omt &origin_pos, const mission_target_params &params, dialogue &d )
{
    if( params.target_var.has_value() ) {
        return project_to<coords::omt>( read_var_value( *params.target_var, d ).tripoint() );
    }

    omt_find_params find_params = build_mission_find_params( origin_pos, params, d );
    const ccb::sim::WorldRuntime *const wr = resolve_target_world( params, d );
    cata_assert( wr != nullptr && wr->overmaps() != nullptr );
    overmapbuffer &omb = *wr->overmaps();
    bool atlas_salvage = false;
    if( params.overmap_special.has_value() ) {
        const overmap_special_id special_id = static_cast<overmap_special_id>(
                ( *params.overmap_special ).evaluate( d ) );
        find_params.om_special = special_id;
        atlas_salvage = north_america::elevation_active( wr ) &&
                        special_id.str() == "sunken_helicopter";
        if( atlas_salvage ) {
            find_params.search_range = std::min( OMAPX,
                                                 find_params.search_range > 0 ? find_params.search_range : OMAPX );
        }
        if( !atlas_salvage && omb.contains_unique_special( special_id ) ) {
            const tripoint_abs_omt unique_pos =
                omb.find_existing_globally_unique( origin_pos, find_params );
            if( unique_pos.is_invalid() ) {
                debugmsg( "Couldn't find placed overmap special %s???", special_id.str() );
                return std::nullopt;
            }
            return unique_pos;
        }
    } else {
        find_params.search_range = find_params.search_range > 0 ?
                                   std::min( find_params.search_range, local_mission_range ) :
                                   local_mission_range;
    }

    const bool can_create = params.create_if_necessary && !params.must_see;
    if( atlas_salvage ) {
        return find_or_place_atlas_salvage( wr, omb, origin_pos, params, find_params, can_create );
    }
    const tripoint_abs_omt target_pos = search_or_create_standard_target(
                                            wr, omb, origin_pos, params, find_params, d, can_create );
    // If we got here and this is still invalid, it means that we couldn't find it nor create it
    // on any overmap (new or existing) within the allowed search range.
    if( target_pos.is_invalid() ) {
        debugmsg( "Unable to find and assign mission target %s within %d tiles.",
                  params.overmap_terrain.evaluate( d ), find_params.search_range );
        return std::nullopt;
    }
    return target_pos;
}

tripoint_abs_omt get_mission_om_origin( const mission_target_params &params, dialogue &d )
{
    // use the player or NPC's current position, adjust for the z value if any
    tripoint_abs_omt origin_pos = d.has_actor( false ) ? d.const_actor( false )->pos_abs_omt() :
                                  tripoint_abs_omt::invalid;
    if( !params.origin_u ) {
        npc *guy = nullptr;

        if( params.guy ) {
            guy = params.guy;
        } else if( params.mission_pointer ) {
            const ccb::sim::WorldRuntime *const wr =
                params.mission_pointer->world() != nullptr ? params.mission_pointer->world() : d.world();
            guy = wr != nullptr && wr->creatures() != nullptr ?
                  wr->creatures()->find_npc( params.mission_pointer->get_npc_id() ) : nullptr;
        }
        if( guy ) {
            origin_pos = guy->pos_abs_omt();
        }
    }
    if( params.z ) {
        origin_pos.z() = ( *params.z ).evaluate( d );
    }
    return origin_pos;
}
} // namespace

std::optional<tripoint_abs_omt> mission_util::assign_mission_target(
    const mission_target_params &params, dialogue &d )
{
    // use the player or NPC's current position, adjust for the z value if any
    tripoint_abs_omt origin_pos = get_mission_om_origin( params, d );
    if( origin_pos.is_invalid() && !params.target_var ) {
        return std::nullopt;
    }

    std::optional<tripoint_abs_omt> target_pos = find_or_create_om_terrain( origin_pos, params, d );
    if( target_pos ) {
        if( params.offset ) {
            *target_pos += *params.offset;
        }
        if( !params.overmap_special && !params.target_var &&
            rl_dist( origin_pos, *target_pos ) > local_mission_range ) {
            return std::nullopt;
        }

        // If we specified a reveal radius, then go ahead and reveal around our found position.
        if( params.reveal_radius ) {
            const ccb::sim::WorldRuntime *const wr = resolve_target_world( params, d );
            if( wr != nullptr && wr->overmaps() != nullptr ) {
                wr->overmaps()->reveal( *target_pos, ( *params.reveal_radius ).evaluate( d ) );
            }
        }

        // Set the mission target to our found position.
        params.mission_pointer->set_target( *target_pos );
    }

    return target_pos;
}

tripoint_abs_omt mission_util::get_om_terrain_pos( const mission_target_params &params,
        dialogue &d )
{
    // use the player or NPC's current position, adjust for the z value if any
    tripoint_abs_omt origin_pos = get_mission_om_origin( params, d );
    if( origin_pos.is_invalid() && !params.target_var ) {
        return origin_pos;
    }
    tripoint_abs_omt target_pos = origin_pos;
    if( !params.overmap_terrain.evaluate( d ).empty() ) {
        std::optional<tripoint_abs_omt> temp_pos = find_or_create_om_terrain( origin_pos, params, d );
        if( temp_pos ) {
            target_pos = *temp_pos;
        }
    }

    if( params.offset ) {
        target_pos += *params.offset;
    }

    // If we specified a reveal radius, then go ahead and reveal around our found position.
    if( params.reveal_radius ) {
        const ccb::sim::WorldRuntime *const wr = resolve_target_world( params, d );
        if( wr != nullptr && wr->overmaps() != nullptr ) {
            wr->overmaps()->reveal( target_pos, ( *params.reveal_radius ).evaluate( d ) );
        }
    }

    return target_pos;
}
