#include "domains/map/map_extras.h"

#include "domains/systems/catacharset.h"
#include "domains/systems/color.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/translation.h"
#include <array>
#include <cstdlib>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/map/cellular_automata.h"
#include "domains/character/character_id.h"
#include "domains/worldgen/city.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enums.h"
#include "domains/map/field_type.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/creatures/fungal_effects.h"
#include "domains/systems/generic_factory.h"
#include "domains/items/item_group.h"
#include "domains/map/line.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/worldgen/north_america_soil.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/worldgen/mapgen.h"
#include "domains/worldgen/mapgen_functions.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "domains/systems/mapgendata.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/point.h"
#include "domains/worldgen/regional_settings.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/sets_intersect.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_group.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/systems/weighted_list.h"
#include "domains/map/map_destruction_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/vehicles/vehicle_collision.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_topology_ops.h"

#include "domains/map/map_extras_split_internal.h"

static const furn_str_id furn_f_cattails( "f_cattails" );
static const furn_str_id furn_f_lilypad( "f_lilypad" );
static const furn_str_id furn_f_lotus( "f_lotus" );
static const furn_str_id furn_f_wreckage( "f_wreckage" );
static const itype_id itype_chunk_sulfur( "chunk_sulfur" );
static const itype_id itype_stick( "stick" );
static const itype_id itype_stick_long( "stick_long" );
static const itype_id itype_withered( "withered" );
static const mongroup_id GROUP_FISH( "GROUP_FISH" );
static const mongroup_id GROUP_MIL_PASSENGER( "GROUP_MIL_PASSENGER" );
static const mongroup_id GROUP_MIL_PILOT( "GROUP_MIL_PILOT" );
static const mongroup_id GROUP_MIL_WEAK( "GROUP_MIL_WEAK" );
static const mongroup_id GROUP_NETHER_PORTAL( "GROUP_NETHER_PORTAL" );
static const relic_procgen_id relic_procgen_data_alien_reality( "alien_reality" );
static const ter_str_id ter_t_grass( "t_grass" );
static const ter_str_id ter_t_grass_dead( "t_grass_dead" );
static const ter_str_id ter_t_grass_golf( "t_grass_golf" );
static const ter_str_id ter_t_grass_long( "t_grass_long" );
static const ter_str_id ter_t_grass_tall( "t_grass_tall" );
static const ter_str_id ter_t_grass_white( "t_grass_white" );
static const ter_str_id ter_t_lava( "t_lava" );
static const ter_str_id ter_t_moss( "t_moss" );
static const ter_str_id ter_t_pit( "t_pit" );
static const ter_str_id ter_t_stump( "t_stump" );
static const ter_str_id ter_t_tree_birch( "t_tree_birch" );
static const ter_str_id ter_t_tree_birch_harvested( "t_tree_birch_harvested" );
static const ter_str_id ter_t_tree_dead( "t_tree_dead" );
static const ter_str_id ter_t_tree_deadpine( "t_tree_deadpine" );
static const ter_str_id ter_t_tree_hickory( "t_tree_hickory" );
static const ter_str_id ter_t_tree_hickory_dead( "t_tree_hickory_dead" );
static const ter_str_id ter_t_tree_hickory_harvested( "t_tree_hickory_harvested" );
static const ter_str_id ter_t_tree_pine( "t_tree_pine" );
static const ter_str_id ter_t_tree_willow( "t_tree_willow" );
static const ter_str_id ter_t_trunk( "t_trunk" );
static const ter_str_id ter_t_water_dp( "t_water_dp" );
static const ter_str_id ter_t_water_moving_dp( "t_water_moving_dp" );
static const ter_str_id ter_t_water_moving_sh( "t_water_moving_sh" );
static const ter_str_id ter_t_water_sh( "t_water_sh" );
static const ter_str_id ter_t_pond_water_sh( "t_pond_water_sh" );
static const ter_str_id ter_t_pond_water_dp( "t_pond_water_dp" );
static const vgroup_id VehicleGroup_crashed_helicopters( "crashed_helicopters" );

