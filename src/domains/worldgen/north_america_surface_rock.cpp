#include "domains/worldgen/north_america_surface_rock.h"

#include <vector>

#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/map/submap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/omdata.h"
#include "sim/world/world_runtime.h"

namespace north_america
{
namespace
{
const ter_str_id ter_t_atlas_bare_rock( "t_atlas_bare_rock" );
const ter_str_id ter_t_atlas_lichen_rock( "t_atlas_lichen_rock" );
const ter_str_id ter_t_rock_floor( "t_rock_floor" );

bool natural_rock_region( const oter_id &terrain )
{
    if( !terrain ) {
        return false;
    }
    switch( terrain->get_travel_cost_type() ) {
        case oter_travel_cost_type::field:
        case oter_travel_cost_type::forest:
        case oter_travel_cost_type::shore:
        case oter_travel_cost_type::swamp:
        case oter_travel_cost_type::water:
            return true;
        default:
            return false;
    }
}

std::vector<point_sm_ms> legacy_rocks( const submap &sm )
{
    std::vector<point_sm_ms> result;
    for( int y = 0; y < SEEY; ++y ) {
        for( int x = 0; x < SEEX; ++x ) {
            const point_sm_ms p( x, y );
            const ter_id terrain = sm.get_ter( p );
            const graded_surface *grade = sm.get_grade( p );
            // Construction stamps and furnished tiles retain their saved geometry.
            if( ( terrain == ter_t_rock_floor.id() || terrain == ter_t_atlas_lichen_rock.id() ) &&
                grade != nullptr && grade->built_at == 0 && !sm.get_furn( p ) ) {
                result.push_back( p );
            }
        }
    }
    return result;
}
} // namespace

bool natural_rock_surface( const ter_id terrain )
{
    return terrain == ter_t_atlas_bare_rock.id() || terrain == ter_t_atlas_lichen_rock.id();
}

void repair_legacy_surface_rocks( const ccb::sim::WorldRuntime *world, submap &sm,
                                  const tripoint_abs_sm &position )
{
    if( position.z() != 0 || !active( world ) || !elevation_active( world ) ||
        world->overmaps() == nullptr ) {
        return;
    }
    const std::vector<point_sm_ms> rocks = legacy_rocks( sm );
    if( rocks.empty() ) {
        return;
    }
    const oter_id terrain = world->overmaps()->ter_existing( project_to<coords::omt>( position ) );
    if( !natural_rock_region( terrain ) ) {
        return;
    }
    const point_abs_ms origin = project_to<coords::ms>( position.xy() );
    for( const point_sm_ms &p : rocks ) {
        const ter_id rock = sm.get_ter( p ) == ter_t_rock_floor.id() ?
                            ter_t_atlas_bare_rock.id() : ter_t_atlas_lichen_rock.id();
        const detail::rock_surface surface = detail::shore_rock_surface( world, origin + p.raw(), rock );
        if( sm.get_ter( p ) != surface.terrain ) {
            sm.set_ter( p, surface.terrain );
        }
        if( sm.get_grade( p )->centimetres != surface.elevation_cm ) {
            sm.set_grade( p, { surface.elevation_cm, 0 } );
        }
    }
}
} // namespace north_america
