#include "domains/worldgen/mapgen_internal.h"

#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_bitset.h"
#include "domains/map/mapdata.h"
#include "domains/worldgen/omdata.h"
#include "domains/map/point.h"

namespace
{

bool check_furn( const furn_id &id, const std::string &context )
{
    const furn_t &furn = id.obj();
    if( furn.has_flag( ter_furn_flag::TFLAG_PLANT ) ) {
        debugmsg( "json mapgen for %s specifies furniture %s, which has flag "
                  "PLANT.  Such furniture must be specified in a \"sealed_item\" special.",
                  context, furn.id.str() );
        return true;
    }
    return false;
}

// Keep in sync with jmapgen_terrain::apply()
bool flags_clear_furniture( const enum_bitset<jmapgen_flags> &flags )
{
    return flags.test( jmapgen_flags::allow_terrain_under_other_data ) ||
           flags.test( jmapgen_flags::erase_all_before_placing_terrain ) ||
           flags.test( jmapgen_flags::dismantle_all_before_placing_terrain ) ||
           flags.test( jmapgen_flags::allow_terrain_under_furniture ) ||
           flags.test( jmapgen_flags::erase_furniture_before_placing_terrain ) ||
           flags.test( jmapgen_flags::dismantle_furniture_before_placing_terrain );
}

// Like flags_clear_furniture but returns false for "dismantle"
bool flags_reliably_clear_furniture( const enum_bitset<jmapgen_flags> &flags )
{
    enum class furn_action { none, allow, dismantle, erase };
    furn_action act = furn_action::none;

    if( flags.test( jmapgen_flags::allow_terrain_under_other_data ) ) {
        act = furn_action::allow;
    } else if( flags.test( jmapgen_flags::dismantle_all_before_placing_terrain ) ) {
        act = furn_action::dismantle;
    } else if( flags.test( jmapgen_flags::erase_all_before_placing_terrain ) ) {
        act = furn_action::erase;
    }

    if( flags.test( jmapgen_flags::allow_terrain_under_furniture ) ) {
        act = furn_action::allow;
    } else if( flags.test( jmapgen_flags::dismantle_furniture_before_placing_terrain ) ) {
        act = furn_action::dismantle;
    } else if( flags.test( jmapgen_flags::erase_furniture_before_placing_terrain ) ) {
        act = furn_action::erase;
    }

    return act == furn_action::allow || act == furn_action::erase;
}

} // namespace

void mapgen_function_json::check() const
{
    check_common();

    if( predecessor_mapgen != oter_str_id::NULL_ID() && expects_predecessor() ) {
        debugmsg( "%s uses both predecessor_mapgen and expects_predecessor; these features are "
                  "incompatible", context_ );
    }
}

void mapgen_function_json::check_with_cache(
    ccb::internal::mapgen_split::mapgen_check_cache *active_cache ) const
{
    check_common( active_cache );

    if( predecessor_mapgen != oter_str_id::NULL_ID() && expects_predecessor() ) {
        debugmsg( "%s uses both predecessor_mapgen and expects_predecessor; these features are "
                  "incompatible", context_ );
    }
}

void mapgen_function_json::check_consistent_with( const oter_t &ter ) const
{
    bool requires_predecessor = ter.has_flag( oter_flags::requires_predecessor );
    if( expects_predecessor() && !requires_predecessor ) {
        debugmsg( "mapgen for oter_t %s expects a predecessor terrain but oter_type_t %s lacks the "
                  "REQUIRES_PREDECESSOR flag", ter.id.str(), ter.get_type_id().str() );
    }
}

void mapgen_function_json_nested::check(
    ccb::internal::mapgen_split::mapgen_check_cache *active_cache ) const
{
    check_common( active_cache );
}

