#include "domains/worldgen/mapgen_internal.h"

#include <algorithm>

#include "all_enum_values.h"
#include "cata_assert.h"
#include "cuboid_rectangle.h"
#include "global_vars.h"
#include "line.h"
#include "mapgen_functions.h"

namespace ccb::internal::mapgen_split
{

const furn_str_id furn_f_console( "f_console" );
const furn_str_id furn_f_rubble( "f_rubble" );
const itype_id itype_avgas( "avgas" );
const itype_id itype_diesel( "diesel" );
const itype_id itype_gasoline( "gasoline" );
const itype_id itype_jp8( "jp8" );
const ter_str_id ter_t_dirt( "t_dirt" );
const ter_str_id ter_t_grass( "t_grass" );
const ter_str_id ter_t_null( "t_null" );

std::unordered_map<std::string, tripoint_abs_ms> queued_points;

namespace mapgen_defer
{
std::string member;
std::string message;
bool defer = false;
JsonObject jsi;
} // namespace mapgen_defer

void set_mapgen_defer( const JsonObject &jsi, const std::string &member,
                       const std::string &message )
{
    mapgen_defer::defer = true;
    mapgen_defer::jsi = jsi;
    mapgen_defer::member = member;
    mapgen_defer::message = message;
}

namespace
{
thread_local mapgen_check_cache *active_mapgen_check_cache = nullptr;
} // namespace

mapgen_check_cache *get_active_mapgen_check_cache()
{
    return active_mapgen_check_cache;
}

scoped_mapgen_check_cache::scoped_mapgen_check_cache()
    : previous( active_mapgen_check_cache )
{
    active_mapgen_check_cache = &cache;
}

scoped_mapgen_check_cache::~scoped_mapgen_check_cache()
{
    active_mapgen_check_cache = previous;
}

bool common_check_bounds( const jmapgen_int &x, const jmapgen_int &y, const jmapgen_int &z,
                          const point_rel_ms &mapgensize, const JsonObject &jso )
{
    half_open_rectangle<point_rel_ms> bounds( point_rel_ms::zero, mapgensize );
    if( !bounds.contains( point_rel_ms( x.val, y.val ) ) ) {
        return false;
    }

    if( x.valmax < x.val ) {
        jso.throw_error( "x maximum is less than x minimum" );
    }

    if( y.valmax < y.val ) {
        jso.throw_error( "y maximum is less than y minimum" );
    }

    if( z.valmax != z.val ) {
        jso.throw_error( "z maximum has to be identical to z minimum" );
    }

    if( x.valmax > mapgensize.x() - 1 ) {
        jso.throw_error_at( "x", "coordinate range cannot cross grid boundaries" );
    }

    if( y.valmax > mapgensize.y() - 1 ) {
        jso.throw_error_at( "y", "coordinate range cannot cross grid boundaries" );
    }

    return true;
}

void for_each_setmap_point( const jmapgen_setmap &sm,
                            const std::function<void( const point_rel_ms & )> &callback )
{
    if( sm.op > JMAPGEN_SETMAP_OPTYPE_POINT && sm.op < JMAPGEN_SETMAP_OPTYPE_LINE ) {
        for( int sx = sm.x.val; sx <= sm.x.valmax; ++sx ) {
            for( int sy = sm.y.val; sy <= sm.y.valmax; ++sy ) {
                callback( point_rel_ms( sx, sy ) );
            }
        }
    } else if( sm.op > JMAPGEN_SETMAP_OPTYPE_LINE && sm.op < JMAPGEN_SETMAP_OPTYPE_SQUARE ) {
        if( sm.x.val == sm.x.valmax && sm.y.val == sm.y.valmax &&
            sm.x2.val == sm.x2.valmax && sm.y2.val == sm.y2.valmax ) {
            for( const point &p : line_to( point( sm.x.val, sm.y.val ),
                                           point( sm.x2.val, sm.y2.val ) ) ) {
                callback( point_rel_ms( p ) );
            }
        } else {
            const int x_min = std::min( sm.x.val, sm.x2.val );
            const int x_max = std::max( sm.x.valmax, sm.x2.valmax );
            const int y_min = std::min( sm.y.val, sm.y2.val );
            const int y_max = std::max( sm.y.valmax, sm.y2.valmax );
            for( int sx = x_min; sx <= x_max; ++sx ) {
                for( int sy = y_min; sy <= y_max; ++sy ) {
                    callback( point_rel_ms( sx, sy ) );
                }
            }
        }
    } else if( sm.op > JMAPGEN_SETMAP_OPTYPE_SQUARE ) {
        for( int sx = sm.x.val; sx <= sm.x2.valmax; ++sx ) {
            for( int sy = sm.y.val; sy <= sm.y2.valmax; ++sy ) {
                callback( point_rel_ms( sx, sy ) );
            }
        }
    }
}

ret_val<void> apply_mapgen_in_phases(
    const mapgendata &md, const std::vector<jmapgen_setmap> &setmap_points,
    const jmapgen_objects &objects, const tripoint_rel_ms &offset, const std::string &context,
    bool verify )
{
    const ret_val<void> has_vehicle_collision = objects.has_vehicle_collision( md, offset );
    if( verify && !has_vehicle_collision.success() ) {
        return has_vehicle_collision;
    }

    auto setmap_point = setmap_points.begin();
    for( mapgen_phase phase : all_enum_values<mapgen_phase>() ) {
        if( std::find( md.skip.begin(), md.skip.end(), phase ) != md.skip.end() ) {
            continue;
        }
        for( ; setmap_point != setmap_points.end(); ++setmap_point ) {
            const jmapgen_setmap &elem = *setmap_point;
            if( elem.phase() != phase ) {
                break;
            }
            const ret_val<void> collision = elem.has_vehicle_collision( md, offset );
            if( verify && !collision.success() ) {
                return collision;
            }
            elem.apply( md, offset );
        }

        objects.apply( md, phase, offset, context );
    }
    cata_assert( setmap_point == setmap_points.end() );

    resolve_regional_terrain_and_furniture( md, offset.z() );

    return ret_val<void>::make_success();
}

const jmapgen_piece *unwrap_constrained_piece( const jmapgen_piece *piece )
{
    while( const auto *constrained =
               dynamic_cast<const jmapgen_constrained<palette_id> *>( piece ) ) {
        piece = constrained->underlying_piece.get();
    }
    return piece;
}

} // namespace ccb::internal::mapgen_split

