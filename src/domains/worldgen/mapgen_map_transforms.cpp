#include "domains/worldgen/mapgen_internal.h"

#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/map/clzones.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/map/field_type.h"
#include "domains/map/line.h"
#include "domains/map/map_scale_constants.h"
#include "domains/worldgen/mapgen_functions.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/rng.h"
#include "domains/map/submap.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_world_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/npc/npc.h"
#include "domains/vehicles/vehicle.h"

static const itype_id itype_rock( "rock" );

static const mongroup_id GROUP_BREATHER( "GROUP_BREATHER" );
static const mongroup_id GROUP_BREATHER_HUB( "GROUP_BREATHER_HUB" );

static const oter_str_id oter_ants_es( "ants_es" );
static const oter_str_id oter_ants_esw( "ants_esw" );
static const oter_str_id oter_ants_ew( "ants_ew" );
static const oter_str_id oter_ants_ne( "ants_ne" );
static const oter_str_id oter_ants_nes( "ants_nes" );
static const oter_str_id oter_ants_nesw( "ants_nesw" );
static const oter_str_id oter_ants_new( "ants_new" );
static const oter_str_id oter_ants_ns( "ants_ns" );
static const oter_str_id oter_ants_nsw( "ants_nsw" );
static const oter_str_id oter_ants_sw( "ants_sw" );
static const oter_str_id oter_ants_wn( "ants_wn" );

static const trap_str_id tr_drain( "tr_drain" );
static const trap_str_id tr_glow( "tr_glow" );
static const trap_str_id tr_hum( "tr_hum" );
static const trap_str_id tr_shadow( "tr_shadow" );
static const trap_str_id tr_snake( "tr_snake" );

