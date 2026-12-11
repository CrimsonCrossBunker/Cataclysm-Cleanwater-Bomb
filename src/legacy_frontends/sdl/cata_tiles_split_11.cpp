#if defined(TILES)

#include "legacy_frontends/sdl/cata_tiles_split_internal.h"

#include <algorithm>
#include <array>
#include <bitset>
#include <iterator>
#include <map>
#include <string>
#include <unordered_set>
#include <vector>

#include "domains/creatures/monstergenerator.h"
#include "domains/creatures/mtype.h"
#include "domains/items/item_factory.h"
#include "domains/items/itype.h"
#include "domains/map/field_type.h"
#include "domains/map/map.h"
#include "domains/map/map_extras.h"
#include "domains/map/map_world_ops.h"
#include "domains/map/mapdata.h"
#include "domains/map/trap.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_type.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/weather_type.h"
#include "game.h"

void cata_tiles::tile_loading_report_dups()
{
    std::vector<std::string> dups_list;
    const std::unordered_set<std::string> &dups_set = tileset_ptr->get_duplicate_ids();
    std::copy( dups_set.begin(), dups_set.end(), std::back_inserter( dups_list ) );
    // NOLINTNEXTLINE(cata-use-localized-sorting)
    std::sort( dups_list.begin(), dups_list.end() );

    std::string res;
    for( const std::string &s : dups_list ) {
        res += s;
        res += " ";
    }
    DebugLog( D_INFO, DC_ALL ) << "Have duplicates: " << res;
}

void cata_tiles::init_light()
{
    g->reset_light_level();
}

void cata_tiles::get_terrain_rota_subtile( const tripoint_bub_ms &p, int &rota, int &subtile )
{
    rota = 0;
    subtile = 0;
    map &here = get_map();
    const ter_id &t = here.ter( p );
    if( !t ) {
        return;
    }
    const std::bitset<NUM_TERCONN> &connect_group = t.obj().connect_to_groups;
    const std::bitset<NUM_TERCONN> &rotate_group = t.obj().rotate_to_groups;
    if( connect_group.any() ) {
        ccb::domains::maps::get_connect_values( p, subtile, rota, connect_group, rotate_group, {} );
    } else {
        ccb::domains::maps::get_terrain_orientation( p, rota, subtile, {}, {}, rotate_group );
    }
}

void cata_tiles::get_furniture_rota_subtile( const tripoint_bub_ms &p, int &rota, int &subtile )
{
    rota = 0;
    subtile = 0;
    map &here = get_map();
    const furn_id &f = here.furn( p );
    if( !f ) {
        return;
    }
    const std::bitset<NUM_TERCONN> &connect_group = f.obj().connect_to_groups;
    const std::bitset<NUM_TERCONN> &rotate_group = f.obj().rotate_to_groups;
    if( connect_group.any() ) {
        ccb::domains::maps::get_furn_connect_values( p, subtile, rota, connect_group, rotate_group, {} );
    } else {
        const std::array<int, 4> neighborhood = {
            static_cast<int>( here.furn( p + point::south ) ),
            static_cast<int>( here.furn( p + point::east ) ),
            static_cast<int>( here.furn( p + point::west ) ),
            static_cast<int>( here.furn( p + point::north ) )
        };
        ccb::domains::maps::get_tile_values_with_ter( p, f.to_i(), neighborhood, subtile, rota,
                rotate_group );
    }
}

void cata_tiles::get_field_rota_subtile_3d( int field_id, const std::array<int, 4> &neighborhood,
        int &subtile, int &rotation )
{
    ccb::domains::maps::get_tile_values( field_id, neighborhood, subtile, rotation, 0 );
}

