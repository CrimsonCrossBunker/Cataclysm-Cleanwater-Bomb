#include "domains/worldgen/mapgen_internal.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/systems/cata_assert.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/map/mapdata.h"
#include "domains/worldgen/mapgen_functions.h"
#include "domains/systems/rng.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_world_ops.h"

static const furn_str_id furn_f_ash( "f_ash" );
static const itype_id itype_ash( "ash" );

jmapgen_objects::jmapgen_objects( const tripoint_rel_ms &offset, const point_rel_ms &mapsize,
                                  const point_rel_ms &tot_size )
    : m_offset( offset )
    , mapgensize( mapsize )
    , total_size( tot_size )
{}

bool jmapgen_objects::check_bounds( const jmapgen_place &place, const JsonObject &jso )
{
    return ccb::internal::mapgen_split::common_check_bounds(
               place.x, place.y, place.z, mapgensize, jso );
}

void jmapgen_objects::add( const jmapgen_place &place,
                           const shared_ptr_fast<const jmapgen_piece> &piece )
{
    objects.emplace_back( place, piece );
}

void jmapgen_objects::finalize()
{
    const std::size_t n = objects.size();
    if( n > 1 ) {
        std::vector<std::uint8_t> phases( n );
        constexpr std::size_t num_phases = static_cast<std::size_t>( mapgen_phase::last );
        std::array<std::size_t, num_phases> counts{};
        bool already_sorted = true;
        std::uint8_t prev_phase = 0;
        for( std::size_t i = 0; i < n; ++i ) {
            const std::size_t p = static_cast<std::size_t>( objects[i].second->phase() );
            phases[i] = static_cast<std::uint8_t>( p );
            ++counts[p];
            if( p < prev_phase ) {
                already_sorted = false;
            }
            prev_phase = static_cast<std::uint8_t>( p );
        }
        if( !already_sorted ) {
            std::array<std::size_t, num_phases> offsets{};
            std::size_t acc = 0;
            for( std::size_t p = 0; p < num_phases; ++p ) {
                offsets[p] = acc;
                acc += counts[p];
            }
            std::vector<jmapgen_obj> sorted( n );
            for( std::size_t i = 0; i < n; ++i ) {
                sorted[offsets[phases[i]]++] = std::move( objects[i] );
            }
            objects = std::move( sorted );
        }
    }
    objects.shrink_to_fit();
}

void jmapgen_objects::check( const std::string &context, const mapgen_parameters &parameters ) const
{
    std::unordered_set<const jmapgen_piece *> checked_pieces;
    for( const jmapgen_obj &obj : objects ) {
        const jmapgen_place &where = obj.first;
        const jmapgen_piece &what = *obj.second;
        if( checked_pieces.count( &what ) != 0 ) {
            continue;
        }
        if( !what.check_depends_on_coords() ) {
            checked_pieces.insert( &what );
        }
        what.check( context, parameters, where.x, where.y, where.z );
    }
}

void jmapgen_objects::merge_parameters_into( mapgen_parameters &params,
        const std::string &outer_context ) const
{
    std::unordered_set<const jmapgen_piece *> seen;
    for( const jmapgen_obj &obj : objects ) {
        const jmapgen_piece *piece = obj.second.get();
        if( piece->phase() != mapgen_phase::nested_mapgen ) {
            continue;
        }
        if( !seen.insert( piece ).second ) {
            continue;
        }
        piece->merge_parameters_into( params, outer_context );
    }
}

bool jmapgen_objects::has_nested_mapgen() const
{
    return std::any_of( objects.begin(), objects.end(), []( const jmapgen_obj & obj ) {
        return obj.second->phase() == mapgen_phase::nested_mapgen;
    } );
}

bool jmapgen_objects::has_z0_furniture() const
{
    return std::any_of( objects.begin(), objects.end(), []( const jmapgen_obj & obj ) {
        return obj.second->phase() == mapgen_phase::furniture &&
               obj.first.z.val <= 0 && obj.first.z.valmax >= 0;
    } );
}