void ccb::domains::maps::rotate( map &map_self,  int turns )
{
    if( map_self.getmapsize() != 2 ) {
        debugmsg( "map::rotate called with map too large to be rotated properly.  Only the top left overmap will be rotated." );
    }

    turns = turns % 4;
    if( turns == 0 ) {
        return;
    }

    const tripoint_abs_sm &abs_sub = map_self.get_abs_sub();
    const tripoint_abs_omt abs_omt = project_to<coords::omt>( abs_sub );

    if( abs_sub.x() % 2 != 0 || abs_sub.y() % 2 != 0 ) {
        debugmsg( "map::rotate called with map not aligned with overmap boundary.  Results will be incorrect at best." );
    }

    if( map_self.world() != nullptr && map_self.world()->overmaps() != nullptr ) {
        const std::vector<shared_ptr_fast<npc>> npcs = map_self.world()->overmaps()->get_npcs_near_omt(
                abs_omt, 0 );
        for( const shared_ptr_fast<npc> &i : npcs ) {
            npc &np = *i;
            const tripoint_abs_ms sq( np.pos_abs() );

            if( sq.z() != abs_sub.z() && !map_self.supports_zlevels() ) {
                continue;
            }

            const point_bub_ms old( map_self.get_bub( np.pos_abs().xy() ) );
            const point_bub_ms new_pos( old.rotate( turns, {SEEX * 2, SEEY * 2} ) );
            np.spawn_at_precise( map_self.get_abs( tripoint_bub_ms( new_pos, sq.z() ) ) );
        }
    }

    ccb::domains::maps::clear_vehicle_level_caches( map_self );

    if( map_self.world() != nullptr && map_self.world()->zones() != nullptr ) {
        map_self.world()->zones()->rotate_zones( map_self, turns );
    }

    const int bottom_level = map_self.supports_zlevels() ? -OVERMAP_DEPTH : abs_sub.z();
    const int top_level = map_self.supports_zlevels() ? OVERMAP_HEIGHT : abs_sub.z();

    for( int z_level = bottom_level; z_level <= top_level; z_level++ ) {
        ccb::domains::maps::clear_vehicle_list( map_self,  z_level );

        submap *pz = map_self.get_submap_at_grid( tripoint_rel_sm{ point_rel_sm::zero, z_level } );
        submap *pse = map_self.get_submap_at_grid( tripoint_rel_sm{ point_rel_sm::south_east, z_level } );
        submap *pe = map_self.get_submap_at_grid( tripoint_rel_sm{ point_rel_sm::east, z_level } );
        submap *ps = map_self.get_submap_at_grid( tripoint_rel_sm{ point_rel_sm::south, z_level } );
        if( pz == nullptr || pse == nullptr || pe == nullptr || ps == nullptr ) {
            debugmsg( "Tried to rotate map at (%d,%d) but the submap is not loaded", point::zero.x,
                      point::zero.y );
            return;
        }

        if( turns == 2 ) {
            std::swap( *pz, *pse );
            std::swap( *pe, *ps );
        } else {
            point_rel_sm p;
            submap tmp;

            std::swap( *pse, tmp );

            for( int k = 0; k < 4; ++k ) {
                p = p.rotate( turns, { 2, 2 } );
                point_rel_sm tmpp = point_rel_sm::south_east - p;
                submap *psep = map_self.get_submap_at_grid( tripoint_rel_sm( tmpp, z_level ) );
                if( psep == nullptr ) {
                    debugmsg( "Tried to rotate map at (%d,%d) but the submap is not loaded", tmpp.x(), tmpp.y() );
                    continue;
                }
                std::swap( *psep, tmp );
            }
        }

        for( int j = 0; j < 2; ++j ) {
            for( int i = 0; i < 2; ++i ) {
                point_rel_sm p( i, j );
                submap *sm = map_self.get_submap_at_grid( tripoint_rel_sm( p, z_level ) );
                if( sm == nullptr ) {
                    debugmsg( "Tried to rotate map at (%d,%d) but the submap is not loaded", p.x(), p.y() );
                    continue;
                }

                sm->rotate( turns );

                for( auto &veh : sm->vehicles ) {
                    veh->sm_pos = { abs_sub.xy() + p, z_level };
                }

                ccb::domains::maps::update_vehicle_list( map_self,  sm, z_level );
            }
        }
        ccb::domains::maps::rebuild_vehicle_level_caches( map_self );

        std::unordered_map<std::string, tripoint_abs_ms> temp_points =
            ccb::internal::mapgen_split::queued_points;
        ccb::internal::mapgen_split::queued_points.clear();
        for( std::pair<const std::string, tripoint_abs_ms> &queued_point : temp_points ) {
            const point_abs_omt queued_point_omt( project_to<coords::omt>( queued_point.second.xy() ) );

            if( queued_point_omt != abs_omt.xy() || ( queued_point.second.z() != abs_sub.z() &&
                    !map_self.supports_zlevels() ) ) {
                continue;
            }
            const point_abs_sm queued_point_sm( project_to<coords::sm>( queued_point.second.xy() ) );
            const point_bub_ms queued_point_bub( map_self.get_bub( queued_point.second.xy() ) );
            point_bub_ms old( queued_point_bub.x() % SEEX, queued_point_bub.y() % SEEY );

            if( queued_point_sm.x() % 2 != 0 ) {
                old.x() += SEEX;
            }
            if( queued_point_sm.y() % 2 != 0 ) {
                old.y() += SEEY;
            }
            const point_bub_ms new_pos( old.rotate( turns, {SEEX * 2, SEEY * 2} ) );
            ccb::internal::mapgen_split::queued_points[queued_point.first] =
                map_self.get_abs( tripoint_bub_ms( new_pos, queued_point.second.z() ) );
        }
    }
}

void ccb::domains::maps::mirror( map &map_self,  bool mirror_horizontal, bool mirror_vertical )
{
    if( !mirror_horizontal && !mirror_vertical ) {
        return;
    }

    const tripoint_abs_sm &abs_sub = map_self.get_abs_sub();

    for( int z_level = map_self.supports_zlevels() ? -OVERMAP_DEPTH : abs_sub.z();
         z_level <= ( map_self.supports_zlevels() ? OVERMAP_HEIGHT : abs_sub.z() ); z_level++ ) {
        submap *pz = map_self.get_submap_at_grid( tripoint_rel_sm{ point_rel_sm::zero, z_level } );
        submap *pse = map_self.get_submap_at_grid( tripoint_rel_sm{ point_rel_sm::south_east, z_level } );
        submap *pe = map_self.get_submap_at_grid( tripoint_rel_sm{ point_rel_sm::east, z_level } );
        submap *ps = map_self.get_submap_at_grid( tripoint_rel_sm{ point_rel_sm::south, z_level } );
        if( pz == nullptr || pse == nullptr || pe == nullptr || ps == nullptr ) {
            debugmsg( "Tried to mirror map at (%d, %d, %d) but the submap is not loaded", point::zero.x,
                      point::zero.y, z_level );
            return;
        }

        if( mirror_horizontal ) {
            std::swap( *pz, *pe );
            std::swap( *ps, *pse );
        }
        if( mirror_vertical ) {
            std::swap( *pz, *ps );
            std::swap( *pe, *pse );
        }

        for( int j = 0; j < 2; ++j ) {
            for( int i = 0; i < 2; ++i ) {
                point_rel_sm p( i, j );
                submap *sm = map_self.get_submap_at_grid( tripoint_rel_sm{ p, z_level } );
                if( sm == nullptr ) {
                    debugmsg( "Tried to mirror map at (%d, %d, %d) but the submap is not loaded", p.x(), p.y(),
                              z_level );
                    continue;
                }

                if( mirror_horizontal ) {
                    sm->mirror( true );
                }
                if( mirror_vertical ) {
                    sm->mirror( false );
                }
            }
        }
    }
}