using ccb::internal::map_extras_split::GROUP_FUNGI_FUNGALOID;
using ccb::internal::map_extras_split::ter_t_dirt;
using ccb::internal::map_extras_split::ter_t_dirtmound;

namespace MapExtras
{

bool mx_null( map &, const tripoint_abs_sm & )
{
    debugmsg( "Tried to generate null map extra." );

    return false;
}

static void dead_vegetation_parser( map &m, const tripoint_bub_ms &loc )
{
    // furniture plants die to withered plants
    const furn_t &fid = m.furn( loc ).obj();
    if( fid.has_flag( ter_furn_flag::TFLAG_PLANT ) || fid.has_flag( ter_furn_flag::TFLAG_FLOWER ) ||
        fid.has_flag( ter_furn_flag::TFLAG_ORGANIC ) ) {
        m.i_clear( loc );
        m.furn_set( loc, furn_str_id::NULL_ID() );
        m.spawn_item( loc, itype_withered );
    }
    // terrain specific conversions
    const ter_id &tid = m.ter( loc );
    static const std::map<ter_id, ter_str_id> dies_into {{
            {ter_t_grass, ter_t_grass_dead},
            {ter_t_grass_long, ter_t_grass_dead},
            {ter_t_grass_tall, ter_t_grass_dead},
            {ter_t_moss, ter_t_grass_dead},
            {ter_t_tree_pine, ter_t_tree_deadpine},
            {ter_t_tree_birch, ter_t_tree_birch_harvested},
            {ter_t_tree_willow, ter_t_tree_dead},
            {ter_t_tree_hickory, ter_t_tree_hickory_dead},
            {ter_t_tree_hickory_harvested, ter_t_tree_hickory_dead},
            {ter_t_grass_golf, ter_t_grass_dead},
            {ter_t_grass_white, ter_t_grass_dead},
        }};

    const auto iter = dies_into.find( north_america::canonical_soil( tid ) );
    if( iter != dies_into.end() ) {
        m.ter_set( loc, north_america::preserve_soil( tid, iter->second.id() ) );
    }
    // non-specific small vegetation falls into sticks, large dies and randomly falls
    const ter_t &tr = tid.obj();
    if( tr.has_flag( ter_furn_flag::TFLAG_SHRUB ) ) {
        m.ter_set( loc, ter_t_dirt );
        if( ccb::sim::random::chance( m.world(),  2 ) ) {
            m.spawn_item( loc, itype_stick );
        }
    } else if( tr.has_flag( ter_furn_flag::TFLAG_TREE ) ) {
        if( ccb::sim::random::chance( m.world(),  4 ) ) {
            m.ter_set( loc, ter_t_trunk );
        } else if( ccb::sim::random::chance( m.world(),  4 ) ) {
            m.ter_set( loc, ter_t_stump );
        } else {
            m.ter_set( loc, ter_t_tree_dead );
        }
    } else if( tr.has_flag( ter_furn_flag::TFLAG_YOUNG ) ) {
        m.ter_set( loc, ter_t_dirt );
        if( ccb::sim::random::chance( m.world(),  2 ) ) {
            m.spawn_item( loc, itype_stick_long );
        }
    }
}

static void delete_items_at_mount( vehicle &veh, const point_rel_ms &pt )
{
    for( const int idx_cargo : veh.parts_at_relative( pt, /* use_cache = */ true ) ) {
        vehicle_part &vp_cargo = veh.part( idx_cargo );
        veh.get_items( vp_cargo ).clear();
    }
}

bool mx_helicopter( map &m, const tripoint_abs_sm &abs_sub )
{
    point_bub_ms c = rng_map_point<point_bub_ms>( m.world(), 6 );

    for( int x = 0; x < SEEX * 2; x++ ) {
        for( int y = 0; y < SEEY * 2; y++ ) {
            const tripoint_bub_ms pos( x,  y, abs_sub.z() );
            if( m.veh_at( pos ) &&
                m.ter( pos )->has_flag( ter_furn_flag::TFLAG_DIGGABLE ) ) {
                m.ter_set( pos, ter_t_dirtmound );
            } else {
                if( x >= c.x() - dice( m.world(),  1, 5 ) && x <= c.x() + dice( m.world(),  1, 5 ) &&
                    y >= c.y() - dice( m.world(),  1, 5 ) &&
                    y <= c.y() + dice( m.world(),  1, 5 ) ) {
                    if( ccb::sim::random::chance( m.world(),  7 ) &&
                        m.ter( pos )->has_flag( ter_furn_flag::TFLAG_DIGGABLE ) ) {
                        m.ter_set( pos, ter_t_dirtmound );
                    }
                }
                if( x >= c.x() - dice( m.world(),  1, 6 ) && x <= c.x() + dice( m.world(),  1, 6 ) &&
                    y >= c.y() - dice( m.world(),  1, 6 ) &&
                    y <= c.y() + dice( m.world(),  1, 6 ) ) {
                    if( !ccb::sim::random::chance( m.world(),  5 ) ) {
                        m.make_rubble( pos, furn_f_wreckage, true );
                        if( m.ter( pos )->has_flag( ter_furn_flag::TFLAG_DIGGABLE ) ) {
                            m.ter_set( pos, ter_t_dirtmound );
                        }
                    } else if( ccb::domains::maps::is_bashable( m,  pos ) ) {
                        ccb::domains::maps::destroy( m,  pos, true );
                        if( m.ter( pos )->has_flag( ter_furn_flag::TFLAG_DIGGABLE ) ) {
                            m.ter_set( pos, ter_t_dirtmound );
                        }
                    }

                } else if( ccb::sim::random::chance( m.world(),  4 + ( std::abs( x - c.x() ) + std::abs( y -
                                         c.y() ) ) ) ) { // 1 in 10 chance of being wreckage anyway
                    m.make_rubble( pos, furn_f_wreckage, true );
                    if( !ccb::sim::random::chance( m.world(),  3 ) ) {
                        if( m.ter( pos )->has_flag( ter_furn_flag::TFLAG_DIGGABLE ) ) {
                            m.ter_set( pos, ter_t_dirtmound );
                        }
                    }
                }
            }
        }
    }

    units::angle dir1 = random_direction( m.world() );

    vproto_id crashed_hull = VehicleGroup_crashed_helicopters->pick( m.world() );

    tripoint_bub_ms wreckage_pos;
    {
        // veh should fall out of scope, don't actually use it, create the vehicle so
        // we can rotate it and calculate its bounding box, but don't place it on the map.
        vehicle veh( crashed_hull );
        ccb::domains::vehicles::kinematics::turn( veh,  dir1 );
        // Find where the center of the vehicle is and adjust the spawn position to get it centered in the
        // debris area.
        const bounding_box bbox = ccb::domains::vehicles::topology::get_bounding_box( veh );

        point_rel_ms center_offset = {( bbox.p1.x() + bbox.p2.x() ) / 2, ( bbox.p1.y() + bbox.p2.y() ) / 2};
        // Clamp x1 & y1 such that no parts of the vehicle extend over the border of the submap.

        wreckage_pos = { clamp( c.x() - center_offset.x(), std::abs( bbox.p1.x() ), SEEX * 2 - 1 - std::abs( bbox.p2.x() ) ),
                         clamp( c.y() - center_offset.y(), std::abs( bbox.p1.y() ), SEEY * 2 - 1 - std::abs( bbox.p2.y() ) ),
                         abs_sub.z()
                       };
    }

    vehicle *wreckage = m.add_vehicle( crashed_hull, wreckage_pos, dir1,
                                       ccb::sim::random::range( m.world(),  1, 33 ),
                                       veh_spawn_status::DISABLED );

    const auto controls_at = [&m]( vehicle * wreckage, const tripoint_bub_ms & pos ) {
        return !wreckage->get_parts_at( &m, pos, "CONTROLS", part_status_flag::any ).empty() ||
               !wreckage->get_parts_at( &m, pos, "CTRL_ELECTRONIC", part_status_flag::any ).empty();
    };

    if( wreckage != nullptr ) {
        const int clowncar_factor = dice( m.world(),  1, 8 );

        switch( clowncar_factor ) {
            case 1:
            case 2:
            case 3:
                // Full clown car
                for( const vpart_reference &vp : wreckage->get_any_parts( VPFLAG_SEATBELT ) ) {
                    const tripoint_bub_ms pos = vp.pos_bub( m );
                    // Spawn pilots in seats with controls.CTRL_ELECTRONIC
                    if( controls_at( wreckage, pos ) ) {
                        m.place_spawns( GROUP_MIL_PILOT, 1, pos.xy(), pos.xy(), pos.z(), 1, true );
                    } else {
                        m.place_spawns( GROUP_MIL_PASSENGER, 1, pos.xy(), pos.xy(), pos.z(), 1, true );
                    }
                    delete_items_at_mount( *wreckage, vp.mount_pos() ); // delete corpse items
                }
                break;
            case 4:
            case 5:
                // 2/3rds clown car
                for( const vpart_reference &vp : wreckage->get_any_parts( VPFLAG_SEATBELT ) ) {
                    const tripoint_bub_ms pos = vp.pos_bub( m );
                    // Spawn pilots in seats with controls.
                    if( controls_at( wreckage, pos ) ) {
                        m.place_spawns( GROUP_MIL_PILOT, 1, pos.xy(), pos.xy(), pos.z(), 1, true );
                    } else {
                        m.place_spawns( GROUP_MIL_WEAK, 2, pos.xy(), pos.xy(), pos.z(), 1, true );
                    }
                    delete_items_at_mount( *wreckage, vp.mount_pos() ); // delete corpse items
                }
                break;
            case 6:
                // Just pilots
                for( const vpart_reference &vp : wreckage->get_any_parts( VPFLAG_CONTROLS ) ) {
                    const tripoint_bub_ms pos = vp.pos_bub( m );
                    m.place_spawns( GROUP_MIL_PILOT, 1, pos.xy(), pos.xy(), pos.z(), 1, true );
                    delete_items_at_mount( *wreckage, vp.mount_pos() ); // delete corpse items
                }
                break;
            case 7:
            // Empty clown car
            case 8:
            default:
                break;
        }
        if( !ccb::sim::random::chance( m.world(),  4 ) ) {
            ccb::domains::vehicles::collision::smash( *( wreckage ),  m, 0.8f, 1.2f, 1.0f, { dice( m.world(),  1, 8 ) - 5, dice( m.world(),  1, 8 ) - 5 },
                    6 + dice( m.world(),  1,
                              10 ) );
        } else {
            ccb::domains::vehicles::collision::smash( *( wreckage ),  m, 0.1f, 0.9f, 1.0f, { dice( m.world(),  1, 8 ) - 5, dice( m.world(),  1, 8 ) - 5 },
                    6 + dice( m.world(),  1,
                              10 ) );
        }
    }

    return true;
}

static void place_fumarole( map &m, const point_bub_ms &p1, const point_bub_ms &p2,
                            std::set<point_bub_ms> &ignited )
{
    // Tracks points nearby for ignition after the lava is placed
    //std::set<point_bub_ms> ignited;

    std::vector<point_bub_ms> fumarole = line_to( p1, p2, 0 );
    for( point_bub_ms &i : fumarole ) {
        m.ter_set( i, ter_t_lava );

        // Add all adjacent tiles (even on diagonals) for possible ignition
        // Since they're being added to a set, duplicates won't occur
        ignited.insert( ( i + point::north_west ) );
        ignited.insert( ( i + point::north ) );
        ignited.insert( ( i + point::north_east ) );
        ignited.insert( ( i + point::west ) );
        ignited.insert( ( i + point::east ) );
        ignited.insert( ( i + point::south_west ) );
        ignited.insert( ( i + point::south ) );
        ignited.insert( ( i + point::south_east ) );

        if( ccb::sim::random::chance( m.world(),  6 ) ) {
            m.spawn_item( i + point::north_west, itype_chunk_sulfur );
        }
    }

}

bool mx_portal_in( map &m, const tripoint_abs_sm &abs_sub )
{
    static constexpr int omt_size = SEEX * 2;
    // minimum 9 tiles from the edge because ARTPROP_FRACTAL calls
    // create_anomaly at an offset of 4, and create_anomaly generates a
    // furniture circle around that of radius 5.
    static constexpr int min_coord = 9;
    static constexpr int max_coord = omt_size - 1 - min_coord;
    static_assert( min_coord < max_coord, "no space for randomness" );
    const tripoint_bub_ms portal_location{
        ccb::sim::random::range( m.world(),  min_coord, max_coord ), ccb::sim::random::range( m.world(),  min_coord, max_coord ), abs_sub.z()};
    const point_bub_ms p( portal_location.xy() );

    switch( ccb::sim::random::range( m.world(),  1, 6 ) ) {
        //Mycus spreading through the portal
        case 1: {
            m.add_field( portal_location, fd_fatigue, 3 );
            fungal_effects fe;
            for( const tripoint_bub_ms &loc : m.points_in_radius( portal_location, 5 ) ) {
                if( ccb::sim::random::chance( m.world(),  3 ) ) {
                    fe.marlossify( m, loc );
                }
            }
            //50% chance to spawn pouf-maker
            m.place_spawns( GROUP_FUNGI_FUNGALOID, 2, p + point::north_west, p + point::south_east,
                            portal_location.z(), 1, true );
            break;
        }
        //Netherworld monsters spawning around the portal
        case 2: {
            m.add_field( portal_location, fd_fatigue, 3 );
            for( const tripoint_bub_ms &loc : m.points_in_radius( portal_location, 5 ) ) {
                m.place_spawns( GROUP_NETHER_PORTAL, 15, loc.xy(), loc.xy(), loc.z(), 1, true );
            }
            break;
        }
        //Several cracks in the ground originating from the portal
        case 3: {
            m.add_field( portal_location, fd_fatigue, 3 );
            for( int i = 0; i < ccb::sim::random::range( m.world(),  1, 10 ); i++ ) {
                tripoint_bub_ms end_location = rng_map_point<tripoint_bub_ms>( m.world(), 0, abs_sub.z() );
                std::vector<tripoint_bub_ms> failure = line_to( portal_location, end_location );
                for( tripoint_bub_ms &i : failure ) {
                    m.ter_set( tripoint_bub_ms{ i.xy(), abs_sub.z()}, ter_t_pit );
                }
            }
            break;
        }
        //Radiation from the portal killed the vegetation
        case 4: {
            m.add_field( portal_location, fd_fatigue, 3 );
            const int rad = 5;
            for( int i = p.x() - rad; i <= p.x() + rad; i++ ) {
                for( int j = p.y() - rad; j <= p.y() + rad; j++ ) {
                    if( trig_dist( p.raw(), point( i, j ) ) + ccb::sim::random::range( m.world(),  0, 3 ) <= rad ) {
                        const tripoint_bub_ms loc( i, j, abs_sub.z() );
                        dead_vegetation_parser( m, loc );
                        ccb::domains::maps::adjust_radiation( m,  loc.xy(), ccb::sim::random::range( m.world(),  20, 40 ) );
                    }
                }
            }
            break;
        }
        //Lava seams originating from the portal
        case 5: {
            if( abs_sub.z() <= 0 ) {
                point_bub_ms p1( ccb::sim::random::range( m.world(),  1,    SEEX     - 3 ),
                                 ccb::sim::random::range( m.world(),  1,    SEEY     - 3 ) );
                point_bub_ms p2( ccb::sim::random::range( m.world(),  SEEX, SEEX * 2 - 3 ),
                                 ccb::sim::random::range( m.world(),  SEEY, SEEY * 2 - 3 ) );
                // Pick a random cardinal direction to also spawn lava in
                // This will make the lava a single connected line, not just on diagonals
                static const std::array<direction, 4> possibilities = { { direction::EAST, direction::WEST, direction::NORTH, direction::SOUTH } };
                const direction extra_lava_dir = random_entry( m.world(),  possibilities );
                point_rel_ms extra;
                switch( extra_lava_dir ) {
                    case direction::NORTH:
                        extra.y() = -1;
                        break;
                    case direction::EAST:
                        extra.x() = 1;
                        break;
                    case direction::SOUTH:
                        extra.y() = 1;
                        break;
                    case direction::WEST:
                        extra.x() = -1;
                        break;
                    default:
                        break;
                }

                const tripoint_bub_ms portal_location = { p1 + tripoint_rel_ms( extra, abs_sub.z() ) };
                m.add_field( portal_location, fd_fatigue, 3 );

                std::set<point_bub_ms> ignited;
                place_fumarole( m, p1, p2, ignited );
                place_fumarole( m, p1 + extra, p2 + extra,
                                ignited );

                for( const point_bub_ms &i : ignited ) {
                    // Don't need to do anything to tiles that already have lava on them
                    if( m.ter( i ) != ter_t_lava ) {
                        // Spawn an intense but short-lived fire
                        // Any furniture or buildings will catch fire, otherwise it will burn out quickly
                        m.add_field( tripoint_bub_ms( i, abs_sub.z() ), fd_fire, 15, 1_minutes );
                    }
                }
            }
            break;
        }
        //Anomaly caused by the portal and spawned an artifact
        case 6: {
            m.add_field( portal_location, fd_fatigue, 3 );
            artifact_natural_property prop =
                static_cast<artifact_natural_property>( ccb::sim::random::range( m.world(),  ARTPROP_NULL + 1,
                        ARTPROP_MAX - 1 ) );
            ccb::domains::maps::create_anomaly( m,  portal_location, prop );
            ccb::domains::maps::spawn_artifact( m,  p + tripoint( ccb::sim::random::range( m.world(),  -1, 1 ),
                                                ccb::sim::random::range( m.world(),  -1, 1 ), abs_sub.z() ),
                                                relic_procgen_data_alien_reality, 5, 1000, -2000, true );
            break;
        }
    }

    return true;
}

static bool mx_helper_clone_plant( map &m, const tripoint_abs_sm &abs_sub, ter_furn_flag tfflag )
{
    // From wikipedia - The main meaning of "grove" is a group of trees that grow close together,
    // generally without many bushes or other plants underneath.

    // This map extra helper finds the first appropriately flagged terrain in the area, and then
    // converts all trees, young trees, and shrubs in the area into that type.

    ter_id tree;
    bool found_tree = false;
    for( int i = 0; !found_tree && i < SEEX * 2; i++ ) {
        for( int j = 0; !found_tree && j < SEEY * 2; j++ ) {
            const tripoint_bub_ms location( i, j, abs_sub.z() );
            if( m.has_flag_ter( tfflag, location ) ) {
                tree = m.ter( location );
                found_tree = true;
            }
        }
    }

    if( !found_tree ) {
        return false;
    }

    for( int i = 0; i < SEEX * 2; i++ ) {
        for( int j = 0; j < SEEY * 2; j++ ) {
            const tripoint_bub_ms location( i, j, abs_sub.z() );
            if( m.has_flag_ter( ter_furn_flag::TFLAG_SHRUB, location ) ||
                m.has_flag_ter( ter_furn_flag::TFLAG_TREE, location ) ||
                m.has_flag_ter( ter_furn_flag::TFLAG_YOUNG, location ) ) {
                m.ter_set( location, tree );
            }
        }
    }

    return true;
}

bool mx_shrubbery( map &m, const tripoint_abs_sm &abs_sub )
{
    return mx_helper_clone_plant( m, abs_sub, ter_furn_flag::TFLAG_SHRUB );
}

bool mx_grove( map &m, const tripoint_abs_sm &abs_sub )
{
    return mx_helper_clone_plant( m, abs_sub, ter_furn_flag::TFLAG_TREE );
}

bool mx_pond( map &m, const tripoint_abs_sm &abs_sub )
{
    // This map extra creates small ponds using a simple cellular automaton.

    constexpr int width = SEEX * 2;
    constexpr int height = SEEY * 2;

    // Generate the cells for our lake.
    std::vector<std::vector<int>> current = CellularAutomata::generate_cellular_automaton( width,
                                            height, 55, 5, 4, 3, m.world() );

    // Loop through and turn every live cell into water.
    // Do a roll for our three possible lake types:
    // - all deep water
    // - all shallow water
    // - shallow water on the shore, deep water in the middle
    const int lake_type = ccb::sim::random::range( m.world(),  1, 3 );
    for( int i = 0; i < width; i++ ) {
        for( int j = 0; j < height; j++ ) {
            if( current[i][j] == 1 ) {
                const tripoint_bub_ms location( i, j, abs_sub.z() );
                m.furn_set( location, furn_str_id::NULL_ID() );

                switch( lake_type ) {
                    case 1:
                        m.ter_set( location, ter_t_pond_water_sh );
                        break;
                    case 2:
                        m.ter_set( location, ter_t_pond_water_dp );
                        break;
                    case 3:
                        const int neighbors = CellularAutomata::neighbor_count( current, width, height, point( i, j ) );
                        if( neighbors == 8 ) {
                            m.ter_set( location, ter_t_pond_water_dp );
                        } else {
                            m.ter_set( location, ter_t_pond_water_sh );
                        }
                        break;
                }
            }
        }
    }

    m.place_spawns( GROUP_FISH, 1, point_bub_ms::zero, point_bub_ms( width, height ),
                    abs_sub.z(),
                    0.15f );
    return true;
}

bool mx_reed( map &m, const tripoint_abs_sm &abs_sub )
{
    // This map extra is for populating river banks, lake shores, etc. with
    // water vegetation

    // intensity consistent for whole overmap terrain bit
    // so vegetation is placed from one_in(1) = full overgrowth
    // to one_in(4) = 1/4 of terrain;
    int intensity = ccb::sim::random::range( m.world(),  1, 4 );

    const auto near_water = [ &m ]( tripoint_bub_ms loc ) {

        for( const tripoint_bub_ms &p : m.points_in_radius( loc, 1 ) ) {
            if( p == loc ) {
                continue;
            }
            const ter_id &t = m.ter( p );
            if( t == ter_t_water_moving_sh || t == ter_t_water_sh ||
                t == ter_t_water_moving_dp || t == ter_t_water_dp ) {
                return true;
            }
        }
        return false;
    };

    weighted_int_list<furn_id> vegetation;
    vegetation.add( furn_f_cattails, 15 );
    vegetation.add( furn_f_lotus, 5 );
    vegetation.add( furn_id( "f_purple_loosestrife" ), 1 );
    vegetation.add( furn_f_lilypad, 1 );
    for( int i = 0; i < SEEX * 2; i++ ) {
        for( int j = 0; j < SEEY * 2; j++ ) {
            const tripoint_bub_ms loc( i, j, abs_sub.z() );
            const ter_id &ter_loc = m.ter( loc );
            if( ( ter_loc == ter_t_water_sh || ter_loc == ter_t_water_moving_sh ) &&
                ccb::sim::random::chance( m.world(),  intensity ) ) {
                m.furn_set( loc, vegetation.pick( ccb::sim::random::bits( m.world() ) )->id() );
            }
            // tall grass imitates reed
            if( ( ter_loc == ter_t_dirt || ter_loc == ter_t_grass ) &&
                ccb::sim::random::chance( m.world(),  near_water( loc ) ? intensity : 7 ) ) {
                m.ter_set( loc, ter_t_grass_tall );
            }
        }
    }

    return true;
}

} // namespace MapExtras
