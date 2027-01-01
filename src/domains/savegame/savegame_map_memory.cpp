#include "domains/savegame/savegame_internal.h"

#include <algorithm>
#include <string>
#include <string_view>

#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/map/map_memory.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units_utility.h"
#include "domains/vehicles/vehicle_part_sprite.h"

void vehicle_part_sprite::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "id", id );
    jsout.member( "subtile", subtile );
    jsout.member( "rotation", rotation );
    jsout.member( "z_order", z_order );
    jsout.member( "angle", exact_angle_deg );
    jsout.member( "offset_x", offset_x );
    jsout.member( "offset_y", offset_y );
    jsout.member( "scale_x", scale_x );
    jsout.member( "scale_y", scale_y );
    jsout.member( "roof", is_roof );
    jsout.member( "cargo", has_cargo );
    jsout.member( "variant", variant );
    jsout.member( "furniture", carried_furn );
    if( tint ) {
        jsout.member( "tint", *tint );
    }
    jsout.end_object();
}

void vehicle_part_sprite::deserialize( const JsonObject &jo )
{
    jo.read( "id", id );
    jo.read( "subtile", subtile );
    jo.read( "rotation", rotation );
    jo.read( "z_order", z_order );
    jo.read( "angle", exact_angle_deg );
    jo.read( "offset_x", offset_x );
    jo.read( "offset_y", offset_y );
    jo.read( "scale_x", scale_x );
    jo.read( "scale_y", scale_y );
    jo.read( "roof", is_roof );
    jo.read( "cargo", has_cargo );
    jo.read( "variant", variant );
    jo.read( "furniture", carried_furn );
    jo.read( "tint", tint );
}

void mm_submap::serialize( JsonOut &jsout ) const
{
    jsout.start_array();

    // Uses RLE for compression.

    memorized_tile last;
    int num_same = 1;

    const auto write_seq = [&]() {
        jsout.start_array();
        jsout.write( num_same );
        jsout.write( static_cast<int>( last.symbol ) );
        jsout.write( last.ter_id );
        jsout.write( static_cast<int>( last.ter_subtile ) );
        jsout.write( static_cast<int>( last.ter_rotation ) );
        if( !last.get_dec_id().empty() ) {
            jsout.write( last.dec_id );
            jsout.write( static_cast<int>( last.dec_subtile ) );
            jsout.write( static_cast<int>( last.dec_rotation ) );
            if( !last.get_vehicle_parts().empty() ) {
                jsout.write( last.get_vehicle_parts() );
            }
        }
        jsout.end_array();
    };

    for( size_t y = 0; y < SEEY; y++ ) {
        for( size_t x = 0; x < SEEX; x++ ) {
            const memorized_tile &elem = get_tile( point_sm_ms( x, y ) );
            if( x == 0 && y == 0 ) {
                last = elem;
                continue;
            }
            if( last == elem ) {
                num_same += 1;
                continue;
            }
            write_seq();
            num_same = 1;
            last = elem;
        }
    }
    write_seq();

    jsout.end_array();
}

static ter_str_id migrate_memorized_terrain_id( const std::string_view ter_sv )
{
    const ter_str_id tid( ter_sv );
    const auto &migrations = ccb::internal::savegame_split::ter_migrations();
    if( !migrations.empty() ) {
        if( const auto it = migrations.find( tid ); it != migrations.end() ) {
            return it->second.first;
        }
    }
    return tid;
}