void jmapgen_objects::add_placement_coords_to( std::unordered_set<point_rel_ms> &result ) const
{
    for( const jmapgen_obj &obj : objects ) {
        const jmapgen_place &where = obj.first;
        for( int x = where.x.val; x <= where.x.valmax; ++x ) {
            for( int y = where.y.val; y <= where.y.valmax; ++y ) {
                result.emplace( x, y );
            }
        }
    }
}

void jmapgen_objects::apply( const mapgendata &dat, mapgen_phase phase,
                             const std::string &context ) const
{
    apply( dat, phase, tripoint_rel_ms::zero, context );
}

void jmapgen_objects::apply( const mapgendata &dat, mapgen_phase phase,
                             const tripoint_rel_ms &offset,
                             const std::string &context ) const
{
    bool terrain_resolved = false;

    auto range_at_phase = std::equal_range(
                              objects.begin(), objects.end(), phase,
                              ccb::internal::mapgen_split::compare_phases );

    for( auto it = range_at_phase.first; it != range_at_phase.second; ++it ) {
        const jmapgen_obj &obj = *it;
        jmapgen_place where = obj.first;
        where.offset( tripoint_rel_ms( -offset.raw() ) );
        const jmapgen_piece &what = *obj.second;

        cata_assert( what.phase() == phase );

        if( !terrain_resolved && ccb::internal::mapgen_split::is_jmapgen_vehicle_piece( &what ) ) {
            resolve_regional_terrain_and_furniture( dat );
            terrain_resolved = true;
        }

        const int repeat = std::max( where.repeat.get( dat.m.world() ), what.repeat.get( dat.m.world() ) );
        for( int i = 0; i < repeat; i++ ) {
            what.apply( dat, where.x, where.y, where.z, context );
        }
    }
}

ret_val<void> jmapgen_objects::has_vehicle_collision( const mapgendata &dat,
        const tripoint_rel_ms &offset ) const
{
    for( const jmapgen_obj &obj : objects ) {
        jmapgen_place where = obj.first;
        where.offset( tripoint_rel_ms( -offset.raw() ) );
        const auto &what = *obj.second;
        const ret_val<void> collision = what.has_vehicle_collision( dat,
                                        tripoint_rel_ms( where.x.get( dat.m.world() ),
                                                where.y.get( dat.m.world() ),
                                                where.z.get( dat.m.world() ) ) );
        if( !collision.success() ) {
            return collision;
        }
    }
    return ret_val<void>::make_success();
}

mapgen_phase jmapgen_setmap::phase() const
{
    switch( op ) {
        case JMAPGEN_SETMAP_TER:
        case JMAPGEN_SETMAP_LINE_TER:
        case JMAPGEN_SETMAP_SQUARE_TER:
            return mapgen_phase::terrain;
        case JMAPGEN_SETMAP_FURN:
        case JMAPGEN_SETMAP_LINE_FURN:
        case JMAPGEN_SETMAP_SQUARE_FURN:
            return mapgen_phase::furniture;
        case JMAPGEN_SETMAP_TRAP:
        case JMAPGEN_SETMAP_TRAP_REMOVE:
        case JMAPGEN_SETMAP_CREATURE_REMOVE:
        case JMAPGEN_SETMAP_CREATURE_KILL:
        case JMAPGEN_SETMAP_ITEM_REMOVE:
        case JMAPGEN_SETMAP_FIELD_REMOVE:
        case JMAPGEN_SETMAP_LINE_TRAP:
        case JMAPGEN_SETMAP_LINE_TRAP_REMOVE:
        case JMAPGEN_SETMAP_LINE_CREATURE_REMOVE:
        case JMAPGEN_SETMAP_LINE_CREATURE_KILL:
        case JMAPGEN_SETMAP_LINE_ITEM_REMOVE:
        case JMAPGEN_SETMAP_LINE_FIELD_REMOVE:
        case JMAPGEN_SETMAP_SQUARE_TRAP:
        case JMAPGEN_SETMAP_SQUARE_TRAP_REMOVE:
        case JMAPGEN_SETMAP_SQUARE_CREATURE_REMOVE:
        case JMAPGEN_SETMAP_SQUARE_CREATURE_KILL:
        case JMAPGEN_SETMAP_SQUARE_ITEM_REMOVE:
        case JMAPGEN_SETMAP_SQUARE_FIELD_REMOVE:
            return mapgen_phase::default_;
        case JMAPGEN_SETMAP_RADIATION:
        case JMAPGEN_SETMAP_BASH:
        case JMAPGEN_SETMAP_BURN:
        case JMAPGEN_SETMAP_VARIABLE:
        case JMAPGEN_SETMAP_LINE_RADIATION:
        case JMAPGEN_SETMAP_SQUARE_RADIATION:
            return mapgen_phase::transform;
        case JMAPGEN_SETMAP_OPTYPE_POINT:
        case JMAPGEN_SETMAP_OPTYPE_LINE:
        case JMAPGEN_SETMAP_OPTYPE_SQUARE:
            break;
    }
    debugmsg( "Invalid jmapgen_setmap::op %d", static_cast<int>( op ) );
    return mapgen_phase::default_;
}