bool connects_to( const oter_id &there, int dir )
{
    switch( dir ) {
        case 2:
            if( there == oter_ants_ns || there == oter_ants_es ||
                there == oter_ants_sw || there == oter_ants_nes || there == oter_ants_nsw ||
                there == oter_ants_esw || there == oter_ants_nesw ) {
                return true;
            }
            return false;
        case 3:
            if( there == oter_ants_ew || there == oter_ants_sw ||
                there == oter_ants_wn || there == oter_ants_new || there == oter_ants_nsw ||
                there == oter_ants_esw || there == oter_ants_nesw ) {
                return true;
            }
            return false;
        case 0:
            if( there == oter_ants_ns || there == oter_ants_ne ||
                there == oter_ants_wn || there == oter_ants_nes || there == oter_ants_new ||
                there == oter_ants_nsw || there == oter_ants_nesw ) {
                return true;
            }
            return false;
        case 1:
            if( there == oter_ants_ew || there == oter_ants_ne ||
                there == oter_ants_es || there == oter_ants_nes || there == oter_ants_new ||
                there == oter_ants_esw || there == oter_ants_nesw ) {
                return true;
            }
            return false;
        default:
            debugmsg( "Connects_to with dir of %d", dir );
            return false;
    }
}

void ccb::domains::maps::create_anomaly( map &map_self,  const tripoint_bub_ms &cp,
        artifact_natural_property prop,
        bool create_rubble )
{
    const int z = cp.z();
    point_bub_ms c( cp.xy() );
    if( create_rubble ) {
        rough_circle( ( &map_self ), ccb::internal::mapgen_split::ter_t_dirt, c, 11 );
        rough_circle_furn( ( &map_self ), ccb::internal::mapgen_split::furn_f_rubble, c, 5 );
        map_self.furn_set( c, furn_str_id::NULL_ID() );
    }
    switch( prop ) {
        case ARTPROP_WRIGGLING:
        case ARTPROP_MOVING:
            for( int i = c.x() - 5; i <= c.x() + 5; i++ ) {
                for( int j = c.y() - 5; j <= c.y() + 5; j++ ) {
                    if( map_self.furn( point_bub_ms( i, j ) ) == ccb::internal::mapgen_split::furn_f_rubble ) {
                        map_self.add_field( tripoint_bub_ms{ i, j, z }, fd_push_items, 1 );
                        if( ccb::sim::random::chance( map_self.world(),  3 ) ) {
                            map_self.spawn_item( point_bub_ms( i, j ), itype_rock );
                        }
                    }
                }
            }
            break;

        case ARTPROP_GLOWING:
        case ARTPROP_GLITTERING:
            for( int i = c.x() - 5; i <= c.x() + 5; i++ ) {
                for( int j = c.y() - 5; j <= c.y() + 5; j++ ) {
                    if( map_self.furn( point_bub_ms( i, j ) ) == ccb::internal::mapgen_split::furn_f_rubble &&
                        ccb::sim::random::chance( map_self.world(),  2 ) ) {
                        mtrap_set( ( &map_self ), tripoint_bub_ms( i, j, z ), tr_glow );
                    }
                }
            }
            break;

        case ARTPROP_HUMMING:
        case ARTPROP_RATTLING:
            for( int i = c.x() - 5; i <= c.x() + 5; i++ ) {
                for( int j = c.y() - 5; j <= c.y() + 5; j++ ) {
                    if( map_self.furn( point_bub_ms( i, j ) ) == ccb::internal::mapgen_split::furn_f_rubble &&
                        ccb::sim::random::chance( map_self.world(),  2 ) ) {
                        mtrap_set( ( &map_self ), tripoint_bub_ms( i, j, z ), tr_hum );
                    }
                }
            }
            break;

        case ARTPROP_WHISPERING:
        case ARTPROP_ENGRAVED:
            for( int i = c.x() - 5; i <= c.x() + 5; i++ ) {
                for( int j = c.y() - 5; j <= c.y() + 5; j++ ) {
                    if( map_self.furn( point_bub_ms( i, j ) ) == ccb::internal::mapgen_split::furn_f_rubble &&
                        ccb::sim::random::chance( map_self.world(),  3 ) ) {
                        mtrap_set( ( &map_self ), tripoint_bub_ms( i, j, z ), tr_shadow );
                    }
                }
            }
            break;

        case ARTPROP_BREATHING:
            for( int i = c.x() - 1; i <= c.x() + 1; i++ ) {
                for( int j = c.y() - 1; j <= c.y() + 1; j++ ) {
                    if( i == c.x() && j == c.y() ) {
                        map_self.place_spawns( GROUP_BREATHER_HUB, 1, point_bub_ms( i, j ), point_bub_ms( i, j ), z, 1,
                                               true );
                    } else {
                        map_self.place_spawns( GROUP_BREATHER, 1, point_bub_ms( i, j ), point_bub_ms( i, j ), z, 1, true );
                    }
                }
            }
            break;

        case ARTPROP_DEAD:
            for( int i = c.x() - 5; i <= c.x() + 5; i++ ) {
                for( int j = c.y() - 5; j <= c.y() + 5; j++ ) {
                    if( map_self.furn( point_bub_ms( i, j ) ) == ccb::internal::mapgen_split::furn_f_rubble ) {
                        mtrap_set( ( &map_self ), tripoint_bub_ms( i, j, z ), tr_drain );
                    }
                }
            }
            break;

        case ARTPROP_ITCHY:
            for( int i = c.x() - 5; i <= c.x() + 5; i++ ) {
                for( int j = c.y() - 5; j <= c.y() + 5; j++ ) {
                    if( map_self.furn( point_bub_ms( i, j ) ) == ccb::internal::mapgen_split::furn_f_rubble ) {
                        ccb::domains::maps::set_radiation( map_self,  point_bub_ms( i, j ),
                                                           ccb::sim::random::range( map_self.world(),  0, 10 ) );
                    }
                }
            }
            break;

        case ARTPROP_ELECTRIC:
        case ARTPROP_CRACKLING:
            map_self.add_field( { c, map_self.abs_sub.z() }, fd_shock_vent, 3 );
            break;

        case ARTPROP_SLIMY:
            map_self.add_field( { c, map_self.abs_sub.z() }, fd_acid_vent, 3 );
            break;

        case ARTPROP_WARM:
            for( int i = c.x() - 5; i <= c.x() + 5; i++ ) {
                for( int j = c.y() - 5; j <= c.y() + 5; j++ ) {
                    if( map_self.furn( point_bub_ms( i, j ) ) == ccb::internal::mapgen_split::furn_f_rubble ) {
                        map_self.add_field( tripoint_bub_ms{ i, j, map_self.abs_sub.z() }, fd_fire_vent,
                                            1 + ( rl_dist( c, point_bub_ms( i, j ) ) % 3 ) );
                    }
                }
            }
            break;

        case ARTPROP_SCALED:
            for( int i = c.x() - 5; i <= c.x() + 5; i++ ) {
                for( int j = c.y() - 5; j <= c.y() + 5; j++ ) {
                    if( map_self.furn( point_bub_ms( i, j ) ) == ccb::internal::mapgen_split::furn_f_rubble ) {
                        mtrap_set( ( &map_self ), tripoint_bub_ms( i, j, z ), tr_snake );
                    }
                }
            }
            break;

        case ARTPROP_FRACTAL: {
            static_assert( ARTPROP_FRACTAL + 1 == ARTPROP_MAX,
                           "ARTPROP_FRACTAL should be the last type in the list before "
                           "ARTPROP_MAX" );
            auto random_type = [&map_self]() {
                return static_cast<artifact_natural_property>(
                           ccb::sim::random::range( map_self.world(),  ARTPROP_NULL + 1, ARTPROP_FRACTAL - 1 ) );
            };
            ccb::domains::maps::create_anomaly( map_self,  c + point( -4, -4 ), random_type() );
            ccb::domains::maps::create_anomaly( map_self,  c + point( 4, -4 ), random_type() );
            ccb::domains::maps::create_anomaly( map_self,  c + point( -4, 4 ), random_type() );
            ccb::domains::maps::create_anomaly( map_self,  c + point( 4, 4 ), random_type() );
            break;
        }
        default:
            break;
    }
}