void mm_submap::deserialize( int version, const JsonArray &ja )
{
    if( version >= 1 ) {
        const size_t num_runs = ja.size();
        size_t tile_idx = 0;
        constexpr size_t kSubmapTiles = static_cast<size_t>( SEEX ) * static_cast<size_t>( SEEY );
        for( size_t run_i = 0; run_i < num_runs && tile_idx < kSubmapTiles; ++run_i ) {
            const JsonArray ja_tile = ja.get_array( run_i );
            const int run_len_raw = ja_tile.get_int( 0 );
            if( run_len_raw <= 0 ) {
                continue;
            }
            const size_t run_end =
                std::min( kSubmapTiles, tile_idx + static_cast<size_t>( run_len_raw ) );
            const size_t entry_sz = ja_tile.size();
            const auto sym = static_cast<char32_t>( ja_tile.get_int( 1 ) );
            const std::string_view ter_sv = ja_tile.get_string_view( 2 );
            const int ter_sub = ja_tile.get_int( 3 );
            const int ter_rot = ja_tile.get_int( 4 );
            if( entry_sz <= 5 && sym == 0 && ter_sv.empty() && ter_sub == 0 && ter_rot == 0 ) {
                tile_idx = run_end;
                continue;
            }

            memorized_tile run_tile;
            run_tile.symbol = sym;
            run_tile.ter_id = migrate_memorized_terrain_id( ter_sv );
            run_tile.ter_subtile = static_cast<int8_t>( ter_sub );
            run_tile.ter_rotation = static_cast<int8_t>( ter_rot );
            if( entry_sz > 5 ) {
                const std::string_view dec_sv = ja_tile.get_string_view( 5 );
                run_tile.dec_id.assign( dec_sv.data(), dec_sv.size() );
                run_tile.dec_subtile = static_cast<int8_t>( ja_tile.get_int( 6 ) );
                run_tile.dec_rotation = static_cast<int8_t>( ja_tile.get_int( 7 ) );
                if( entry_sz > 8 ) {
                    std::vector<vehicle_part_sprite> parts;
                    ja_tile.read( 8, parts );
                    run_tile.set_vehicle_parts( parts );
                }
            }
            if( run_tile != mm_submap::default_tile ) {
                if( tiles.empty() ) {
                    tiles.reserve( kSubmapTiles );
                    tiles.resize( kSubmapTiles, default_tile );
                }
                std::fill( tiles.begin() + static_cast<std::ptrdiff_t>( tile_idx ),
                           tiles.begin() + static_cast<std::ptrdiff_t>( run_end ), run_tile );
                dirty = true;
                ++dirty_rev;
            }
            tile_idx = run_end;
        }
        return;
    }

    size_t submap_array_idx = 0;

    // Legacy version 0 fallback (remove after 0.H comes out).
    memorized_tile tile;
    size_t remaining = 0;

    for( size_t y = 0; y < SEEY; y++ ) {
        for( size_t x = 0; x < SEEX; x++ ) {
            if( remaining > 0 ) {
                remaining -= 1;
            } else {
                const JsonArray ja_tile = ja.get_array( submap_array_idx++ );
                std::string id = ja_tile.get_string( 0 );
                if( string_starts_with( id, "t_" ) ) {
                    tile.ter_id = migrate_memorized_terrain_id( id );
                    tile.set_ter_subtile( ja_tile.get_int( 1 ) );
                    tile.set_ter_rotation( ja_tile.get_int( 2 ) );
                    tile.set_dec_id( "" );
                    tile.set_dec_subtile( 0 );
                    tile.set_dec_rotation( 0 );
                } else {
                    tile.set_ter_id( "" );
                    tile.set_ter_subtile( 0 );
                    tile.set_ter_rotation( 0 );
                    tile.set_dec_id( id );
                    tile.set_dec_subtile( ja_tile.get_int( 1 ) );
                    const int legacy_rotation = ja_tile.get_int( 2 );
                    if( string_starts_with( tile.dec_id, "vp_" ) ) {
                        const units::angle legacy_angle = units::from_degrees( legacy_rotation );
                        tile.set_dec_rotation( angle_to_dir4( legacy_angle - 270_degrees ) );
                    } else {
                        tile.set_dec_rotation( legacy_rotation );
                    }
                }
                tile.symbol = ja_tile.get_int( 3 );
                if( ja_tile.size() > 4 ) {
                    remaining = ja_tile.get_int( 4 ) - 1;
                }
            }
            if( tile != mm_submap::default_tile ) {
                set_tile( point_sm_ms( x, y ), tile );
            }
        }
    }
}

void mm_region::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "version", 2 );
    jsout.write( "data" );
    jsout.write_member_separator();
    jsout.start_array();
    for( size_t y = 0; y < MM_REG_SIZE; y++ ) {
        // NOLINTNEXTLINE(modernize-loop-convert)
        for( size_t x = 0; x < MM_REG_SIZE; x++ ) {
            const shared_ptr_fast<mm_submap> &sm = submaps[x][y];
            if( sm->is_empty() ) {
                jsout.write_null();
            } else {
                sm->serialize( jsout );
            }
        }
    }
    jsout.end_array();
    jsout.end_object();
}

void mm_region::deserialize( const JsonValue &ja )
{
    int version;
    JsonArray region_json;

    if( ja.test_array() ) { // legacy, remove after 0.H comes out
        version = 0;
        region_json = ja;
    } else {
        JsonObject region_obj = ja;
        version = region_obj.get_int( "version" );
        region_json = region_obj.get_array( "data" );
    }

    for( size_t y = 0; y < MM_REG_SIZE; y++ ) {
        // NOLINTNEXTLINE(modernize-loop-convert)
        for( size_t x = 0; x < MM_REG_SIZE; x++ ) {
            shared_ptr_fast<mm_submap> &sm = submaps[x][y];
            sm = make_shared_fast<mm_submap>();
            const JsonValue jsin = region_json.next_value();
            if( !jsin.test_null() ) {
                sm->deserialize( version, jsin );
            }
        }
    }
}
