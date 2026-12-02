#include "domains/worldgen/mapgen_internal.h"

#include <algorithm>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "coordinates.h"
#include "debug.h"
#include "mapdata.h"
#include "point.h"

void jmapgen_objects::collect_terrain_data(
    terrain_coord_map &data,
    const mapgen_parameters &params, int depth_limit ) const
{
    static std::unordered_map<nested_mapgen_id, terrain_coord_map> data_cache;

    std::unordered_map<const jmapgen_piece *, std::set<ter_str_id>> piece_ter_cache;
    for( const jmapgen_obj &obj : objects ) {
        if( obj.second->phase() != mapgen_phase::terrain ) {
            continue;
        }
        const jmapgen_place &where = obj.first;
        if( where.z.val > 0 || where.z.valmax < 0 ) {
            continue;
        }
        const jmapgen_piece *piece = obj.second.get();
        auto cache_it = piece_ter_cache.find( piece );
        if( cache_it == piece_ter_cache.end() ) {
            cache_it = piece_ter_cache.emplace(
                           piece,
                           ccb::internal::mapgen_split::get_jmapgen_terrain_ids( piece, params ) ).first;
        }
        const std::set<ter_str_id> &ids = cache_it->second;
        if( ids.empty() ) {
            continue;
        }
        for( int x = where.x.val; x <= where.x.valmax; ++x ) {
            for( int y = where.y.val; y <= where.y.valmax; ++y ) {
                data[point_rel_ms( x, y )].insert( ids.begin(), ids.end() );
            }
        }
    }

    if( depth_limit <= 0 ) {
        return;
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
            auto cache_it = data_cache.find( nest_id );
            if( cache_it == data_cache.end() ) {
                const auto map_it = nested_mapgens.find( nest_id );
                if( map_it == nested_mapgens.end() ) {
                    data_cache.emplace( nest_id, terrain_coord_map() );
                    return true;
                }
                terrain_coord_map sub_data;
                for( const std::pair<std::shared_ptr<mapgen_function_json_nested>, int>
                     &variant_pair : map_it->second.funcs() ) {
                    variant_pair.first->collect_terrain_data( sub_data, depth_limit - 1 );
                }
                cache_it = data_cache.emplace( nest_id, std::move( sub_data ) ).first;
            }
            const terrain_coord_map &sub_data = cache_it->second;
            for( const auto &[sc, ids] : sub_data ) {
                for( int nx = where.x.val; nx <= where.x.valmax; ++nx ) {
                    for( int ny = where.y.val; ny <= where.y.valmax; ++ny ) {
                        auto &dest = data[point_rel_ms( nx + sc.x(), ny + sc.y() )];
                        dest.insert( ids.begin(), ids.end() );
                    }
                }
            }
            return true;
        } );
    }
}

void mapgen_function_json_base::collect_furniture_coords(
    std::set<point_rel_ms> &coords, int depth_limit ) const
{
    if( depth_limit <= 0 ) {
        return;
    }
    objects.collect_furniture_coords( coords, parameters, depth_limit );
}