void ccb::domains::maps::create_anomaly( map &map_self, const point_bub_ms &cp,
        artifact_natural_property prop, bool create_rubble )
{
    create_anomaly( map_self, tripoint_bub_ms( cp, map_self.get_abs_sub().z() ), prop, create_rubble );
}

void line( map *m, const ter_id &type, const point_bub_ms &p1, const point_bub_ms &p2, int z )
{
    ccb::domains::maps::draw_line_ter( *( m ),  type, p1, p2, z );
}
void line( tinymap *m, const ter_id &type, const point_omt_ms &p1, const point_omt_ms &p2 )
{
    m->draw_line_ter( type, p1, p2 );
}
void line_furn( map *m, const furn_id &type, const point_bub_ms &p1, const point_bub_ms &p2,
                int z )
{
    ccb::domains::maps::draw_line_furn( *( m ),  type, p1, p2, z );
}
void line_furn( tinymap *m, const furn_id &type, const point_omt_ms &p1,
                const point_omt_ms &p2 )
{
    m->draw_line_furn( type, p1, p2 );
}
void fill_background( map *m, const ter_id &type )
{
    ccb::domains::maps::draw_fill_background( *( m ),  type );
}
void fill_background( map *m, ter_id( *f )() )
{
    ccb::domains::maps::draw_fill_background( *( m ),  f );
}
void square( map *m, const ter_id &type, const point_bub_ms &p1, const point_bub_ms &p2 )
{
    ccb::domains::maps::draw_square_ter( *( m ),  type, p1, p2, m->get_abs_sub().z() );
}
void square_furn( map *m, const furn_id &type, const point_bub_ms &p1,
                  const point_bub_ms &p2 )
{
    ccb::domains::maps::draw_square_furn( *( m ),  type, p1, p2, m->get_abs_sub().z() );
}
void square_furn( tinymap *m, const furn_id &type, const point_omt_ms &p1,
                  const point_omt_ms &p2 )
{
    m->draw_square_furn( type, p1, p2 );
}
void square( map *m, ter_id( *f )(), const point_bub_ms &p1, const point_bub_ms &p2 )
{
    ccb::domains::maps::draw_square_ter( *( m ),  f, p1, p2 );
}
void square( map *m, const weighted_int_list<ter_id> &f, const point_bub_ms &p1,
             const point_bub_ms &p2 )
{
    ccb::domains::maps::draw_square_ter( *( m ),  f, p1, p2 );
}
void rough_circle( map *m, const ter_id &type, const point_bub_ms &p, int rad )
{
    ccb::domains::maps::draw_rough_circle_ter( *( m ),  type, p, rad );
}
void rough_circle_furn( map *m, const furn_id &type, const point_bub_ms &p, int rad )
{
    ccb::domains::maps::draw_rough_circle_furn( *( m ),  type, p, rad );
}
void circle( map *m, const ter_id &type, double x, double y, double rad )
{
    ccb::domains::maps::draw_circle_ter( *( m ),  type, rl_vec2d( x, y ), rad );
}
void circle( map *m, const ter_id &type, const point_bub_ms &p, int rad )
{
    ccb::domains::maps::draw_circle_ter( *( m ),  type, p, rad );
}
void circle_furn( map *m, const furn_id &type, const point_bub_ms &p, int rad )
{
    ccb::domains::maps::draw_circle_furn( *( m ),  type, p, rad );
}
void add_corpse( map *m, const point_bub_ms &p )
{
    ccb::domains::maps::add_corpse( *( m ),  { p, m->get_abs_sub().z() } );
}