void mapgen_function_json_base::check_common(
    ccb::internal::mapgen_split::mapgen_check_cache *active_cache ) const
{
    if( static_cast<int>( flags_.test( jmapgen_flags::allow_terrain_under_other_data ) ) +
        static_cast<int>( flags_.test( jmapgen_flags::dismantle_all_before_placing_terrain ) ) +
        static_cast<int>( flags_.test( jmapgen_flags::erase_all_before_placing_terrain ) ) > 1 ) {
        debugmsg( "In %s, the mutually exclusive flags ERASE_ALL_BEFORE_PLACING_TERRAIN, "
                  "DISMANTLE_ALL_BEFORE_PLACING_TERRAIN and ALLOW_TERRAIN_UNDER_OTHER_DATA "
                  "cannot be used together.", context_ );
    }
    if( static_cast<int>( flags_.test( jmapgen_flags::allow_terrain_under_furniture ) ) +
        static_cast<int>( flags_.test( jmapgen_flags::dismantle_furniture_before_placing_terrain ) ) +
        static_cast<int>( flags_.test( jmapgen_flags::erase_furniture_before_placing_terrain ) ) > 1 ) {
        debugmsg( "In %s, the mutually exclusive flags ALLOW_TERRAIN_UNDER_FURNITURE, "
                  "DISMANTLE_FURNITURE_BEFORE_PLACING_TERRAIN and ERASE_FURNITURE_BEFORE_PLACING_TERRAIN "
                  "cannot be used together.", context_ );
    }
    if( static_cast<int>( flags_.test( jmapgen_flags::allow_terrain_under_trap ) ) +
        static_cast<int>( flags_.test( jmapgen_flags::dismantle_trap_before_placing_terrain ) ) +
        static_cast<int>( flags_.test( jmapgen_flags::erase_trap_before_placing_terrain ) ) > 1 ) {
        debugmsg( "In %s, the mutually exclusive flags ALLOW_TERRAIN_UNDER_TRAP, "
                  "DISMANTLE_TRAP_BEFORE_PLACING_TERRAIN and ERASE_TRAP_BEFORE_PLACING_TERRAIN "
                  "cannot be used together.", context_ );
    }
    if( static_cast<int>( flags_.test( jmapgen_flags::allow_terrain_under_items ) ) +
        static_cast<int>( flags_.test( jmapgen_flags::erase_items_before_placing_terrain ) ) > 1 ) {
        debugmsg( "In %s, the mutually exclusive flags "
                  "ALLOW_TERRAIN_UNDER_ITEMS and ERASE_ITEMS_BEFORE_PLACING_TERRAIN "
                  "cannot be used together.", context_ );
    }
    for( const jmapgen_setmap &setmap : setmap_points ) {
        if( setmap.op != JMAPGEN_SETMAP_FURN &&
            setmap.op != JMAPGEN_SETMAP_LINE_FURN &&
            setmap.op != JMAPGEN_SETMAP_SQUARE_FURN ) {
            continue;
        }
        furn_id id( setmap.val.get() );
        if( check_furn( id, context_ ) ) {
            return;
        }
    }

    objects.check( context_, parameters );

    if( objects.has_nested_mapgen() ) {
        std::set<point_rel_ms> setmap_furn;
        for( const jmapgen_setmap &sm : setmap_points ) {
            if( sm.phase() == mapgen_phase::furniture &&
                sm.z.val <= 0 && sm.z.valmax >= 0 ) {
                ccb::internal::mapgen_split::for_each_setmap_point( sm, [&]( const point_rel_ms & p ) {
                    setmap_furn.insert( p );
                } );
            }
        }

        terrain_coord_map parent_terrain;
        if( !setmap_furn.empty() || objects.has_z0_furniture() ) {
            objects.collect_terrain_data( parent_terrain, parameters, 0 );
            collect_setmap_terrain( parent_terrain );
        }

        objects.check_nested_overlaps( context_, parameters, setmap_furn,
                                       parent_terrain, get_fill_ter(), active_cache );
    }
}

void mapgen_function_json_base::add_placement_coords_to( std::unordered_set<point_rel_ms> &result )
const
{
    objects.add_placement_coords_to( result );
}

bool mapgen_function_json_base::has_furniture_clearing_flags() const
{
    return flags_clear_furniture( flags_ );
}

bool mapgen_function_json_base::reliably_clears_furniture() const
{
    return flags_reliably_clear_furniture( flags_ );
}

point_rel_ms mapgen_function_json_base::get_mapgensize() const
{
    return mapgensize;
}

bool jmapgen_objects::has_terrain_placements( const mapgen_parameters &params ) const
{
    for( const jmapgen_obj &obj : objects ) {
        if( obj.second->phase() == mapgen_phase::terrain &&
            !ccb::internal::mapgen_split::is_jmapgen_terrain_effectively_nop(
                obj.second.get(), params ) ) {
            return true;
        }
    }
    return false;
}

bool mapgen_function_json_base::has_unguarded_terrain_for_furniture( int depth_limit ) const
{
    if( depth_limit <= 0 ) {
        return false;
    }
    if( has_furniture_clearing_flags() ) {
        return false;
    }
    if( objects.has_terrain_placements( parameters ) ) {
        return true;
    }
    return objects.any_nested_has_unguarded_terrain_for_furniture( parameters, depth_limit );
}

