#include "domains/savegame/savegame_internal.h"

#include <map>
#include <string>
#include <string_view>

#include "domains/character/effect_source.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/map/mapdata.h"
#include "domains/map/point.h"
#include "domains/map/submap.h"
#include "domains/map/trap.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/json.h"
#include "domains/systems/type_id.h"

namespace ccb::internal::savegame_split
{

namespace
{

void write_rle_terrain( JsonOut &jsout, std::string_view ter, int num )
{
    jsout.start_array();
    jsout.write( ter );
    jsout.write( num );
    jsout.end_array();
}

} // namespace

void store_submap_uniform_terrain( JsonOut &jsout, const ter_id &uniform_ter )
{
    write_rle_terrain( jsout, uniform_ter.id().str(), SEEX * SEEY );
}

void store_submap_terrain_and_rad(
    JsonOut &jsout, const maptile_soa &m,
    const std::map<point_sm_ms, terrain_growth_state> &terrain_growth,
    const std::map<point_sm_ms, int> &finite_liquids )
{
    bool has_last = false;
    ter_id last_ter;
    int num_same = 1;
    for( int j = 0; j < SEEY; j++ ) {
        // NOLINTNEXTLINE(modernize-loop-convert)
        for( int i = 0; i < SEEX; i++ ) {
            const ter_id this_ter = m.ter[i][j];
            if( !has_last ) {
                last_ter = this_ter;
                has_last = true;
            } else if( this_ter == last_ter ) {
                num_same++;
            } else {
                const std::string &last_id = last_ter.obj().id.str();
                if( num_same == 1 ) {
                    // if there's only one element don't write as an array
                    jsout.write( last_id );
                } else {
                    write_rle_terrain( jsout, last_id, num_same );
                    num_same = 1;
                }
                last_ter = this_ter;
            }
        }
    }
    // Because of the RLE scheme we have to do one last pass
    const std::string &last_id = last_ter.obj().id.str();
    if( num_same == 1 ) {
        jsout.write( last_id );
    } else {
        write_rle_terrain( jsout, last_id, num_same );
    }
    jsout.end_array();

    jsout.member( "terrain_growth" );
    jsout.start_array();
    for( const auto &entry : terrain_growth ) {
        jsout.start_array();
        jsout.write( entry.first.x() );
        jsout.write( entry.first.y() );
        jsout.write( entry.second.fertilized_at );
        jsout.end_array();
    }
    jsout.end_array();

    jsout.member( "finite_liquids" );
    jsout.start_array();
    for( const auto &entry : finite_liquids ) {
        jsout.start_array();
        jsout.write( entry.first.x() );
        jsout.write( entry.first.y() );
        jsout.write( entry.second );
        jsout.end_array();
    }
    jsout.end_array();

    // Write out the radiation array in a simple RLE scheme (intensity, count pairs)
    jsout.member( "radiation" );
    jsout.start_array();
    int lastrad = -1;
    int count = 0;
    for( int j = 0; j < SEEY; j++ ) {
        for( int i = 0; i < SEEX; i++ ) {
            const int r = m.rad[i][j];
            if( r == lastrad ) {
                count++;
            } else {
                if( count ) {
                    jsout.write( count );
                }
                jsout.write( r );
                lastrad = r;
                count = 1;
            }
        }
    }
    jsout.write( count );
    jsout.end_array();
}

void store_submap_tile_contents( JsonOut &jsout, const submap &sm, const maptile_soa &m )
{
    jsout.member( "furniture" );
    jsout.start_array();
    for( int j = 0; j < SEEY; j++ ) {
        for( int i = 0; i < SEEX; i++ ) {
            if( const furn_id furn = m.frn[i][j] ) {
                jsout.start_array();
                jsout.write( i );
                jsout.write( j );
                jsout.write( furn.obj().id );
                jsout.end_array();
            }
        }
    }
    jsout.end_array();

    jsout.member( "items" );
    jsout.start_array();
    for( int j = 0; j < SEEY; j++ ) {
        for( int i = 0; i < SEEX; i++ ) {
            if( m.itm[i][j].empty() ) {
                continue;
            }
            jsout.write( i );
            jsout.write( j );
            jsout.write( m.itm[i][j] );
        }
    }
    jsout.end_array();

    jsout.member( "traps" );
    jsout.start_array();
    for( int j = 0; j < SEEY; j++ ) {
        for( int i = 0; i < SEEX; i++ ) {
            if( const trap_id trap_at = m.trp[i][j] ) {
                jsout.start_array();
                jsout.write( i );
                jsout.write( j );
                jsout.write( trap_at.id().str() );
                jsout.write( trap_at->trap_item_type );
                jsout.end_array();
            }
        }
    }
    jsout.end_array();

    jsout.member( "fields" );
    jsout.start_array();
    if( sm.field_count > 0 ) {
        for( int j = 0; j < SEEY; j++ ) {
            for( int i = 0; i < SEEX; i++ ) {
                if( m.fld[i][j].field_count() > 0 ) {
                    jsout.write( i );
                    jsout.write( j );
                    jsout.start_array();
                    for( const auto &elem : m.fld[i][j] ) {
                        const field_entry &cur = elem.second;
                        jsout.write( cur.get_field_type().id() );
                        jsout.write( cur.get_field_intensity() );
                        jsout.write( cur.get_field_age() );
                        cur.get_effect_source().serialize( jsout );
                    }
                    jsout.end_array();
                }
            }
        }
    }
    jsout.end_array();
}

} // namespace ccb::internal::savegame_split