namespace
{

int offset_coord( const jmapgen_int &v, int off )
{
    return v.get() + off;
}

void apply_setmap_burn( map &m, const tripoint_bub_ms &target_pos )
{
    const furn_str_id &furn = m.furn( target_pos ).id();
    const ter_str_id &ter = m.ter( target_pos ).id();
    if( ter_furn_has_flag( *ter, *furn, ter_furn_flag::TFLAG_FLAMMABLE ) ||
        ter_furn_has_flag( *ter, *furn, ter_furn_flag::TFLAG_FLAMMABLE_HARD ) ) {
        while( ccb::domains::maps::is_bashable( m, target_pos ) ) {
            ccb::domains::maps::bash( m, target_pos, 9999, true );
        }
        if( ccb::sim::random::chance( m.world(),  5 ) && !ter->has_flag( ter_furn_flag::TFLAG_LIQUID ) ) {
            m.spawn_item( target_pos, itype_ash, 1, ccb::sim::random::range( m.world(),  1, 10 ) );
        }
    } else if( ter_furn_has_flag( *ter, *furn, ter_furn_flag::TFLAG_FLAMMABLE_ASH ) ) {
        while( ccb::domains::maps::is_bashable( m, target_pos ) ) {
            ccb::domains::maps::bash( m, target_pos, 9999, true );
        }
        if( !ccb::domains::maps::is_open_air( m, target_pos ) ) {
            m.furn_set( target_pos, furn_f_ash );
            if( !ter->has_flag( ter_furn_flag::TFLAG_LIQUID ) ) {
                m.spawn_item( target_pos, itype_ash, 1, ccb::sim::random::range( m.world(),  10, 1000 ) );
            }
        }
    }
    while( ccb::domains::maps::flammable_items_at( m, target_pos ) ) {
        map_stack stack = m.i_at( target_pos );
        for( auto it = stack.begin(); it != stack.end(); ) {
            if( ccb::domains::items::flammable( *it ) ) {
                ccb::domains::maps::create_burnproducts( m, target_pos, *it, it->weight() );
                it = stack.erase( it );
            } else {
                ++it;
            }
        }
    }
}

bool apply_setmap_point_op( const jmapgen_setmap &self, const mapgendata &dat, map &m,
                            const tripoint_bub_ms &target_pos )
{
    switch( self.op ) {
        case JMAPGEN_SETMAP_TER:
            m.ter_set( target_pos, ter_id( self.val.get( m.world() ) ),
                       dat.has_flag( jmapgen_flags::avoid_creatures ) );
            return true;
        case JMAPGEN_SETMAP_FURN:
            m.furn_set( target_pos, furn_id( self.val.get( m.world() ) ),
                        dat.has_flag( jmapgen_flags::avoid_creatures ) );
            return true;
        case JMAPGEN_SETMAP_TRAP:
            mtrap_set( &m, target_pos, trap_id( self.val.get( m.world() ) ),
                       dat.has_flag( jmapgen_flags::avoid_creatures ) );
            return true;
        case JMAPGEN_SETMAP_RADIATION:
            ccb::domains::maps::set_radiation( m, target_pos, self.val.get( m.world() ) );
            return true;
        case JMAPGEN_SETMAP_TRAP_REMOVE:
            mremove_trap( &m, target_pos, trap_id( self.val.get( m.world() ) ).id() );
            return true;
        case JMAPGEN_SETMAP_CREATURE_REMOVE:
            ccb::domains::maps::kill_creature( m, target_pos, true );
            return true;
        case JMAPGEN_SETMAP_CREATURE_KILL:
            ccb::domains::maps::kill_creature( m, target_pos, false );
            return true;
        case JMAPGEN_SETMAP_ITEM_REMOVE:
            m.i_clear( target_pos );
            return true;
        case JMAPGEN_SETMAP_FIELD_REMOVE:
            mremove_fields( &m, target_pos );
            return true;
        case JMAPGEN_SETMAP_BASH:
            ccb::domains::maps::bash( m, target_pos, 9999, true );
            return true;
        case JMAPGEN_SETMAP_BURN:
            apply_setmap_burn( m, target_pos );
            return true;
        case JMAPGEN_SETMAP_VARIABLE:
            if( m.world() != nullptr ) {
                ccb::internal::mapgen_split::queued_points[self.string_val] = m.get_abs( target_pos );
            }
            return true;
        default:
            return false;
    }
}

bool apply_setmap_line_op( const jmapgen_setmap &self, const mapgendata &dat, map &m,
                           const tripoint_rel_ms &offset, int z_level )
{
    const auto line_pts = [&]() {
        const point_bub_ms p1( offset_coord( self.x, offset.x() ), offset_coord( self.y, offset.y() ) );
        const point_bub_ms p2( offset_coord( self.x2, offset.x() ), offset_coord( self.y2, offset.y() ) );
        return line_to( p1, p2, 0 );
    };

    switch( self.op ) {
        case JMAPGEN_SETMAP_LINE_TER:
            ccb::domains::maps::draw_line_ter( m, ter_id( self.val.get( m.world() ) ),
                                               point_bub_ms( offset_coord( self.x, offset.x() ), offset_coord( self.y, offset.y() ) ),
                                               point_bub_ms( offset_coord( self.x2, offset.x() ), offset_coord( self.y2, offset.y() ) ),
                                               z_level, dat.has_flag( jmapgen_flags::avoid_creatures ) );
            return true;
        case JMAPGEN_SETMAP_LINE_FURN:
            ccb::domains::maps::draw_line_furn( m, furn_id( self.val.get( m.world() ) ),
                                                point_bub_ms( offset_coord( self.x, offset.x() ), offset_coord( self.y, offset.y() ) ),
                                                point_bub_ms( offset_coord( self.x2, offset.x() ), offset_coord( self.y2, offset.y() ) ),
                                                z_level, dat.has_flag( jmapgen_flags::avoid_creatures ) );
            return true;
        case JMAPGEN_SETMAP_LINE_TRAP:
            for( const point_bub_ms &pt : line_pts() ) {
                mtrap_set( &m, tripoint_bub_ms( pt.x(), pt.y(), z_level ), trap_id( self.val.get( m.world() ) ),
                           dat.has_flag( jmapgen_flags::avoid_creatures ) );
            }
            return true;
        case JMAPGEN_SETMAP_LINE_TRAP_REMOVE:
            for( const point_bub_ms &pt : line_pts() ) {
                mremove_trap( &m, tripoint_bub_ms( pt.x(), pt.y(), z_level ),
                              trap_id( self.val.get( m.world() ) ).id() );
            }
            return true;
        case JMAPGEN_SETMAP_LINE_CREATURE_REMOVE:
            for( const point_bub_ms &pt : line_pts() ) {
                ccb::domains::maps::kill_creature( m, tripoint_bub_ms( pt.x(), pt.y(), z_level ), true );
            }
            return true;
        case JMAPGEN_SETMAP_LINE_CREATURE_KILL:
            for( const point_bub_ms &pt : line_pts() ) {
                ccb::domains::maps::kill_creature( m, tripoint_bub_ms( pt.x(), pt.y(), z_level ), false );
            }
            return true;
        case JMAPGEN_SETMAP_LINE_ITEM_REMOVE:
            for( const point_bub_ms &pt : line_pts() ) {
                m.i_clear( tripoint_bub_ms( pt.x(), pt.y(), z_level ) );
            }
            return true;
        case JMAPGEN_SETMAP_LINE_FIELD_REMOVE:
            for( const point_bub_ms &pt : line_pts() ) {
                mremove_fields( &m, tripoint_bub_ms( pt.x(), pt.y(), z_level ) );
            }
            return true;
        case JMAPGEN_SETMAP_LINE_RADIATION:
            for( const point_bub_ms &pt : line_pts() ) {
                ccb::domains::maps::set_radiation( m, tripoint_bub_ms( pt.x(), pt.y(), z_level ),
                                                   static_cast<int>( self.val.get( m.world() ) ) );
            }
            return true;
        default:
            return false;
    }
}

void apply_setmap_square_op( const jmapgen_setmap &self, const mapgendata &dat, map &m,
                             const tripoint_rel_ms &offset, int z_level )
{
    const auto for_square = [&]( const auto & fn ) {
        const point_rel_ms c( offset_coord( self.x, offset.x() ), offset_coord( self.y, offset.y() ) );
        const int cx2 = offset_coord( self.x2, offset.x() );
        const int cy2 = offset_coord( self.y2, offset.y() );
        for( int tx = c.x(); tx <= cx2; tx++ ) {
            for( int ty = c.y(); ty <= cy2; ty++ ) {
                fn( tripoint_bub_ms( tx, ty, z_level ) );
            }
        }
    };

    switch( self.op ) {
        case JMAPGEN_SETMAP_SQUARE_TER:
            ccb::domains::maps::draw_square_ter( m, ter_id( self.val.get( m.world() ) ),
                                                 point_bub_ms( offset_coord( self.x, offset.x() ), offset_coord( self.y, offset.y() ) ),
                                                 point_bub_ms( offset_coord( self.x2, offset.x() ), offset_coord( self.y2, offset.y() ) ),
                                                 z_level, dat.has_flag( jmapgen_flags::avoid_creatures ) );
            break;
        case JMAPGEN_SETMAP_SQUARE_FURN:
            ccb::domains::maps::draw_square_furn( m, furn_id( self.val.get( m.world() ) ),
                                                  point_bub_ms( offset_coord( self.x, offset.x() ), offset_coord( self.y, offset.y() ) ),
                                                  point_bub_ms( offset_coord( self.x2, offset.x() ), offset_coord( self.y2, offset.y() ) ),
                                                  z_level, dat.has_flag( jmapgen_flags::avoid_creatures ) );
            break;
        case JMAPGEN_SETMAP_SQUARE_TRAP:
            for_square( [&]( const tripoint_bub_ms & pt ) {
                mtrap_set( &m, pt, trap_id( self.val.get( m.world() ) ),
                           dat.has_flag( jmapgen_flags::avoid_creatures ) );
            } );
            break;
        case JMAPGEN_SETMAP_SQUARE_TRAP_REMOVE:
            for_square( [&]( const tripoint_bub_ms & pt ) {
                mremove_trap( &m, pt, trap_id( self.val.get( m.world() ) ).id() );
            } );
            break;
        case JMAPGEN_SETMAP_SQUARE_CREATURE_REMOVE:
            for_square( [&]( const tripoint_bub_ms & pt ) {
                ccb::domains::maps::kill_creature( m, pt, true );
            } );
            break;
        case JMAPGEN_SETMAP_SQUARE_CREATURE_KILL:
            for_square( [&]( const tripoint_bub_ms & pt ) {
                ccb::domains::maps::kill_creature( m, pt, false );
            } );
            break;
        case JMAPGEN_SETMAP_SQUARE_ITEM_REMOVE:
            for_square( [&]( const tripoint_bub_ms & pt ) {
                m.i_clear( pt );
            } );
            break;
        case JMAPGEN_SETMAP_SQUARE_FIELD_REMOVE:
            for_square( [&]( const tripoint_bub_ms & pt ) {
                mremove_fields( &m, pt );
            } );
            break;
        case JMAPGEN_SETMAP_SQUARE_RADIATION:
            for_square( [&]( const tripoint_bub_ms & pt ) {
                ccb::domains::maps::set_radiation( m, pt, static_cast<int>( self.val.get( m.world() ) ) );
            } );
            break;
        default:
            break;
    }
}

} // namespace