bool jmapgen_objects::any_nested_has_unguarded_terrain_for_furniture(
    const mapgen_parameters &params, int depth_limit ) const
{
    static std::unordered_map<nested_mapgen_id, bool> cache;

    for( const jmapgen_obj &obj : objects ) {
        if( obj.second->phase() != mapgen_phase::nested_mapgen ) {
            continue;
        }
        bool found = false;
        const bool is_nested = ccb::internal::mapgen_split::for_each_nested_piece_id(
        obj.second.get(), params, [&]( const nested_mapgen_id & nest_id ) {
            if( nest_id.is_null() ) {
                return true;
            }
            auto cache_it = cache.find( nest_id );
            if( cache_it != cache.end() ) {
                if( cache_it->second ) {
                    found = true;
                    return false;
                }
                return true;
            }
            const auto it = nested_mapgens.find( nest_id );
            if( it == nested_mapgens.end() ) {
                cache.emplace( nest_id, false );
                return true;
            }
            bool result = false;
            for( const std::pair<std::shared_ptr<mapgen_function_json_nested>, int>
                 &variant_pair : it->second.funcs() ) {
                if( variant_pair.first->has_unguarded_terrain_for_furniture( depth_limit - 1 ) ) {
                    result = true;
                    break;
                }
            }
            cache.emplace( nest_id, result );
            if( result ) {
                found = true;
                return false;
            }
            return true;
        } );
        if( is_nested && found ) {
            return true;
        }
    }
    return false;
}

void mapgen_function_json_base::collect_terrain_coords(
    std::set<point_rel_ms> &coords, int depth_limit ) const
{
    if( depth_limit <= 0 || has_furniture_clearing_flags() ) {
        return;
    }
    objects.collect_terrain_coords( coords, parameters, depth_limit );
}

void jmapgen_objects::collect_terrain_coords(
    std::set<point_rel_ms> &coords,
    const mapgen_parameters &params, int depth_limit ) const
{
    static std::unordered_map<nested_mapgen_id, std::set<point_rel_ms>> coord_cache;

    for( const jmapgen_obj &obj : objects ) {
        if( obj.second->phase() == mapgen_phase::terrain &&
            !ccb::internal::mapgen_split::is_jmapgen_terrain_effectively_nop(
                obj.second.get(), params ) ) {
            const jmapgen_place &where = obj.first;
            for( int x = where.x.val; x <= where.x.valmax; ++x ) {
                for( int y = where.y.val; y <= where.y.valmax; ++y ) {
                    coords.emplace( x, y );
                }
            }
        }
    }

    for( const jmapgen_obj &obj : objects ) {
        if( obj.second->phase() != mapgen_phase::nested_mapgen ) {
            continue;
        }
        const jmapgen_place &where = obj.first;
        ccb::internal::mapgen_split::for_each_nested_piece_id(
        obj.second.get(), params, [&]( const nested_mapgen_id & nest_id ) {
            if( nest_id.is_null() ) {
                return true;
            }
            auto cache_it = coord_cache.find( nest_id );
            if( cache_it == coord_cache.end() ) {
                const auto map_it = nested_mapgens.find( nest_id );
                if( map_it == nested_mapgens.end() ) {
                    coord_cache.emplace( nest_id, std::set<point_rel_ms>() );
                    return true;
                }
                std::set<point_rel_ms> sub_coords;
                for( const std::pair<std::shared_ptr<mapgen_function_json_nested>, int>
                     &variant_pair : map_it->second.funcs() ) {
                    variant_pair.first->collect_terrain_coords( sub_coords, depth_limit - 1 );
                }
                cache_it = coord_cache.emplace( nest_id, std::move( sub_coords ) ).first;
            }
            const std::set<point_rel_ms> &sub_coords = cache_it->second;
            for( const point_rel_ms &sc : sub_coords ) {
                for( int nx = where.x.val; nx <= where.x.valmax; ++nx ) {
                    for( int ny = where.y.val; ny <= where.y.valmax; ++ny ) {
                        coords.emplace( nx + sc.x(), ny + sc.y() );
                    }
                }
            }
            return true;
        } );
    }
}

void mapgen_function_json_base::collect_terrain_data(
    terrain_coord_map &data, int depth_limit ) const
{
    if( depth_limit <= 0 || has_furniture_clearing_flags() ) {
        return;
    }
    objects.collect_terrain_data( data, parameters, depth_limit );
    collect_setmap_terrain( data );
}

void mapgen_function_json_base::collect_setmap_terrain( terrain_coord_map &data ) const
{
    for( const jmapgen_setmap &sm : setmap_points ) {
        if( sm.phase() != mapgen_phase::terrain ) {
            continue;
        }
        if( sm.z.val > 0 || sm.z.valmax < 0 ) {
            continue;
        }
        const ter_str_id tid = ter_id( sm.val.val ).id();
        if( tid.is_null() || tid == ccb::internal::mapgen_split::ter_t_null ) {
            continue;
        }
        ccb::internal::mapgen_split::for_each_setmap_point( sm, [&]( const point_rel_ms & p ) {
            data[p].insert( tid );
        } );
    }
}