void jmapgen_objects::collect_furniture_coords(
    std::set<point_rel_ms> &coords,
    const mapgen_parameters &params, int depth_limit ) const
{
    static std::unordered_map<nested_mapgen_id, std::set<point_rel_ms>> furn_cache;

    for( const jmapgen_obj &obj : objects ) {
        const jmapgen_place &where = obj.first;
        if( where.z.val > 0 || where.z.valmax < 0 ) {
            continue;
        }
        bool produces_furn = false;
        if( obj.second->phase() == mapgen_phase::furniture &&
            !ccb::internal::mapgen_split::is_jmapgen_furniture_effectively_nop(
                obj.second.get(), params ) ) {
            produces_furn = true;
        }
        if( obj.second->phase() == mapgen_phase::default_ &&
            ccb::internal::mapgen_split::is_jmapgen_rubble_piece( obj.second.get() ) ) {
            produces_furn = true;
        }
        if( produces_furn ) {
            for( int x = where.x.val; x <= where.x.valmax; ++x ) {
                for( int y = where.y.val; y <= where.y.valmax; ++y ) {
                    coords.emplace( x, y );
                }
            }
        }
    }

    if( depth_limit <= 0 ) {
        return;
    }
    for( const jmapgen_obj &obj : objects ) {
        if( obj.second->phase() != mapgen_phase::nested_mapgen ) {
            continue;
        }
        const jmapgen_place &where = obj.first;
        if( where.z.val > 0 || where.z.valmax < 0 ) {
            continue;
        }
        ccb::internal::mapgen_split::for_each_nested_piece_id(
        obj.second.get(), params, [&]( const nested_mapgen_id & nest_id ) {
            if( nest_id.is_null() ) {
                return true;
            }
            auto cache_it = furn_cache.find( nest_id );
            if( cache_it == furn_cache.end() ) {
                const auto map_it = nested_mapgens.find( nest_id );
                if( map_it == nested_mapgens.end() ) {
                    furn_cache.emplace( nest_id, std::set<point_rel_ms>() );
                    return true;
                }
                std::set<point_rel_ms> sub_coords;
                for( const std::pair<std::shared_ptr<mapgen_function_json_nested>, int>
                     &variant_pair : map_it->second.funcs() ) {
                    variant_pair.first->collect_furniture_coords( sub_coords, depth_limit - 1 );
                }
                cache_it = furn_cache.emplace( nest_id, std::move( sub_coords ) ).first;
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

void jmapgen_objects::collect_terrain_coords_for_sibling(
    std::set<point_rel_ms> &coords,
    const mapgen_parameters &/*params*/ ) const
{
    for( const jmapgen_obj &obj : objects ) {
        if( obj.second->phase() != mapgen_phase::terrain ) {
            continue;
        }
        if( obj.second->is_nop() ) {
            continue;
        }
        const jmapgen_place &where = obj.first;
        if( where.z.val > 0 || where.z.valmax < 0 ) {
            continue;
        }
        for( int x = where.x.val; x <= where.x.valmax; ++x ) {
            for( int y = where.y.val; y <= where.y.valmax; ++y ) {
                coords.emplace( x, y );
            }
        }
    }
}

namespace
{

using overlap_jmapgen_obj = std::pair<jmapgen_place, shared_ptr_fast<const jmapgen_piece>>;

struct sibling_overlap_info {
    const jmapgen_place *where;
    std::string nest_id_str;
    point_rel_ms nest_size;
    const ccb::internal::mapgen_split::cached_sibling_coords *coords;
    bool reliably_clears;
    size_t piece_index;
};

bool check_parent_furn_vs_nested_terrain(
    const std::vector<overlap_jmapgen_obj> &objects,
    const std::string &context,
    const mapgen_parameters &parameters,
    const std::set<point_rel_ms> &furn_positions,
    const terrain_coord_map &parent_explicit_terrain,
    const mapgen_value<ter_id> *fill_ter,
    ccb::internal::mapgen_split::mapgen_check_cache *active_cache )
{
    std::unordered_map<const mapgen_function_json_nested *, terrain_coord_map>
    local_nest_terrain_cache;
    auto &nest_terrain_cache = active_cache != nullptr ?
                               active_cache->nest_terrain_cache :
                               local_nest_terrain_cache;

    for( const overlap_jmapgen_obj &obj : objects ) {
        if( obj.second->phase() != mapgen_phase::nested_mapgen ) {
            continue;
        }
        const jmapgen_place &where = obj.first;
        if( where.z.val > 0 || where.z.valmax < 0 ) {
            continue;
        }

        bool hit_overlap = false;
        ccb::internal::mapgen_split::for_each_nested_piece_id(
        obj.second.get(), parameters, [&]( const nested_mapgen_id & nest_id ) {
            if( nest_id.is_null() ) {
                return true;
            }
            const auto it = nested_mapgens.find( nest_id );
            if( it == nested_mapgens.end() ) {
                return true;
            }
            for( const std::pair<std::shared_ptr<mapgen_function_json_nested>, int>
                 &variant_pair : it->second.funcs() ) {
                const mapgen_function_json_nested &variant = *variant_pair.first;
                auto ncache_it = nest_terrain_cache.find( &variant );
                if( ncache_it == nest_terrain_cache.end() ) {
                    terrain_coord_map nt;
                    variant.collect_terrain_data( nt );
                    ncache_it = nest_terrain_cache.emplace( &variant, std::move( nt ) ).first;
                }
                const terrain_coord_map &nest_terrain = ncache_it->second;
                if( nest_terrain.empty() ) {
                    continue;
                }
                for( const auto &[tc, nest_ter_ids] : nest_terrain ) {
                    for( int nx = where.x.val; nx <= where.x.valmax; ++nx ) {
                        for( int ny = where.y.val; ny <= where.y.valmax; ++ny ) {
                            const point_rel_ms abs_pos( nx + tc.x(), ny + tc.y() );
                            if( !furn_positions.count( abs_pos ) ) {
                                continue;
                            }

                            std::set<ter_str_id> parent_ter;
                            auto pit = parent_explicit_terrain.find( abs_pos );
                            if( pit != parent_explicit_terrain.end() ) {
                                parent_ter = pit->second;
                            } else if( fill_ter ) {
                                for( const ter_str_id &tid :
                                     fill_ter->all_possible_results( parameters ) ) {
                                    parent_ter.insert( tid );
                                }
                            }

                            if( parent_ter.size() == 1 && nest_ter_ids.size() == 1 &&
                                *parent_ter.begin() == *nest_ter_ids.begin() ) {
                                continue;
                            }

                            bool all_boring_walls = true;
                            for( const ter_str_id &tid : nest_ter_ids ) {
                                const ter_t &t = *tid.id();
                                if( !t.has_flag( ter_furn_flag::TFLAG_WALL ) ||
                                    t.has_flag( ter_furn_flag::TFLAG_PLACE_ITEM ) ) {
                                    all_boring_walls = false;
                                    break;
                                }
                            }
                            if( all_boring_walls ) {
                                continue;
                            }

                            const point_rel_ms nest_size = variant.get_mapgensize();
                            debugmsg(
                                "In %s, nested mapgen %s (size %dx%d) placed at "
                                "(%d-%d, %d-%d) sets terrain at (%d, %d) which "
                                "overlaps with furniture.  Add a clearing flag "
                                "(e.g. ERASE_FURNITURE_BEFORE_PLACING_TERRAIN) to "
                                "the nested mapgen, or move the furniture.",
                                context,
                                nest_id.str(),
                                nest_size.x(), nest_size.y(),
                                where.x.val, where.x.valmax,
                                where.y.val, where.y.valmax,
                                abs_pos.x(), abs_pos.y() );
                            hit_overlap = true;
                            return false;
                        }
                    }
                }
            }
            return true;
        } );
        if( hit_overlap ) {
            return true;
        }
    }
    return false;
}

std::vector<sibling_overlap_info> collect_nested_sibling_infos(
    const std::vector<overlap_jmapgen_obj> &objects,
    const mapgen_parameters &parameters,
    std::unordered_map<const mapgen_function_json_nested *,
    ccb::internal::mapgen_split::cached_sibling_coords> &sibling_coords_cache )
{
    std::vector<sibling_overlap_info> siblings;
    size_t current_piece_index = 0;

    for( const overlap_jmapgen_obj &obj : objects ) {
        if( obj.second->phase() != mapgen_phase::nested_mapgen ) {
            continue;
        }
        const jmapgen_place &where = obj.first;
        if( where.z.val > 0 || where.z.valmax < 0 ) {
            continue;
        }

        const size_t this_piece_index = current_piece_index++;
        ccb::internal::mapgen_split::for_each_nested_piece_id(
        obj.second.get(), parameters, [&]( const nested_mapgen_id & nest_id ) {
            if( nest_id.is_null() ) {
                return true;
            }
            const auto it = nested_mapgens.find( nest_id );
            if( it == nested_mapgens.end() ) {
                return true;
            }
            for( const std::pair<std::shared_ptr<mapgen_function_json_nested>, int>
                 &variant_pair : it->second.funcs() ) {
                const mapgen_function_json_nested &variant = *variant_pair.first;

                auto sc_it = sibling_coords_cache.find( &variant );
                if( sc_it == sibling_coords_cache.end() ) {
                    ccb::internal::mapgen_split::cached_sibling_coords cached;
                    const mapgen_parameters &nest_params = variant.get_parameters();
                    variant.jmapgen_objects_for_check().collect_terrain_coords_for_sibling(
                        cached.terrain, nest_params );
                    variant.collect_furniture_coords( cached.furniture, 3 );
                    if( !cached.terrain.empty() ) {
                        const point_rel_ms first = *cached.terrain.begin();
                        cached.ter_min_x = cached.ter_max_x = first.x();
                        cached.ter_min_y = cached.ter_max_y = first.y();
                        for( const point_rel_ms &pt : cached.terrain ) {
                            cached.ter_min_x = std::min( cached.ter_min_x, pt.x() );
                            cached.ter_max_x = std::max( cached.ter_max_x, pt.x() );
                            cached.ter_min_y = std::min( cached.ter_min_y, pt.y() );
                            cached.ter_max_y = std::max( cached.ter_max_y, pt.y() );
                        }
                    }
                    if( !cached.furniture.empty() ) {
                        const point_rel_ms first = *cached.furniture.begin();
                        cached.furn_min_x = cached.furn_max_x = first.x();
                        cached.furn_min_y = cached.furn_max_y = first.y();
                        for( const point_rel_ms &pt : cached.furniture ) {
                            cached.furn_min_x = std::min( cached.furn_min_x, pt.x() );
                            cached.furn_max_x = std::max( cached.furn_max_x, pt.x() );
                            cached.furn_min_y = std::min( cached.furn_min_y, pt.y() );
                            cached.furn_max_y = std::max( cached.furn_max_y, pt.y() );
                        }
                    }
                    sc_it = sibling_coords_cache.emplace( &variant, std::move( cached ) ).first;
                }

                if( !sc_it->second.terrain.empty() || !sc_it->second.furniture.empty() ) {
                    sibling_overlap_info info;
                    info.where = &where;
                    info.nest_id_str = nest_id.str();
                    info.nest_size = variant.get_mapgensize();
                    info.coords = &sc_it->second;
                    info.reliably_clears = variant.reliably_clears_furniture();
                    info.piece_index = this_piece_index;
                    siblings.push_back( std::move( info ) );
                }
            }
            return true;
        } );
    }
    return siblings;
}

void check_sibling_pair_overlap( const std::string &context,
                                 const sibling_overlap_info &furn_sib,
                                 const sibling_overlap_info &ter_sib )
{
    if( ter_sib.reliably_clears || ter_sib.coords->terrain.empty() ||
        furn_sib.coords->furniture.empty() ) {
        return;
    }
    const jmapgen_place &fw = *furn_sib.where;
    const jmapgen_place &tw = *ter_sib.where;
    if( tw.x.val > tw.x.valmax || tw.y.val > tw.y.valmax ||
        fw.x.val > fw.x.valmax || fw.y.val > fw.y.valmax ) {
        return;
    }
    const ccb::internal::mapgen_split::cached_sibling_coords &tc_data = *ter_sib.coords;
    const ccb::internal::mapgen_split::cached_sibling_coords &fc_data = *furn_sib.coords;
    if( tw.x.valmax + tc_data.ter_max_x < fw.x.val + fc_data.furn_min_x ||
        tw.x.val + tc_data.ter_min_x > fw.x.valmax + fc_data.furn_max_x ||
        tw.y.valmax + tc_data.ter_max_y < fw.y.val + fc_data.furn_min_y ||
        tw.y.val + tc_data.ter_min_y > fw.y.valmax + fc_data.furn_max_y ) {
        return;
    }
    for( const point_rel_ms &tc : tc_data.terrain ) {
        for( int tnx = tw.x.val; tnx <= tw.x.valmax; ++tnx ) {
            for( int tny = tw.y.val; tny <= tw.y.valmax; ++tny ) {
                const point_rel_ms ter_abs( tnx + tc.x(), tny + tc.y() );
                for( int fnx = fw.x.val; fnx <= fw.x.valmax; ++fnx ) {
                    for( int fny = fw.y.val; fny <= fw.y.valmax; ++fny ) {
                        if( fc_data.furniture.count(
                                point_rel_ms( ter_abs.x() - fnx, ter_abs.y() - fny ) ) != 0 ) {
                            debugmsg(
                                "In %s, sibling nested mapgens %s and %s "
                                "overlap at (%d, %d): %s places furniture "
                                "and %s places terrain without a reliable "
                                "clearing flag (ALLOW_TERRAIN_UNDER_FURNITURE "
                                "or ERASE_FURNITURE_BEFORE_PLACING_TERRAIN).  "
                                "Add a clearing flag to %s, or prevent the "
                                "overlap.",
                                context,
                                furn_sib.nest_id_str,
                                ter_sib.nest_id_str,
                                ter_abs.x(), ter_abs.y(),
                                furn_sib.nest_id_str,
                                ter_sib.nest_id_str,
                                ter_sib.nest_id_str );
                            return;
                        }
                    }
                }
            }
        }
    }
}

} // namespace

void jmapgen_objects::check_nested_overlaps(
    const std::string &context,
    const mapgen_parameters &parameters,
    const std::set<point_rel_ms> &extra_furn_positions,
    const terrain_coord_map &parent_explicit_terrain,
    const mapgen_value<ter_id> *fill_ter ) const
{
    std::set<point_rel_ms> furn_positions = extra_furn_positions;
    for( const jmapgen_obj &obj : objects ) {
        if( obj.second->phase() == mapgen_phase::furniture &&
            !ccb::internal::mapgen_split::is_jmapgen_furniture_effectively_nop(
                obj.second.get(), parameters ) ) {
            const jmapgen_place &where = obj.first;
            if( where.z.val > 0 || where.z.valmax < 0 ) {
                continue;
            }
            for( int x = where.x.val; x <= where.x.valmax; ++x ) {
                for( int y = where.y.val; y <= where.y.valmax; ++y ) {
                    furn_positions.emplace( x, y );
                }
            }
        }
    }

    ccb::internal::mapgen_split::mapgen_check_cache *active_cache =
        ccb::internal::mapgen_split::get_active_mapgen_check_cache();

    if( !furn_positions.empty() &&
        check_parent_furn_vs_nested_terrain( objects, context, parameters, furn_positions,
                                             parent_explicit_terrain, fill_ter, active_cache ) ) {
        return;
    }

    std::unordered_map<const mapgen_function_json_nested *,
        ccb::internal::mapgen_split::cached_sibling_coords> local_sibling_cache;
    auto &sibling_coords_cache = active_cache != nullptr ?
                                 active_cache->sibling_coords_cache :
                                 local_sibling_cache;

    const std::vector<sibling_overlap_info> siblings =
        collect_nested_sibling_infos( objects, parameters, sibling_coords_cache );

    for( size_t i = 0; i < siblings.size(); ++i ) {
        for( size_t j = i + 1; j < siblings.size(); ++j ) {
            if( siblings[i].piece_index == siblings[j].piece_index ) {
                continue;
            }
            check_sibling_pair_overlap( context, siblings[i], siblings[j] );
            check_sibling_pair_overlap( context, siblings[j], siblings[i] );
        }
    }
}