bool jmapgen_setmap::apply( const mapgendata &dat, const tripoint_rel_ms &offset ) const
{
    if( chance != 1 && !ccb::sim::random::chance( dat.m.world(),  chance ) ) {
        return true;
    }

    map &m = dat.m;
    const int trepeat = repeat.get( m.world() );
    const tripoint_bub_ms target_pos( offset_coord( x, offset.x() ), offset_coord( y, offset.y() ),
                                      dat.zlevel() + offset_coord( z, offset.z() ) );
    const int z_level = dat.zlevel() + offset_coord( z, offset.z() );

    for( int i = 0; i < trepeat; i++ ) {
        if( apply_setmap_point_op( *this, dat, m, target_pos ) ) {
            continue;
        }
        if( apply_setmap_line_op( *this, dat, m, offset, z_level ) ) {
            continue;
        }
        apply_setmap_square_op( *this, dat, m, offset, z_level );
    }
    return true;
}

ret_val<void> jmapgen_setmap::has_vehicle_collision( const mapgendata &dat,
        const tripoint_rel_ms &offset ) const
{
    static const auto get = []( const jmapgen_int & v, int v_offset ) {
        return v.get() + v_offset;
    };
    const auto x_get = [this, &offset]() {
        return get( x, offset.x() );
    };
    const auto y_get = [this, &offset]() {
        return get( y, offset.y() );
    };
    const auto z_get = [this, &offset]() {
        return get( z, offset.z() );
    };
    const auto x2_get = [this, &offset]() {
        return get( x2, offset.x() );
    };
    const auto y2_get = [this, &offset]() {
        return get( y2, offset.y() );
    };
    const tripoint_bub_ms start = tripoint_bub_ms( x_get(), y_get(), dat.zlevel() + z_get() );
    tripoint_bub_ms end = start;
    switch( op ) {
        case JMAPGEN_SETMAP_TER:
        case JMAPGEN_SETMAP_FURN:
        case JMAPGEN_SETMAP_TRAP:
            break;
        case JMAPGEN_SETMAP_LINE_TER:
        case JMAPGEN_SETMAP_LINE_FURN:
        case JMAPGEN_SETMAP_LINE_TRAP:
        case JMAPGEN_SETMAP_LINE_TRAP_REMOVE:
        case JMAPGEN_SETMAP_LINE_ITEM_REMOVE:
        case JMAPGEN_SETMAP_SQUARE_TER:
        case JMAPGEN_SETMAP_SQUARE_FURN:
        case JMAPGEN_SETMAP_SQUARE_TRAP:
        case JMAPGEN_SETMAP_SQUARE_TRAP_REMOVE:
        case JMAPGEN_SETMAP_SQUARE_ITEM_REMOVE:
            end.x() = x2_get();
            end.y() = y2_get();
            break;
        default:
            return ret_val<void>::make_success();
    }
    for( const tripoint_bub_ms &p : dat.m.points_in_rectangle( start, end ) ) {
        const optional_vpart_position &vp = dat.m.veh_at( p );
        if( vp ) {
            return ret_val<void>::make_failure( vp.value().vehicle().disp_name() );
        }
    }
    return ret_val<void>::make_success();
}

ret_val<void> mapgen_function_json_base::has_vehicle_collision(
    const mapgendata &dat, const tripoint_rel_ms &offset ) const
{
    for( const jmapgen_setmap &elem : setmap_points ) {
        const ret_val<void> collision = elem.has_vehicle_collision( dat, offset );
        if( !collision.success() ) {
            return collision;
        }
    }

    return objects.has_vehicle_collision( dat, offset );
}