namespace io
{

template<>
std::string enum_to_string<jmapgen_flags>( jmapgen_flags v )
{
    switch( v ) {
        // *INDENT-OFF*
        case jmapgen_flags::allow_terrain_under_other_data: return "ALLOW_TERRAIN_UNDER_OTHER_DATA";
        case jmapgen_flags::dismantle_all_before_placing_terrain:
            return "DISMANTLE_ALL_BEFORE_PLACING_TERRAIN";
        case jmapgen_flags::erase_all_before_placing_terrain:
            return "ERASE_ALL_BEFORE_PLACING_TERRAIN";
        case jmapgen_flags::allow_terrain_under_furniture: return "ALLOW_TERRAIN_UNDER_FURNITURE";
        case jmapgen_flags::dismantle_furniture_before_placing_terrain:
            return "DISMANTLE_FURNITURE_BEFORE_PLACING_TERRAIN";
        case jmapgen_flags::erase_furniture_before_placing_terrain:
            return "ERASE_FURNITURE_BEFORE_PLACING_TERRAIN";
        case jmapgen_flags::allow_terrain_under_trap: return "ALLOW_TERRAIN_UNDER_TRAP";
        case jmapgen_flags::dismantle_trap_before_placing_terrain:
            return "DISMANTLE_TRAP_BEFORE_PLACING_TERRAIN";
        case jmapgen_flags::erase_trap_before_placing_terrain:
            return "ERASE_TRAP_BEFORE_PLACING_TERRAIN";
        case jmapgen_flags::allow_terrain_under_items: return "ALLOW_TERRAIN_UNDER_ITEMS";
        case jmapgen_flags::erase_items_before_placing_terrain:
            return "ERASE_ITEMS_BEFORE_PLACING_TERRAIN";
        case jmapgen_flags::no_underlying_rotate: return "NO_UNDERLYING_ROTATE";
        case jmapgen_flags::avoid_creatures: return "AVOID_CREATURES";
        case jmapgen_flags::skip_on_open_air: return "SKIP_ON_OPEN_AIR";
        // *INDENT-ON*
        case jmapgen_flags::last:
            break;
    }
    debugmsg( "unknown jmapgen_flags %d", static_cast<int>( v ) );
    return "";
}

template<>
std::string enum_to_string<mapgen_parameter_scope>( mapgen_parameter_scope v )
{
    switch( v ) {
        // *INDENT-OFF*
        case mapgen_parameter_scope::overmap_special: return "overmap_special";
        case mapgen_parameter_scope::omt_stack: return "omt_stack";
        case mapgen_parameter_scope::omt: return "omt";
        case mapgen_parameter_scope::nest: return "nest";
        // *INDENT-ON*
        case mapgen_parameter_scope::last:
            break;
    }
    debugmsg( "unknown mapgen_parameter_scope %d", static_cast<int>( v ) );
    return "";
}

} // namespace io

void set_queued_points()
{
    global_variables &globvars = get_globals();
    for( std::pair<const std::string, tripoint_abs_ms> &queued_point :
         ccb::internal::mapgen_split::queued_points ) {
        globvars.set_global_value( queued_point.first, queued_point.second );
    }
    ccb::internal::mapgen_split::queued_points.clear();
}

void queue_mapgen_point( const std::string &name, const tripoint_abs_ms &point )
{
    ccb::internal::mapgen_split::queued_points[name] = point;
}