void cata_tiles::do_tile_loading_report()
{
    DebugLog( D_INFO, DC_ALL ) << "Loaded tileset: " << tileset_ptr->get_tileset_id();
    if( !g->is_core_data_loaded() ) {
        return;
    }
    tile_loading_report_seq_types( vehicles::parts::get_all(), TILE_CATEGORY::VEHICLE_PART, "vp_" );
    tile_loading_report_count<ter_t>( ter_t::count(), TILE_CATEGORY::TERRAIN );

    std::map<itype_id, const itype *> items;
    for( const itype *e : item_controller->all() ) {
        items.emplace( e->get_id(), e );
    }
    tile_loading_report_map( items, TILE_CATEGORY::ITEM );

    tile_loading_report_count<furn_t>( furn_t::count(), TILE_CATEGORY::FURNITURE );
    tile_loading_report_count<trap>( trap::count(), TILE_CATEGORY::TRAP );
    tile_loading_report_count<field_type>( field_type::count(), TILE_CATEGORY::FIELD );
    tile_loading_report_seq_types( MonsterGenerator::generator().get_all_mtypes(),
                                   TILE_CATEGORY::MONSTER );

    std::vector<std::string> weather_overlays;
    for( const weather_type &weather : weather_types::get_all() ) {
        weather_overlays.emplace_back( weather.tiles_animation );
    }
    std::sort( weather_overlays.begin(), weather_overlays.end() );
    weather_overlays.erase( std::unique( weather_overlays.begin(), weather_overlays.end() ),
                            weather_overlays.end() );
    tile_loading_report_seq_ids( weather_overlays, TILE_CATEGORY::WEATHER );
    tile_loading_report_seq_types( weather_types::get_all(), TILE_CATEGORY::OVERMAP_WEATHER );

    std::vector<oter_type_str_id> oter_types;
    for( const oter_t &oter : overmap_terrains::get_all() ) {
        oter_types.push_back( oter.get_type_id() );
    }
    std::sort( oter_types.begin(), oter_types.end() );
    oter_types.erase( std::unique( oter_types.begin(), oter_types.end() ), oter_types.end() );
    tile_loading_report_seq_ids( oter_types, TILE_CATEGORY::OVERMAP_TERRAIN );

    std::vector<std::string> oter_vision_levels;
    for( const oter_vision &level : oter_vision::get_all() ) {
        oter_vision_levels.push_back( level.get_id().str() + "$" +
                                      io::enum_to_string( om_vision_level::details ) );
        oter_vision_levels.push_back( level.get_id().str() + "$" +
                                      io::enum_to_string( om_vision_level::outlines ) );
        oter_vision_levels.push_back( level.get_id().str() + "$" +
                                      io::enum_to_string( om_vision_level::vague ) );
    }
    tile_loading_report_seq_ids( oter_vision_levels, TILE_CATEGORY::OVERMAP_VISION_LEVEL );

    std::vector<map_extra_id> map_extra_ids = MapExtras::get_all_function_names();
    map_extra_ids.erase(
        std::remove_if( map_extra_ids.begin(), map_extra_ids.end(),
    []( const map_extra_id & id ) {
        return id->visibility == map_extra_visibility::none;
    } ), map_extra_ids.end() );
    tile_loading_report_seq_ids( map_extra_ids, TILE_CATEGORY::MAP_EXTRA );

    static_assert( static_cast<int>( TILE_CATEGORY::last ) == 17,
                   "If you add more tile categories then update this tile loading report and then "
                   "increment the value in this static_assert accordingly" );

    tile_loading_report_dups();
    DebugLog( D_INFO, DC_ALL );
}

template<typename Iter, typename Func>
void cata_tiles::lr_generic( Iter begin, Iter end, Func id_func, TILE_CATEGORY category,
                             const std::string &prefix )
{
    std::string missing_list;
    std::string missing_with_looks_like_list;
    for( ; begin != end; ++begin ) {
        const std::string id_string = id_func( begin );
        if( !tileset_ptr->find_tile_type( prefix + id_string ) &&
            !find_tile_looks_like( id_string, category, "" ) ) {
            missing_list.append( id_string + " " );
        } else if( !tileset_ptr->find_tile_type( prefix + id_string ) ) {
            missing_with_looks_like_list.append( id_string + " " );
        }
    }
    const std::string &category_name = TILE_CATEGORY_IDS[static_cast<size_t>( category )];
    DebugLog( D_INFO, DC_ALL ) << "Missing " << category_name << ": " << missing_list;
    DebugLog( D_INFO, DC_ALL ) << "Missing " << category_name <<
                                  " (but looks_like tile exists): " << missing_with_looks_like_list;
}

template <typename maptype>
void cata_tiles::tile_loading_report_map( const maptype &tiletypemap, TILE_CATEGORY category,
        const std::string &prefix )
{
    lr_generic( tiletypemap.begin(), tiletypemap.end(),
    []( const decltype( tiletypemap.begin() ) & v ) {
        return v->first.c_str();
    }, category, prefix );
}

template <typename Sequence>
void cata_tiles::tile_loading_report_seq_types( const Sequence &tiletypes, TILE_CATEGORY category,
        const std::string &prefix )
{
    lr_generic( tiletypes.begin(), tiletypes.end(),
    []( const decltype( tiletypes.begin() ) & v ) {
        return v->id.c_str();
    }, category, prefix );
}

template <typename Sequence>
void cata_tiles::tile_loading_report_seq_ids( const Sequence &tiletypes, TILE_CATEGORY category,
        const std::string &prefix )
{
    lr_generic( tiletypes.begin(), tiletypes.end(),
    []( const decltype( tiletypes.begin() ) & v ) {
        return v->c_str();
    }, category, prefix );
}

template <typename base_type>
void cata_tiles::tile_loading_report_count( const size_t count, TILE_CATEGORY category,
        const std::string &prefix )
{
    lr_generic( static_cast<size_t>( 0 ), count,
    []( const size_t i ) {
        return int_id<base_type>( i ).id().str();
    }, category, prefix );
}

#endif // TILES
