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

static const flag_id json_flag_FILTHY( "FILTHY" );
static const furn_str_id furn_f_barricade_road( "f_barricade_road" );
static const furn_str_id furn_f_beach_log( "f_beach_log" );
static const furn_str_id furn_f_beach_seaweed( "f_beach_seaweed" );
static const furn_str_id furn_f_boulder_large( "f_boulder_large" );
static const furn_str_id furn_f_boulder_medium( "f_boulder_medium" );
static const furn_str_id furn_f_boulder_small( "f_boulder_small" );
static const furn_str_id furn_f_crate_c( "f_crate_c" );
static const item_group_id Item_spawn_data_ammo_casings( "ammo_casings" );
static const item_group_id Item_spawn_data_everyday_corpse( "everyday_corpse" );
static const item_group_id Item_spawn_data_map_extra_casings( "map_extra_casings" );
static const item_group_id Item_spawn_data_mine_equipment( "mine_equipment" );
static const item_group_id Item_spawn_data_remains_human_generic( "remains_human_generic" );
static const itype_id itype_material_soil( "material_soil" );
static const itype_id itype_sheet_cotton( "sheet_cotton" );
static const mongroup_id GROUP_FUNGI_QUEEN( "GROUP_FUNGI_QUEEN" );
static const mongroup_id GROUP_STRAY_DOGS( "GROUP_STRAY_DOGS" );
static const oter_type_str_id oter_type_road( "road" );
static const ter_str_id ter_t_coast_rock_surf( "t_coast_rock_surf" );
static const ter_str_id ter_t_pavement( "t_pavement" );
static const ter_str_id ter_t_pit_shallow( "t_pit_shallow" );
static const ter_str_id ter_t_sand( "t_sand" );
static const ter_str_id ter_t_swater_surf( "t_swater_surf" );
static const ter_str_id ter_t_tidepool( "t_tidepool" );
static const vproto_id vehicle_prototype_excavator( "excavator" );
static const vproto_id vehicle_prototype_road_roller( "road_roller" );

using ccb::internal::map_extras_split::GROUP_FUNGI_FUNGALOID;
using ccb::internal::map_extras_split::map_extra_mx_fungal_zone;
using ccb::internal::map_extras_split::ter_t_dirt;
using ccb::internal::map_extras_split::ter_t_dirtmound;

namespace MapExtras
{

struct roadworks_layout {
    point_bub_ms defects_from;
    point_bub_ms defects_to;
    point_bub_ms defects_centered;
    tripoint_bub_ms veh;
    point_bub_ms equipment;
};

static bool resolve_roadworks_orientation( const ccb::sim::WorldRuntime *world,
        const tripoint_abs_sm &abs_sub, bool &straight, int &turns )
{
    if( world == nullptr || world->overmaps() == nullptr ) {
        return false;
    }
    const tripoint_abs_omt abs_omt( coords::project_to<coords::omt>( abs_sub ) );
    overmapbuffer &omb = *world->overmaps();
    const oter_id &north = omb.ter( abs_omt + point::north );
    const oter_id &south = omb.ter( abs_omt + point::south );
    const oter_id &west = omb.ter( abs_omt + point::west );
    const oter_id &east = omb.ter( abs_omt + point::east );

    const bool road_at_north = north->get_type_id() == oter_type_road;
    const bool road_at_south = south->get_type_id() == oter_type_road;
    const bool road_at_west = west->get_type_id() == oter_type_road;
    const bool road_at_east = east->get_type_id() == oter_type_road;

    straight = true;
    turns = -1;
    if( road_at_north && road_at_south && !road_at_east && !road_at_west ) {
        turns = ccb::sim::random::chance( omb.world(),  2 ) ? 0 : 2;
    } else if( road_at_west && road_at_east && !road_at_north && !road_at_south ) {
        turns = ccb::sim::random::chance( omb.world(),  2 ) ? 1 : 3;
    } else if( road_at_north && road_at_east && !road_at_west && !road_at_south ) {
        straight = false;
        turns = 0;
    } else if( road_at_south && road_at_west && !road_at_east && !road_at_north ) {
        straight = false;
        turns = 2;
    } else if( road_at_north && road_at_west && !road_at_east && !road_at_south ) {
        straight = false;
        turns = 3;
    } else if( road_at_south && road_at_east && !road_at_west && !road_at_north ) {
        straight = false;
        turns = 1;
    } else {
        return false; // crossroads and strange roads - no generation, bail out
    }
    return true;
}

static roadworks_layout place_roadworks_barricades( map &m, const tripoint_abs_sm &abs_sub,
        bool straight, int turns )
{
    roadworks_layout layout;
    if( straight ) {
        line_furn( &m, furn_f_barricade_road,
                   point_bub_ms( 4, 0 ).rotate_in_map( turns ), point_bub_ms( 11, 7 ).rotate_in_map( turns ),
                   abs_sub.z() );
        line_furn( &m, furn_f_barricade_road,
                   point_bub_ms( 11, 8 ).rotate_in_map( turns ), point_bub_ms( 11, 15 ).rotate_in_map( turns ),
                   abs_sub.z() );
        line_furn( &m, furn_f_barricade_road,
                   point_bub_ms( 11, 16 ).rotate_in_map( turns ), point_bub_ms( 4, 23 ).rotate_in_map( turns ),
                   abs_sub.z() );
        layout.defects_from = point_bub_ms( 9, 7 ).rotate_in_map( turns );
        layout.defects_to = point_bub_ms( 4, 16 ).rotate_in_map( turns );
        layout.defects_centered = point_bub_ms( ccb::sim::random::range( m.world(),  4, 7 ),
                                                ccb::sim::random::range( m.world(),  10, 16 ) ).rotate_in_map( turns );
        layout.veh = tripoint_bub_ms( ccb::sim::random::range( m.world(),  4, 6 ),
                                      ccb::sim::random::range( m.world(),  8, 10 ), abs_sub.z() ).rotate_in_map( turns );
        layout.equipment = ccb::sim::random::chance( m.world(),  2 ) ?
                           point_bub_ms( ccb::sim::random::range( m.world(),  0, 4 ), ccb::sim::random::range( m.world(),  1,
                                         2 ) ).rotate_in_map( turns ) :
                           point_bub_ms( ccb::sim::random::range( m.world(),  0, 4 ), ccb::sim::random::range( m.world(),  21,
                                         22 ) ).rotate_in_map( turns );
    } else {
        line_furn( &m, furn_f_barricade_road,
                   // NOLINTNEXTLINE(cata-use-named-point-constants)
                   point_bub_ms( 1, 0 ).rotate_in_map( turns ), point_bub_ms( 11, 0 ).rotate_in_map( turns ),
                   abs_sub.z() );
        line_furn( &m, furn_f_barricade_road,
                   point_bub_ms( 12, 0 ).rotate_in_map( turns ), point_bub_ms( 23, 10 ).rotate_in_map( turns ),
                   abs_sub.z() );
        line_furn( &m, furn_f_barricade_road,
                   point_bub_ms( 23, 22 ).rotate_in_map( turns ), point_bub_ms( 23, 11 ).rotate_in_map( turns ),
                   abs_sub.z() );
        switch( ccb::sim::random::range( m.world(),  1, 3 ) ) {
            case 1:
                layout.defects_from = point_bub_ms( 9, 8 ).rotate_in_map( turns );
                layout.defects_to = point_bub_ms( 14, 3 ).rotate_in_map( turns );
                break;
            case 2:
                layout.defects_from = point_bub_ms( 12, 11 ).rotate_in_map( turns );
                layout.defects_to = point_bub_ms( 17, 6 ).rotate_in_map( turns );
                break;
            case 3:
                layout.defects_from = point_bub_ms( 16, 15 ).rotate_in_map( turns );
                layout.defects_to = point_bub_ms( 21, 10 ).rotate_in_map( turns );
                break;
        }
        layout.defects_centered = point_bub_ms( ccb::sim::random::range( m.world(),  8, 14 ),
                                                ccb::sim::random::range( m.world(),  8, 14 ) ).rotate_in_map( turns );
        layout.veh = tripoint_bub_ms( ccb::sim::random::range( m.world(),  7, 15 ),
                                      ccb::sim::random::range( m.world(),  7, 15 ), abs_sub.z() ).rotate_in_map( turns );
        layout.equipment = ccb::sim::random::chance( m.world(),  2 ) ?
                           point_bub_ms( ccb::sim::random::range( m.world(),  0, 1 ), ccb::sim::random::range( m.world(),  2,
                                         23 ) ).rotate_in_map( turns ) :
                           point_bub_ms( ccb::sim::random::range( m.world(),  0, 22 ), ccb::sim::random::range( m.world(),  22,
                                         23 ) ).rotate_in_map( turns );
    }
    return layout;
}

bool mx_roadworks( map &m, const tripoint_abs_sm &abs_sub )
{
    bool straight = true;
    int turns = -1;
    if( !resolve_roadworks_orientation( m.world(), abs_sub, straight, turns ) ) {
        return false;
    }

    weighted_int_list<ter_id> road_defects;
    road_defects.add( ter_t_pit_shallow, 15 );
    road_defects.add( ter_t_dirt, 15 );
    road_defects.add( ter_t_dirtmound, 15 );
    road_defects.add( ter_t_pavement, 55 );
    const weighted_int_list<ter_id> defects = road_defects;

    const roadworks_layout layout = place_roadworks_barricades( m, abs_sub, straight, turns );

    // road defects generator
    switch( ccb::sim::random::range( m.world(),  1, 5 ) ) {
        case 1:
            square( &m, defects, layout.defects_from, layout.defects_to );
            break;
        case 2:
            rough_circle( &m, ter_t_pit_shallow, layout.defects_centered, ccb::sim::random::range( m.world(),
                          2, 4 ) );
            break;
        case 3:
            circle( &m, ter_t_pit_shallow, layout.defects_centered, ccb::sim::random::range( m.world(),  2,
                    4 ) );
            break;
        case 4:
            rough_circle( &m, ter_t_dirtmound, layout.defects_centered, ccb::sim::random::range( m.world(),  2,
                          4 ) );
            break;
        case 5:
            circle( &m, ter_t_dirtmound, layout.defects_centered, ccb::sim::random::range( m.world(),  2, 4 ) );
            break;
    }
    // soil generator
    for( int i = 1; i <= 10; i++ ) {
        m.spawn_item( point_bub_ms( ccb::sim::random::range( m.world(),  layout.defects_from.x(),
                                    layout.defects_to.x() ),
                                    ccb::sim::random::range( m.world(),  layout.defects_from.y(), layout.defects_to.y() ) ),
                      itype_material_soil );
    }
    // vehicle placer
    switch( ccb::sim::random::range( m.world(),  1, 6 ) ) {
        case 1:
            m.add_vehicle( vehicle_prototype_road_roller, layout.veh, random_direction( m.world() ) );
            break;
        case 2:
            m.add_vehicle( vehicle_prototype_excavator, layout.veh, random_direction( m.world() ) );
            break;
        case 3:
        case 4:
        case 5:
        case 6:
            break;
    }
    // equipment placer
    if( ccb::sim::random::chance( m.world(),  3 ) ) {
        m.furn_set( layout.equipment, furn_f_crate_c );
        m.place_items( Item_spawn_data_mine_equipment, 100, tripoint_bub_ms( layout.equipment, abs_sub.z() ),
                       tripoint_bub_ms( layout.equipment, abs_sub.z() ), true,
                       calendar::start_of_cataclysm_for( m.world() ), 100 );
    }

    return true;
}

bool mx_casings( map &m, const tripoint_abs_sm &abs_sub )
{
    const std::vector<item> items = item_group::items_from( Item_spawn_data_ammo_casings,
                                    calendar::now( m.world() ), spawn_flags::none, m.world() );

    // Spawn a pile of casings around location
    const auto spawn_casings_pile = [&m]( const tripoint_bub_ms & location,
    const std::vector<item> &items ) {
        for( const tripoint_bub_ms &loc : m.points_in_radius( location, ccb::sim::random::range( m.world(),
                1, 2 ) ) ) {
            if( ccb::sim::random::chance( m.world(),  2 ) ) {
                m.spawn_items( loc, items );
            }
        }
    };

    //Spawn blood and bloody rag and sometimes trail of blood
    const auto spawn_blood = [&m]( const tripoint_bub_ms & location, const int radius, bool trail ) {
        if( ccb::sim::random::chance( m.world(),  2 ) ) {
            m.add_field( location, fd_blood, ccb::sim::random::range( m.world(),  1, 3 ) );
            if( ccb::sim::random::chance( m.world(),  2 ) ) {
                const tripoint_bub_ms bloody_rag_loc = random_entry( m.world(),  m.points_in_radius( location,
                                                       radius ) );
                m.spawn_item( bloody_rag_loc, itype_sheet_cotton, 1, 0,
                              calendar::start_of_cataclysm_for( m.world() ), 0, { json_flag_FILTHY } );
            }
            if( trail && ccb::sim::random::chance( m.world(),  2 ) ) {
                ccb::domains::maps::add_splatter_trail( m,  fd_blood, location,
                                                        random_entry( m.world(),  m.points_in_radius( location, ccb::sim::random::range( m.world(),  1,
                                                                4 ) ) ) );
            }
        }
    };

    // Spawn random trash
    const int num = ccb::sim::random::range( m.world(),  1, 3 );
    for( int i = 0; i < num; i++ ) {
        const std::vector<item> trash =
            item_group::items_from( Item_spawn_data_map_extra_casings, calendar::now( m.world() ),
                                    spawn_flags::none, m.world() );
        m.spawn_items( rng_map_point<tripoint_bub_ms>( m.world(), 1, abs_sub.z() ), trash );
    }

    const tripoint_bub_ms random_loc = rng_map_point<tripoint_bub_ms>( m.world(), 1, abs_sub.z() );
    switch( ccb::sim::random::range( m.world(),  1, 4 ) ) {
        //Pile of random casings in random place
        case 1: {
            spawn_casings_pile( random_loc, items );
            spawn_blood( random_loc, 3, true );
            break;
        }
        //Entire battlefield filled with casings
        case 2: {
            //Spawn casings
            for( int i = 0; i < SEEX * 2; i++ ) {
                for( int j = 0; j < SEEY * 2; j++ ) {
                    if( ccb::sim::random::chance( m.world(),  20 ) ) {
                        m.spawn_items( { i, j, abs_sub.z()}, items );
                    }
                }
            }
            spawn_blood( { SEEX, SEEY, abs_sub.z() }, ccb::sim::random::range( m.world(),  1, 10 ), false );
            break;
        }
        //Person moved and fired in some direction
        case 3: {
            //Spawn casings and blood trail along the direction of movement
            const tripoint_bub_ms to = rng_map_point<tripoint_bub_ms>( m.world(), 1, abs_sub.z() );
            std::vector<tripoint_bub_ms> casings = line_to( random_loc, to );
            for( const tripoint_bub_ms &i : casings ) {
                if( ccb::sim::random::chance( m.world(),  2 ) ) {
                    m.spawn_items( { i.xy(), abs_sub.z()}, items );
                    if( ccb::sim::random::chance( m.world(),  2 ) ) {
                        m.add_field( { i.xy(), abs_sub.z()}, fd_blood, ccb::sim::random::range( m.world(),  1, 3 ) );
                    }
                }
            }
            spawn_blood( to, 3, false );
            break;
        }
        //Two persons shot and created two piles of casings
        case 4: {
            const tripoint_bub_ms second_loc = rng_map_point<tripoint_bub_ms>( m.world(), 1, abs_sub.z() );
            const std::vector<item> second_items =
                item_group::items_from( Item_spawn_data_ammo_casings, calendar::now( m.world() ), spawn_flags::none,
                                        m.world() );
            spawn_casings_pile( random_loc, items );
            spawn_casings_pile( second_loc, second_items );
            spawn_blood( random_loc, 3, true );
            spawn_blood( second_loc, 3, true );
            break;
        }
    }

    return true;
}

bool mx_looters( map &m, const tripoint_abs_sm &abs_sub )
{
    const tripoint_bub_ms center = rng_map_point<tripoint_bub_ms>( m.world(), 4, abs_sub.z() );
    //25% chance to spawn a corpse with some blood around it
    if( ccb::sim::random::chance( m.world(),  4 ) && m.passable_through( center ) ) {
        ccb::domains::maps::add_corpse( m,  center );
        const tripoint_range<tripoint_bub_ms> points = m.points_in_radius( center, 1 );
        const int num = ccb::sim::random::range( m.world(),  1, 3 );
        for( int i = 0; i < num; i++ ) {
            m.add_field( random_entry( m.world(),  points ), fd_blood, ccb::sim::random::range( m.world(),  1,
                         3 ) );
        }
    }

    //Spawn up to 5 hostile bandits with equal chance to be ranged or melee type
    const int num_looters = ccb::sim::random::range( m.world(),  1, 5 );
    const tripoint_range<tripoint_bub_ms> looter_points = m.points_in_radius( center,
            ccb::sim::random::range( m.world(),  1, 4 ) );
    for( int i = 0; i < num_looters; i++ ) {
        const std::optional<tripoint_bub_ms> pos_ =
        random_point( m.world(),  looter_points, [&]( const tripoint_bub_ms & p ) {
            return m.passable_through( p );
        } );
        if( pos_ ) {
            m.place_npc( pos_->xy(), string_id<npc_template>( ccb::sim::random::chance( m.world(),
                         2 ) ? "thug" : "bandit" ) );
        }
    }

    return true;
}

bool mx_corpses( map &m, const tripoint_abs_sm &abs_sub )
{
    const int num_corpses = ccb::sim::random::range( m.world(),  1, 5 );
    //Spawn up to 5 human corpses in random places
    for( int i = 0; i < num_corpses; i++ ) {
        const tripoint_bub_ms corpse_location = rng_map_point<tripoint_bub_ms>( m.world(), 1, abs_sub.z() );
        if( m.passable_through( corpse_location ) ) {
            m.add_field( corpse_location, fd_blood, ccb::sim::random::range( m.world(),  1, 3 ) );
            ccb::domains::maps::put_items_from_loc( m,  Item_spawn_data_everyday_corpse, corpse_location );
            //50% chance to spawn blood in every tile around every corpse in 1-tile radius
            for( const tripoint_bub_ms &loc : m.points_in_radius( corpse_location, 1 ) ) {
                if( ccb::sim::random::chance( m.world(),  2 ) ) {
                    m.add_field( loc, fd_blood, ccb::sim::random::range( m.world(),  1, 3 ) );
                }
            }
        }
    }
    //10% chance to spawn a flock of stray dogs feeding on human flesh
    if( ccb::sim::random::chance( m.world(),  10 ) && num_corpses <= 4 ) {
        const tripoint_bub_ms corpse_location = rng_map_point<tripoint_bub_ms>( m.world(), 1, abs_sub.z() );
        const std::vector<item> gibs =
            item_group::items_from( Item_spawn_data_remains_human_generic,
                                    calendar::start_of_cataclysm_for( m.world() ), spawn_flags::none, m.world() );
        m.spawn_items( corpse_location, gibs );
        m.add_field( corpse_location, fd_gibs_flesh, ccb::sim::random::range( m.world(),  1, 3 ) );
        //50% chance to spawn gibs and dogs in every tile around what's left of human corpse in 1-tile radius
        for( const tripoint_bub_ms &loc : m.points_in_radius( corpse_location, 1 ) ) {
            if( ccb::sim::random::chance( m.world(),  2 ) ) {
                m.add_field( { loc.xy(), abs_sub.z()}, fd_gibs_flesh, ccb::sim::random::range( m.world(),  1, 3 ) );
                m.place_spawns( GROUP_STRAY_DOGS, 1, loc.xy(), loc.xy(), loc.z(), 1, true );
            }
        }
    }

    return true;
}

static bool city_has_fungal_zone( const ccb::sim::WorldRuntime *world, const tripoint_abs_sm &abs_sub )
{
    if( world == nullptr || world->overmaps() == nullptr ) {
        return false;
    }
    overmapbuffer &omb = *world->overmaps();
    const city_reference city_ref = omb.closest_city( abs_sub );
    if( !city_ref ) {
        return false;
    }

    const tripoint_abs_omt city_center = project_to<coords::omt>( city_ref.abs_sm_pos );
    for( const tripoint_abs_omt &omt : points_in_radius( city_center, city_ref.city->size ) ) {
        if( omb.extra( omt ) == map_extra_mx_fungal_zone ) {
            return true;
        }
    }

    return false;
}

bool mx_fungal_zone( map &m, const tripoint_abs_sm &abs_sub )
{
    if( city_has_fungal_zone( m.world(), abs_sub ) ) {
        return false;
    }

    // Find suitable location for fungal spire to spawn (grass, dirt etc)
    const tripoint_bub_ms omt_center = { SEEX, SEEY, abs_sub.z()};
    std::vector<tripoint_bub_ms> suitable_locations;
    for( const tripoint_bub_ms &loc : m.points_in_radius( omt_center, 10 ) ) {
        if( m.has_flag_ter( ter_furn_flag::TFLAG_DIGGABLE, loc ) ) {
            suitable_locations.push_back( loc );
        }
    }

    // If there's no suitable location found, bail out
    if( suitable_locations.empty() ) {
        return false;
    }

    const tripoint_bub_ms suitable_location = random_entry( m.world(),  suitable_locations,
            omt_center );
    m.place_spawns( GROUP_FUNGI_QUEEN, 1, suitable_location.xy(), suitable_location.xy(),
                    suitable_location.z(), 1, true );
    m.place_spawns( GROUP_FUNGI_FUNGALOID, 1,
                    suitable_location.xy() + point::north_west,
                    suitable_location.xy() + point::south_east,
                    suitable_location.z(),
                    3, true );
    return true;
}

bool mx_sandy_beach( map &m, const tripoint_abs_sm &abs_sub )
{
    weighted_int_list<furn_id> detritus;
    detritus.add( furn_f_beach_log, 10 );
    detritus.add( furn_f_beach_seaweed, 25 );
    detritus.add( furn_f_boulder_small, 20 );
    detritus.add( furn_f_boulder_medium, 10 );
    detritus.add( furn_f_boulder_large, 3 );

    for( int i = 0; i < SEEX * 2; i++ ) {
        for( int j = 0; j < SEEY * 2; j++ ) {
            const tripoint_bub_ms loc( i, j, abs_sub.z() );
            const ter_id &ter_loc = m.ter( loc );
            if( ter_loc == ter_t_sand && ccb::sim::random::chance( m.world(),  20 ) ) {
                !ccb::sim::random::chance( m.world(),  10 ) ? m.furn_set( loc,
                        detritus.pick( ccb::sim::random::bits( m.world() ) )->id() ) : m.ter_set( loc, ter_t_tidepool );
            }
            if( ter_loc == ter_t_swater_surf && ccb::sim::random::chance( m.world(),  10 ) ) {
                m.ter_set( loc, ter_t_coast_rock_surf );
            }
        }
    }

    return true;
}

} // namespace MapExtras
